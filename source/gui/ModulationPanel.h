#pragma once

#include "Widgets.h"

namespace airverbs
{

/** Pop-up with the two LFOs and the envelope follower */
class ModulationPanel : public juce::Component, private juce::Timer
{
public:
    explicit ModulationPanel (AirverbsProcessor&);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    juce::ComboBox& addChoice (const juce::String& paramID, const juce::String& tip);
    static int rowTop (int row) { return 38 + row * 150; }
    static juce::Rectangle<float> graph (int row) { return { 14.0f, (float) rowTop (row) + 100.0f, 392.0f, 40.0f }; }
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    int graphAt (juce::Point<float>) const;


    struct Row { std::unique_ptr<AirKnob> speed, depth; juce::ComboBox *first = nullptr, *second = nullptr, *target = nullptr; };

    AirverbsProcessor& processor;
    std::array<Row, 3> rows;
    juce::OwnedArray<juce::ComboBox> choices;
    juce::OwnedArray<juce::ComboBoxParameterAttachment> attachments;
    std::array<float, 3> shown {};
    std::array<std::array<float, 90>, 3> trail {};      // the last three seconds of each modulator
    int dragged = -1;
    juce::Point<float> last;
};

} // namespace airverbs
