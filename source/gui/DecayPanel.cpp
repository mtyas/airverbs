#include "DecayPanel.h"
#include "../PluginProcessor.h"
#include <juce_audio_formats/juce_audio_formats.h>

namespace airverbs
{

static const juce::Colour bandColours[] = { juce::Colour (0xffe1b675), juce::Colour (0xff9fe7ff), juce::Colour (0xffc9b6ff) };

bool writeImpulse (const ImpulseResponse& ir, const juce::File& file)
{
    if (ir.left.empty() || (file.existsAsFile() && ! file.deleteFile())) return false;
    std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
    if (stream == nullptr) return false;
    auto writer = juce::WavAudioFormat().createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (ir.sampleRate).withNumChannels (2).withBitsPerSample (24));
    if (writer == nullptr) return false;
    const float* channels[] = { ir.left.data(), ir.right.data() };
    return writer->writeFromFloatArrays (channels, 2, (int) ir.left.size());
}

DecayPanel::DecayPanel (AirverbsProcessor& p) : juce::Thread ("Airverbs impulse"), processor (p)
{
    save.setTooltip ("Saves this reverb as a stereo WAV for convolution reverbs. Movement, ducking and freeze can't be part of it.");
    save.onClick = [this] { saveFile(); };
    save.setEnabled (false);
    addAndMakeVisible (save);
    setSize (460, 300);
    startTimer (150);
    timerCallback();
}

DecayPanel::~DecayPanel()
{
    stopTimer();
    stopThread (4000);
}

std::vector<float> DecayPanel::values() const
{
    std::vector<float> v;
    for (auto* p : processor.getParameters()) v.push_back (p->getValue());
    v.push_back ((float) processor.getSampleRate());
    return v;
}

void DecayPanel::timerCallback()
{
    if (finished.exchange (false))
    {
        stopThread (1000);
        result = std::move (working);
        ready = result != nullptr && ! result->left.empty();
        save.setEnabled (ready);
        repaint();
    }
    // Render again once the controls have come to rest
    const auto now = values();
    const bool still = now == lastValues || lastValues.empty();
    lastValues = now;
    if (! still || now == renderedValues) return;
    stopThread (4000);
    finished = false;
    renderedValues = now;
    settings = processor.getSettings();
    rate = processor.getSampleRate() > 0.0 ? processor.getSampleRate() : 48000.0;
    ready = false;
    save.setEnabled (false);
    startThread (juce::Thread::Priority::low);
    repaint();
}

void DecayPanel::run()
{
    auto ir = std::make_unique<ImpulseResponse>();
    if (! ImpulseResponse::render (settings, rate, 20.0, [this] { return threadShouldExit(); }, *ir)) return;
    working = std::move (ir);
    finished = true;
}

void DecayPanel::saveFile()
{
    const auto name = juce::File::createLegalFileName (processor.presets.getCurrentName());
    chooser = std::make_unique<juce::FileChooser> ("Save impulse response", juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile (name + ".wav"), "*.wav");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                          [safe = juce::Component::SafePointer<DecayPanel> (this)] (const juce::FileChooser& c)
    {
        const auto file = c.getResult();
        if (safe == nullptr || file == juce::File() || safe->result == nullptr) return;
        if (! writeImpulse (*safe->result, file.withFileExtension ("wav")))
            juce::NativeMessageBox::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::WarningIcon)
                .withTitle ("Could not save the impulse").withMessage (file.getFullPathName()).withButton ("OK"), nullptr);
    });
}

juce::RangedAudioParameter& DecayPanel::macro (bool tone) const { return *processor.apvts.getParameter (tone ? ids::tone : ids::decay); }

void DecayPanel::mouseMove (const juce::MouseEvent& e)
{
    setMouseCursor (plotArea().contains (e.position) ? juce::MouseCursor::UpDownLeftRightResizeCursor : juce::MouseCursor::NormalCursor);
}

void DecayPanel::mouseDown (const juce::MouseEvent& e)
{
    dragging = plotArea().contains (e.position) && ! e.mods.isPopupMenu();
    last = e.position;
    if (dragging) for (bool tone : { false, true }) macro (tone).beginChangeGesture();
    repaint();
}

void DecayPanel::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging) return;
    const float speed = (e.mods.isShiftDown() ? 0.15f : 1.0f) / 300.0f;
    macro (false).setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, macro (false).getValue() + speed * (e.position.x - last.x)));
    macro (true).setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, macro (true).getValue() + speed * (last.y - e.position.y)));
    last = e.position;
    repaint();
}

void DecayPanel::mouseUp (const juce::MouseEvent&)
{
    if (dragging) for (bool tone : { false, true }) macro (tone).endChangeGesture();
    dragging = false;
    repaint();
}

void DecayPanel::paint (juce::Graphics& g)
{
    g.fillAll (palette::panel);
    drawSectionTitle (g, { 14.0f, 10.0f, 80.0f, 14.0f }, "DECAY", palette::accent);
    const auto plot = plotArea();
    g.setColour (juce::Colour (0xff07080a));
    g.fillRoundedRectangle (plot, 4.0f);
    g.setFont (AirverbsLookAndFeel::font (11.0f));
    for (int db = 0; db <= 60; db += 20)
    {
        const float y = plot.getY() + plot.getHeight() * (float) db / 72.0f;
        g.setColour (palette::line);
        g.fillRect (plot.getX(), y, plot.getWidth(), 1.0f);
        g.setColour (palette::textDim);
        g.drawText (juce::String (-db) + " dB", 4, (int) y - 7, 38, 14, juce::Justification::centredRight);
    }
    if (! ready)
    {
        g.setFont (AirverbsLookAndFeel::font (14.0f));
        g.setColour (palette::textDim);
        g.drawText ("Measuring...", plot.reduced (10.0f), juce::Justification::topRight);
    }
    g.setFont (AirverbsLookAndFeel::font (12.0f));
    g.setColour (dragging ? palette::accent : palette::textDim);
    g.drawText (dragging ? "Decay " + macro (false).getCurrentValueAsText() + "    Tone " + macro (true).getCurrentValueAsText()
                         : juce::String ("Drag the graph: sideways for Decay, up and down for Tone"), 100, 8, 346, 18, juce::Justification::centredRight);
    if (result == nullptr || result->left.empty()) return;
    g.saveState();
    g.reduceClipRegion (plot.toNearestInt());
    for (size_t b = 0; b < ImpulseResponse::numBands; ++b)
    {
        juce::Path line;
        for (int i = 0; i < ImpulseResponse::numPoints; ++i)
        {
            const juce::Point<float> pt (plot.getX() + plot.getWidth() * (float) i / (float) (ImpulseResponse::numPoints - 1),
                                         plot.getY() - plot.getHeight() * std::max (-90.0f, result->curve[b][(size_t) i]) / 72.0f);
            if (i == 0) line.startNewSubPath (pt); else line.lineTo (pt);
        }
        g.setColour (bandColours[b].withAlpha (ready ? 1.0f : 0.35f));  // the old curve stays until the new one is measured
        g.strokePath (line, juce::PathStrokeType (1.8f));
    }
    g.restoreState();

    g.setFont (AirverbsLookAndFeel::font (11.0f));
    g.setColour (palette::textDim);
    g.drawText ("0 s", 46, 216, 60, 14, juce::Justification::centredLeft);
    g.drawText (juce::String (result->seconds(), 1) + " s", 386, 216, 60, 14, juce::Justification::centredRight);
    const char* names[] = { "Below 250 Hz", "250 Hz - 4 kHz", "Above 4 kHz" };
    for (int b = 0; b < ImpulseResponse::numBands; ++b)
    {
        const int y = 236 + b * 18;
        const double t = result->rt60[(size_t) b];
        g.setColour (bandColours[b]);
        g.fillEllipse (16.0f, (float) y + 5.0f, 7.0f, 7.0f);
        g.setFont (AirverbsLookAndFeel::font (13.0f));
        g.setColour (palette::text);
        g.drawText (names[b], 30, y, 110, 17, juce::Justification::centredLeft);
        g.drawText (t > 0.0 ? juce::String (t, 2) + " s to fall 60 dB" : juce::String ("no steady decay"), 144, y, 130, 17, juce::Justification::centredLeft);
    }
}

} // namespace airverbs
