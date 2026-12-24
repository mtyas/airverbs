#include "StarPreset.h"
#include "../PluginProcessor.h"

namespace airverbs
{

/** The star's parameters, named without the star's letter so that they fit every star */
static juce::StringArray suffixes()
{
    juce::StringArray s { "level", "pan", "width", "predelay", "predelay_sync", "mute" };
    for (int k = 0; k < EngineRegistry::maxControls; ++k) s.add ("p" + juce::String (k + 1));
    return s;
}

juce::File StarPreset::directory() { return PresetManager::getUserDirectory().getChildFile ("Stars"); }

juce::Array<juce::File> StarPreset::list()
{
    auto files = directory().findChildFiles (juce::File::findFiles, false, juce::String ("*") + extension);
    files.sort();
    return files;
}

juce::String StarPreset::capture (AirverbsProcessor& p, int slot)
{
    juce::XmlElement xml ("AirverbsStar");
    xml.setAttribute ("version", 1);
    xml.setAttribute ("engine", juce::String (EngineRegistry::get().info ((int) p.apvts.getRawParameterValue (ids::engine (slot))->load()).name));
    for (auto& suffix : suffixes())
    {
        auto* e = xml.createNewChildElement ("PARAM");
        e->setAttribute ("id", suffix);
        e->setAttribute ("value", p.apvts.getRawParameterValue (ids::slotPrefix (slot) + suffix)->load());
    }
    return xml.toString();
}

bool StarPreset::apply (AirverbsProcessor& p, int slot, const juce::String& text, const juce::String& name)
{
    const auto xml = juce::parseXML (text);
    if (xml == nullptr || ! xml->hasTagName ("AirverbsStar")) return false;
    const auto& reg = EngineRegistry::get();
    int engine = -1;
    for (int i = 0; i < reg.size(); ++i)
        if (xml->getStringAttribute ("engine") == juce::String (reg.info (i).name)) engine = i;
    if (engine < 0) return false;

    auto set = [&p] (const juce::String& id, float norm)
    {
        if (auto* param = p.apvts.getParameter (id))
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost (norm);
            param->endChangeGesture();
        }
    };
    p.history.beginAction ("Star " + ids::slotName (slot) + ": " + name);
    set (ids::engine (slot), p.apvts.getParameter (ids::engine (slot))->convertTo0to1 ((float) engine));
    for (auto& suffix : suffixes())
    {
        const auto id = ids::slotPrefix (slot) + suffix;
        auto* param = p.apvts.getParameter (id);
        const auto* e = xml->getChildByAttribute ("id", suffix);
        const auto value = e != nullptr ? (float) e->getDoubleAttribute ("value", param->convertFrom0to1 (param->getDefaultValue())) : param->convertFrom0to1 (param->getDefaultValue());
        set (id, param->convertTo0to1 (param->getNormalisableRange().snapToLegalValue (std::isfinite (value) ? value : 0.0f)));
    }
    p.history.commitNow();
    return true;
}

bool StarPreset::save (AirverbsProcessor& p, int slot, const juce::String& name)
{
    const auto clean = juce::File::createLegalFileName (name.trim());
    if (clean.isEmpty() || ! directory().createDirectory()) return false;
    return directory().getChildFile (clean + extension).replaceWithText (capture (p, slot));
}

} // namespace airverbs
