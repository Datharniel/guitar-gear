#include "TestHelpers.h"

#include "dsp/drums/DrumMachine.h"
#include "engine/DrumLibrary.h"
#include "engine/MidiMapping.h"
#include "plugin/Parameters.h"
#include "plugin/PluginProcessor.h"
#include "plugin/Rig.h"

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
