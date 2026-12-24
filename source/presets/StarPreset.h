#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace airverbs
{

class AirverbsProcessor;

/** One star's algorithm, controls and mix settings as a small XML file (*.airstar) or as text on the clipboard */
struct StarPreset
{
    static constexpr const char* extension = ".airstar";

    static juce::File directory();                      // the "Stars" folder beside the full presets
    static juce::Array<juce::File> list();              // sorted by name

    static juce::String capture (AirverbsProcessor&, int slot);
    /** One undo step. Returns false, changing nothing, if the text is no star or names an unknown algorithm */
    static bool apply (AirverbsProcessor&, int slot, const juce::String& xml, const juce::String& name);
    static bool save (AirverbsProcessor&, int slot, const juce::String& name);
};

} // namespace airverbs
