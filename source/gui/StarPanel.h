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
    /** The panel's two pages: the reverb's own controls, or level, pan, width and predelay */
    void showMix (bool);
    std::function<void (bool mixPage)> onPageForAll; // shift-click on a tab

private:
    class EngineButton;
    class Badge;
    class Fader;
    class Tab;
    void engineChanged (int index);
    void showEngineMenu();
    void stepEngine (int delta);
    void askForName();
    juce::Rectangle<int> cpuArea() const { return (juce::Rectangle<float> (226, 47, 92, 18) * ((float) getWidth() / 330.0f)).toNearestInt(); }

    AirverbsProcessor& processor;
    const int slot;
    const juce::Colour colour;
    std::unique_ptr<EngineButton> engineButton;
    IconButton prevButton { IconButton::Icon::Left, "Previous engine" };
    IconButton nextButton { IconButton::Icon::Right, "Next engine" };
    IconButton diceButton { IconButton::Icon::Dice, "Randomise this star" };
    std::unique_ptr<Badge> mute;
    std::unique_ptr<Fader> fader;
    std::unique_ptr<Tab> reverbTab, mixTab;
    bool mixPage = false, muted = false;
    void showMuted();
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
