#include "ModulationPanel.h"
#include "../PluginProcessor.h"

namespace airverbs
{

static const juce::Colour modColour { 0xffc9b6ff };

ModulationPanel::ModulationPanel (AirverbsProcessor& p) : processor (p)
{
    for (int i = 0; i < 3; ++i)
    {
        auto& row = rows[(size_t) i];
        const bool lfo = i < 2;
        row.speed = std::make_unique<AirKnob> (p, lfo ? ids::lfo (i, "rate") : ids::followRelease, modColour);
        row.speed->setLabel (lfo ? "Rate" : "Release");
        row.speed->setDescription (lfo ? "Speed of this LFO when Sync is Free." : "How slowly the follower falls after the sound stops.");
        row.depth = std::make_unique<AirKnob> (p, lfo ? ids::lfo (i, "depth") : ids::followDepth, modColour, true);
        row.depth->setLabel ("Depth");
        row.depth->setDescription ("How far the target moves. Turn left to move it the other way.");
        addAndMakeVisible (*row.speed);
        addAndMakeVisible (*row.depth);
        if (lfo)
        {
            row.first = &addChoice (ids::lfo (i, "shape"), "Shape of the movement. Steps jumps to a new random value each cycle, Drift glides between them.");
            row.second = &addChoice (ids::lfo (i, "sync"), "Length of one cycle in the project's tempo, following the song position. Free uses the Rate knob.");
            row.second->onChange = [&row] { row.speed->setAlpha (row.second->getSelectedId() > 1 ? 0.4f : 1.0f); };
            row.second->onChange();
        }
        else
            row.first = &addChoice (ids::followSource, "Which signal the follower listens to. With no sidechain connected, the input is used.");
        row.target = &addChoice (lfo ? ids::lfo (i, "target") : ids::followTarget, "The control that moves. Off switches this modulator off.");
    }
    setSize (420, 490);
    startTimerHz (30);
}

juce::ComboBox& ModulationPanel::addChoice (const juce::String& id, const juce::String& tip)
{
    auto* box = choices.add (new juce::ComboBox());
    auto* param = processor.apvts.getParameter (id);
    box->addItemList (dynamic_cast<juce::AudioParameterChoice*> (param)->choices, 1);
    box->setTooltip (tip);
    attachments.add (new juce::ComboBoxParameterAttachment (*param, *box, nullptr));
    addAndMakeVisible (box);
    return *box;
}

void ModulationPanel::resized()
{
    for (int i = 0; i < 3; ++i)
    {
        auto& row = rows[(size_t) i];
        const int y = rowTop (i);
        row.speed->setBounds (12, y + 14, 70, 82);
        row.first->setBounds (92, y + 30, 100, 26);
        if (row.second != nullptr) row.second->setBounds (92, y + 62, 100, 26);
        row.target->setBounds (216, y + 45, 110, 26);
        row.depth->setBounds (338, y + 14, 70, 82);
    }
}

void ModulationPanel::timerCallback()
{
    for (int i = 0; i < 3; ++i)
    {
        auto& t = trail[(size_t) i];
        const float v = processor.network.telemetry.modulator[(size_t) i].load();
        std::move (t.begin() + 1, t.end(), t.begin());
        t.back() = v;
        shown[(size_t) i] = v;
        repaint (216, rowTop (i) + 78, 110, 8);
        repaint (graph (i).toNearestInt());
    }
}

int ModulationPanel::graphAt (juce::Point<float> p) const
{
    for (int i = 0; i < 3; ++i) if (graph (i).contains (p)) return i;
    return -1;
}

void ModulationPanel::mouseMove (const juce::MouseEvent& e)
{
    setMouseCursor (graphAt (e.position) >= 0 ? juce::MouseCursor::UpDownLeftRightResizeCursor : juce::MouseCursor::NormalCursor);
}

// The knobs do the work, so that MIDI learn, undo and the host see the same as when they are turned
void ModulationPanel::mouseDown (const juce::MouseEvent& e)
{
    dragged = e.mods.isPopupMenu() ? -1 : graphAt (e.position);
    last = e.position;
    if (dragged >= 0) for (auto* k : { rows[(size_t) dragged].speed.get(), rows[(size_t) dragged].depth.get() }) k->startedDragging();
}

void ModulationPanel::mouseDrag (const juce::MouseEvent& e)
{
    if (dragged < 0) return;
    const float fine = e.mods.isShiftDown() ? 0.15f : 1.0f;
    const auto move = [fine] (AirKnob& k, float amount)
    {
        k.setValue (k.proportionOfLengthToValue (juce::jlimit (0.0, 1.0, k.valueToProportionOfLength (k.getValue()) + fine * amount)), juce::sendNotificationSync);
    };
    auto& row = rows[(size_t) dragged];
    move (*row.speed, (e.position.x - last.x) / 392.0f * (dragged < 2 ? -1.0f : 1.0f));    // pulling the wave apart slows it down
    move (*row.depth, (last.y - e.position.y) / 120.0f);
    last = e.position;
}

void ModulationPanel::mouseUp (const juce::MouseEvent&)
{
    if (dragged >= 0) for (auto* k : { rows[(size_t) dragged].speed.get(), rows[(size_t) dragged].depth.get() }) k->stoppedDragging();
    dragged = -1;
}

void ModulationPanel::paint (juce::Graphics& g)
{
    g.fillAll (palette::panel);
    g.setFont (AirverbsLookAndFeel::font (12.0f));
    g.setColour (palette::textDim);
    g.drawText ("Movement added on top of the knobs. Drag a graph: sideways for speed, up and down for depth.", 14, 10, 396, 18, juce::Justification::centredLeft);
    for (int i = 0; i < 3; ++i)
    {
        const int y = rowTop (i);
        drawSectionTitle (g, { 14.0f, (float) y, 392.0f, 14.0f }, i < 2 ? "LFO " + juce::String (i + 1) : juce::String ("FOLLOWER"), modColour);
        g.setFont (AirverbsLookAndFeel::font (11.0f, true).withExtraKerningFactor (0.12f));
        g.setColour (palette::textFaint);
        g.drawText ("MOVES", 216, y + 28, 110, 14, juce::Justification::centredLeft);

        const juce::Rectangle<float> bar (216.0f, (float) y + 80.0f, 110.0f, 4.0f);
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.fillRoundedRectangle (bar, 2.0f);
        const float v = shown[(size_t) i], start = i < 2 ? bar.getCentreX() : bar.getX(), length = v * (i < 2 ? 0.5f : 1.0f) * bar.getWidth();
        g.setColour (modColour);
        g.fillRoundedRectangle (bar.withX (std::min (start, start + length)).withWidth (std::abs (length)), 2.0f);

        // The movement of the last three seconds, as tall as its depth, newest on the right
        const auto area = graph (i);
        g.setColour (juce::Colour (0xff07080a));
        g.fillRoundedRectangle (area, 4.0f);
        const bool on = rows[(size_t) i].target->getSelectedId() > 1;
        const float depth = (float) rows[(size_t) i].depth->getValue(), half = area.getHeight() * 0.5f - 4.0f;
        g.setColour (palette::line);
        g.fillRect (area.withHeight (1.0f).withCentre (area.getCentre()));
        juce::Path wave;
        const auto& t = trail[(size_t) i];
        for (size_t k = 0; k < t.size(); ++k)
        {
            const juce::Point<float> p (area.getX() + 4.0f + (area.getWidth() - 12.0f) * (float) k / (float) (t.size() - 1), area.getCentreY() - half * depth * t[k]);
            if (k == 0) wave.startNewSubPath (p); else wave.lineTo (p);
        }
        g.setColour (modColour.withAlpha (on ? 1.0f : 0.4f));
        g.strokePath (wave, juce::PathStrokeType (1.6f));
        g.fillEllipse (juce::Rectangle<float> (7.0f, 7.0f).withCentre ({ area.getRight() - 8.0f, area.getCentreY() - half * depth * t.back() }));
    }
}

} // namespace airverbs
