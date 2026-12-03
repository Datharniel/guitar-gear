#include "TestHelpers.h"

#include "dsp/drums/DrumMachine.h"
#include "engine/DrumLibrary.h"
#include "engine/MidiMapping.h"
#include "plugin/Parameters.h"
#include "plugin/PluginProcessor.h"
#include "plugin/Rig.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>

namespace
{

using dsg::DrumHit;
using dsg::DrumPattern;
using dsg::DrumVoice;

constexpr double rate = 48000.0;

/** A pattern with a kick on every beat of a 4/4 bar of 16ths. */
DrumPattern kickOnTheBeat()
{
    DrumPattern p;
    p.parts[DrumPattern::groove][(size_t) DrumVoice::kick] = dsg::laneFromText("x... x... x... x...");
    return p;
}

/** Runs the machine for `seconds` in blocks of 100 (an odd size on purpose); returns the output. */
std::vector<float> run(dsg::DrumMachine& machine, double seconds, bool playing, dsg::Metronome::Transport transport = {},
                       std::function<void(int)> beforeBlock = {})
{
    const int total = (int) (seconds * rate);
    std::vector<float> left((size_t) total, 0.0f), right((size_t) total, 0.0f);
    const double beatsPerSample = transport.bpm / 60.0 / rate;

    for (int position = 0; position < total; position += 100)
    {
        const int n = std::min(100, total - position);

        if (beforeBlock)
            beforeBlock(position);

        auto blockTransport = transport;

        if (transport.ppq)
            blockTransport.ppq = *transport.ppq + beatsPerSample * position;

        machine.process(left.data() + position, right.data() + position, n, playing, blockTransport, 1.0f);
    }

    return left;
}

int hits(const dsg::DrumMachine& machine, DrumVoice voice) { return machine.getHitCount(voice); }

} // namespace

TEST_CASE("Drum patterns: every factory lane fits its grid, and JSON keeps everything", "[drums]")
{
    REQUIRE(dsg::factoryDrumPatternsAreWellFormed());
    REQUIRE(dsg::factoryDrumPatterns().size() >= 12);

    for (const auto& named : dsg::factoryDrumPatterns())
    {
        INFO(named.name.toStdString());
        REQUIRE(dsg::drumStyles().contains(named.style));
        REQUIRE_FALSE(named.pattern.partIsEmpty(DrumPattern::groove));
        REQUIRE_FALSE(named.pattern.partIsEmpty(DrumPattern::fill));

        const auto back = dsg::drumPatternFromVar(juce::JSON::parse(juce::JSON::toString(dsg::drumPatternToVar(named))));
        REQUIRE(back.has_value());
        REQUIRE(back->name == named.name);
        REQUIRE(back->style == named.style);
        REQUIRE(back->pattern == named.pattern);
    }

    REQUIRE(dsg::laneToText(dsg::laneFromText("X.x. g... | ..x. ...."), 16) == "X.x.g.....x.....");
    REQUIRE_FALSE(dsg::drumPatternFromVar(juce::var()).has_value());
}

TEST_CASE("Drum patterns: a new grid keeps every hit at its time", "[drums]")
{
    DrumPattern p;
    auto& snare = p.parts[DrumPattern::groove][(size_t) DrumVoice::snare];
    snare = dsg::laneFromText("X... x... ..g. x...");

    p.resize(4, 2); // 8ths: the 16th "and-a" (step 10) goes to the nearest 8th
    REQUIRE(dsg::laneToText(snare, p.numSteps()) == "X.x..gx.");

    p.resize(4, 4); // back to 16ths: the hits stay on their beats
    REQUIRE(dsg::laneToText(snare, p.numSteps()) == "X...x.....g.x...");

    p.resize(3, 4); // a shorter bar drops the fourth beat
    REQUIRE(dsg::laneToText(snare, p.numSteps()) == "X...x.....g.");
}

TEST_CASE("Drum machine: on its own it starts on the first beat and keeps time at any block size", "[drums]")
{
    dsg::DrumMachine machine;
    machine.prepare(rate);
    machine.setPattern(kickOnTheBeat());

    dsg::Metronome::Transport transport;
    transport.bpm = 120.0;
    const auto out = run(machine, 2.0, true, transport);

    REQUIRE(hits(machine, DrumVoice::kick) == 4); // 2 s at 120 BPM: four beats, the first at once
    REQUIRE(machine.getLastHitSample(DrumVoice::kick) == 72000); // the fourth beat, at 1.5 s, to the sample
    REQUIRE(machine.getStep() == 15); // the last 16th of the bar
    REQUIRE(dsg::test::allFinite(out));
    REQUIRE(dsg::test::rmsDb(out) > -40.0f);
}

TEST_CASE("Drum machine: swing moves every second 16th later", "[drums]")
{
    for (const float swing : { 0.0f, 1.0f })
    {
        dsg::DrumMachine machine;
        machine.prepare(rate);
        DrumPattern p;
        p.swing = swing;
        p.parts[DrumPattern::groove][(size_t) DrumVoice::closedHat] = dsg::laneFromText(".x.. .... .... ....");
        machine.setPattern(p);

        dsg::Metronome::Transport transport;
        transport.bpm = 120.0;
        run(machine, 0.4, true, transport);

        // A 16th at 120 BPM is 6000 samples; at full swing the second one starts at 75 % of the 8th: 9000.
        REQUIRE(machine.getLastHitSample(DrumVoice::closedHat) == (swing > 0.0f ? 9000 : 6000));
    }
}

TEST_CASE("Drum machine: a fill takes over to the end of the bar, then a crash on the one", "[drums]")
{
    DrumPattern p = kickOnTheBeat();
    p.parts[DrumPattern::fill][(size_t) DrumVoice::snare] = dsg::laneFromText("xxxx xxxx xxxx xxxx");

    SECTION("Asked for in the first beat: it starts at the next step")
    {
        dsg::DrumMachine machine;
        machine.prepare(rate);
        machine.setPattern(p);
        dsg::Metronome::Transport transport;
        transport.bpm = 120.0;

        // Ask at 0.1 s (inside the first 16th): the fill plays steps 1 to 15, then the groove comes back.
        run(machine, 2.2, true, transport, [&](int position) { if (position == 4800) machine.requestFill(); });

        REQUIRE(hits(machine, DrumVoice::snare) == 15);
        REQUIRE(hits(machine, DrumVoice::kick) == 2); // beat 1 of bar 1 (before the fill) and beat 1 of bar 2
        REQUIRE(hits(machine, DrumVoice::crash) == 1);
        REQUIRE(machine.getLastHitSample(DrumVoice::crash) == 96000); // bar 2 starts at 2 s
        REQUIRE_FALSE(machine.isFillComing());
        REQUIRE(machine.getPart() == DrumPattern::groove);
    }

    SECTION("Asked for in the last beat: it plays the whole next bar")
    {
        dsg::DrumMachine machine;
        machine.prepare(rate);
        machine.setPattern(p);
        dsg::Metronome::Transport transport;
        transport.bpm = 120.0;

        run(machine, 4.1, true, transport, [&](int position) { if (position == 80000) machine.requestFill(); }); // at 1.67 s: beat 4

        REQUIRE(hits(machine, DrumVoice::snare) == 16);
        REQUIRE(machine.getLastHitSample(DrumVoice::snare) == 96000 + 15 * 6000);
        REQUIRE(machine.getLastHitSample(DrumVoice::crash) == 192000); // bar 3
    }
}

TEST_CASE("Drum machine: following the host, it waits for the next step and plays on its bars", "[drums]")
{
    dsg::DrumMachine machine;
    machine.prepare(rate);
    machine.setPattern(kickOnTheBeat());

    dsg::Metronome::Transport transport;
    transport.bpm = 120.0;
    transport.ppq = 0.6; // the host started in the middle of the first beat
    transport.lastBarPpq = 0.0;
    run(machine, 1.0, true, transport);

    // Beats 2 and 3 (ppq 1 and 2) are crossed in one second; the beat it started in is not played.
    REQUIRE(hits(machine, DrumVoice::kick) == 2);
    REQUIRE(machine.getLastHitSample(DrumVoice::kick) == 33600); // ppq 2.0: 1.4 beats after 0.6, at 24000 samples a beat
}

TEST_CASE("Drum machine: stopping plays no new hits and the kit dies away", "[drums]")
{
    dsg::DrumMachine machine;
    machine.prepare(rate);
    machine.setPattern(kickOnTheBeat());
    dsg::Metronome::Transport transport;
    transport.bpm = 120.0;

    run(machine, 0.6, true, transport);
    REQUIRE(hits(machine, DrumVoice::kick) == 2);

    const auto after = run(machine, 4.0, false, transport);
    REQUIRE(hits(machine, DrumVoice::kick) == 2);
    REQUIRE(machine.getStep() == -1);
    REQUIRE(dsg::test::rmsDb(after, (size_t) (3.0 * rate)) < -90.0f);
}

TEST_CASE("Drum machine: every factory pattern stays under full scale at Level 0 dB, at every rate", "[drums]")
{
    for (const double sampleRate : { 44100.0, 48000.0, 96000.0 })
    {
        for (const auto& named : dsg::factoryDrumPatterns())
        {
            INFO(named.name.toStdString() << " at " << sampleRate);
            dsg::DrumMachine machine;
            machine.prepare(sampleRate);
            machine.setPattern(named.pattern);
            dsg::Metronome::Transport transport;
            transport.bpm = 140.0;

            const int total = (int) (4.0 * sampleRate);
            std::vector<float> left((size_t) total, 0.0f), right((size_t) total, 0.0f);

            for (int position = 0; position < total; position += 256)
            {
                if (position == 256 * 300)
                    machine.requestFill();

                machine.process(left.data() + position, right.data() + position, std::min(256, total - position), true, transport, 1.0f);
            }

            float peak = 0.0f;

            for (size_t i = 0; i < left.size(); ++i)
                peak = std::max({ peak, std::abs(left[i]), std::abs(right[i]) });

            REQUIRE(dsg::test::allFinite(left));
            REQUIRE(dsg::test::allFinite(right));
            REQUIRE(peak < 1.0f);
            REQUIRE(peak > 0.1f);
        }
    }
}

TEST_CASE("Drum library: the player's patterns are saved, replaced by name and deleted", "[drums]")
{
    const auto folder = juce::File::createTempFile("drums");
    folder.createDirectory();
    const auto file = folder.getChildFile("DrumPatterns.json");
    juce::String error;

    {
        dsg::DrumLibrary library(file);
        auto mine = dsg::defaultDrumPattern();
        mine.name = "My Groove";
        REQUIRE(library.save(mine, error));
        mine.pattern.beatsPerBar = 3;
        REQUIRE(library.save(mine, error)); // same name: replaced
        REQUIRE(library.getUserPatterns().size() == 1);
    }

    dsg::DrumLibrary reopened(file);
    REQUIRE(reopened.getUserPatterns().size() == 1);
    REQUIRE(reopened.getUserPatterns().front().style == dsg::NamedDrumPattern::userStyle);
    REQUIRE(reopened.getUserPatterns().front().pattern.beatsPerBar == 3);
    REQUIRE(reopened.remove("my groove", error));
    REQUIRE(reopened.getUserPatterns().empty());

    folder.deleteRecursively();
}

TEST_CASE("Drums in the plugin: an edited pattern comes back with the project, the drums stopped; MIDI starts them and fills", "[drums][processor]")
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    juce::MemoryBlock saved;
    namespace id = dsg::params::id;

    {
        dsg::PluginProcessor processor;
        processor.prepareToPlay(rate, 128);
        auto& drums = processor.getDrums();

        auto edited = drums.getCurrent().pattern;
        edited.set(DrumPattern::groove, DrumVoice::china, 0, DrumHit::accent);
        drums.edit(edited);
        REQUIRE(drums.isModified());

        // A footswitch for start/stop and one for the fill (global mappings).
        auto settings = processor.getRig().getMidiSettings();
        dsg::MidiMapping startStop, fill;
        startStop.source = { dsg::MidiSource::Type::controlChange, 0, 20 };
        startStop.target.kind = dsg::MidiTarget::Kind::drumsStartStop;
        startStop.mode = dsg::SwitchMode::onOff;
        fill.source = { dsg::MidiSource::Type::controlChange, 0, 21 };
        fill.target.kind = dsg::MidiTarget::Kind::drumsFill;
        fill.mode = dsg::SwitchMode::onOff;
        settings.mappings = { startStop, fill };
        processor.getRig().setMidiSettings(settings);
        processor.updateFromEngine();

        juce::AudioBuffer<float> buffer(2, 128);
        const auto block = [&](std::optional<juce::MidiMessage> message)
        {
            juce::MidiBuffer midi;

            if (message)
                midi.addEvent(*message, 0);

            buffer.clear();
            processor.processBlock(buffer, midi);
        };

        block(juce::MidiMessage::controllerEvent(1, 20, 127));
        processor.updateFromEngine();
        REQUIRE(processor.getParameters().getRawParameterValue(id::drumsOn)->load() > 0.5f);

        for (int i = 0; i < 40; ++i)
            block(std::nullopt);

        REQUIRE(processor.getDrumMachine().getStep() >= 0);
        REQUIRE(processor.getDrumMachine().getHitCount(DrumVoice::china) == 1); // the edit reached the audio thread

        block(juce::MidiMessage::controllerEvent(1, 21, 127));
        block(std::nullopt);
        REQUIRE(processor.getDrumMachine().isFillComing());

        processor.getStateInformation(saved);

        auto cleared = processor.getRig().getMidiSettings();
        cleared.mappings.clear();
        processor.getRig().setMidiSettings(cleared);
    }

    dsg::PluginProcessor restored;
    restored.setStateInformation(saved.getData(), (int) saved.getSize());
    REQUIRE(restored.getParameters().getRawParameterValue(id::drumsOn)->load() < 0.5f);
    REQUIRE(restored.getDrums().isModified());
    REQUIRE(restored.getDrums().getCurrent().pattern.at(DrumPattern::groove, DrumVoice::china, 0) == DrumHit::accent);
    REQUIRE(restored.getDrums().getCurrent().name == dsg::defaultDrumPattern().name);
}

TEST_CASE("Drum MIDI targets survive Settings.json", "[drums][midi]")
{
    dsg::MidiMapping m;
    m.source = { dsg::MidiSource::Type::programChange, 0, 9 };
    m.target.kind = dsg::MidiTarget::Kind::drumsFill;
    const auto back = dsg::mappingsFromVar(dsg::mappingsToVar({ m }));
    REQUIRE(back.size() == 1);
    REQUIRE(back.front().target.kind == dsg::MidiTarget::Kind::drumsFill);
    REQUIRE(m.target.describe() == "Drums: Fill");
}

//==============================================================================
// Recorded kits: a tiny DrumGizmo kit written by the test (a kick with three hits, a snare with one).

#include "dsp/drums/DrumSampler.h"
#include "engine/DrumKitLibrary.h"

namespace
{

/**
    Writes a kit in the DrumGizmo format into `folder`: channels KdrumL (close mic), OHL, OHR and a
    Trigger channel that must be left out. Each hit is a decaying 100 Hz tone at its power, louder on
    the close mic than on the overheads, with a loud click on the trigger channel.
*/
void writeTestKit(const juce::File& folder)
{
    folder.createDirectory();
    folder.getChildFile("TestKit.xml").replaceWithText(R"(<?xml version="1.0" encoding="UTF-8"?>
<drumkit samplerate="48000" version="2.0.0">
  <metadata><title>Test Kit</title><author>The tests</author><license>CC BY 4.0</license></metadata>
  <channels><channel name="KdrumL"/><channel name="OHL"/><channel name="OHR"/><channel name="Trigger"/></channels>
  <instruments>
    <instrument name="KdrumL" file="Kick/Kick.xml">
      <channelmap in="KdrumL" out="KdrumL"/><channelmap in="OHL" out="OHL"/><channelmap in="OHR" out="OHR"/><channelmap in="Trigger" out="Trigger"/>
    </instrument>
    <instrument name="Snare" file="Snare/Snare.xml">
      <channelmap in="KdrumL" out="KdrumL"/><channelmap in="OHL" out="OHL"/><channelmap in="OHR" out="OHR"/><channelmap in="Trigger" out="Trigger"/>
    </instrument>
  </instruments>
</drumkit>)");
    folder.getChildFile("Midimap.xml").replaceWithText(R"(<?xml version="1.0" encoding="UTF-8"?>
<midimap><map note="36" instr="KdrumL"/><map note="38" instr="Snare"/></midimap>)");

    const auto writeInstrument = [&folder](const juce::String& name, const std::vector<float>& powers)
    {
        auto dir = folder.getChildFile(name);
        dir.getChildFile("samples").createDirectory();
        juce::String xml = "<?xml version='1.0' encoding='UTF-8'?>\n<instrument version=\"2.0\"><samples>\n";

        for (size_t i = 0; i < powers.size(); ++i)
        {
            const auto file = dir.getChildFile("samples").getChildFile(juce::String((int) i + 1) + "-" + name + ".wav");
            juce::AudioBuffer<float> audio(4, 4800);
            audio.clear();

            for (int n = 0; n < 2400; ++n)
            {
                const float tone = powers[i] * std::exp(-(float) n / 400.0f) * (float) std::sin(2.0 * juce::MathConstants<double>::pi * 100.0 * n / 48000.0);
                audio.setSample(0, n, tone);         // close mic
                audio.setSample(1, n, 0.25f * tone); // overheads
                audio.setSample(2, n, 0.25f * tone);
            }

            audio.setSample(3, 10, 1.0f); // the trigger: must not be heard

            juce::WavAudioFormat wav;
            std::unique_ptr<juce::OutputStream> stream(file.createOutputStream());
            auto writer = wav.createWriterFor(stream, juce::AudioFormatWriterOptions {}.withSampleRate(48000.0).withNumChannels(4).withBitsPerSample(24));
            REQUIRE(writer != nullptr);
            REQUIRE(writer->writeFromAudioSampleBuffer(audio, 0, audio.getNumSamples()));
            writer.reset();

            const auto relative = "samples/" + file.getFileName();
            xml << "<sample name=\"" << name << i << "\" power=\"" << powers[i] << "\">"
                << "<audiofile channel=\"KdrumL\" file=\"" << relative << "\" filechannel=\"1\"/>"
                << "<audiofile channel=\"OHL\" file=\"" << relative << "\" filechannel=\"2\"/>"
                << "<audiofile channel=\"OHR\" file=\"" << relative << "\" filechannel=\"3\"/>"
                << "<audiofile channel=\"Trigger\" file=\"" << relative << "\" filechannel=\"4\"/></sample>\n";
        }

        xml << "</samples></instrument>";
        dir.getChildFile(name + ".xml").replaceWithText(xml);
    };

    writeInstrument("Kick", { 0.9f, 0.1f, 0.5f }); // out of order on purpose
    writeInstrument("Snare", { 0.6f });
}

} // namespace

TEST_CASE("Recorded kits: a DrumGizmo kit is found, mixed to stereo and sorted by how hard each hit is", "[drums][kits]")
{
    const auto folder = dsg::drumKitsFolder().getChildFile("TestKit");
    writeTestKit(folder);

    const auto kits = dsg::scanDrumKits(dsg::drumKitsFolder());
    REQUIRE(kits.size() == 1);
    REQUIRE(kits.front().folderName == "TestKit");
    REQUIRE(kits.front().title == "Test Kit");

    juce::String error;
    const auto kit = dsg::loadDrumGizmoKit(kits.front(), {}, error);
    REQUIRE(kit != nullptr);
    INFO(error.toStdString());

    REQUIRE(kit->name == "Test Kit");
    REQUIRE(kit->licence == "CC BY 4.0");
    REQUIRE(kit->sampleRate == 48000.0);

    const auto& kick = kit->pieces[(size_t) DrumVoice::kick];
    REQUIRE(kick.hits.size() == 3);
    REQUIRE(kick.hits[0].power < kick.hits[1].power);
    REQUIRE(kick.hits[1].power < kick.hits[2].power);
    REQUIRE(kit->pieces[(size_t) DrumVoice::snare].hits.size() == 1);
    REQUIRE_FALSE(kit->pieces[(size_t) DrumVoice::china].present()); // not in the kit: stays synthesized

    // Every kit is levelled by its hardest snare hit: 0.12 RMS over its first 150 ms (7200 frames at 48 kHz).
    const auto& snare = kit->pieces[(size_t) DrumVoice::snare].hits.front();
    double sum = 0.0;

    for (int i = 0; i < std::min(snare.length, 7200); ++i)
        sum += 0.5 * ((double) snare.left(i) * snare.left(i) + (double) snare.right(i) * snare.right(i));

    REQUIRE(std::sqrt(sum / std::min(snare.length, 7200)) == Catch::Approx(0.12).margin(0.002));

    // The kick's close mic carries the tone; the trigger click (1.0 at frame 10) is not in the mix.
    const auto& loudest = kick.hits[2];
    const float toneAt10 = std::abs(loudest.left(12)); // a frame later, the tone alone
    REQUIRE(std::abs(loudest.left(10)) < toneAt10 * 1.5f + 0.05f);

    // The end of each hit is trimmed (the files are 4800 frames, the tone dies away long before).
    REQUIRE(loudest.length < 4800);

    folder.deleteRecursively();
}

TEST_CASE("Recorded kits: a velocity picks a hit near its strength, never the same twice in a row", "[drums][kits]")
{
    REQUIRE(dsg::DrumSampler::chooseHit(1, 0.5f, 0.3f, 0) == 0);

    for (float random = 0.0f; random < 1.0f; random += 0.1f)
    {
        REQUIRE(dsg::DrumSampler::chooseHit(100, 0.0f, random, -1) <= 6);
        REQUIRE(dsg::DrumSampler::chooseHit(100, 1.0f, random, -1) >= 93);

        const int first = dsg::DrumSampler::chooseHit(100, 0.5f, random, -1);
        REQUIRE(dsg::DrumSampler::chooseHit(100, 0.5f, random, first) != first);
    }
}

TEST_CASE("Recorded kits: the machine plays the recordings, keeps synthesized drums the kit lacks, and hands back a replaced kit", "[drums][kits]")
{
    const auto folder = dsg::drumKitsFolder().getChildFile("TestKit");
    writeTestKit(folder);
    juce::String error;
    const auto kit = dsg::loadDrumGizmoKit(dsg::scanDrumKits(dsg::drumKitsFolder()).front(), {}, error);
    REQUIRE(kit != nullptr);

    for (const double sampleRate : { 44100.0, 48000.0 })
    {
        dsg::DrumMachine machine;
        machine.prepare(sampleRate);
        REQUIRE(machine.setSampledKit(kit.get()));

        dsg::Metronome::Transport transport;
        const auto render = [&](DrumVoice voice)
        {
            machine.audition(voice, DrumHit::accent);
            std::vector<float> left(4800, 0.0f), right(4800, 0.0f);
            machine.process(left.data(), right.data(), 4800, false, transport, 1.0f);
            return left;
        };

        // The kick is the recording: a 100 Hz tone (about 20 zero crossings in 0.1 s), not the synthesized kick.
        const auto kick = render(DrumVoice::kick);
        int crossings = 0, sign = 0;

        for (const float x : kick)
        {
            if (std::abs(x) < 1.0e-3f)
                continue; // only clear swings count

            const int now = x > 0.0f ? 1 : -1;
            crossings += sign != 0 && now != sign ? 1 : 0;
            sign = now;
        }

        REQUIRE(dsg::test::allFinite(kick));
        REQUIRE(crossings >= 8);
        REQUIRE(crossings <= 30);

        // The china is not in the kit: the synthesized one plays.
        REQUIRE(dsg::test::rmsDb(render(DrumVoice::china)) > -60.0f);

        // A new kit (none): the old one fades out in 10 ms and is handed back once.
        machine.audition(DrumVoice::kick, DrumHit::accent);
        REQUIRE(machine.setSampledKit(nullptr));
        REQUIRE(machine.takeRetiredKit() == nullptr); // still sounding
        std::vector<float> left(960, 0.0f), right(960, 0.0f);
        machine.process(left.data(), right.data(), 960, false, transport, 1.0f); // 20 ms
        REQUIRE(machine.takeRetiredKit() == kit.get());
        REQUIRE(machine.takeRetiredKit() == nullptr);
    }

    folder.deleteRecursively();
}

TEST_CASE("Recorded kits in the plugin: chosen, loaded in the background, kept with the project", "[drums][kits][processor]")
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    const auto folder = dsg::drumKitsFolder().getChildFile("TestKit");
    writeTestKit(folder);
    juce::MemoryBlock saved;

    {
        dsg::PluginProcessor processor;
        processor.prepareToPlay(rate, 128);
        processor.setDrumKit("TestKit");

        // Loading in the background, or already done: setDrumKit() checks once at the end, and a fast machine (CI)
        // or a kit the library still holds can finish before it returns.
        REQUIRE((processor.getDrumKitStatus().loading || processor.getDrumKitStatus().kit != nullptr));

        for (int i = 0; i < 500 && processor.getDrumKitStatus().loading; ++i)
        {
            juce::Thread::sleep(10);
            processor.updateFromEngine(); // as the timer does
        }

        REQUIRE_FALSE(processor.getDrumKitStatus().loading);
        REQUIRE(processor.getDrumKitStatus().kit != nullptr);
        REQUIRE(processor.getDrumKitStatus().kit->name == "Test Kit");

        juce::AudioBuffer<float> buffer(2, 128);
        juce::MidiBuffer midi;
        processor.processBlock(buffer, midi); // the audio thread takes the kit
        processor.getStateInformation(saved);

        processor.setDrumKit({}); // back to the synthesized kit: the recorded one is handed back and freed
        processor.processBlock(buffer, midi);
        processor.processBlock(buffer, midi);
        processor.updateFromEngine();
        REQUIRE(processor.getDrumKitStatus().folder.isEmpty());
    }

    dsg::PluginProcessor restored;
    restored.setStateInformation(saved.getData(), (int) saved.getSize());
    REQUIRE(restored.getDrumKitStatus().folder == "TestKit");
    REQUIRE(restored.getDrums().getKitFolder() == "TestKit");

    for (int i = 0; i < 500 && restored.getDrumKitStatus().loading; ++i)
    {
        juce::Thread::sleep(10);
        restored.updateFromEngine();
    }

    REQUIRE(restored.getDrumKitStatus().kit != nullptr);
    folder.deleteRecursively();
}

//==============================================================================
// Downloading a kit: the same steps as from drumgizmo.org, from a zip on disk (a file:// URL).

#include "engine/DrumKitDownloader.h"

#include <juce_cryptography/juce_cryptography.h>

namespace
{
struct DownloadTestFolder
{
    juce::File root = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("dsg-kit-download-" + juce::String(juce::Random::getSystemRandom().nextInt64()));
    juce::File kits = root.getChildFile("DrumKits");
    juce::File zip = root.getChildFile("TestKit.zip");
    juce::String url, md5;

    DownloadTestFolder()
    {
        kits.createDirectory();
        const auto source = root.getChildFile("source").getChildFile("TestKit");
        writeTestKit(source);

        juce::ZipFile::Builder builder;

        for (const auto& file : source.findChildFiles(juce::File::findFiles, true))
            builder.addFile(file, 6, "TestKit/" + file.getRelativePathFrom(source).replaceCharacter('\\', '/'));

        juce::FileOutputStream out(zip);
        REQUIRE(out.openedOk());
        REQUIRE(builder.writeToStream(out, nullptr));
        out.flush();

        url = juce::URL(zip).toString(false);
        md5 = juce::MD5(zip).toHexString();
    }

    ~DownloadTestFolder() { root.deleteRecursively(); }

    dsg::DownloadableDrumKit kit(const char* checksum) const
    {
        return { "TestKit", "Test Kit", "A kit for the tests", url.toRawUTF8(), zip.getSize(), 1000000, checksum };
    }
};

dsg::DrumKitDownloader::Status waitFor(dsg::DrumKitDownloader& downloader)
{
    for (int i = 0; i < 600 && downloader.getStatus().busy(); ++i)
        juce::Thread::sleep(50);

    return downloader.getStatus();
}
} // namespace

TEST_CASE("A kit downloads, its checksum is checked, and it is unpacked into DrumKits", "[drums][download]")
{
    DownloadTestFolder folder;
    const auto kit = folder.kit(folder.md5.toRawUTF8());
    dsg::DrumKitDownloader downloader;

    REQUIRE_FALSE(dsg::isDrumKitInstalled(kit, folder.kits));
    REQUIRE(downloader.start(kit, folder.kits));
    const auto status = waitFor(downloader);

    INFO(status.error);
    CHECK(status.state == dsg::DrumKitDownloader::Status::State::finished);
    CHECK(status.finishedCount == 1);
    CHECK(dsg::isDrumKitInstalled(kit, folder.kits));

    const auto found = dsg::scanDrumKits(folder.kits);
    REQUIRE(found.size() == 1);
    CHECK(found.front().kitFile.existsAsFile());
    CHECK_FALSE(folder.kits.getChildFile(".downloading").getChildFile("TestKit.zip").exists()); // cleaned up

    // A second time: it is already there.
    REQUIRE(downloader.start(kit, folder.kits));
    const auto again = waitFor(downloader);
    CHECK(again.state == dsg::DrumKitDownloader::Status::State::failed);
    CHECK(again.error.contains("already"));
}

TEST_CASE("A damaged download is refused and deleted", "[drums][download]")
{
    DownloadTestFolder folder;
    const auto kit = folder.kit("00000000000000000000000000000000");
    dsg::DrumKitDownloader downloader;

    REQUIRE(downloader.start(kit, folder.kits));
    const auto status = waitFor(downloader);

    CHECK(status.state == dsg::DrumKitDownloader::Status::State::failed);
    CHECK(status.error.contains("damaged"));
    CHECK_FALSE(dsg::isDrumKitInstalled(kit, folder.kits));
    CHECK_FALSE(folder.kits.getChildFile(".downloading").getChildFile("TestKit.zip").exists());
}

TEST_CASE("The downloadable kits are the two checked DrumGizmo kits, with sizes and checksums", "[drums][download]")
{
    const auto& kits = dsg::downloadableDrumKits();
    REQUIRE(kits.size() == 2);

    for (const auto& kit : kits)
    {
        CHECK(juce::String(kit.url).startsWith("https://drumgizmo.org/kits/"));
        CHECK(juce::String(kit.md5).length() == 32);
        CHECK(kit.downloadBytes > 1000000000LL);
        CHECK(kit.unpackedBytes > kit.downloadBytes);
    }
}

// Network: the real server, a few MB of the smaller kit, stopped and resumed. Hidden (run by hand:
// build/dsg_tests "[.network]"), so the normal check never downloads anything.
TEST_CASE("A real kit download stops and resumes where it stopped", "[.network]")
{
    const auto root = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("dsg-kit-network-" + juce::String(juce::Random::getSystemRandom().nextInt64()));
    const auto kits = root.getChildFile("DrumKits");
    kits.createDirectory();
    const auto kit = dsg::downloadableDrumKits().back(); // MuldjordKit 3, the smaller one
    dsg::DrumKitDownloader downloader;

    const auto fetchSome = [&](juce::int64 atLeast)
    {
        REQUIRE(downloader.start(kit, kits));

        for (int i = 0; i < 600 && downloader.getStatus().done < atLeast && downloader.getStatus().busy(); ++i)
            juce::Thread::sleep(50);

        downloader.cancel();

        for (int i = 0; i < 200 && downloader.getStatus().busy(); ++i)
            juce::Thread::sleep(50);

        return downloader.getStatus();
    };

    const auto first = fetchSome(3 << 20);
    INFO(first.error);
    CHECK(first.state == dsg::DrumKitDownloader::Status::State::cancelled);
    const auto partial = kits.getChildFile(".downloading").getChildFile(juce::String(kit.folderName) + ".zip");
    const auto kept = partial.getSize();
    CHECK(kept >= (3 << 20));

    // The second start goes on from the partial file: its first progress is already past what was kept
    // (a fresh start would count from zero).
    REQUIRE(downloader.start(kit, kits));
    juce::int64 firstSeen = 0;

    for (int i = 0; i < 600 && firstSeen == 0 && downloader.getStatus().busy(); ++i)
    {
        firstSeen = downloader.getStatus().done;
        juce::Thread::sleep(5);
    }

    downloader.cancel();

    for (int i = 0; i < 200 && downloader.getStatus().busy(); ++i)
        juce::Thread::sleep(50);

    CHECK(firstSeen > kept);
    CHECK(partial.getSize() > kept);

    root.deleteRecursively();
}
