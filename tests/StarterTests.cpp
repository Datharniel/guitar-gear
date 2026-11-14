#include "TestHelpers.h"
#include "engine/Engine.h"
#include "engine/FactoryPresets.h"
#include "engine/Preset.h"
#include "engine/StarterPack.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <thread>

namespace
{
template <typename Predicate>
bool pumpUntil(dsg::Engine& engine, Predicate done)
{
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(20);
    std::vector<float> silence(128);
    const dsg::Engine::Settings settings;

    while (std::chrono::steady_clock::now() < deadline)
    {
        std::fill(silence.begin(), silence.end(), 0.0f);
        engine.process(silence.data(), 128, settings);
        engine.update();

        if (done())
            return true;

        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }

    return false;
}

juce::File starterAmp(int i) { return juce::File(dsg::starter::ampPath(dsg::starter::amps[i])); }
juce::File starterCab(int i) { return juce::File(dsg::starter::cabPath(dsg::starter::cabs[i])); }
} // namespace

TEST_CASE("Starter tones: installed once with their credits and licence; a tone the player deleted stays deleted", "[starter]")
{
    const auto root = dsg::starter::folder();
    root.deleteRecursively();

    REQUIRE(dsg::starter::install());

    for (int i = 0; i < 4; ++i)
    {
        REQUIRE(starterAmp(i).existsAsFile());
        REQUIRE(starterCab(i).existsAsFile());
    }

    REQUIRE(root.getChildFile("CREDITS.md").loadFileAsString().contains("Adventure Kid"));
    REQUIRE(root.getChildFile("GPL-3.0.txt").loadFileAsString().contains("GNU GENERAL PUBLIC LICENSE"));

    // Deleted after the first time: not brought back. The credits are.
    starterAmp(1).deleteFile();
    root.getChildFile("CREDITS.md").deleteFile();
    REQUIRE(dsg::starter::install());
    CHECK_FALSE(starterAmp(1).existsAsFile());
    CHECK(root.getChildFile("CREDITS.md").existsAsFile());

    // A newer starter pack (here: the marker gone) writes what is missing again.
    root.getChildFile(".installed").deleteFile();
    REQUIRE(dsg::starter::install());
    CHECK(starterAmp(1).existsAsFile());
}

TEST_CASE("Starter tones: every amp and cab loads, the amps carry a loudness, and the four rigs land within a few dB", "[starter]")
{
    REQUIRE(dsg::starter::install());

    dsg::Engine engine;
    engine.prepare(48000.0, 128);
    // The synthetic guitar at the level of a real DI recording (about -30 dB RMS): clean amps are linear, so the
    // input level decides how they sit next to the high-gain ones.
    auto di = dsg::test::guitarDi(48000.0);
    const float toRealDi = juce::Decibels::decibelsToGain(-30.0f - dsg::test::rmsDb(di));

    for (auto& sample : di)
        sample *= toRealDi;

    std::vector<float> levels;

    for (int i = 0; i < 4; ++i)
    {
        INFO(dsg::starter::amps[i]);
        engine.requestLoad(dsg::SlotKind::amp, 0, starterAmp(i));
        engine.requestLoad(dsg::SlotKind::cab, 0, starterCab(i));
        REQUIRE(pumpUntil(engine, [&]
        {
            return engine.getSlotStatus(dsg::SlotKind::amp, 0).state == dsg::Engine::SlotStatus::State::loaded
                && engine.getSlotStatus(dsg::SlotKind::amp, 0).file == starterAmp(i)
                && engine.getSlotStatus(dsg::SlotKind::cab, 0).state == dsg::Engine::SlotStatus::State::loaded
                && engine.getSlotStatus(dsg::SlotKind::cab, 0).file == starterCab(i);
        }));
        CHECK(engine.getSlotStatus(dsg::SlotKind::amp, 0).detail.contains("loudness"));

        // Let the slot crossfades finish, then play the guitar through.
        pumpUntil(engine, [n = 0]() mutable { return ++n > 50; });
        std::vector<float> out = di;
        const dsg::Engine::Settings settings;

        for (size_t pos = 0; pos < out.size(); pos += 128)
            engine.process(out.data() + pos, (int) std::min<size_t>(128, out.size() - pos), settings);

        REQUIRE(dsg::test::allFinite(out));
        levels.push_back(dsg::test::rmsDb(out, out.size() / 4));
    }

    const auto [quietest, loudest] = std::minmax_element(levels.begin(), levels.end());
    INFO("levels " << levels[0] << " " << levels[1] << " " << levels[2] << " " << levels[3]);
    CHECK(*quietest > -40.0f);
    CHECK(*loudest - *quietest < 8.0f); // normalised by their loudness: no rig jumps out
}

TEST_CASE("Factory presets: an untouched 0.2 Starter Rig gets Funk and Swells; one the player changed is kept", "[starter][preset]")
{
    for (const int change : { 0, 1, 2 }) // untouched; a knob moved; a footswitch learned in it
    {
        INFO("change " << change);
        const juce::TemporaryFile folder;
        folder.getFile().createDirectory();
        dsg::PresetLibrary library(folder.getFile());
        auto saved = dsg::Preset::starterRig(2);

        // As a 0.2 file had it: without the pedals added since.
        for (auto& scene : saved.scenes)
            std::erase_if(scene.values, [](const auto& entry) { return entry.first.startsWith("stalk_") || entry.first.startsWith("meow_"); });

        if (change == 1)
            saved.scenes[1].values["amp_treble"] = 7.0f;

        if (change == 2)
            saved.midiMappings.push_back({ { dsg::MidiSource::Type::controlChange, 0, 30 }, { dsg::MidiTarget::Kind::parameter, 0, "od_on" } });

        juce::String error;
        const auto file = folder.getFile().getChildFile("Starter Rig" + juce::String(dsg::Preset::fileExtension));
        REQUIRE(library.save(saved, file, error));
        folder.getFile().getChildFile(".factory-presets").replaceWithText("2");

        library.installFactoryPresets();
        const auto loaded = library.load(file);
        REQUIRE(loaded.preset.has_value());
        CHECK(loaded.preset->scenes[6].name == (change == 0 ? "Funk" : "Scene 7"));
        CHECK(folder.getFile().getChildFile("Funk Machine" + juce::String(dsg::Preset::fileExtension)).existsAsFile()); // new presets arrive either way
        folder.getFile().deleteRecursively();
    }
}

TEST_CASE("Factory presets: the old empty Starter Rig gets the starter tones; one the player changed is kept", "[starter][preset]")
{
    // The Starter Rig as versions before 0.2 saved it: empty slots, three scenes, then "Scene 4" to "Scene 8".
    auto old = dsg::Preset::starterRig();
    old.amps = {};
    old.cabs = {};

    for (int i = 3; i < dsg::Preset::numScenes; ++i)
        old.scenes[(size_t) i].name = "Scene " + juce::String(i + 1);

    for (const bool changed : { false, true })
    {
        INFO((changed ? "changed" : "untouched"));
        const juce::TemporaryFile folder;
        folder.getFile().createDirectory();
        dsg::PresetLibrary library(folder.getFile());
        auto saved = old;

        if (changed)
            saved.scenes[0].name = "My Distortion";

        juce::String error;
        const auto file = folder.getFile().getChildFile("Starter Rig" + juce::String(dsg::Preset::fileExtension));
        REQUIRE(library.save(saved, file, error));
        folder.getFile().getChildFile(".factory-presets").replaceWithText("1");

        library.installFactoryPresets();
        const auto loaded = library.load(file);
        REQUIRE(loaded.preset.has_value());

        if (changed)
        {
            CHECK(loaded.preset->scenes[0].name == "My Distortion");
            CHECK(loaded.preset->amps[0].isEmpty());
        }
        else
        {
            CHECK(loaded.preset->amps[0].path == dsg::starter::ampPath(dsg::starter::amps[0]));
            CHECK(loaded.preset->scenes[3].name == "Crunch");
        }

        folder.getFile().deleteRecursively();
    }
}
