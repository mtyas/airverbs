#pragma once

#include "Widgets.h"

namespace airverbs
{

/** One "star": an Airwindows engine slot with its native controls. */
class StarPanel : public juce::Component
{
public:
    StarPanel (AirverbsProcessor&, int slot);
    ~StarPanel() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void updateMeters();
    AirKnob& getLevel() { return *level; }
    AirKnob& getPan() { return *pan; }

private:
    class EngineButton;
    void engineChanged (int index);
    void showEngineMenu();
    void stepEngine (int delta);
    void askForName();
    juce::Rectangle<int> cpuArea() const { return (juce::Rectangle<float> (250, 124, 66, 12) * ((float) getWidth() / 330.0f)).toNearestInt(); }

    AirverbsProcessor& processor;
    const int slot;
    const juce::Colour colour;
    std::unique_ptr<EngineButton> engineButton;
    IconButton prevButton { IconButton::Icon::Left, "Previous engine" };
    IconButton nextButton { IconButton::Icon::Right, "Next engine" };
    IconButton diceButton { IconButton::Icon::Dice, "Randomise this star" };
    std::unique_ptr<GlowToggle> mute;
    juce::ComboBox predelaySync;
    std::unique_ptr<juce::ComboBoxParameterAttachment> predelaySyncAttachment;
    juce::OwnedArray<AirKnob> natives;
    std::unique_ptr<AirKnob> level, pan, width, predelay;
    std::unique_ptr<juce::ParameterAttachment> engineAttachment;
    int engineIndex = 0;
    float energy = 0.0f, weight = 0.0f, cpu = 0.0f;
    int cpuTicks = 15;
};

} // namespace airverbs
