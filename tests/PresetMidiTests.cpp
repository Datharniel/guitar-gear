#include "engine/StarterPack.h"
#include "engine/MidiMapping.h"
#include "engine/FactoryPresets.h"
#include "engine/Pedalboard.h"
#include "engine/Preset.h"
#include "plugin/Parameters.h"

#include "t3k/Types.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <set>
#include <vector>

using dsg::MidiEvent;
using dsg::MidiRouter;
using Action = MidiRouter::Action;

namespace
{

MidiEvent programChange(int number, int channel = 1)
{
    return MidiEvent::fromMessage(juce::MidiMessage::programChange(channel, number), 0);
}

MidiEvent controlChange(int number, int value, int channel = 1)
{
    return MidiEvent::fromMessage(juce::MidiMessage::controllerEvent(channel, number, value), 0);
}

std::vector<Action> run(MidiRouter& router, const MidiEvent& event, double timeMs)
{
    std::vector<Action> actions;
    router.process(event, timeMs, [&](const Action& a) { actions.push_back(a); });
    return actions;
}

MidiRouter::Table compile(const dsg::MidiSettings& settings)
{
    return MidiRouter::compile(settings,
                               [](const juce::String& id) { return id == "amp_gain" ? 5 : id == "gate_on" ? 2 : -1; },
                               [](const juce::String& id) { return id == "gate_on"; });
}

} // namespace

//==============================================================================
TEST_CASE("Program Change 0-7 selects scenes 1-8 by default, on any channel", "[midi][router]")
{
    MidiRouter router;
    router.setTable(compile({}));

    auto actions = run(router, programChange(2, 9), 0.0);
    REQUIRE(actions.size() == 1);
    REQUIRE(actions[0].type == Action::Type::selectScene);
    REQUIRE(actions[0].index == 2);

    REQUIRE(run(router, programChange(8), 1000.0).empty()); // there is no ninth scene
}

TEST_CASE("Program Change can select presets instead", "[midi][router]")
{
    dsg::MidiSettings settings;
    settings.programChangeSelectsPresets = true;
    MidiRouter router;
    router.setTable(compile(settings));

    auto actions = run(router, programChange(12), 0.0);
    REQUIRE(actions.size() == 1);
    REQUIRE(actions[0].type == Action::Type::selectPreset);
    REQUIRE(actions[0].index == 12);
}

TEST_CASE("Repeated identical messages within 100 ms count once", "[midi][router]")
{
    MidiRouter router;
    router.setTable(compile({}));

    REQUIRE(run(router, programChange(1), 0.0).size() == 1);
    REQUIRE(run(router, programChange(1), 40.0).empty());   // the controller sent it twice
    REQUIRE(run(router, programChange(1), 250.0).size() == 1); // a real second press
}

TEST_CASE("Learned CC with value 0 selects a scene (controllers that send only CC n = 0)", "[midi][router]")
{
    dsg::MidiSettings settings;
    settings.mappings.push_back({ { dsg::MidiSource::Type::controlChange, 0, 24 }, { dsg::MidiTarget::Kind::scene, 1, {} },
                                  dsg::SwitchMode::anyMessage });
    MidiRouter router;
    router.setTable(compile(settings));

    auto actions = run(router, controlChange(24, 0), 0.0);
    REQUIRE(actions.size() == 1);
    REQUIRE(actions[0].type == Action::Type::selectScene);
    REQUIRE(actions[0].index == 1);

    // A second press 300 ms later also arrives as CC 24 = 0 and must work again.
    REQUIRE(run(router, controlChange(24, 0), 300.0).size() == 1);
}

TEST_CASE("Switch modes for a toggle parameter", "[midi][router]")
{
    const auto routerFor = [](dsg::SwitchMode mode)
    {
        dsg::MidiSettings settings;
        settings.mappings.push_back({ { dsg::MidiSource::Type::controlChange, 0, 20 },
                                      { dsg::MidiTarget::Kind::parameter, 0, "gate_on" }, mode });
        MidiRouter router;
        router.setTable(compile(settings));
        return router;
    };

    SECTION("Toggle on press ignores the release (127 then 0)")
    {
        auto router = routerFor(dsg::SwitchMode::togglePress);
        REQUIRE(run(router, controlChange(20, 127), 0.0).size() == 1);
        REQUIRE(run(router, controlChange(20, 0), 50.0).empty());
        auto again = run(router, controlChange(20, 127), 400.0);
        REQUIRE(again.size() == 1);
        REQUIRE(again[0].type == Action::Type::toggleParameter);
        REQUIRE(again[0].index == 2);
    }

    SECTION("Toggle on every message")
    {
        auto router = routerFor(dsg::SwitchMode::toggleEvery);
        REQUIRE(run(router, controlChange(20, 127), 0.0).size() == 1);
        REQUIRE(run(router, controlChange(20, 0), 50.0).size() == 1);
    }

    SECTION("Above 0 is on, 0 is off")
    {
        auto router = routerFor(dsg::SwitchMode::onOff);
        auto on = run(router, controlChange(20, 64), 0.0);
        auto off = run(router, controlChange(20, 0), 50.0);
        REQUIRE(on[0].type == Action::Type::setParameter);
        REQUIRE(on[0].value == 1.0f);
        REQUIRE(off[0].value == 0.0f);
    }
}

TEST_CASE("Continuous parameters follow the CC with range and inversion", "[midi][router]")
{
    dsg::MidiSettings settings;
    settings.mappings.push_back({ { dsg::MidiSource::Type::controlChange, 2, 11 }, { dsg::MidiTarget::Kind::parameter, 0, "amp_gain" },
                                  dsg::SwitchMode::anyMessage, 0.2f, 0.6f, true });
    MidiRouter router;
    router.setTable(compile(settings));

    REQUIRE(run(router, controlChange(11, 127, 1), 0.0).empty()); // wrong channel

    auto top = run(router, controlChange(11, 127, 2), 0.0);
    REQUIRE(top.size() == 1);
    REQUIRE(top[0].type == Action::Type::setParameter);
    REQUIRE(top[0].index == 5);
    REQUIRE(top[0].value == 0.2f); // inverted: pedal fully down -> minimum

    auto bottom = run(router, controlChange(11, 0, 2), 10.0);
    REQUIRE(bottom[0].value == 0.6f);
}

TEST_CASE("An expression pedal rocked quickly keeps every value; footswitch repeats still count once", "[midi][router]")
{
    dsg::MidiSettings settings;
    settings.mappings.push_back({ { dsg::MidiSource::Type::controlChange, 0, 4 }, { dsg::MidiTarget::Kind::expression, 0, {} },
                                  dsg::SwitchMode::anyMessage, 0.0f, 1.0f, false });
    settings.mappings.push_back({ { dsg::MidiSource::Type::controlChange, 0, 20 }, { dsg::MidiTarget::Kind::parameter, 0, "gate_on" },
                                  dsg::SwitchMode::togglePress, 0.0f, 1.0f, false });
    MidiRouter router;
    router.setTable(compile(settings));

    // Toe down and straight back to the middle, within 100 ms: 64 comes twice and must count twice.
    double time = 0.0;

    for (int value : { 64, 90, 127, 90, 64 })
    {
        const auto actions = run(router, controlChange(4, value), time);
        REQUIRE(actions.size() == 1);
        REQUIRE(actions[0].type == Action::Type::setExpression);
        REQUIRE(actions[0].value == (float) value / 127.0f);
        time += 10.0;
    }

    // A footswitch that sends its press twice still toggles once.
    REQUIRE(run(router, controlChange(20, 127), 500.0).size() == 1);
    REQUIRE(run(router, controlChange(20, 127), 520.0).empty());
}

TEST_CASE("A calibrated expression pedal sweeps the whole range, either way round", "[midi][router]")
{
    for (const auto& [heel, toe] : { std::pair { 0, 53 }, std::pair { 9, 4 } })
    {
        INFO("heel " << heel << ", toe " << toe);
        dsg::MidiSettings settings;
        dsg::MidiMapping pedal { { dsg::MidiSource::Type::controlChange, 0, 0 }, { dsg::MidiTarget::Kind::expression, 0, {} } };
        pedal.heelValue = (std::uint8_t) heel;
        pedal.toeValue = (std::uint8_t) toe;
        settings.mappings.push_back(pedal);
        MidiRouter router;
        router.setTable(compile(settings));

        const auto positionAt = [&router](int value, double time)
        {
            const auto actions = run(router, controlChange(0, value), time);
            REQUIRE(actions.size() == 1);
            REQUIRE(actions[0].type == Action::Type::setExpression);
            return actions[0].value;
        };

        CHECK(positionAt(heel, 0.0) == 0.0f);
        CHECK(positionAt(toe, 10.0) == 1.0f);
        CHECK(std::abs(positionAt((heel + toe) / 2, 20.0) - (float) ((heel + toe) / 2 - heel) / (float) (toe - heel)) < 1.0e-6f);

        // Past either end (a pedal that drifts a little): held at the end.
        CHECK(positionAt(heel < toe ? 127 : 0, 30.0) == 1.0f);
        CHECK(positionAt(heel < toe ? 0 : 127, 40.0) == 0.0f);
    }
}

TEST_CASE("Mappings to removed parameters are dropped when compiling", "[midi][router]")
{
    dsg::MidiSettings settings;
    settings.mappings.push_back({ { dsg::MidiSource::Type::controlChange, 0, 1 }, { dsg::MidiTarget::Kind::parameter, 0, "gone" } });
    REQUIRE(compile(settings).size == 0);
}

TEST_CASE("MIDI settings survive a JSON round trip", "[midi]")
{
    dsg::MidiSettings settings;
    settings.programNumbersStartAtOne = true;
    settings.mappings.push_back({ { dsg::MidiSource::Type::note, 10, 36 }, { dsg::MidiTarget::Kind::tuner, 0, {} },
                                  dsg::SwitchMode::togglePress });
    settings.mappings.push_back({ { dsg::MidiSource::Type::controlChange, 0, 7 }, { dsg::MidiTarget::Kind::parameter, 0, "amp_level" },
                                  dsg::SwitchMode::anyMessage, 0.1f, 0.9f, true });

    dsg::MidiMapping pedal { { dsg::MidiSource::Type::controlChange, 0, 0 }, { dsg::MidiTarget::Kind::expression, 0, {} } };
    pedal.heelValue = 9;
    pedal.toeValue = 4;
    settings.mappings.push_back(pedal);

    const auto text = juce::JSON::toString(settings.toVar());
    REQUIRE(dsg::MidiSettings::fromVar(juce::JSON::parse(text)) == settings);
    REQUIRE(dsg::MidiSettings::fromVar(juce::JSON::parse(text)).mappings[2].isCalibrated());
    REQUIRE_FALSE(dsg::MidiSettings::fromVar(juce::JSON::parse(text)).mappings[1].isCalibrated()); // older files: 0 to 127
    REQUIRE(settings.mappings[0].source.describe(false) == "Note C2, channel 10");
}

//==============================================================================
TEST_CASE("Presets survive a JSON round trip", "[preset]")
{
    auto preset = dsg::Preset::starterRig();
    preset.amps[0] = { "/captures/high gain.nam", "123", "456", {} };
    preset.cabs[2] = { "/irs/4x12.wav", {}, {}, {} };
    preset.scenes[3].name = "Lead";
    preset.scenes[3].values[dsg::params::id::ampGain] = 6.5f;

    const auto parsed = dsg::Preset::fromJson(preset.toJson());
    REQUIRE(parsed.error.isEmpty());
    REQUIRE(parsed.warnings.isEmpty());
    REQUIRE(parsed.preset.has_value());
    REQUIRE(*parsed.preset == preset);
}

TEST_CASE("The starter rig: eight scenes over the four starter amps, each with its own cab", "[preset]")
{
    const auto preset = dsg::Preset::starterRig();
    const char* names[] { "Distortion", "Clean", "Ambient Clean", "Crunch", "Chime", "Lead", "Funk", "Swells" };
    const float slots[] { 0.0f, 1.0f, 1.0f, 3.0f, 2.0f, 0.0f, 1.0f, 1.0f };
    REQUIRE(preset.scenes[6].values.at("meow_on") == 1.0f);
    REQUIRE(preset.scenes[7].values.at("stalk_on") == 1.0f);
    REQUIRE(dsg::Preset::starterRig(2).scenes[6].name == "Scene 7"); // as 0.2 to 0.3.1 wrote it

    for (int i = 0; i < 8; ++i)
    {
        REQUIRE(preset.scenes[(size_t) i].name == names[i]);
        REQUIRE(preset.scenes[(size_t) i].values.at(dsg::params::id::ampSlot) == slots[i]);
        REQUIRE(preset.scenes[(size_t) i].values.at(dsg::params::id::cabSlot) == slots[i]);
    }

    REQUIRE(preset.scenes[0].values.at(dsg::params::id::gateOn) == 1.0f);

    for (int i = 0; i < dsg::Preset::numSlots; ++i)
    {
        REQUIRE(preset.amps[(size_t) i].path == dsg::starter::ampPath(dsg::starter::amps[i]));
        REQUIRE(preset.cabs[(size_t) i].path == dsg::starter::cabPath(dsg::starter::cabs[i]));
    }

    // Every scene stores every scene-scope parameter.
    for (const auto& scene : preset.scenes)
        for (const auto& id : dsg::params::sceneParameterIds())
            REQUIRE(scene.values.count(id) == 1);
}

TEST_CASE("Damaged, foreign and newer presets", "[preset]")
{
    REQUIRE_FALSE(dsg::Preset::fromJson("not json").preset.has_value());
    REQUIRE_FALSE(dsg::Preset::fromJson(R"({"format":"something else"})").preset.has_value());

    // Missing fields keep defaults; a newer version loads with a warning.
    const auto newer = dsg::Preset::fromJson(R"({"format":"DarkProwler preset","formatVersion":99,"name":"Future",
                                               "scenes":[{"name":"One","values":{"amp_gain":3}}],"futureField":true})");
    REQUIRE(newer.preset.has_value());
    REQUIRE(newer.warnings.size() == 1);
    REQUIRE(newer.preset->name == "Future");
    REQUIRE(newer.preset->scenes[0].values.at("amp_gain") == 3.0f);
    REQUIRE(newer.preset->scenes[5].name == "Scene 6");
}

TEST_CASE("Preset library lists, numbers and saves presets", "[preset]")
{
    const auto folder = juce::File::createTempFile("dsg-presets");
    dsg::PresetLibrary library(folder);
    library.ensureStarterRig();
    REQUIRE(library.size() == 1);
    REQUIRE(library.nameAt(0) == "Starter Rig");
    REQUIRE(library.numberAt(0) == 0);

    auto second = dsg::Preset::starterRig();
    second.name = "Djent";
    second.number = library.nextNumber();
    juce::String error;
    const auto file = library.fileForNewPreset(second.name);
    REQUIRE(library.save(second, file, error));
    library.rescan();

    REQUIRE(library.size() == 2);
    REQUIRE(library.indexOfNumber(1) == 1);
    REQUIRE(library.nameAt(1) == "Djent");
    REQUIRE(library.load(library.fileAt(1)).preset->name == "Djent");
    REQUIRE(library.fileForNewPreset("Djent") != file); // never overwrites

    folder.deleteRecursively();
}

TEST_CASE("Factory presets: complete, numbered, portable, and installed once without overwriting", "[preset]")
{
    const auto presets = dsg::factoryPresets();
    REQUIRE(presets.size() == 11);
    std::set<int> numbers;

    for (const auto& preset : presets)
    {
        INFO(preset.name);
        REQUIRE(numbers.insert(preset.number).second); // no two share a number

        // Every scene has every scene parameter, so switching scenes never leaves a pedal from the last one.
        for (const auto& scene : preset.scenes)
            for (const auto& id : dsg::params::sceneParameterIds())
                REQUIRE(scene.values.count(id) == 1);

        // TONE3000 tones by id only, or the starter tones inside the support folder: they work on any computer.
        const auto starterFolder = dsg::starter::folder();
        const auto json = preset.toJson();

        for (int i = 0; i < dsg::Preset::numSlots; ++i)
            for (const auto* slot : { &preset.amps[(size_t) i], &preset.cabs[(size_t) i] })
                REQUIRE((slot->path.isEmpty() || juce::File(slot->path).isAChildOf(starterFolder)));

        REQUIRE_FALSE(json.contains(starterFolder.getFullPathName())); // saved as support:Starter/...

        // And they survive a save and load.
        const auto parsed = dsg::Preset::fromJson(preset.toJson());
        REQUIRE(parsed.preset.has_value());
        REQUIRE(parsed.preset->amps == preset.amps);
    }

    const juce::TemporaryFile folder;
    dsg::PresetLibrary library(folder.getFile());
    library.installFactoryPresets();
    REQUIRE(library.size() == 11);

    // A preset the user deleted stays deleted; one they changed is not overwritten.
    library.fileAt(1).deleteFile();
    library.installFactoryPresets();
    library.rescan();
    REQUIRE(library.size() == 10);
    folder.getFile().deleteRecursively();
}

TEST_CASE("Factory presets: an update adds only the new ones, and never takes a number the player uses", "[preset]")
{
    // A library from before the A2 presets: the player deleted Blues and saved a preset of their own as number 9.
    const juce::TemporaryFile folder;
    dsg::PresetLibrary library(folder.getFile());
    library.installFactoryPresets();
    juce::String error;

    for (const auto& old : dsg::retiredFactoryPresets())
        REQUIRE(library.save(old, folder.getFile().getChildFile(old.name + juce::String(dsg::Preset::fileExtension)), error));

    for (const auto* name : { "A2 High Gain", "A2 Rock", "A2 Cleans", "Blues" })
        REQUIRE(folder.getFile().getChildFile(juce::String(name) + dsg::Preset::fileExtension).deleteFile());

    folder.getFile().getChildFile(".factory-presets").replaceWithText("3");
    auto mine = dsg::Preset::starterRig();
    mine.name = "Mine";
    mine.number = 9;
    REQUIRE(library.save(mine, folder.getFile().getChildFile("Mine" + juce::String(dsg::Preset::fileExtension)), error));

    library.installFactoryPresets();
    library.rescan();
    REQUIRE(library.size() == 11); // 7 older ones, Mine and the three new ones
    REQUIRE_FALSE(folder.getFile().getChildFile("Blues" + juce::String(dsg::Preset::fileExtension)).exists());
    REQUIRE(library.nameAt(library.indexOfNumber(9)) == "Mine");

    std::set<int> numbers;

    for (int i = 0; i < library.size(); ++i)
        REQUIRE(numbers.insert(library.load(library.fileAt(i)).preset->number).second);

    folder.getFile().deleteRecursively();
}

TEST_CASE("Factory presets: one nobody changed moves to its A2 version in place; one the player changed stays, with the new one beside it", "[preset]")
{
    const auto fileOf = [](const juce::TemporaryFile& folder, const juce::String& name)
    { return folder.getFile().getChildFile(name + juce::String(dsg::Preset::fileExtension)); };

    const auto retired = dsg::retiredFactoryPresets();
    REQUIRE(retired.size() == 7);

    const auto newOne = [](const juce::String& name)
    {
        for (const auto& preset : dsg::factoryPresets())
            if (preset.name == name)
                return preset;

        FAIL("no factory preset " << name);
        return dsg::Preset {};
    };

    enum class Change { none, savedAgain, knob, tone, board, sceneName, footswitch };

    for (const auto change : { Change::none, Change::savedAgain, Change::knob, Change::tone, Change::board, Change::sceneName, Change::footswitch })
    {
        INFO("change " << (int) change);
        const juce::TemporaryFile folder;
        folder.getFile().createDirectory();
        dsg::PresetLibrary library(folder.getFile());
        juce::String error;
        juce::String savedBlues;

        for (auto old : retired)
        {
            // As 1.1.0 wrote them: without the pedals added since.
            for (auto& scene : old.scenes)
                std::erase_if(scene.values, [](const auto& entry) { return entry.first.startsWith("slink_") || entry.first.startsWith("shadow_"); });

            if (old.name == "Blues")
            {
                old.number = 31; // the player renumbered it

                if (change == Change::savedAgain) // the app fills in where the tone's file is
                    old.amps[0].path = folder.getFile().getChildFile("Deluxe.nam").getFullPathName();

                if (change == Change::knob)
                    old.scenes[2].values["amp_treble"] = 6.5f;

                if (change == Change::tone)
                    old.amps[1].modelId = "1";

                if (change == Change::board)
                    old.pedalboard = dsg::BoardLayout().toVar();

                if (change == Change::sceneName)
                    old.scenes[0].name = "Mine";

                if (change == Change::footswitch)
                    old.midiMappings.push_back({ { dsg::MidiSource::Type::controlChange, 0, 30 }, { dsg::MidiTarget::Kind::parameter, 0, "od_on" } });
            }

            REQUIRE(library.save(old, fileOf(folder, old.name), error));
        }

        savedBlues = fileOf(folder, "Blues").loadFileAsString();
        REQUIRE(fileOf(folder, "Hard Rock").deleteFile()); // deleted on purpose
        folder.getFile().getChildFile(".factory-presets").replaceWithText("3");

        library.installFactoryPresets();

        for (const auto* name : { "Modern Metal 8-String", "Modern Metal 6-String", "Classic Rock", "Funk Machine", "Dream Machine" })
        {
            INFO(name);
            REQUIRE(library.load(fileOf(folder, name)).preset->amps == newOne(name).amps);
            REQUIRE_FALSE(fileOf(folder, juce::String(name) + " A2").exists());
        }

        REQUIRE_FALSE(fileOf(folder, "Hard Rock").exists());
        REQUIRE_FALSE(fileOf(folder, "Hard Rock A2").exists());

        if (change == Change::none || change == Change::savedAgain)
        {
            const auto blues = library.load(fileOf(folder, "Blues")).preset;
            REQUIRE(blues->amps == newOne("Blues").amps);
            REQUIRE(blues->number == 31); // its Program Change still finds it
            REQUIRE_FALSE(fileOf(folder, "Blues A2").exists());
        }
        else
        {
            REQUIRE(fileOf(folder, "Blues").loadFileAsString() == savedBlues); // not one byte of theirs changed
            const auto beside = library.load(fileOf(folder, "Blues A2")).preset;
            REQUIRE(beside.has_value());
            REQUIRE(beside->name == "Blues A2");
            REQUIRE(beside->amps == newOne("Blues").amps);
        }

        std::set<int> numbers;

        for (int i = 0; i < library.size(); ++i)
            REQUIRE(numbers.insert(library.load(library.fileAt(i)).preset->number).second);

        // Only once: a second start changes nothing.
        const int before = library.size();
        library.installFactoryPresets();
        library.rescan();
        REQUIRE(library.size() == before);
        folder.getFile().deleteRecursively();
    }
}

TEST_CASE("Factory presets on A2 captures name their models, and the name survives a save and load", "[preset][t3k]")
{
    int named = 0;

    for (const auto& preset : dsg::factoryPresets())
    {
        const auto loaded = dsg::Preset::fromJson(preset.toJson());
        REQUIRE(loaded.preset.has_value());

        for (size_t i = 0; i < preset.amps.size(); ++i)
        {
            const auto& slot = preset.amps[i];
            REQUIRE(loaded.preset->amps[i].modelName == slot.modelName);

            if (slot.toneId.isNotEmpty())
                REQUIRE((slot.modelId.isNotEmpty() || slot.modelName.isNotEmpty())); // or it could never download

            named += slot.modelName.isNotEmpty() ? 1 : 0;
        }
    }

    REQUIRE(named == 40); // all ten on TONE3000 tones

    // By id when there is one; by name, the A2 model first, when there isn't.
    juce::Array<dsg::t3k::Model> models;
    models.add({ 11, 5, "Crunch", {}, {}, "2", {} });
    models.add({ 12, 5, "Lead", {}, {}, "2", {} });
    models.add({ 21, 5, "Lead", {}, {}, "1", {} });
    REQUIRE(dsg::t3k::indexOfModel(models, 21, "Crunch") == 2);
    REQUIRE(dsg::t3k::indexOfModel(models, 0, " Lead ") == 1);
    REQUIRE(dsg::t3k::indexOfModel(models, 0, "Clean") == -1);
    REQUIRE(dsg::t3k::indexOfModel(models, 99, "Lead") == -1);
}

//==============================================================================
// Dark Pride imports Dark Prowler's looper and Tap footswitches from Settings.json (dark::prowler in dark-common).

#include "dark/midi/ProwlerFootswitches.h"
#include "plugin/PluginProcessor.h"
#include "plugin/Rig.h"

TEST_CASE("Settings.json: the footswitches other apps read are the ones Dark Prowler saved", "[midi]")
{
    using dsg::MidiTarget;
    using Shared = dark::prowler::Target;

    dsg::PluginProcessor processor;
    auto& rig = processor.getRig();
    const auto before = rig.getMidiSettings();

    const std::vector<std::pair<MidiTarget::Kind, Shared>> shared {
        { MidiTarget::Kind::tapTempo, Shared::tapTempo },           { MidiTarget::Kind::looperRecord, Shared::looperRecord },
        { MidiTarget::Kind::looperStop, Shared::looperStop },       { MidiTarget::Kind::looperUndo, Shared::looperUndo },
        { MidiTarget::Kind::looperClear, Shared::looperClear },     { MidiTarget::Kind::drumsStartStop, Shared::drumsStartStop },
        { MidiTarget::Kind::drumsFill, Shared::drumsFill } };

    auto settings = before;
    settings.mappings.clear();
    int number = 40;

    for (const auto& [kind, target] : shared)
    {
        dsg::MidiMapping m;
        m.source = { dsg::MidiSource::Type::controlChange, 2, (std::uint8_t) number++ };
        m.target.kind = kind;
        m.mode = dsg::SwitchMode::togglePress;
        m.invert = kind == MidiTarget::Kind::looperUndo;
        settings.mappings.push_back(m);
    }

    dsg::MidiMapping scene; // not shared: left out
    scene.source = { dsg::MidiSource::Type::programChange, 0, 3 };
    scene.target.index = 3;
    settings.mappings.push_back(scene);

    rig.setMidiSettings(settings); // writes Settings.json in the support folder

    const auto file = dsg::Rig::supportFolder().getChildFile(dark::prowler::settingsFile().getFileName());
    REQUIRE(file.existsAsFile());
    const auto read = dark::prowler::readFootswitches(juce::JSON::parse(file.loadFileAsString()));

    REQUIRE(read.size() == shared.size());

    for (size_t i = 0; i < shared.size(); ++i)
    {
        CHECK(read[i].target == shared[i].second);
        CHECK(read[i].source == settings.mappings[i].source);
        CHECK(read[i].mode == dsg::SwitchMode::togglePress);
        CHECK(read[i].invert == settings.mappings[i].invert);
    }

    rig.setMidiSettings(before);
}
