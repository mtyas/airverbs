#pragma once

#include "Widgets.h"
#include "../dsp/ImpulseResponse.h"

namespace airverbs
{

/** Writes a 24-bit stereo WAV */
bool writeImpulse (const ImpulseResponse&, const juce::File&);

/** Pop-up showing how the current reverb dies away, with a button to save it as an impulse response */
class DecayPanel : public juce::Component, private juce::Timer, private juce::Thread
{
public:
    explicit DecayPanel (AirverbsProcessor&);
    ~DecayPanel() override;

    void paint (juce::Graphics&) override;
    void resized() override { save.setBounds (getWidth() - 184, getHeight() - 40, 170, 28); }
    bool isReady() const { return ready; }

private:
    void timerCallback() override;
    void run() override;
    void saveFile();
    std::vector<float> values() const;

    AirverbsProcessor& processor;
    juce::TextButton save { "Save impulse..." };
    std::unique_ptr<juce::FileChooser> chooser;
    std::vector<float> renderedValues, lastValues;
    NetworkParams settings;
    double rate = 48000.0;
    std::unique_ptr<ImpulseResponse> working, result;   // working belongs to the thread while it runs
    std::atomic<bool> finished { false };
    bool ready = false;
};

} // namespace airverbs
