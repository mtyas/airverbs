#include "StarPanel.h"
#include "../PluginProcessor.h"
#include "../presets/StarPreset.h"

namespace airverbs
{

class StarPanel::EngineButton : public juce::Button
{
public:
    EngineButton() : juce::Button ("engine") {}
    juce::String name, familyName;
    juce::Colour familyColour;

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (juce::Colour (down ? 0xff181a20 : 0xff0c0d11));
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (over ? palette::textFaint : palette::line);
        g.drawRoundedRectangle (r, 5.0f, 1.0f);
        auto pill = r.reduced (4.0f).removeFromLeft (r.getHeight() * 0.32f);
        g.setColour (familyColour);
        g.fillRoundedRectangle (pill.reduced (0.0f, 2.0f), 2.0f);
        auto text = r.withTrimmedLeft (r.getHeight() * 0.55f).withTrimmedRight (r.getHeight() * 0.7f);
        g.setFont (AirverbsLookAndFeel::font (r.getHeight() * 0.56f, true));
        g.setColour (palette::text);
        g.drawFittedText (name, text.toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);
        g.setFont (AirverbsLookAndFeel::font (r.getHeight() * 0.46f));
        g.setColour (familyColour.withAlpha (0.8f));
        const float nameW = juce::GlyphArrangement::getStringWidth (AirverbsLookAndFeel::font (r.getHeight() * 0.56f, true), name);
        g.drawFittedText (familyName, text.withTrimmedLeft (nameW + 8.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);
        juce::Path p;
        const float cx = r.getRight() - r.getHeight() * 0.4f, cy = r.getCentreY();
        p.addTriangle (cx - 4, cy - 2, cx + 4, cy - 2, cx, cy + 3);
        g.setColour (palette::textDim);
        g.fillPath (p);
    }
};

/** The letter. A click mutes the star */
class StarPanel::Badge : public GlowToggle
{
public:
    Badge (AirverbsProcessor& p, int slot, juce::Colour c) : GlowToggle (p, ids::mute (slot), ids::slotName (slot), c), processor (p), id (ids::mute (slot)), colour (c) {}

    void set (float newGlow, float newWeight) { glow = newGlow; weight = newWeight; repaint(); }

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        const auto r = getLocalBounds().toFloat();
        const auto badge = r.reduced (r.getWidth() * 0.13f);
        const bool off = getToggleState();
        if (! off)
            for (int i = 3; i > 0; --i)
            {
                g.setColour (colour.withAlpha (0.08f * glow * (float) i));
                g.fillEllipse (badge.expanded ((float) i * r.getWidth() * 0.04f));
            }
        g.setColour (off ? juce::Colour (0xff0b0c10) : colour.withAlpha (0.18f + 0.5f * weight));
        g.fillEllipse (badge);
        if (over || down) { g.setColour (juce::Colours::white.withAlpha (down ? 0.16f : 0.09f)); g.fillEllipse (badge); }
        g.setColour (off ? palette::warn : colour);
        g.drawEllipse (badge.reduced (0.75f), over ? 2.2f : 1.5f);
        g.setFont (AirverbsLookAndFeel::font (r.getHeight() * 0.5f, true));
        g.setColour (off ? palette::textFaint : juce::Colours::white);
        g.drawText (getButtonText(), badge, juce::Justification::centred);
        if (off)
        {
            g.setColour (palette::warn);
            g.drawLine ({ badge.getRelativePoint (0.17f, 0.83f), badge.getRelativePoint (0.83f, 0.17f) }, 2.0f);
        }
        if (processor.midiLearn.getLearningParam() == id) { g.setColour (palette::warn); g.drawEllipse (r.reduced (1.0f), 2.0f); }
    }

private:
    AirverbsProcessor& processor;
    juce::String id;
    juce::Colour colour;
    float glow = 0.0f, weight = 0.0f;
};

/** The star's level, with its meter inside. On both pages */
class StarPanel::Fader : public juce::Slider
{
public:
    Fader (AirverbsProcessor& p, int slot, juce::Colour c) : colour (c)
    {
        auto& param = *p.apvts.getParameter (ids::level (slot));
        setSliderStyle (juce::Slider::LinearVertical);
        setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        attachment = std::make_unique<juce::SliderParameterAttachment> (param, *this, nullptr);
        setDoubleClickReturnValue (true, param.convertFrom0to1 (param.getDefaultValue()));
        setPopupDisplayEnabled (true, true, nullptr);
        setTooltip ("Level of star " + ids::slotName (slot) + ", with its meter. Double-click for 0 dB.");
    }
    void setMeter (float energy)
    {
        const float now = juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (energy, -60.0f) + 60.0f) / 60.0f);
        if (std::abs (now - meter) > 0.004f) { meter = now; repaint(); }
    }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        const float w = r.getWidth();
        auto track = r.withSizeKeepingCentre (w * 0.32f, r.getHeight());
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillRoundedRectangle (track, track.getWidth() * 0.5f);
        g.setColour (colour.withAlpha (0.8f));
        g.fillRoundedRectangle (track.reduced (1.0f).withTrimmedTop ((track.getHeight() - 2.0f) * (1.0f - meter)), track.getWidth() * 0.4f);
        const float h = w * 0.42f, y = (1.0f - (float) valueToProportionOfLength (getValue())) * (r.getHeight() - h);
        auto thumb = juce::Rectangle<float> (0.0f, y, w, h).reduced (0.5f);
        g.setColour (juce::Colour (isMouseOverOrDragging() ? 0xff4b515e : 0xff363b46));
        g.fillRoundedRectangle (thumb, 3.0f);
        g.setColour (palette::text);
        g.fillRect (thumb.withSizeKeepingCentre (w * 0.62f, 1.5f));
    }
    void mouseEnter (const juce::MouseEvent& e) override { juce::Slider::mouseEnter (e); repaint(); }
    void mouseExit (const juce::MouseEvent& e) override { juce::Slider::mouseExit (e); repaint(); }

private:
    juce::Colour colour;
    float meter = 0.0f;
    std::unique_ptr<juce::SliderParameterAttachment> attachment;
};

class StarPanel::Tab : public juce::Button
{
public:
    Tab (const juce::String& name, juce::Colour c) : juce::Button (name), colour (c) {}
    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        auto r = getLocalBounds().toFloat();
        const bool on = getToggleState();
        g.setFont (AirverbsLookAndFeel::font (r.getHeight() * 0.66f, true));
        g.setColour (on || over ? palette::text : palette::textDim);
        g.drawText (getButtonText(), r.withTrimmedBottom (3.0f), juce::Justification::centred);
        g.setColour (on ? colour : palette::line);
        g.fillRect (r.removeFromBottom (on ? 2.0f : 1.0f));
    }
private:
    juce::Colour colour;
};

StarPanel::StarPanel (AirverbsProcessor& p, int s)
    : processor (p), slot (s), colour (palette::star (s))
{
    engineButton = std::make_unique<EngineButton>();
    engineButton->setTooltip ("Choose the Airwindows algorithm for star " + ids::slotName (s));
    engineButton->onClick = [this] { showEngineMenu(); };
    addAndMakeVisible (*engineButton);

    for (auto* b : { &prevButton, &nextButton, &diceButton })
    {
        b->accent = colour;
        addAndMakeVisible (*b);
    }
    prevButton.onClick = [this] { stepEngine (-1); };
    nextButton.onClick = [this] { stepEngine (1); };
    diceButton.onClick = [this] { processor.randomise (slot); };

    mute = std::make_unique<Badge> (processor, s, colour);
    mute->setTooltip ("Click to mute or unmute this star. In Chain, Twin and Bloom a muted star becomes a bypass so the signal flows through.");
    mute->onStateChange = [this] { if (mute->getToggleState() != muted) showMuted(); };
    addAndMakeVisible (*mute);
    fader = std::make_unique<Fader> (processor, s, colour);
    addAndMakeVisible (*fader);
    reverbTab = std::make_unique<Tab> ("Reverb", colour);
    mixTab = std::make_unique<Tab> ("Mix", colour);
    reverbTab->setTooltip ("The controls of this reverb. Shift-click: for all four stars.");
    mixTab->setTooltip ("Level, pan, width and predelay. Shift-click: for all four stars.");
    for (auto* t : { reverbTab.get(), mixTab.get() })
    {
        t->onClick = [this, t]
        {
            const bool wanted = t == mixTab.get();
            if (juce::ModifierKeys::currentModifiers.isShiftDown() && onPageForAll) onPageForAll (wanted);
            else showMix (wanted);
        };
        addAndMakeVisible (*t);
    }

    for (int k = 0; k < EngineRegistry::maxControls; ++k)
        addAndMakeVisible (natives.add (new AirKnob (processor, ids::control (s, k), colour)));

    level    = std::make_unique<AirKnob> (processor, ids::level (s), colour.withMultipliedSaturation (0.5f));
    pan      = std::make_unique<AirKnob> (processor, ids::pan (s), colour.withMultipliedSaturation (0.5f), true);
    width    = std::make_unique<AirKnob> (processor, ids::slotWidth (s), colour.withMultipliedSaturation (0.5f));
    predelay = std::make_unique<AirKnob> (processor, ids::predelay (s), colour.withMultipliedSaturation (0.5f));
    level->setDescription ("Output level of this star. In series topologies it also sets how hard it drives the next star.");
    pan->setDescription ("Balance of this star's return.");
    width->setDescription ("Stereo width of this star's return: 0% mono, 100% as-is, 200% extra wide.");
    predelay->setDescription ("Delay before this star, up to 500 ms. Offset the stars to build early and late fields.");
    for (auto* k : { level.get(), pan.get(), width.get(), predelay.get() })
        addAndMakeVisible (*k);

    predelaySync.addItemList ({ "Free", "1/64", "1/32", "1/16 T", "1/16", "1/8 T", "1/16 D", "1/8", "1/8 D", "1/4" }, 1);
    predelaySync.setTooltip ("Predelay as a note length in the project's tempo. Free uses the Predelay knob. Lengths over 500 ms are halved until they fit.");
    predelaySyncAttachment = std::make_unique<juce::ComboBoxParameterAttachment> (*processor.apvts.getParameter (ids::predelaySync (s)), predelaySync, nullptr);
    predelaySync.onChange = [this] { predelay->setAlpha (predelaySync.getSelectedId() > 1 ? 0.4f : 1.0f); };
    predelaySync.onChange();
    addAndMakeVisible (predelaySync);

    auto* engineParam = processor.apvts.getParameter (ids::engine (s));
    engineAttachment = std::make_unique<juce::ParameterAttachment> (*engineParam, [this] (float v) { engineChanged ((int) v); }, nullptr);
    engineAttachment->sendInitialUpdate();
    showMix ((bool) processor.uiState.getProperty ("mixPage" + ids::slotName (s), false));
    showMuted();
}

StarPanel::~StarPanel() = default;

void StarPanel::showMix (bool wanted)
{
    mixPage = wanted;
    processor.uiState.setProperty ("mixPage" + ids::slotName (slot), wanted, nullptr);
    reverbTab->setToggleState (! mixPage, juce::dontSendNotification);
    mixTab->setToggleState (mixPage, juce::dontSendNotification);
    const int used = (int) EngineRegistry::get().info (engineIndex).controls.size();
    for (int k = 0; k < natives.size(); ++k) natives[k]->setVisible (! mixPage && k < used);
    for (auto* c : std::initializer_list<juce::Component*> { level.get(), pan.get(), width.get(), predelay.get(), &predelaySync }) c->setVisible (mixPage);
    resized();
    repaint();
}

/** A muted star is drawn dimmed */
void StarPanel::showMuted()
{
    muted = mute->getToggleState();
    for (auto* k : natives) k->setAlpha (muted ? 0.45f : 1.0f);
    for (auto* k : { level.get(), pan.get(), width.get() }) if (k != nullptr) k->setAlpha (muted ? 0.45f : 1.0f);
    fader->setAlpha (muted ? 0.45f : 1.0f);
    repaint();
}

void StarPanel::engineChanged (int index)
{
    engineIndex = EngineRegistry::get().clampIndex (index);
    const auto& info = EngineRegistry::get().info (engineIndex);
    engineButton->name = info.name;
    engineButton->familyName = EngineRegistry::get().familyNames()[(size_t) info.family];
    engineButton->familyColour = palette::family (info.family);
    engineButton->setTooltip (juce::String (info.description) + "\n\nClick to choose another of the 53 Airwindows reverbs.");
    engineButton->repaint();

    for (int k = 0; k < natives.size(); ++k)
    {
        auto* knob = natives[k];
        if (k < (int) info.controls.size())
        {
            const auto c = info.controls[(size_t) k];
            knob->setLabel (c.name);
            knob->setValueFormatter ([c] (float v) { return juce::String (c.formatValue (v)); });
            juce::String role;
            switch (c.role)
            {
                case ParamRole::Size:     role = "Follows the global Size macro."; break;
                case ParamRole::Decay:
                case ParamRole::DecayInv: role = "Follows the global Decay macro."; break;
                case ParamRole::Tone:
                case ParamRole::ToneInv:  role = "Follows the global Tone macro."; break;
                default: break;
            }
            knob->setDescription ("Native " + juce::String (info.name) + " control. " + role);
        }
        knob->setVisible (! mixPage && k < (int) info.controls.size());
    }
    resized();
    repaint();
}

void StarPanel::stepEngine (int delta)
{
    const int n = EngineRegistry::get().size();
    processor.setSlotEngine (slot, ((engineIndex + delta) % n + n) % n);
}

void StarPanel::showEngineMenu()
{
    const auto& reg = EngineRegistry::get();
    juce::PopupMenu menu;
    menu.addSectionHeader ("Star " + ids::slotName (slot) + " - Airwindows engines");
    for (size_t f = 0; f < reg.familyNames().size(); ++f)
    {
        juce::PopupMenu sub;
        bool containsCurrent = false;
        for (int i = 0; i < reg.size(); ++i)
            if (reg.info (i).family == (int) f)
            {
                sub.addItem (i + 1, reg.info (i).name, true, i == engineIndex);
                containsCurrent |= i == engineIndex;
            }
        menu.addSubMenu (reg.familyNames()[f], sub, true, nullptr, containsCurrent);
    }
    menu.addSeparator();
    menu.addItem (1000, "Random engine");
    menu.addSeparator();
    juce::PopupMenu saved;
    const auto files = StarPreset::list();
    for (int i = 0; i < files.size(); ++i) saved.addItem (2000 + i, files[i].getFileNameWithoutExtension());
    menu.addSubMenu ("Load star", saved, ! files.isEmpty());
    menu.addItem (1001, "Save this star...");
    menu.addItem (1002, "Copy star");
    menu.addItem (1003, "Paste star", juce::SystemClipboard::getTextFromClipboard().contains ("<AirverbsStar"));
    menu.addItem (1004, "Show star folder", StarPreset::directory().isDirectory());
    juce::Component::SafePointer<StarPanel> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (engineButton.get()).withMinimumWidth (engineButton->getWidth()),
                        [safe, files] (int r)
    {
        if (safe == nullptr || r == 0) return;
        auto& p = safe->processor;
        const int star = safe->slot;
        if (r >= 2000) { StarPreset::apply (p, star, files[r - 2000].loadFileAsString(), files[r - 2000].getFileNameWithoutExtension()); return; }
        if (r == 1001) { safe->askForName(); return; }
        if (r == 1002) { juce::SystemClipboard::copyTextToClipboard (StarPreset::capture (p, star)); return; }
        if (r == 1003) { StarPreset::apply (p, star, juce::SystemClipboard::getTextFromClipboard(), "paste"); return; }
        if (r == 1004) { StarPreset::directory().revealToUser(); return; }
        if (r == 1000) r = juce::Random::getSystemRandom().nextInt (EngineRegistry::get().size()) + 1;
        safe->processor.setSlotEngine (safe->slot, r - 1);
    });
}

void StarPanel::askForName()
{
    auto* window = new juce::AlertWindow ("Save star " + ids::slotName (slot), "Its algorithm, controls and mix settings can be loaded into any star.", juce::MessageBoxIconType::NoIcon, this);
    window->addTextEditor ("name", engineButton->name);
    window->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    window->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<StarPanel> (this), window] (int r)
    {
        if (r == 1 && safe != nullptr) StarPreset::save (safe->processor, safe->slot, window->getTextEditorContents ("name"));
    }), true);
}

void StarPanel::resized()
{
    const float s = (float) getWidth() / 330.0f;
    auto R = [s] (float x, float y, float w, float h) { return juce::Rectangle<float> (x * s, y * s, w * s, h * s).toNearestInt(); };

    engineButton->setBounds (R (44, 14, 176, 26));
    prevButton.setBounds (R (224, 14, 26, 26));
    nextButton.setBounds (R (252, 14, 26, 26));
    diceButton.setBounds (R (288, 14, 28, 26));

    mute->setBounds (R (8, 10, 34, 34));
    reverbTab->setBounds (R (14, 47, 74, 20));
    mixTab->setBounds (R (90, 47, 52, 20));
    fader->setBounds (R (298, 74, 20, 142));

    // Up to four controls stand in one row, below what the reverb is; five or six in two rows
    const int used = (int) EngineRegistry::get().info (engineIndex).controls.size();
    const float text = 15.5f * s;
    for (int k = 0; k < juce::jmin (used, natives.size()); ++k)
    {
        const int perRow = used > 4 ? 3 : used, row = k / perRow, inRow = juce::jmin (perRow, used - row * perRow);
        const float w = used > 4 ? 92.0f : 70.0f, x0 = 12.0f + (280.0f - w * (float) inRow) * 0.5f;
        natives[k]->setTextHeight (text);
        natives[k]->setBounds (used > 4 ? R (x0 + w * (float) (k % perRow), 70.0f + 75.0f * (float) row, w, 74) : R (x0 + w * (float) k, 112, w, 104));
    }
    int i = 0;
    for (auto* k : { level.get(), pan.get(), width.get(), predelay.get() })
    {
        k->setTextHeight (text);
        k->setBounds (R (12.0f + 70.0f * (float) i++, 76, 70, 98));
    }
    predelaySync.setBounds (R (190, 186, 94, 26));
}

void StarPanel::updateMeters()
{
    const float e = processor.network.telemetry.energy[(size_t) slot].load();
    const float w = processor.network.telemetry.weight[(size_t) slot].load();
    // A fresh figure twice a second is easier to read
    if (++cpuTicks >= 15)
    {
        cpuTicks = 0;
        const float now = processor.network.telemetry.cpu[(size_t) slot].load() * 100.0f;
        if (std::abs (now - cpu) > 0.05f) { cpu = now; repaint (cpuArea()); }
    }
    if (std::abs (e - energy) > 0.002f || std::abs (w - weight) > 0.01f)
    {
        energy = e; weight = w;
        mute->set (juce::jlimit (0.0f, 1.0f, std::sqrt (energy) * 2.5f), weight);
        fader->setMeter (energy);
    }
}

void StarPanel::paint (juce::Graphics& g)
{
    const float s = (float) getWidth() / 330.0f;
    const auto& info = EngineRegistry::get().info (engineIndex);
    const float alpha = muted ? 0.5f : 1.0f;

    g.setFont (AirverbsLookAndFeel::font (12.5f * s));
    g.setColour (muted ? palette::warn : palette::textDim);
    g.drawText (muted ? juce::String ("Muted") : "CPU " + juce::String (cpu, 1) + "%", cpuArea(), juce::Justification::centredRight);

    if (mixPage)
    {
        g.setColour (palette::textDim.withMultipliedAlpha (alpha));
        g.setFont (AirverbsLookAndFeel::font (13.0f * s));
        g.drawText ("Predelay in time with the song", juce::Rectangle<float> (14 * s, 186 * s, 172 * s, 26 * s), juce::Justification::centredLeft);
    }
    else if (info.controls.size() <= 4)
    {
        const bool none = info.controls.empty();
        g.setFont (AirverbsLookAndFeel::font (13.5f * s));
        g.setColour (palette::textDim.withMultipliedAlpha (alpha));
        g.drawFittedText (none ? juce::String (info.description) + "\nIt has no controls of its own." : juce::String (info.description),
                          juce::Rectangle<float> (14 * s, 74 * s, 274 * s, (none ? 120.0f : 34.0f) * s).toNearestInt(), juce::Justification::centredLeft, none ? 5 : 2, 0.9f);
    }
}

} // namespace airverbs
