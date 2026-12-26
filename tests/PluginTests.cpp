// Processor-level checks: every factory preset renders cleanly, state survives a save/load
// round trip, MIDI learn maps a CC, and undo/redo restores parameters.
#include "../source/PluginProcessor.h"
#include "../source/presets/StarPreset.h"
#include "../source/gui/DecayPanel.h"
#include "../source/gui/ModulationPanel.h"
#include <juce_audio_formats/juce_audio_formats.h>

using namespace airverbs;

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

static int failures = 0;
#define CHECK(c, msg) do { if (! (c)) { ++failures; std::cout << "  FAIL: " << msg << std::endl; } } while (0)

static void pump (int ms) { juce::Thread::sleep (ms); } // engines are built by the loader thread

struct Render { double rms = 0, peak = 0; bool finite = true; };

static Render render (AirverbsProcessor& p, double seconds, double sr, int block, juce::MidiBuffer* midi = nullptr)
{
    Render r;
    juce::AudioBuffer<float> buf (2, block);
    juce::MidiBuffer empty;
    juce::Random rnd (1);
    const int total = (int) (seconds * sr);
    double sq = 0; long n = 0;
    for (int pos = 0; pos < total; pos += block)
    {
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < block; ++i)
                buf.setSample (ch, i, ((pos + i) % (int) sr) < (int) (0.25 * sr) ? (rnd.nextFloat() * 2.0f - 1.0f) * 0.25f : 0.0f);
        p.processBlock (buf, midi != nullptr && pos == 0 ? *midi : empty);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < block; ++i)
            {
                const float s = buf.getSample (ch, i);
                if (! std::isfinite (s)) r.finite = false;
                r.peak = std::max (r.peak, (double) std::abs (s));
                sq += (double) s * s; ++n;
            }
    }
    r.rms = std::sqrt (sq / (double) std::max (1L, n));
    return r;
}

struct TestPlayHead : juce::AudioPlayHead
{
    double bpm = 120.0, ppq = 0.0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setBpm (bpm); info.setPpqPosition (ppq); info.setIsPlaying (true);
        return info;
    }
};

/** Sidechain, beat ducking and tempo sync */
/** Every value's own text, typed back in, must give that value: "50%" used to be read as 50 */
static void testTypedValues()
{
    std::cout << "Typed values:" << std::endl;
    AirverbsProcessor p;
    int wrong = 0;
    for (auto* prm : p.getParameters())
        for (float at : { 0.0f, 0.21f, 0.5f, 0.77f, 1.0f })
        {
            const auto text = prm->getText (at, 64);
            if (prm->getText (prm->getValueForText (text), 64) == text) continue;
            if (++wrong < 6) std::cout << "  " << prm->getName (40) << " misreads " << text << std::endl;
        }
    CHECK (wrong == 0, "typed values are misread");
}

static void testSyncAndSidechain()
{
    std::cout << "Sync and sidechain:" << std::endl;
    std::unique_ptr<AirverbsProcessor> proc (dynamic_cast<AirverbsProcessor*> (createPluginFilter()));
    auto& p = *proc;
    constexpr double sr = 48000.0;
    constexpr int block = 480;
    auto layout = p.getBusesLayout();
    layout.inputBuses.getReference (1) = juce::AudioChannelSet::stereo();
    CHECK (p.setBusesLayout (layout), "sidechain bus refused");
    p.setRateAndBufferSizeDetails (sr, block);
    p.prepareToPlay (sr, block);
    TestPlayHead head;
    p.setPlayHead (&head);
    auto set = [&p] (const juce::String& id, float plain) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (plain)); };
    set (ids::mix, 1.0f);
    pump (60);

    juce::MidiBuffer midi;
    juce::Random rnd (3);
    long position = 0;
    // Returns the wet level of each 10 ms block
    auto run = [&] (double seconds, bool key)
    {
        std::vector<double> levels;
        juce::AudioBuffer<float> buf (p.getTotalNumInputChannels(), block);
        for (int b = 0; b < (int) (seconds * sr) / block; ++b)
        {
            for (int ch = 0; ch < 4; ++ch)
                for (int i = 0; i < block; ++i)
                    buf.setSample (ch, i, ch < 2 ? (rnd.nextFloat() - 0.5f) * 0.1f : key ? (i % 40 < 20 ? 0.8f : -0.8f) : 0.0f);
            head.ppq = (double) position / sr * head.bpm / 60.0;
            p.processBlock (buf, midi);
            position += block;
            levels.push_back (buf.getRMSLevel (0, 0, block) + buf.getRMSLevel (1, 0, block));
        }
        return levels;
    };
    auto mean = [] (const std::vector<double>& v, size_t from, size_t to) { double s = 0; for (size_t i = from; i < to; ++i) s += v[i]; return s / (double) (to - from); };

    run (2.0, false);
    set (ids::duckSource, 1.0f); set (ids::duck, 1.0f);
    const auto open = run (1.0, false), held = run (1.0, true);
    CHECK (mean (open, 50, 100) > 1.0e-3, "sidechain ducking silenced the reverb with a silent key");
    CHECK (mean (held, 50, 100) < 0.2 * mean (open, 50, 100), "sidechain did not duck the reverb");
    set (ids::duckSource, 0.0f);
    const auto ignored = run (2.0, true);
    CHECK (mean (ignored, 100, 200) > 0.5 * mean (open, 50, 100), "sidechain used although the source is the input");

    // Ducking on the beat: at 120 bpm a quarter is 50 blocks
    set (ids::duckSource, 3.0f);
    position = 0;
    run (2.0, false);
    const auto beats = run (2.0, false);
    double early = 0, late = 0;
    for (size_t b = 0; b < 4; ++b) { early += mean (beats, b * 50 + 1, b * 50 + 6); late += mean (beats, b * 50 + 42, b * 50 + 49); }
    CHECK (early < 0.4 * late, "beat ducking does not follow the beat");

    // The orbit's position depends only on the song position
    set (ids::duck, 0.0f); set (ids::orbitSync, 4.0f); set (ids::orbitDepth, 1.0f); set (ids::vecX, 0.5f); set (ids::vecY, 0.5f);
    position = (long) (sr * 0.5) * 9; // bar 3, beat 2 = a quarter of the way round
    run (0.01, false);
    CHECK (std::abs (p.network.telemetry.posX.load() - 0.5f) < 0.03f && std::abs (p.network.telemetry.posY.load() - 1.0f) < 0.03f, "synced orbit is not where the song position puts it");

    // Pulsar listens to the sidechain
    set (ids::orbitDepth, 0.0f); set (ids::topology, (float) (int) Topology::Pulsar); set (ids::pulsarSource, 1.0f); set (ids::morph, 1.0f);
    run (2.0, false);
    const float quiet = p.network.telemetry.transient.load();
    run (0.02, true);
    CHECK (quiet < 0.05f && p.network.telemetry.transient.load() > 0.5f, "Pulsar does not follow the sidechain");

    CHECK (std::abs (SyncRates::predelayMs (4, 120.0) - 125.0) < 1.0e-9, "1/16 at 120 bpm");
    CHECK (std::abs (SyncRates::predelayMs (9, 60.0) - 500.0) < 1.0e-9, "1/4 at 60 bpm");
    CHECK (std::abs (SyncRates::predelayMs (9, 40.0) - 375.0) < 1.0e-9, "too long a pre-delay is not halved");
    p.setPlayHead (nullptr);
}

/** The LFOs, the follower, single stars and the impulse response */
static void testModulationStarsAndImpulse()
{
    std::cout << "Modulation, stars and impulse:" << std::endl;
    CHECK (std::abs (lfoValue (LfoShape::Sine, 0.25) - 1.0) < 1e-9 && std::abs (lfoValue (LfoShape::Triangle, 0.75) + 1.0) < 1e-9, "LFO shape");
    CHECK (lfoValue (LfoShape::Steps, 7.1) == lfoValue (LfoShape::Steps, 7.9) && lfoValue (LfoShape::Steps, 7.5) != lfoValue (LfoShape::Steps, 8.5), "Steps");
    for (double x = 0; x < 40; x += 0.01)
        for (int s = 0; s < (int) LfoShape::count; ++s) CHECK (std::abs (lfoValue ((LfoShape) s, x)) <= 1.0, "LFO out of range");
    for (double x = 0; x < 40; x += 0.01) CHECK (std::abs (lfoValue (LfoShape::Drift, x + 0.001) - lfoValue (LfoShape::Drift, x)) < 0.01, "Drift jumps");

    std::unique_ptr<AirverbsProcessor> proc (dynamic_cast<AirverbsProcessor*> (createPluginFilter()));
    auto& p = *proc;
    constexpr double sr = 48000.0;
    constexpr int block = 480;
    p.setPlayConfigDetails (2, 2, sr, block);
    p.prepareToPlay (sr, block);
    TestPlayHead head;
    p.setPlayHead (&head);
    auto set = [&p] (const juce::String& id, float plain) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (plain)); };
    auto value = [&p] (const juce::String& id) { return p.apvts.getRawParameterValue (id)->load(); };
    juce::MidiBuffer midi;
    juce::Random rnd (5);
    // Plays 10 ms and returns its level
    auto play = [&] (double seconds, float level)
    {
        juce::AudioBuffer<float> buf (2, block);
        head.ppq = seconds * head.bpm / 60.0;
        for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < block; ++i) buf.setSample (ch, i, (rnd.nextFloat() - 0.5f) * level);
        p.processBlock (buf, midi);
        return buf.getRMSLevel (0, 0, block);
    };

    // A square LFO of one bar opens and closes the mix (120 bpm: 2 s per bar)
    set (ids::mix, 0.5f);
    set (ids::lfo (0, "target"), (float) (int) ModTarget::ListenerX); set (ids::lfo (0, "shape"), (float) (int) LfoShape::Square);
    set (ids::lfo (0, "sync"), 5.0f); set (ids::lfo (0, "depth"), 1.0f);
    pump (60);
    play (0.5, 0.1f);
    CHECK (p.network.telemetry.posX.load() > 0.99f, "LFO does not move the listener right");
    play (1.5, 0.1f);
    CHECK (p.network.telemetry.posX.load() < 0.01f, "LFO does not move the listener left");
    CHECK (std::abs (value (ids::vecX) - 0.5f) < 1e-6f, "LFO changed the parameter itself");
    // Every target can be moved to both ends without trouble
    for (int t = 0; t < (int) ModTarget::count; ++t)
        for (float depth : { -1.0f, 1.0f })
        {
            set (ids::lfo (0, "target"), (float) t); set (ids::lfo (0, "depth"), depth);
            float loudest = 0.0f;
            for (int b = 0; b < 20; ++b) loudest = std::max (loudest, play (b * 0.1, 0.2f));
            CHECK (std::isfinite (loudest) && loudest < 2.0f, "target " << modTargetName (t) << " level " << loudest);
        }
    set (ids::lfo (0, "target"), 0.0f);

    // The follower rises with the input and falls at its release
    set (ids::followTarget, (float) (int) ModTarget::Regen); set (ids::followDepth, 0.0f); set (ids::followRelease, 100.0f);
    for (int b = 0; b < 10; ++b) play (0, 1.0f);
    CHECK (p.network.telemetry.modulator[2].load() > 0.9f, "follower does not rise");
    for (int b = 0; b < 50; ++b) play (0, 0.0f);
    CHECK (p.network.telemetry.modulator[2].load() < 0.05f, "follower does not fall");
    for (auto& cpu : p.network.telemetry.cpu) CHECK (cpu.load() > 0.0f && cpu.load() < 1.0f, "CPU reading " << cpu.load());

    // The padlock keeps the output section out of presets and Random
    {
        auto put = [&p] (const juce::String& id, float plain) { auto* prm = p.apvts.getParameter (id); prm->setValueNotifyingHost (prm->convertTo0to1 (plain)); };
        auto read = [&p] (const juce::String& id) { return p.apvts.getRawParameterValue (id)->load(); };
        put (ids::mix, 0.77f); put (ids::lowCut, 333.0f); put (ids::output, -5.0f); put (ids::size, 0.9f);
        p.setOutputLocked (true);
        p.presets.load (3); p.randomise (-1);
        CHECK (std::abs (read (ids::mix) - 0.77f) < 1e-3f && std::abs (read (ids::lowCut) - 333.0f) < 1.0f && std::abs (read (ids::output) + 5.0f) < 0.02f, "a locked output section was changed");
        CHECK (std::abs (read (ids::size) - 0.9f) > 1e-3f, "the lock kept more than the output section");
        p.presets.loadInit();
        CHECK (std::abs (read (ids::mix) - 0.77f) < 1e-3f, "Init changed a locked output section");
        juce::MemoryBlock saved; p.getStateInformation (saved);
        AirverbsProcessor q; q.setStateInformation (saved.getData(), (int) saved.getSize());
        CHECK (q.isOutputLocked(), "the lock is not saved with the project");
        p.setOutputLocked (false);
        p.presets.loadInit();
        CHECK (std::abs (read (ids::mix) - 0.77f) > 1e-3f, "unlocked, a preset should set the output section");
    }

    // A star carried from B to C, and undone
    const auto& reg = EngineRegistry::get();
    p.setSlotEngine (1, reg.indexOf ("Galactic3"));
    set (ids::control (1, 2), 0.77f); set (ids::pan (1), -0.4f); set (ids::predelaySync (1), 4.0f);
    p.history.commitNow();
    const auto star = StarPreset::capture (p, 1);
    const float oldEngine = value (ids::engine (2)), oldPan = value (ids::pan (2));
    CHECK (StarPreset::apply (p, 2, star, "test"), "star refused");
    CHECK ((int) value (ids::engine (2)) == reg.indexOf ("Galactic3") && std::abs (value (ids::control (2, 2)) - 0.77f) < 1e-4f
           && std::abs (value (ids::pan (2)) + 0.4f) < 1e-4f && (int) value (ids::predelaySync (2)) == 4, "star not carried over");
    p.history.undo();
    CHECK (value (ids::engine (2)) == oldEngine && std::abs (value (ids::pan (2)) - oldPan) < 1e-4f, "loading a star is not one undo step");
    CHECK (! StarPreset::apply (p, 2, "<AirverbsStar engine=\"nothing\"/>", "x") && ! StarPreset::apply (p, 2, "hello", "x"), "nonsense accepted as a star");
    CHECK (StarPreset::save (p, 1, "Airverbs Test Star") && StarPreset::list().size() == 1, "star not saved");
    CHECK (StarPreset::list().getFirst().loadFileAsString() == star, "saved star differs");
    StarPreset::list().getFirst().deleteFile();

    // An older session, without the new parameters, gets their defaults
    juce::MemoryBlock state;
    p.getStateInformation (state);
    auto xml = juce::AudioProcessor::getXmlFromBinary (state.getData(), (int) state.getSize());
    auto* params = xml->getChildByName ("AIRVERBS");
    CHECK (params != nullptr, "state layout");
    if (params != nullptr)
    {
        for (auto* e = params->getFirstChildElement(); e != nullptr;)
        {
            auto* next = e->getNextElement();
            if (e->getStringAttribute ("id").startsWith ("follow_")) params->removeChildElement (e, true);
            e = next;
        }
        juce::AudioProcessor::copyXmlToBinary (*xml, state);
        p.setStateInformation (state.getData(), (int) state.getSize());
        CHECK ((int) value (ids::followTarget) == 0 && std::abs (value (ids::followRelease) - 300.0f) < 0.5f, "old session kept the follower's settings");
    }

    // The impulse: a longer decay setting lasts longer, and the file holds what was rendered
    p.presets.loadInit();
    auto never = [] { return false; };
    ImpulseResponse shorter, longer;
    set (ids::decay, -0.6f);
    CHECK (ImpulseResponse::render (p.getSettings(), sr, 20.0, never, shorter), "render stopped");
    set (ids::decay, 0.6f);
    CHECK (ImpulseResponse::render (p.getSettings(), sr, 20.0, never, longer), "render stopped");
    std::cout << "  RT60 " << shorter.rt60[1] << " s and " << longer.rt60[1] << " s, " << shorter.seconds() << " s and " << longer.seconds() << " s long" << std::endl;
    CHECK (shorter.rt60[1] > 0.1 && longer.rt60[1] > 1.3 * shorter.rt60[1], "decay time does not follow Decay");
    for (auto& curve : longer.curve) for (size_t i = 1; i < curve.size(); ++i) CHECK (curve[i] <= curve[i - 1] + 1e-3f, "decay curve rises");
    CHECK (longer.left.back() == 0.0f && longer.right.back() == 0.0f, "a long tail is cut off");
    int asked = 0;
    ImpulseResponse stopped;
    CHECK (! ImpulseResponse::render (p.getSettings(), sr, 20.0, [&asked] { return ++asked > 3; }, stopped) && asked == 4, "render does not stop when asked");
    const auto file = juce::File::createTempFile (".wav");
    CHECK (writeImpulse (longer, file), "impulse not written");
    std::unique_ptr<juce::AudioFormatReader> reader (juce::WavAudioFormat().createReaderFor (file.createInputStream().release(), true));
    CHECK (reader != nullptr && reader->lengthInSamples == (juce::int64) longer.left.size() && reader->numChannels == 2 && reader->bitsPerSample == 24, "impulse file");
    if (reader != nullptr)
    {
        juce::AudioBuffer<float> buf (2, 48000);
        reader->read (&buf, 0, 48000, 0, true, true);
        float worst = 0.0f;
        for (int i = 0; i < 48000; ++i) worst = std::max (worst, std::abs (buf.getSample (1, i) - longer.right[(size_t) i]));
        CHECK (worst < 1.0e-6f, "impulse file differs by " << worst);
    }
    reader.reset();
    file.deleteFile();

    // The pop-ups
    set (ids::lfo (0, "target"), 3.0f); set (ids::lfo (0, "depth"), 0.5f);
    AirverbsLookAndFeel lnf;
    juce::LookAndFeel::setDefaultLookAndFeel (&lnf);
    auto picture = [] (juce::Component& c, const char* name)
    {
        const auto image = c.createComponentSnapshot (c.getLocalBounds(), true, 2.0f);
        if (const auto folder = juce::SystemStats::getEnvironmentVariable ("AIRVERBS_SHOTS", {}); folder.isNotEmpty())
        {
            juce::FileOutputStream out (juce::File (folder).getChildFile (name));
            out.setPosition (0); out.truncate();
            juce::PNGImageFormat().writeImageToStream (image, out);
        }
    };
    {
        ModulationPanel modulation (p);
        picture (modulation, "modulation.png");
        DecayPanel decay (p);
        for (int i = 0; i < 100 && ! decay.isReady(); ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        CHECK (decay.isReady(), "decay display never finished");
        picture (decay, "decay.png");
        set (ids::decay, 0.0f);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (400); // closed while it measures again
    }
    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    p.setPlayHead (nullptr);
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    std::unique_ptr<AirverbsProcessor> proc (dynamic_cast<AirverbsProcessor*> (createPluginFilter()));
    auto& p = *proc;
    const double sr = 48000.0;
    p.setPlayConfigDetails (2, 2, sr, 512);
    p.prepareToPlay (sr, 512);

    std::cout << "Factory presets (" << p.presets.getAll().size() << "):" << std::endl;
    for (int i = 0; i < (int) p.presets.getAll().size(); ++i)
    {
        const auto& pr = p.presets.getAll()[(size_t) i];
        if (! pr.factory) continue;
        p.presets.load (i);
        pump (40); // let the loader thread build the engines
        const auto r = render (p, 4.0, sr, 512);
        std::cout << "  " << juce::String (pr.name).paddedRight (' ', 26) << juce::String (pr.category).paddedRight (' ', 22)
                  << "rms " << juce::String (juce::Decibels::gainToDecibels (r.rms), 1) << " dB  peak "
                  << juce::String (juce::Decibels::gainToDecibels (r.peak), 1) << " dB" << std::endl;
        CHECK (r.finite, pr.name << " produced NaN/Inf");
        CHECK (r.peak < 4.0, pr.name << " too hot");
        CHECK (r.rms > 1.0e-4, pr.name << " silent");
        for (int s = 0; s < numSlots; ++s)
        {
            const int want = (int) p.apvts.getRawParameterValue (ids::engine (s))->load();
            CHECK (p.network.slot (s).getActiveEngine() == want, pr.name << " star " << s << " engine not active");
        }
    }

    std::cout << "State round trip:" << std::endl;
    p.presets.load (5);
    pump (40);
    p.midiLearn.startLearning (ids::mix);
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::controllerEvent (1, 74, 100), 0);
    render (p, 0.05, sr, 512, &midi);
    p.midiLearn.dispatchPending();
    CHECK (p.midiLearn.describeMapping (ids::mix) == "CC 74 Ch 1", "MIDI learn did not map CC 74");
    CHECK (std::abs (p.apvts.getRawParameterValue (ids::mix)->load() - 100.0f / 127.0f) < 0.01f, "learned CC did not move Mix");

    juce::MemoryBlock state;
    p.getStateInformation (state);
    std::unique_ptr<AirverbsProcessor> proc2 (dynamic_cast<AirverbsProcessor*> (createPluginFilter()));
    proc2->setPlayConfigDetails (2, 2, sr, 512);
    proc2->prepareToPlay (sr, 512);
    proc2->setStateInformation (state.getData(), (int) state.getSize());
    render (*proc2, 0.1, sr, 512); // engines are handed to the audio thread on the next block
    bool same = true;
    for (int i = 0; i < p.getParameters().size(); ++i)
        same &= std::abs (p.getParameters()[i]->getValue() - proc2->getParameters()[i]->getValue()) < 1.0e-5f;
    CHECK (same, "parameters differ after state round trip");
    CHECK (proc2->midiLearn.describeMapping (ids::mix) == "CC 74 Ch 1", "MIDI map lost in state");
    CHECK (proc2->presets.getCurrentName() == p.presets.getCurrentName(), "preset name lost in state");
    for (int s = 0; s < numSlots; ++s)
        CHECK (proc2->network.slot (s).getActiveEngine() == (int) proc2->apvts.getRawParameterValue (ids::engine (s))->load(),
               "engine not rebuilt after setState (star " << s << ")");

    std::cout << "Undo / redo:" << std::endl;
    p.history.reset();
    auto* decay = p.apvts.getParameter (ids::decay);
    const float before = decay->getValue();
    decay->beginChangeGesture(); decay->setValueNotifyingHost (0.9f); decay->endChangeGesture();
    p.history.commitNow();
    p.setSlotEngine (2, EngineRegistry::get().indexOf ("kPlateC"));
    CHECK ((int) p.apvts.getRawParameterValue (ids::engine (2))->load() == EngineRegistry::get().indexOf ("kPlateC"), "setSlotEngine failed");
    p.history.undo();
    CHECK ((int) p.apvts.getRawParameterValue (ids::engine (2))->load() != EngineRegistry::get().indexOf ("kPlateC"), "undo engine swap failed");
    p.history.undo();
    CHECK (std::abs (decay->getValue() - before) < 1.0e-5f, "undo of decay failed");
    p.history.redo();
    CHECK (std::abs (decay->getValue() - 0.9f) < 1.0e-5f, "redo of decay failed");
    std::cout << "  history: " << p.history.getLabels().joinIntoString (" | ") << std::endl;

    std::cout << "User preset save / load / delete:" << std::endl;
    const int before2 = (int) p.presets.getAll().size();
    CHECK (p.presets.saveUser ("Airverbs Test Preset", "Test", "temporary"), "save failed");
    CHECK ((int) p.presets.getAll().size() == before2 + 1, "saved preset not listed");
    const int idx = p.presets.getCurrentIndex();
    CHECK (idx >= 0 && ! p.presets.getAll()[(size_t) idx].factory, "saved preset not current");
    CHECK (p.presets.load (idx), "load user preset failed");
    {
        auto& pm = p.presets;
        CHECK (pm.listed (PresetManager::lastUsed).front() == idx && pm.listed (PresetManager::ownOnes).size() == 1, "last used or own presets not listed");
        pm.setFavourite (pm.getAll()[(size_t) idx], true);
        CHECK (pm.renameUser (idx, "Airverbs Renamed Preset") && pm.getCurrentName() == "Airverbs Renamed Preset", "rename failed");
        const int renamed = pm.getCurrentIndex();
        CHECK (renamed >= 0 && pm.isFavourite (pm.getAll()[(size_t) renamed]) && pm.listed (PresetManager::lastUsed).front() == renamed, "the renamed preset lost its star or its place");
        CHECK (pm.saveUser ("Airverbs Test Preset", "Test", "temporary") && ! pm.renameUser (pm.getCurrentIndex(), "Airverbs Renamed Preset"), "renaming replaced another preset");
        CHECK (pm.deleteUser (pm.getCurrentIndex()), "delete failed");

        // The arrows and Random stay within the group
        const auto category = pm.getAll()[0].category;
        const auto inside = pm.listed (category);
        pm.load (inside.front());
        pm.setGroup (category);
        for (size_t i = 1; i <= inside.size(); ++i)
            CHECK (pm.loadNext (1) && pm.getCurrentIndex() == inside[i % inside.size()], "the arrow left the group");
        CHECK (pm.loadNext (-1) && pm.getCurrentIndex() == inside.back(), "the back arrow left the group");
        for (int i = 0; i < 20; ++i)
        {
            const int was = pm.getCurrentIndex();
            CHECK (pm.loadRandom() && pm.getCurrentIndex() != was && pm.getAll()[(size_t) pm.getCurrentIndex()].category == category, "Random left the group");
        }
        pm.setGroup (PresetManager::lastUsed);
        const auto order = pm.listed (PresetManager::lastUsed);
        for (size_t i = 1; i < order.size(); ++i)
            CHECK (pm.loadNext (1) && pm.getCurrentIndex() == order[i], "stepping through the last used ones changed their order");
        pm.setGroup (PresetManager::everything);
        for (int i = 0; i < (int) pm.getAll().size(); ++i)
            if (pm.getAll()[(size_t) i].name == "Airverbs Renamed Preset") { CHECK (pm.load (i) && pm.deleteUser (i), "delete failed"); break; }
        CHECK (pm.listed (PresetManager::favouriteOnes).empty() && pm.listed (PresetManager::ownOnes).empty(), "a deleted preset left traces");
    }
    PresetManager::getUserDirectory().getChildFile ("Test").deleteRecursively();

    testTypedValues();
    testSyncAndSidechain();
    testModulationStarsAndImpulse();

    proc2.reset();
    proc.reset();
    std::cout << (failures == 0 ? "\nALL PASSED" : "\nFAILURES: " + std::to_string (failures)) << std::endl;
    return failures == 0 ? 0 : 1;
}
