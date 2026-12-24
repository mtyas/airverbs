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
    setSize (420, 346);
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
        const float v = processor.network.telemetry.modulator[(size_t) i].load();
        if (std::abs (v - shown[(size_t) i]) < 0.005f) continue;
        shown[(size_t) i] = v;
        repaint (216, rowTop (i) + 78, 110, 8);
    }
}

void ModulationPanel::paint (juce::Graphics& g)
{
    g.fillAll (palette::panel);
    g.setFont (AirverbsLookAndFeel::font (13.0f));
    g.setColour (palette::textDim);
    g.drawText ("Movement added on top of the knobs", 14, 10, 390, 18, juce::Justification::centredLeft);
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
    }
}

} // namespace airverbs
