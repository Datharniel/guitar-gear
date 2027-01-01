#include "TestHelpers.h"

#include "engine/PedalCatalog.h"
#include "plugin/Parameters.h"
#include "plugin/PluginProcessor.h"
#include "plugin/Rig.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <numbers>

namespace
{

namespace id = dsg::params::id;

/** A prepared processor on a known preset: scene 1 at 0 dB amp level, scene 2 at -24 dB. */
struct Rig
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    dsg::PluginProcessor processor;
    double phase = 0.0;

    Rig()
    {
        auto preset = dsg::Preset::starterRig();
        preset.name = "Test";

        for (auto& scene : preset.scenes)
        {
            scene.values[id::gateOn] = 0.0f;
            scene.values[id::cabHighPass] = 20.0f;
            scene.values[id::cabLowPass] = 20000.0f;
            scene.values[id::ampLevel] = 0.0f;
            scene.values[id::ampBass] = 5.0f;   // flat tone stack in every scene, so only the level differs
            scene.values[id::ampMiddle] = 5.0f;
            scene.values[id::ampTreble] = 5.0f;

            for (const auto& pedal : dsg::pedalCatalog()) // no pedals: only the amp level differs
                scene.values[pedal.onId] = 0.0f;
        }

        preset.scenes[1].values[id::ampLevel] = -24.0f;
        preset.scenes[2].values[id::ampGain] = 7.0f;
        processor.getRig().loadPreset(preset, {});
        processor.prepareToPlay(48000.0, 128);
        processor.updateFromEngine();
    }

    /** Runs one block of a 220 Hz tone with optional MIDI at the start; returns the block's RMS in dB. */
    float block(const juce::MidiMessage* message = nullptr)
    {
        juce::AudioBuffer<float> buffer(2, 128);

        for (int i = 0; i < 128; ++i)
        {
            buffer.setSample(0, i, 0.25f * (float) std::sin(phase));
            phase += 2.0 * std::numbers::pi * 220.0 / 48000.0;
        }

        juce::MidiBuffer midi;

        if (message != nullptr)
            midi.addEvent(*message, 0);

        processor.processBlock(buffer, midi);
        return juce::Decibels::gainToDecibels(buffer.getRMSLevel(0, 0, 128), -200.0f);
    }

    float plain(const char* parameterId)
    {
        auto* parameter = processor.getParameters().getParameter(parameterId);
        return parameter->convertFrom0to1(parameter->getValue());
    }

    void setPlain(const char* parameterId, float value)
    {
        auto* parameter = processor.getParameters().getParameter(parameterId);
        parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
    }

    /** RMS in dB over several blocks (whole cycles of the tone, so the phase does not matter). */
    float level(int blocks = 40)
    {
        double sum = 0.0;

        for (int b = 0; b < blocks; ++b)
            sum += std::pow(10.0, block() / 10.0);

        return (float) (10.0 * std::log10(sum / blocks));
    }

    /** Waits past the MIDI duplicate filter (100 ms) by running audio. */
    void wait(int milliseconds)
    {
        for (int i = 0; i < milliseconds * 48 / 128 + 1; ++i)
            block();
    }
};

} // namespace

TEST_CASE("Program Change switches the scene on the next block, then the host sees it", "[scenes][midi]")
{
    Rig rig;

    for (int i = 0; i < 20; ++i)
        rig.block();

    const float before = rig.level();
    const auto programChange = juce::MidiMessage::programChange(1, 1); // PC 1 -> scene 2
    rig.block(&programChange);

    // The level ramps over 20 ms (about 8 blocks); after that it is 24 dB down.
    for (int i = 0; i < 10; ++i)
        rig.block();

    REQUIRE(rig.level() - before == Catch::Approx(-24.0f).margin(0.2));

    // Before the message thread runs, the parameters still show scene 1...
    REQUIRE(rig.processor.getActiveScene() == 0);

    // ...and after it, the host and the UI see scene 2 and its values.
    rig.processor.updateFromEngine();
    REQUIRE(rig.processor.getActiveScene() == 1);
    REQUIRE(rig.plain(id::ampLevel) == Catch::Approx(-24.0f).margin(1.0e-4));
    REQUIRE_FALSE(rig.processor.getRig().isSceneModified());
}

TEST_CASE("The expression pedal moves the wah, stays where it is across scenes, and is not an unsaved change", "[scenes][midi][pedals]")
{
    Rig rig;
    auto& r = rig.processor.getRig();
    auto layout = r.getBoardLayout();
    layout.place(dsg::PedalType::wah, dsg::PedalZone::pre, 0);
    r.setBoardLayout(layout);
    juce::String error;
    REQUIRE(r.saveAsNew("Expression Test", error));

    for (int scene : { 0, 1 })
        r.setExpressionTarget(scene, "wah_position");

    // Learn: the next message from the pedal (CC 4) becomes the expression pedal.
    dsg::MidiTarget expression;
    expression.kind = dsg::MidiTarget::Kind::expression;
    r.addLearnedMapping(expression, dsg::MidiEvent::fromMessage(juce::MidiMessage::controllerEvent(1, 4, 30), 0));
    REQUIRE(r.mappingsFor(expression).size() == 1);
    rig.block(); // the processor picks up the new MIDI table

    const auto toeDown = juce::MidiMessage::controllerEvent(1, 4, 127);
    rig.block(&toeDown);
    rig.processor.updateFromEngine();
    REQUIRE(rig.plain("wah_position") == Catch::Approx(100.0f));
    REQUIRE_FALSE(r.isSceneModified()); // playing the pedal is not editing the scene

    // Scene 2 by Program Change: its stored wah position is 50, but the treadle is still toe down.
    const auto programChange = juce::MidiMessage::programChange(1, 1);
    rig.block(&programChange);
    rig.processor.updateFromEngine();
    REQUIRE(rig.processor.getActiveScene() == 1);
    REQUIRE(rig.plain("wah_position") == Catch::Approx(100.0f));

    // And from the UI.
    r.selectScene(0);
    rig.processor.updateFromEngine();
    REQUIRE(rig.plain("wah_position") == Catch::Approx(100.0f));

    // Rocked back to the middle.
    rig.wait(150);
    const auto middle = juce::MidiMessage::controllerEvent(1, 4, 64);
    rig.block(&middle);
    rig.processor.updateFromEngine();
    REQUIRE(rig.plain("wah_position") == Catch::Approx(50.4f).margin(0.5f));

    auto settings = r.getMidiSettings();
    settings.mappings.clear();
    r.setMidiSettings(settings);
    r.getPresetFile().deleteFile();
}

TEST_CASE("Auto expression target: each scene moves the foot pedal that is on", "[scenes][midi][pedals]")
{
    Rig rig;
    auto& r = rig.processor.getRig();
    auto layout = r.getBoardLayout();
    layout.place(dsg::PedalType::wah, dsg::PedalZone::pre, 0);
    layout.place(dsg::PedalType::volume, dsg::PedalZone::post, 0);
    r.setBoardLayout(layout);

    // Scene 1: wah on. Scene 2: wah off, Tiptoe (volume) on. Both scenes on Auto (the default).
    auto preset = r.getPreset();
    preset.pedalboard = layout.toVar();
    preset.scenes[0].values["wah_on"] = 1.0f;
    preset.scenes[1].values["vol_on"] = 1.0f;
    REQUIRE(preset.scenes[0].expressionTarget.isEmpty());
    r.loadPreset(preset, {});
    REQUIRE(r.expressionTargetNow(0) == "wah_position");
    REQUIRE(r.expressionTargetNow(1) == "vol_volume");

    dsg::MidiTarget expression;
    expression.kind = dsg::MidiTarget::Kind::expression;
    r.addLearnedMapping(expression, dsg::MidiEvent::fromMessage(juce::MidiMessage::controllerEvent(1, 4, 30), 0));
    rig.block();

    // Heel down in scene 1: the wah closes; the volume is untouched.
    const auto heel = juce::MidiMessage::controllerEvent(1, 4, 0);
    rig.block(&heel);
    rig.processor.updateFromEngine();
    REQUIRE(rig.plain("wah_position") == Catch::Approx(0.0f));
    REQUIRE(rig.plain("vol_volume") == Catch::Approx(100.0f));

    // Scene 2 by Program Change: the volume pedal follows the heel-down treadle at once.
    const auto programChange = juce::MidiMessage::programChange(1, 1);
    rig.block(&programChange);
    rig.processor.updateFromEngine();
    REQUIRE(rig.processor.getActiveScene() == 1);
    REQUIRE(rig.plain("vol_volume") == Catch::Approx(0.0f));

    // A footswitch turns the wah on in this scene: it comes first in the chain, so the pedal moves it now.
    rig.setPlain("wah_on", 1.0f);
    rig.wait(150);
    const auto toe = juce::MidiMessage::controllerEvent(1, 4, 127);
    rig.block(&toe);
    rig.processor.updateFromEngine();
    REQUIRE(rig.plain("wah_position") == Catch::Approx(100.0f));
    REQUIRE(rig.plain("vol_volume") == Catch::Approx(0.0f));

    // None: the pedal moves nothing in that scene.
    r.setExpressionTarget(1, dsg::expressionNone);
    REQUIRE(r.expressionTargetNow(1).isEmpty());
    rig.wait(150);
    rig.block(&heel);
    rig.processor.updateFromEngine();
    REQUIRE(rig.plain("wah_position") == Catch::Approx(100.0f));

    // The choice survives the preset file.
    const auto saved = dsg::Preset::fromJson(r.getPreset().toJson()).preset;
    REQUIRE(saved->scenes[1].expressionTarget == dsg::expressionNone);
    REQUIRE(saved->scenes[0].expressionTarget.isEmpty());

    auto settings = r.getMidiSettings();
    settings.mappings.clear();
    r.setMidiSettings(settings);
}

TEST_CASE("Footswitch mappings of knobs and switches belong to the preset; scene buttons stay global; copying to other presets", "[scenes][preset][midi]")
{
    Rig rig;
    auto& r = rig.processor.getRig();
    juce::String error;

    // Preset B: a plain preset, saved first.
    auto plain = dsg::Preset::starterRig();
    plain.name = "Mapping B";
    r.loadPreset(plain, {});
    REQUIRE(r.saveAsNew("Mapping B", error));
    const auto fileB = r.getPresetFile();

    // Preset A: footswitch CC 21 switches the overdrive; CC 22 selects scene 3.
    auto withDrive = dsg::Preset::starterRig();
    withDrive.name = "Mapping A";
    r.loadPreset(withDrive, {});
    REQUIRE(r.saveAsNew("Mapping A", error));
    const auto fileA = r.getPresetFile();

    const auto cc = [](int number, int value) { return dsg::MidiEvent::fromMessage(juce::MidiMessage::controllerEvent(1, number, value), 0); };
    r.addLearnedMapping({ dsg::MidiTarget::Kind::parameter, 0, "od_on" }, cc(21, 127));
    r.addLearnedMapping({ dsg::MidiTarget::Kind::scene, 2, {} }, cc(22, 127));

    REQUIRE(r.getPreset().midiMappings.size() == 1);
    REQUIRE(r.getMidiSettings().mappings.size() == 1); // the scene button is global
    REQUIRE(r.isInPreset(r.getPreset().midiMappings[0]));

    // Written to A's file at once, without saving anything else.
    rig.setPlain(id::ampGain, 9.0f); // an unsaved change
    r.addLearnedMapping({ dsg::MidiTarget::Kind::parameter, 0, "chorus_on" }, cc(23, 127));
    const auto storedA = dsg::Preset::fromJson(fileA.loadFileAsString()).preset;
    REQUIRE(storedA->midiMappings.size() == 2);
    REQUIRE(storedA->scenes[0].values.at(id::ampGain) != 9.0f);

    // In A the footswitch switches the chorus on (off in the starter rig's first scene). No audio ran during all that, so the queue filled
    // and the newest MIDI table waited: the audio thread takes the old ones, then the newest goes in.
    rig.block();
    rig.processor.updateFromEngine();
    rig.block();
    const auto press = juce::MidiMessage::controllerEvent(1, 23, 127);
    REQUIRE(rig.plain("chorus_on") == 0.0f);
    rig.block(&press);
    rig.processor.updateFromEngine();
    REQUIRE(rig.plain("chorus_on") == 1.0f);

    // In B it does nothing; the global scene button still works.
    REQUIRE(r.loadPresetFile(fileB, error));
    rig.processor.updateFromEngine();
    REQUIRE(r.getPreset().midiMappings.empty());
    REQUIRE(r.allMappings().size() == 1);
    rig.wait(150);
    rig.block(&press);
    rig.processor.updateFromEngine();
    REQUIRE(rig.plain("chorus_on") == 0.0f);
    const auto sceneButton = juce::MidiMessage::controllerEvent(1, 22, 127);
    rig.block(&sceneButton);
    rig.processor.updateFromEngine();
    REQUIRE(rig.processor.getActiveScene() == 2);

    // Copy A's mappings into B: now B has them too.
    REQUIRE(r.loadPresetFile(fileA, error));
    REQUIRE(r.copyMappingsTo({ fileB, fileA }) == 1); // never onto itself
    REQUIRE(dsg::Preset::fromJson(fileB.loadFileAsString()).preset->midiMappings.size() == 2);

    // A mapping can be made global, and back.
    const auto chorus = r.mappingsFor({ dsg::MidiTarget::Kind::parameter, 0, "chorus_on" })[0];
    r.setMappingInPreset(chorus, false);
    REQUIRE_FALSE(r.isInPreset(chorus));
    REQUIRE(r.getPreset().midiMappings.size() == 1);
    REQUIRE(r.getMidiSettings().mappings.size() == 2);
    r.setMappingInPreset(chorus, true);
    REQUIRE(r.isInPreset(chorus));

    auto settings = r.getMidiSettings();
    settings.mappings.clear();
    r.setMidiSettings(settings);
    fileA.deleteFile();
    fileB.deleteFile();
}

TEST_CASE("Learning the expression pedal skips Bank Select and footswitches, and takes the CC that moves", "[scenes][midi]")
{
    Rig rig;
    auto& r = rig.processor.getRig();
    dsg::MidiTarget expression;
    expression.kind = dsg::MidiTarget::Kind::expression;
    rig.processor.startMidiLearn(expression);

    // A footswitch in Program Change mode sends Bank Select (CC 0 = 0) first, then the program.
    const auto bankSelect = juce::MidiMessage::controllerEvent(1, 0, 0);
    const auto program = juce::MidiMessage::programChange(1, 2);
    rig.block(&bankSelect);
    rig.block(&program);

    // A footswitch in CC mode, pressed and released three times: only ever two values, so never the pedal.
    for (int value : { 127, 0, 127, 0, 127, 0 })
    {
        const auto footswitch = juce::MidiMessage::controllerEvent(1, 20, value);
        rig.block(&footswitch);
    }

    rig.processor.updateFromEngine();
    REQUIRE(rig.processor.isLearningMidi());
    REQUIRE(r.mappingsFor(expression).empty());

    // The pedal moves: CC 7, several values.
    for (int value : { 20, 45, 80, 110 })
    {
        const auto pedal = juce::MidiMessage::controllerEvent(1, 7, value);
        rig.block(&pedal);
    }

    rig.processor.updateFromEngine();
    REQUIRE_FALSE(rig.processor.isLearningMidi());
    const auto mappings = r.mappingsFor(expression);
    REQUIRE(mappings.size() == 1);
    REQUIRE(mappings[0].source.type == dsg::MidiSource::Type::controlChange);
    REQUIRE(mappings[0].source.number == 7);

    auto settings = r.getMidiSettings();
    settings.mappings.clear();
    r.setMidiSettings(settings);
}

TEST_CASE("Looper on the board: a learned footswitch records and plays; the loop plays on across scenes", "[scenes][midi][looper]")
{
    Rig rig;
    auto& r = rig.processor.getRig();
    auto layout = r.getBoardLayout();
    layout.place(dsg::PedalType::looper, dsg::PedalZone::post, 0);
    r.setBoardLayout(layout);
    REQUIRE(dsg::params::scopeOf("looper_level") == dsg::params::Scope::preset); // not part of scenes
    REQUIRE(rig.plain("looper_on") == 1.0f);                                      // on by default

    // Learned on the looper's footswitch: global, not in the preset.
    dsg::MidiTarget record;
    record.kind = dsg::MidiTarget::Kind::looperRecord;
    r.addLearnedMapping(record, dsg::MidiEvent::fromMessage(juce::MidiMessage::controllerEvent(1, 40, 127), 0));
    REQUIRE(r.getPreset().midiMappings.empty());
    REQUIRE(r.getMidiSettings().mappings.size() == 1);
    rig.block();
    rig.processor.updateFromEngine();
    rig.block();

    const auto press = juce::MidiMessage::controllerEvent(1, 40, 127);
    rig.block(&press); // record
    REQUIRE(rig.processor.getLooperStatus().state == dsg::LooperStatus::State::recording);

    for (int i = 0; i < 400; ++i) // about a second of the tone
        rig.block();

    rig.wait(150); // past the duplicate filter
    rig.block(&press); // play
    REQUIRE(rig.processor.getLooperStatus().state == dsg::LooperStatus::State::playing);

    // Scene 2 by Program Change: the loop keeps playing.
    const auto programChange = juce::MidiMessage::programChange(1, 1);
    rig.block(&programChange);
    rig.processor.updateFromEngine();
    REQUIRE(rig.processor.getActiveScene() == 1);
    REQUIRE(rig.processor.getLooperStatus().state == dsg::LooperStatus::State::playing);
    REQUIRE(rig.plain("looper_on") == 1.0f);

    auto settings = r.getMidiSettings();
    settings.mappings.clear();
    r.setMidiSettings(settings);
}

TEST_CASE("Metronome: clicks on its own at the tempo, and is always off when a project opens", "[scenes][metronome]")
{
    juce::MemoryBlock saved;

    {
        Rig rig;
        rig.setPlain(id::tempoFollowsHost, 0.0f);
        rig.setPlain(id::tempo, 120.0f);
        rig.setPlain(id::metronomeOn, 1.0f);
        rig.setPlain(id::metronomeAccent, 3.0f); // every 4
        const int before = rig.processor.getMetronomeBeats();

        for (int i = 0; i < 750; ++i) // 2 s at 120 BPM: four clicks (the first at once)
            rig.block();

        REQUIRE(rig.processor.getMetronomeBeats() - before == 4);
        rig.processor.getStateInformation(saved);
    }

    Rig restored;
    restored.processor.setStateInformation(saved.getData(), (int) saved.getSize());
    REQUIRE(restored.plain(id::metronomeOn) == 0.0f);
    REQUIRE(restored.plain(id::metronomeAccent) == 3.0f); // the other settings are kept
}

TEST_CASE("The host changing the scene parameter (REAPER Learn, automation) switches scenes", "[scenes]")
{
    Rig rig;
    rig.block();
    rig.setPlain(id::scene, 3.0f); // as the host would
    rig.block();
    rig.processor.updateFromEngine();

    REQUIRE(rig.processor.getActiveScene() == 2);
    REQUIRE(rig.plain(id::ampGain) == Catch::Approx(7.0f).margin(1.0e-4));
}

TEST_CASE("Selecting a scene in the UI applies it and discards unsaved changes", "[scenes]")
{
    Rig rig;
    auto& r = rig.processor.getRig();

    rig.setPlain(id::ampBass, 8.0f);
    REQUIRE(r.isSceneModified());
    REQUIRE(r.isModified());

    r.selectScene(1);
    rig.block();
    rig.processor.updateFromEngine();
    r.selectScene(0);
    rig.block();
    rig.processor.updateFromEngine();

    REQUIRE(rig.plain(id::ampBass) == Catch::Approx(5.0f).margin(1.0e-4)); // the change to scene 1 was not saved
    REQUIRE_FALSE(r.isSceneModified());
}

TEST_CASE("Moving a scene: the others shift, the active scene keeps playing (with its unsaved changes), MIDI keeps the positions", "[scenes][preset]")
{
    Rig rig;
    auto& r = rig.processor.getRig();
    REQUIRE(r.getActiveScene() == 0);
    const auto first = r.getPreset().scenes[0].name, second = r.getPreset().scenes[1].name, third = r.getPreset().scenes[2].name;

    rig.setPlain(id::ampTreble, 8.0f); // an unsaved change in the active scene
    r.moveScene(0, 2);
    rig.block();
    rig.processor.updateFromEngine();

    REQUIRE(r.getPreset().scenes[0].name == second);
    REQUIRE(r.getPreset().scenes[1].name == third);
    REQUIRE(r.getPreset().scenes[2].name == first);
    REQUIRE(r.getActiveScene() == 2);                      // still the same scene, now third
    REQUIRE(rig.plain(id::ampTreble) == Catch::Approx(8.0f)); // nothing re-applied
    REQUIRE(r.isSceneModified());
    REQUIRE(r.isModified());

    // Program Change 0 selects position 1: now the scene that was second (amp level -24 dB in this preset).
    const auto programChange = juce::MidiMessage::programChange(1, 0);
    rig.block(&programChange);
    rig.processor.updateFromEngine();
    REQUIRE(r.getActiveScene() == 0);
    REQUIRE(rig.plain(id::ampLevel) == Catch::Approx(-24.0f));

    // Moving back the other way.
    r.moveScene(2, 0);
    REQUIRE(r.getPreset().scenes[0].name == first);
    REQUIRE(r.getPreset().scenes[1].name == second);
    REQUIRE(r.getActiveScene() == 1); // the active scene (was 1st position) shifted right

    juce::String error;
    REQUIRE(r.saveAsNew("Moved Scenes", error));
    REQUIRE_FALSE(r.isModified());
    r.getPresetFile().deleteFile();
}

TEST_CASE("Saving a scene writes the preset; copying and renaming scenes", "[scenes][preset]")
{
    Rig rig;
    auto& r = rig.processor.getRig();

    rig.setPlain(id::ampTreble, 7.5f);
    juce::String error;
    REQUIRE(r.saveAsNew("Saved Rig", error));
    REQUIRE(error.isEmpty());
    REQUIRE(r.getPresetFile().existsAsFile());
    REQUIRE_FALSE(r.isModified());

    const auto saved = dsg::Preset::fromJson(r.getPresetFile().loadFileAsString());
    REQUIRE(saved.preset->scenes[0].values.at(id::ampTreble) == Catch::Approx(7.5f).margin(1.0e-4));

    r.copyScene(0, 4);
    r.renameScene(4, "Lead");
    REQUIRE(r.getPreset().scenes[4].values.at(id::ampTreble) == Catch::Approx(7.5f).margin(1.0e-4));
    REQUIRE(r.getPreset().scenes[4].name == "Lead");

    rig.setPlain(id::ampTreble, 6.0f);
    REQUIRE(r.save(error));
    REQUIRE(dsg::Preset::fromJson(r.getPresetFile().loadFileAsString()).preset->scenes[0].values.at(id::ampTreble) == Catch::Approx(6.0f).margin(1.0e-4));
    r.getPresetFile().deleteFile();
}

TEST_CASE("MIDI Learn: a controller that only sends CC 24 = 0 selects a scene", "[scenes][midi]")
{
    Rig rig;
    rig.processor.startMidiLearn({ dsg::MidiTarget::Kind::scene, 2, {} });

    const auto cc = juce::MidiMessage::controllerEvent(1, 24, 0);
    rig.block(&cc);
    REQUIRE_FALSE(rig.processor.isLearningMidi());
    REQUIRE(rig.processor.getActiveScene() == 0); // the learning message does nothing else

    rig.processor.updateFromEngine(); // creates and publishes the mapping
    const auto mappings = rig.processor.getRig().mappingsFor({ dsg::MidiTarget::Kind::scene, 2, {} });
    REQUIRE(mappings.size() == 1);
    REQUIRE(mappings[0].source.type == dsg::MidiSource::Type::controlChange);
    REQUIRE(mappings[0].source.number == 24);
    REQUIRE(mappings[0].mode == dsg::SwitchMode::anyMessage);

    rig.wait(150);
    rig.block(&cc);
    rig.processor.updateFromEngine();
    REQUIRE(rig.processor.getActiveScene() == 2);

    rig.processor.getRig().removeMappings({ dsg::MidiTarget::Kind::scene, 2, {} });
    REQUIRE(rig.processor.getRig().getMidiSettings().mappings.empty());
}

TEST_CASE("MIDI Learn on Savanna's Infinite: on while the footswitch is held, off when it comes up", "[scenes][midi]")
{
    Rig rig;
    const dsg::MidiTarget infinite { dsg::MidiTarget::Kind::parameter, 0, "reverb_infinite" };
    rig.processor.startMidiLearn(infinite);

    const auto press = juce::MidiMessage::controllerEvent(1, 21, 127);
    const auto release = juce::MidiMessage::controllerEvent(1, 21, 0);
    rig.block(&press);
    rig.processor.updateFromEngine();
    rig.block(&release);

    const auto mappings = rig.processor.getRig().mappingsFor(infinite);
    REQUIRE(mappings.size() == 1);
    REQUIRE(mappings[0].mode == dsg::SwitchMode::onOff);
    REQUIRE_FALSE(rig.processor.getRig().isInPreset(mappings[0])); // played, not part of a preset

    rig.wait(150);
    rig.block(&press);
    rig.processor.updateFromEngine();
    REQUIRE(rig.plain("reverb_infinite") == 1.0f);
    rig.wait(150);
    rig.block(&release);
    rig.processor.updateFromEngine();
    REQUIRE(rig.plain("reverb_infinite") == 0.0f);

    rig.processor.getRig().removeMappings(infinite);
}

TEST_CASE("MIDI Learn on a toggle: press and release from a momentary footswitch toggles once", "[scenes][midi]")
{
    Rig rig;
    REQUIRE(rig.plain(id::gateOn) == 0.0f);
    rig.processor.startMidiLearn({ dsg::MidiTarget::Kind::parameter, 0, id::gateOn });

    const auto press = juce::MidiMessage::controllerEvent(1, 20, 127);
    const auto release = juce::MidiMessage::controllerEvent(1, 20, 0);
    rig.block(&press);
    rig.processor.updateFromEngine();
    rig.block(&release);

    rig.wait(150);
    rig.block(&press);
    rig.block(&release);
    rig.processor.updateFromEngine();
    REQUIRE(rig.plain(id::gateOn) == 1.0f);

    rig.processor.getRig().removeMappings({ dsg::MidiTarget::Kind::parameter, 0, id::gateOn });
}

TEST_CASE("Program Change can select presets by number", "[scenes][preset][midi]")
{
    Rig rig;
    auto& r = rig.processor.getRig();
    juce::String error;

    auto second = dsg::Preset::starterRig();
    second.name = "Number Forty-Two";
    second.number = 42; // clear of the factory presets (0 to 5)
    auto& library = r.getLibrary();
    const auto file = library.fileForNewPreset(second.name);
    REQUIRE(library.save(second, file, error));

    auto settings = r.getMidiSettings();
    settings.programChangeSelectsPresets = true;
    r.setMidiSettings(settings);
    rig.processor.updateFromEngine();

    const auto pc = juce::MidiMessage::programChange(1, 42);
    rig.block(&pc);
    rig.processor.updateFromEngine();
    REQUIRE(r.getPreset().name == "Number Forty-Two");

    settings.programChangeSelectsPresets = false;
    r.setMidiSettings(settings);
    file.deleteFile();
}

TEST_CASE("The project state keeps the preset, its scenes and the active scene", "[scenes][state]")
{
    juce::MemoryBlock saved;

    {
        Rig rig;
        rig.processor.getRig().renameScene(3, "Solo");
        rig.processor.getRig().selectScene(3);
        rig.setPlain(id::ampGain, 4.0f); // an unsaved change: the project keeps it too
        rig.processor.getStateInformation(saved);
    }

    Rig restored;
    restored.processor.setStateInformation(saved.getData(), (int) saved.getSize());
    restored.block();
    restored.processor.updateFromEngine();

    REQUIRE(restored.processor.getActiveScene() == 3);
    REQUIRE(restored.processor.getRig().getPreset().scenes[3].name == "Solo");
    REQUIRE(restored.processor.getRig().getPreset().name == "Test");
    REQUIRE(restored.plain(id::ampGain) == Catch::Approx(4.0f).margin(1.0e-4)); // not overwritten by the stored scene
}

TEST_CASE("The pedal layout belongs to the preset: unsaved changes, save, and the project state", "[scenes][preset][pedals]")
{
    juce::MemoryBlock saved;

    {
        Rig rig;
        auto& r = rig.processor.getRig();
        REQUIRE_FALSE(r.isLayoutModified());

        auto layout = r.getBoardLayout();
        layout.place(dsg::PedalType::chorus, dsg::PedalZone::pre, 0);
        r.setBoardLayout(layout);
        REQUIRE(r.isLayoutModified());
        REQUIRE(r.isModified());

        // The project keeps the unsaved layout.
        rig.processor.getStateInformation(saved);

        juce::String error;
        REQUIRE(r.saveAsNew("Layout Test", error));
        REQUIRE_FALSE(r.isLayoutModified());
        const auto stored = dsg::BoardLayout::fromVar(dsg::Preset::fromJson(r.getPresetFile().loadFileAsString()).preset->pedalboard);
        REQUIRE(stored.zoneOf(dsg::PedalType::chorus) == dsg::PedalZone::pre);
        r.getPresetFile().deleteFile();
    }

    Rig restored;
    restored.processor.setStateInformation(saved.getData(), (int) saved.getSize());
    REQUIRE(restored.processor.getRig().getBoardLayout().zoneOf(dsg::PedalType::chorus) == dsg::PedalZone::pre);
    REQUIRE(restored.processor.getRig().isLayoutModified()); // still unsaved, as it was in the project
}

TEST_CASE("Pedal copies: each scene keeps each copy's settings, and presets and the project keep the copies", "[scenes][preset][pedals][copies]")
{
    juce::MemoryBlock saved;

    {
        Rig rig;
        auto& r = rig.processor.getRig();
        auto layout = r.getBoardLayout();
        layout.place(dsg::PedalType::overdrive, dsg::PedalZone::pre, 0);
        layout.place({ dsg::PedalType::overdrive, 1 }, dsg::PedalZone::pre, 1);
        r.setBoardLayout(layout);

        // Scene 1: both copies on, with different drives.
        rig.setPlain("od_on", 1.0f);
        rig.setPlain("od_drive", 2.0f);
        rig.setPlain("od_on_2", 1.0f);
        rig.setPlain("od_drive_2", 8.0f);
        juce::String error;
        REQUIRE(r.saveAsNew("Copies Test", error)); // stores the active scene (1)

        r.selectScene(1);
        rig.processor.updateFromEngine();
        REQUIRE(rig.plain("od_on_2") == 0.0f); // scene 2 never switched the copy on

        r.selectScene(0);
        rig.processor.updateFromEngine();
        REQUIRE(rig.plain("od_drive") == Catch::Approx(2.0f));
        REQUIRE(rig.plain("od_drive_2") == Catch::Approx(8.0f));
        REQUIRE(rig.plain("od_on_2") == 1.0f);

        const auto stored = dsg::Preset::fromJson(r.getPresetFile().loadFileAsString()).preset;
        REQUIRE(stored->scenes[0].values.at("od_drive_2") == Catch::Approx(8.0f));
        REQUIRE(dsg::BoardLayout::fromVar(stored->pedalboard).contains({ dsg::PedalType::overdrive, 1 }));
        r.getPresetFile().deleteFile();

        rig.processor.getStateInformation(saved);
    }

    Rig restored;
    restored.processor.setStateInformation(saved.getData(), (int) saved.getSize());
    restored.processor.updateFromEngine();
    REQUIRE(restored.processor.getRig().getBoardLayout().contains({ dsg::PedalType::overdrive, 1 }));
    REQUIRE(restored.plain("od_drive_2") == Catch::Approx(8.0f));
}

TEST_CASE("Latency is reported only when a scene uses an oversampled pedal", "[scenes][pedals]")
{
    Rig rig;
    auto& r = rig.processor.getRig();
    rig.processor.updateFromEngine();
    REQUIRE(rig.processor.getLatencySamples() == 0); // the test scenes use no pedals

    auto preset = r.getPreset();
    preset.scenes[1].values["dist_on"] = 1.0f;
    auto withDistortion = dsg::BoardLayout::fromVar(preset.pedalboard);
    withDistortion.place(dsg::PedalType::distortion, dsg::PedalZone::pre, 0);
    preset.pedalboard = withDistortion.toVar();
    r.loadPreset(preset, {});
    rig.processor.updateFromEngine();
    const int distortionLatency = rig.processor.getEngine().getPedalboard().getPedalLatency(dsg::PedalType::distortion);
    REQUIRE(distortionLatency > 0);
    REQUIRE(rig.processor.getLatencySamples() == distortionLatency);

    // Off the board: no latency, even though a scene switches it on.
    auto layout = r.getBoardLayout();
    layout.remove(dsg::PedalType::distortion);
    r.setBoardLayout(layout);
    REQUIRE(rig.processor.getLatencySamples() == 0);
}

TEST_CASE("Tap tempo from a footswitch sets the tempo and the Free delay time", "[scenes][midi][pedals]")
{
    Rig rig;
    auto settings = rig.processor.getRig().getMidiSettings();
    dsg::MidiMapping mapping;
    mapping.source = { dsg::MidiSource::Type::controlChange, 0, 30 };
    mapping.target = { dsg::MidiTarget::Kind::tapTempo, 0, {} };
    mapping.mode = dsg::SwitchMode::anyMessage;
    settings.mappings.push_back(mapping);
    rig.processor.getRig().setMidiSettings(settings);
    rig.processor.updateFromEngine();

    const auto tap = juce::MidiMessage::controllerEvent(1, 30, 127);

    for (int i = 0; i < 3; ++i)
    {
        rig.block(&tap);
        rig.wait(500 - 3); // 0.5 s between taps (one block is about 2.7 ms)
    }

    rig.processor.updateFromEngine();
    REQUIRE(rig.plain(dsg::params::id::tempo) == Catch::Approx(120.0f).margin(1.0f));
    REQUIRE(rig.plain("delay_time") == Catch::Approx(500.0f).margin(5.0f));
    rig.processor.getRig().removeMappings(mapping.target);
}

TEST_CASE("A preset without pedal values (milestone 3) switches every pedal back to its defaults", "[scenes][preset][pedals]")
{
    Rig rig;
    auto& r = rig.processor.getRig();
    rig.setPlain("od_on", 1.0f);
    rig.setPlain("od_drive", 9.0f);
    rig.setPlain(dsg::params::id::tempo, 72.8f);

    dsg::Preset old;
    old.name = "Old";
    old.scenes[0].values[id::ampGain] = 3.0f;
    r.loadPreset(old, {});

    REQUIRE(rig.plain("od_on") == 0.0f);
    REQUIRE(rig.plain("od_drive") == Catch::Approx(4.0f).margin(1.0e-4));
    REQUIRE(rig.plain(dsg::params::id::tempo) == Catch::Approx(120.0f).margin(1.0e-3)); // no tempo stored: the default
    REQUIRE(rig.plain(id::ampGain) == Catch::Approx(3.0f).margin(1.0e-4));
}

namespace
{
/** Runs audio and the message-thread update until no slot is loading. */
void waitForLoads(Rig& rig)
{
    for (int i = 0; i < 2000; ++i)
    {
        rig.block();
        rig.processor.updateFromEngine();

        if (! rig.processor.getEngine().isLoading())
            break;

        juce::Thread::sleep(2);
    }

    for (int i = 0; i < 4; ++i)
    {
        rig.block();
        rig.processor.updateFromEngine();
    }
}
} // namespace

TEST_CASE("TONE3000 models: the preset keeps their ids, and finds them again in the library", "[scenes][preset][t3k]")
{
    Rig rig;
    auto& r = rig.processor.getRig();
    const auto& library = r.getTone3000Library();

    // A model "downloaded" into the library (the NAM example capture stands in for it).
    dsg::t3k::Tone tone;
    tone.id = 4242;
    tone.title = "Test Amp";
    tone.format = "nam";
    tone.gear = dsg::t3k::Gear::amp;
    tone.license = "cc-by";
    tone.creator.username = "someone";
    dsg::t3k::Model model;
    model.id = 99;
    model.name = "Standard";
    juce::MemoryBlock bytes;
    REQUIRE(juce::File(DSG_NAM_EXAMPLES_DIR).getChildFile("lstm.nam").loadFileAsData(bytes));
    juce::String error;
    const auto stored = library.store(tone, model, bytes, error);
    REQUIRE(stored.has_value());

    rig.processor.getEngine().requestLoad(dsg::SlotKind::amp, 0, *stored);
    waitForLoads(rig);
    REQUIRE(rig.processor.getEngine().getSlotStatus(dsg::SlotKind::amp, 0).state == dsg::Engine::SlotStatus::State::loaded);

    REQUIRE(r.saveAsNew("T3K Test", error));
    auto saved = dsg::Preset::fromJson(r.getPresetFile().loadFileAsString()).preset;
    REQUIRE(saved->amps[0].toneId == "4242");
    REQUIRE(saved->amps[0].modelId == "99");
    r.getPresetFile().deleteFile();

    // The preset points at an old path (the folder was renamed): the model is found by its ids, without the network.
    saved->amps[0].path = stored->getParentDirectory().getSiblingFile("old name").getChildFile(stored->getFileName()).getFullPathName();
    r.loadPreset(*saved, {});
    waitForLoads(rig);
    const auto status = rig.processor.getEngine().getSlotStatus(dsg::SlotKind::amp, 0);
    REQUIRE(status.state == dsg::Engine::SlotStatus::State::loaded);
    REQUIRE(status.file == *stored);
    REQUIRE(r.getRecovery(dsg::SlotKind::amp, 0).state == dsg::Rig::Recovery::State::none);

    // Ids only, no path (factory presets, presets from another computer): found in the library, and not "modified".
    saved->amps[0].path = {};
    r.loadPreset(*saved, {});
    waitForLoads(rig);
    REQUIRE(rig.processor.getEngine().getSlotStatus(dsg::SlotKind::amp, 0).file == *stored);
    REQUIRE_FALSE(r.isModified());

    // The tone's id and the model's name (the A2 factory presets): the same.
    saved->amps[0] = { {}, "4242", {}, {}, "Standard" };
    r.loadPreset(*saved, {});
    waitForLoads(rig);
    REQUIRE(rig.processor.getEngine().getSlotStatus(dsg::SlotKind::amp, 0).file == *stored);
    REQUIRE_FALSE(r.isModified());

    // A name that tone does not have is missing, not another model of it.
    saved->amps[0].modelName = "Lead";
    r.loadPreset(*saved, {});
    waitForLoads(rig);
    REQUIRE(rig.processor.getEngine().getSlotStatus(dsg::SlotKind::amp, 0).state == dsg::Engine::SlotStatus::State::missing);

    // Ids of a model this computer does not have: the slot shows as missing (and downloads when signed in).
    saved->amps[0] = { {}, "777777", "888888", {} };
    r.loadPreset(*saved, {});
    waitForLoads(rig);
    REQUIRE(rig.processor.getEngine().getSlotStatus(dsg::SlotKind::amp, 0).state == dsg::Engine::SlotStatus::State::missing);

    library.getRoot().deleteRecursively();
}
