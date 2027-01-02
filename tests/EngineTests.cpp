#include "TestHelpers.h"

#include "engine/AmpStage.h"
#include "engine/Engine.h"
#include "engine/ImportedFiles.h"
#include "engine/SupportFolder.h"
#include "engine/Preset.h"
#include "dsp/CabImpulse.h"
#include "plugin/Parameters.h"
#include "plugin/PluginProcessor.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <numbers>

#include <chrono>
#include <thread>

namespace
{

using Status = dsg::Engine::SlotStatus::State;

juce::File exampleModel(const char* name)
{
    return juce::File(DSG_NAM_EXAMPLES_DIR).getChildFile(name);
}

/** Where a file loaded from outside the support folder is copied to (Imported/<kind>/<name>). */
juce::File imported(const char* kindFolder, const char* name)
{
    return dsg::importedFilesFolder().getChildFile(kindFolder).getChildFile(name);
}

/** The NAM example guitar clip, looped, starting where the playing starts (the file opens with silence). */
std::vector<float> guitar(double seconds)
{
    auto clip = dsg::test::readMonoFile(juce::File(DSG_NAM_EXAMPLE_AUDIO));
    REQUIRE(! clip.empty());

    const auto start = (size_t) std::distance(clip.begin(), std::find_if(clip.begin(), clip.end(),
                                                                         [](float s) { return std::abs(s) > 0.01f; }));
    REQUIRE(start < clip.size());
    clip.erase(clip.begin(), clip.begin() + (std::ptrdiff_t) start);

    std::vector<float> out((size_t) (seconds * 48000.0));

    for (size_t i = 0; i < out.size(); ++i)
        out[i] = clip[i % clip.size()];

    return out;
}

dsg::NamModel* loadModel(const char* name, double rate = 48000.0, int block = 128)
{
    auto result = dsg::NamModel::load(exampleModel(name), rate, block);
    INFO(result.error.toStdString());
    REQUIRE(result.model != nullptr);
    return result.model.release();
}

float maxStep(const std::vector<float>& s, size_t from = 0, size_t to = SIZE_MAX)
{
    float worst = 0.0f;

    for (size_t i = std::max<size_t>(from, 1); i < std::min(to, s.size()); ++i)
        worst = std::max(worst, std::abs(s[i] - s[i - 1]));

    return worst;
}

/** Renders `input` through an AmpStage, calling `beforeBlock(sampleIndex)` before each block. */
template <typename Callback>
std::vector<float> renderAmp(dsg::AmpStage& stage, const std::vector<float>& input, int block, Callback beforeBlock)
{
    std::vector<float> output(input);

    for (size_t offset = 0; offset < output.size(); offset += (size_t) block)
    {
        beforeBlock(offset);
        const int count = (int) std::min((size_t) block, output.size() - offset);
        REQUIRE(stage.process(output.data() + offset, count));

        while (auto* finished = stage.popDisposal())
            delete finished;
    }

    return output;
}

/** Feeds silence and runs the message-thread update until `done` or the timeout. */
template <typename Predicate>
bool pump(dsg::Engine& engine, Predicate done, int timeoutMs = 10000)
{
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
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

void writeWav(const juce::File& file, const std::vector<float>& samples, double rate)
{
    juce::AudioBuffer<float> buffer(1, (int) samples.size());
    buffer.copyFrom(0, 0, samples.data(), (int) samples.size());
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> stream(file.createOutputStream());
    REQUIRE(stream != nullptr);
    auto writer = wav.createWriterFor(stream, juce::AudioFormatWriterOptions {}.withSampleRate(rate).withNumChannels(1).withBitsPerSample(24));
    REQUIRE(writer != nullptr);
    REQUIRE(writer->writeFromAudioSampleBuffer(buffer, 0, buffer.getNumSamples()));
}

std::vector<float> simpleCabIr()
{
    std::vector<float> ir(2400, 0.0f);

    for (size_t i = 0; i < ir.size(); ++i)
        ir[i] = std::exp(-(float) i / 200.0f) * (i % 7 == 0 ? 1.0f : -0.3f);

    return ir;
}

} // namespace

//==============================================================================
TEST_CASE("Amp stage plays a capture and normalises its loudness", "[engine][amp]")
{
    const auto input = guitar(1.0);

    dsg::AmpStage stage;
    delete stage.installModel(0, loadModel("A2.nam"));
    stage.prepare(48000.0, 128);

    dsg::AmpStage::Settings settings;
    settings.normalise = false;
    stage.setSettings(settings);
    const auto raw = renderAmp(stage, input, 128, [](size_t) {});

    dsg::AmpStage normalised;
    delete normalised.installModel(0, loadModel("A2.nam"));
    normalised.prepare(48000.0, 128);
    settings.normalise = true;
    normalised.setSettings(settings);
    const auto louder = renderAmp(normalised, input, 128, [](size_t) {});

    REQUIRE(dsg::test::allFinite(raw));
    REQUIRE(dsg::test::rmsDb(raw) > -60.0f);

    // A2.nam reports a loudness of -26.38 dB: normalising to -18 dB adds about 8.4 dB.
    REQUIRE(dsg::test::rmsDb(louder, 4800) - dsg::test::rmsDb(raw, 4800) == Catch::Approx(8.38f).margin(0.1));
}

TEST_CASE("Switching amp slots crossfades without clicks", "[engine][amp][clicks]")
{
    constexpr int block = 128;
    const auto input = guitar(2.0);

    const auto steadyStep = [&](const char* name)
    {
        dsg::AmpStage alone;
        delete alone.installModel(0, loadModel(name));
        alone.prepare(48000.0, block);
        return maxStep(renderAmp(alone, input, block, [](size_t) {}), 4800);
    };

    const float steady = std::max(steadyStep("A2.nam"), steadyStep("wavenet.nam"));

    dsg::AmpStage stage;
    delete stage.installModel(0, loadModel("A2.nam"));
    delete stage.installModel(1, loadModel("wavenet.nam"));
    stage.prepare(48000.0, block);

    // A -> B -> A -> C (empty: dry) -> A, every 250 ms, while the guitar plays.
    const int order[] = { 0, 1, 0, 2, 0, 1, 0 };
    dsg::AmpStage::Settings settings;

    const auto output = renderAmp(stage, input, block, [&](size_t offset)
    {
        settings.activeSlot = order[std::min<size_t>(offset / 12000, 6)];
        stage.setSettings(settings);
    });

    REQUIRE(dsg::test::allFinite(output));
    INFO("steady " << steady << ", with switches " << maxStep(output, 4800));
    REQUIRE(maxStep(output, 4800) <= steady * 1.5f);
}

TEST_CASE("Replacing the capture that is playing crossfades without clicks", "[engine][amp][clicks]")
{
    constexpr int block = 128;
    const auto input = guitar(1.0);

    dsg::AmpStage stage;
    delete stage.installModel(0, loadModel("A2.nam"));
    stage.prepare(48000.0, block);

    float steady = 0.0f;
    {
        dsg::AmpStage alone;
        delete alone.installModel(0, loadModel("lstm.nam"));
        alone.prepare(48000.0, block);
        steady = maxStep(renderAmp(alone, input, block, [](size_t) {}), 4800);
    }
    {
        dsg::AmpStage alone;
        delete alone.installModel(0, loadModel("A2.nam"));
        alone.prepare(48000.0, block);
        steady = std::max(steady, maxStep(renderAmp(alone, input, block, [](size_t) {}), 4800));
    }

    auto* replacement = loadModel("lstm.nam");
    const auto output = renderAmp(stage, input, block, [&](size_t offset)
    {
        if (offset == 24064 && replacement != nullptr)
        {
            delete stage.installModel(0, std::exchange(replacement, nullptr)); // old one fades out
        }
    });

    REQUIRE(dsg::test::allFinite(output));
    REQUIRE(maxStep(output, 4800) <= steady * 1.5f);
}

TEST_CASE("Captures at another rate are aligned and the latency is reported", "[engine][amp]")
{
    dsg::AmpStage stage;
    auto* model = loadModel("A2.nam", 44100.0, 256);
    REQUIRE(model->getLatencySamples() > 0);
    delete stage.installModel(0, model);
    stage.prepare(44100.0, 256);
    REQUIRE(stage.getLatencySamples() == model->getLatencySamples());
}

//==============================================================================
TEST_CASE("Engine loads amps and cabs in the background", "[engine]")
{
    const juce::TemporaryFile cabFile(".wav");
    writeWav(cabFile.getFile(), simpleCabIr(), 48000.0);

    dsg::Engine engine;
    engine.prepare(48000.0, 128);
    engine.requestLoad(dsg::SlotKind::amp, 0, exampleModel("A2.nam"));
    engine.requestLoad(dsg::SlotKind::cab, 0, cabFile.getFile());

    REQUIRE(engine.getSlotStatus(dsg::SlotKind::amp, 0).state == Status::loading);
    REQUIRE(pump(engine, [&]
    {
        return engine.getSlotStatus(dsg::SlotKind::amp, 0).state == Status::loaded
            && engine.getSlotStatus(dsg::SlotKind::cab, 0).state == Status::loaded;
    }));

    const auto ampStatus = engine.getSlotStatus(dsg::SlotKind::amp, 0);
    REQUIRE(ampStatus.file == exampleModel("A2.nam"));
    REQUIRE(ampStatus.detail.contains("48.0 kHz"));
    REQUIRE(ampStatus.error.isEmpty());

    // It plays: the guitar comes out through the amp and the cab.
    auto audio = guitar(0.5);
    dsg::Engine::Settings settings;

    for (size_t offset = 0; offset < audio.size(); offset += 128)
        engine.process(audio.data() + offset, (int) std::min<size_t>(128, audio.size() - offset), settings);

    REQUIRE(dsg::test::allFinite(audio));
    REQUIRE(dsg::test::rmsDb(audio, 4800) > -40.0f);
}

TEST_CASE("Amp oversampling: changing it while playing loads the amps again, without a click or a gap", "[engine][amp][oversampling]")
{
    dsg::Engine engine;
    engine.prepare(48000.0, 128);
    engine.requestLoad(dsg::SlotKind::amp, 0, exampleModel("A2.nam"));
    engine.requestLoad(dsg::SlotKind::pedal, 0, exampleModel("A2.nam"));
    const auto loaded = [&engine]
    {
        return engine.getSlotStatus(dsg::SlotKind::amp, 0).state == Status::loaded
            && engine.getSlotStatus(dsg::SlotKind::pedal, 0).state == Status::loaded;
    };
    REQUIRE(pump(engine, loaded));
    const int plainLatency = engine.getLatencySamples();
    REQUIRE_FALSE(engine.getSlotStatus(dsg::SlotKind::amp, 0).detail.contains("oversampled"));

    dsg::Engine::Settings settings;
    std::vector<float> tone(48000 * 4);

    for (size_t i = 0; i < tone.size(); ++i)
        tone[i] = 0.05f * (float) std::sin(2.0 * juce::MathConstants<double>::pi * 110.0 * (double) i / 48000.0);

    size_t position = 0;
    const auto play = [&](size_t until)
    {
        for (; position + 128 <= until; position += 128)
        {
            engine.process(tone.data() + position, 128, settings);
            engine.update();
            juce::Thread::sleep(position % 1280 == 0 ? 1 : 0);
        }
    };

    play(48000);
    engine.setAmpOversampling(2);

    while (position + 128 <= 48000 * 3 && ! (loaded() && engine.getSlotStatus(dsg::SlotKind::amp, 0).detail.contains("oversampled 2x")))
        play(position + 128);

    REQUIRE(engine.getSlotStatus(dsg::SlotKind::amp, 0).detail.contains("oversampled 2x"));
    REQUIRE_FALSE(engine.getSlotStatus(dsg::SlotKind::pedal, 0).detail.contains("oversampled")); // amps only
    play(tone.size());

    CHECK(engine.getLatencySamples() > plainLatency);
    CHECK(engine.getLatencySamples() < plainLatency + 12);

    const float steady = maxStep(tone, 24000, 47000);
    CHECK(maxStep(tone, 47000, tone.size()) < 1.5f * steady);

    // No hole either: every 10 ms is about as loud as before.
    const auto level = [&tone](size_t from)
    {
        double sum = 0.0;

        for (size_t i = from; i < from + 480; ++i)
            sum += (double) tone[i] * tone[i];

        return std::sqrt(sum / 480.0);
    };

    for (size_t from = 47000; from + 480 < tone.size(); from += 480)
        REQUIRE(level(from) > 0.6 * level(40000));
}

TEST_CASE("Amp power switch: off passes the guitar straight to the cab, with no click either way", "[engine][amp]")
{
    dsg::Engine engine;
    engine.prepare(48000.0, 128);
    engine.requestLoad(dsg::SlotKind::amp, 0, exampleModel("A2.nam"));
    REQUIRE(pump(engine, [&] { return engine.getSlotStatus(dsg::SlotKind::amp, 0).state == Status::loaded; }));

    // A soft 220 Hz tone, the amp switched off after 0.3 s and on again after 0.7 s (empty cab slot: it passes).
    std::vector<float> input(48000);

    for (size_t i = 0; i < input.size(); ++i)
        input[i] = 0.05f * (float) std::sin(2.0 * std::numbers::pi * 220.0 * (double) i / 48000.0);

    auto output = input;
    dsg::Engine::Settings settings;

    for (size_t offset = 0; offset < output.size(); offset += 128)
    {
        settings.ampOn = offset < 14400 || offset >= 33600;
        engine.process(output.data() + offset, 128, settings);
    }

    // On: the capture changes the sound. Off (from 10 ms after the switch): exactly the guitar.
    REQUIRE(dsg::test::maxAbsDifference(std::vector<float>(output.begin() + 9600, output.begin() + 14400),
                                        std::vector<float>(input.begin() + 9600, input.begin() + 14400)) > 0.01f);
    REQUIRE(dsg::test::maxAbsDifference(std::vector<float>(output.begin() + 15360, output.begin() + 33600),
                                        std::vector<float>(input.begin() + 15360, input.begin() + 33600)) < 1.0e-5f);

    // No jump bigger than the signals' own steepest steps around both switches.
    const float own = std::max(maxStep(output, 9600, 14400), maxStep(input, 9600, 14400));
    REQUIRE(maxStep(output, 14000, 16000) <= own * 1.5f + 1.0e-4f);
    REQUIRE(maxStep(output, 33200, 35200) <= own * 1.5f + 1.0e-4f);
}

TEST_CASE("Engine reports bad and missing files and keeps the previous sound", "[engine]")
{
    dsg::Engine engine;
    engine.prepare(48000.0, 128);
    engine.requestLoad(dsg::SlotKind::amp, 1, exampleModel("lstm.nam"));
    REQUIRE(pump(engine, [&] { return engine.getSlotStatus(dsg::SlotKind::amp, 1).state == Status::loaded; }));

    const juce::TemporaryFile broken(".nam");
    REQUIRE(broken.getFile().replaceWithText("{ not a capture"));
    engine.requestLoad(dsg::SlotKind::amp, 1, broken.getFile());
    REQUIRE(pump(engine, [&] { return engine.getSlotStatus(dsg::SlotKind::amp, 1).state != Status::loading; }));

    auto status = engine.getSlotStatus(dsg::SlotKind::amp, 1);
    REQUIRE(status.state == Status::loaded);              // the LSTM keeps playing
    REQUIRE(status.file == exampleModel("lstm.nam"));
    REQUIRE(status.error.isNotEmpty());

    // A saved state pointing at files that are gone: reported, never fatal.
    // (An absolute path on every system: "/no/such" is not absolute on Windows.)
    const auto gone = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("no-such-folder").getChildFile("capture.nam");
    juce::ValueTree slots(dsg::Engine::slotsTreeType);
    juce::ValueTree slot("Slot");
    slot.setProperty("kind", "amp", nullptr);
    slot.setProperty("index", 1, nullptr);
    slot.setProperty("path", gone.getFullPathName(), nullptr);
    slots.appendChild(slot, nullptr);
    engine.restoreSlots(slots);

    status = engine.getSlotStatus(dsg::SlotKind::amp, 1);
    REQUIRE(status.state == Status::missing);
    REQUIRE(status.error.contains(gone.getFullPathName()));

    // The missing path is kept, so saving does not lose it.
    const auto saved = engine.saveSlots();
    REQUIRE(saved.getNumChildren() == 1);
    REQUIRE(saved.getChild(0).getProperty("path").toString() == gone.getFullPathName());
}

TEST_CASE("Changing the session rate re-prepares loaded captures", "[engine]")
{
    dsg::Engine engine;
    engine.prepare(48000.0, 128);
    engine.requestLoad(dsg::SlotKind::amp, 0, exampleModel("A2.nam"));
    REQUIRE(pump(engine, [&] { return engine.getSlotStatus(dsg::SlotKind::amp, 0).state == Status::loaded; }));
    REQUIRE(engine.getLatencySamples() == 0);

    engine.prepare(44100.0, 256);
    REQUIRE(engine.getLatencySamples() > 0); // now resampling 48k -> 44.1k

    auto audio = dsg::test::resampleLinear(guitar(0.5), 48000.0, 44100.0);
    dsg::Engine::Settings settings;

    for (size_t offset = 0; offset + 256 <= audio.size(); offset += 256)
        engine.process(audio.data() + offset, 256, settings);

    REQUIRE(dsg::test::allFinite(audio));
    REQUIRE(dsg::test::rmsDb(audio, 4410) > -40.0f);
}

TEST_CASE("Loading and swapping captures while audio runs (stress)", "[engine][stress]")
{
    dsg::Engine engine;
    engine.prepare(48000.0, 64);

    std::atomic<bool> running { true };
    std::atomic<int> blocks { 0 };
    std::atomic<bool> allFinite { true };

    // The "audio thread": processes continuously and switches slots.
    std::thread audio([&]
    {
        auto clip = guitar(1.0);
        dsg::Engine::Settings settings;
        std::vector<float> block(64);
        size_t position = 0;

        while (running.load())
        {
            for (auto& s : block)
            {
                s = clip[position];
                position = (position + 1) % clip.size();
            }

            settings.amp.activeSlot = (blocks.load() / 50) % 4;
            settings.cab.activeSlot = (blocks.load() / 70) % 4;
            engine.process(block.data(), 64, settings);

            for (auto s : block)
                if (! std::isfinite(s))
                    allFinite.store(false);

            ++blocks;
        }
    });

    // The "message thread": keeps loading, replacing and clearing slots.
    const juce::TemporaryFile cabFile(".wav");
    writeWav(cabFile.getFile(), simpleCabIr(), 44100.0);
    const char* models[] = { "A2.nam", "lstm.nam", "wavenet.nam", "wavenet_a1_standard.nam" };

    for (int round = 0; round < 24; ++round)
    {
        const int slot = round % 4;
        engine.requestLoad(dsg::SlotKind::amp, slot, round % 7 == 6 ? juce::File() : exampleModel(models[round % 4]));
        engine.requestLoad(dsg::SlotKind::cab, (slot + 1) % 4, cabFile.getFile());
        engine.update();
        std::this_thread::sleep_for(std::chrono::milliseconds(40));
    }

    REQUIRE(std::chrono::steady_clock::now().time_since_epoch().count() > 0);

    // Let the last loads land, then stop.
    for (int i = 0; i < 200 && engine.isLoading(); ++i)
    {
        engine.update();
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    running.store(false);
    audio.join();
    engine.update();

    REQUIRE(allFinite.load());
    REQUIRE(blocks.load() > 100);
}

//==============================================================================
TEST_CASE("Plugin state saves and restores the slot files", "[engine][state]")
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    juce::MemoryBlock saved;

    {
        dsg::PluginProcessor source;
        source.prepareToPlay(48000.0, 128);
        source.getEngine().requestLoad(dsg::SlotKind::amp, 0, {}); // the starter rig's amp out: an empty slot is saved empty
        source.getEngine().requestLoad(dsg::SlotKind::amp, 1, exampleModel("wavenet.nam"));
        REQUIRE(pump(source.getEngine(), [&]
        {
            return source.getEngine().getSlotStatus(dsg::SlotKind::amp, 1).state == Status::loaded
                && source.getEngine().getSlotStatus(dsg::SlotKind::amp, 0).state == Status::empty;
        }));
        source.getStateInformation(saved);
    }

    dsg::PluginProcessor restored;
    restored.prepareToPlay(48000.0, 128);
    restored.setStateInformation(saved.getData(), (int) saved.getSize());

    REQUIRE(pump(restored.getEngine(), [&]
    {
        return restored.getEngine().getSlotStatus(dsg::SlotKind::amp, 1).state == Status::loaded;
    }));
    REQUIRE(restored.getEngine().getSlotStatus(dsg::SlotKind::amp, 1).file == imported("Amps", "wavenet.nam")); // gathered into the support folder
    REQUIRE(restored.getEngine().getSlotStatus(dsg::SlotKind::amp, 0).state == Status::empty);
}


TEST_CASE("Copycat pedal: loads a NAM capture, plays it, replaces and clears it, survives a rate change", "[engine][capture]")
{
    dsg::Engine engine;
    dsg::BoardLayout layout;
    layout.place(dsg::PedalType::capture, dsg::PedalZone::pre, 0);
    engine.setBoardLayout(layout);
    engine.prepare(48000.0, 128);

    dsg::Engine::Settings settings;
    settings.pedals.on[(size_t) dsg::PedalType::capture] = true;
    settings.gate.enabled = false;

    const auto play = [&](double seconds)
    {
        auto audio = guitar(seconds);

        for (size_t offset = 0; offset < audio.size(); offset += 128)
            engine.process(audio.data() + offset, (int) std::min<size_t>(128, audio.size() - offset), settings);

        engine.update();
        return audio;
    };

    // Nothing loaded: the pedal passes the guitar through (what the rest of the empty chain does to it stays the same).
    const auto dry = play(0.5);
    REQUIRE(dsg::test::allFinite(dry));

    engine.requestLoad(dsg::SlotKind::pedal, 0, exampleModel("A2.nam"));
    REQUIRE(pump(engine, [&] { return engine.getSlotStatus(dsg::SlotKind::pedal, 0).state == Status::loaded; }));
    REQUIRE(engine.getSlotStatus(dsg::SlotKind::pedal, 0).file == exampleModel("A2.nam"));

    const auto captured = play(0.5);
    REQUIRE(dsg::test::allFinite(captured));
    REQUIRE(dsg::test::maxAbsDifference(captured, dry) > 0.01f); // the capture changes the sound
    REQUIRE(dsg::test::rmsDb(captured, 4800) > -40.0f);

    // Replace while playing, then clear.
    engine.requestLoad(dsg::SlotKind::pedal, 0, exampleModel("lstm.nam"));
    REQUIRE(pump(engine, [&] { return engine.getSlotStatus(dsg::SlotKind::pedal, 0).file == exampleModel("lstm.nam"); }));
    REQUIRE(dsg::test::allFinite(play(0.3)));

    engine.prepare(44100.0, 256); // the model is re-prepared for the new rate
    REQUIRE(dsg::test::allFinite(play(0.3)));
    REQUIRE(engine.getSlotStatus(dsg::SlotKind::pedal, 0).state == Status::loaded);

    engine.requestLoad(dsg::SlotKind::pedal, 0, {});
    REQUIRE(pump(engine, [&] { return engine.getSlotStatus(dsg::SlotKind::pedal, 0).state == Status::empty; }));
}

TEST_CASE("The Copycat's capture is saved in the plugin state and in presets", "[engine][capture][state]")
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    juce::MemoryBlock saved;

    {
        dsg::PluginProcessor source;
        source.prepareToPlay(48000.0, 128);
        source.getEngine().requestLoad(dsg::SlotKind::pedal, 0, exampleModel("A2.nam"));
        REQUIRE(pump(source.getEngine(), [&] { return source.getEngine().getSlotStatus(dsg::SlotKind::pedal, 0).state == Status::loaded; }));
        source.getStateInformation(saved);
    }

    dsg::PluginProcessor restored;
    restored.prepareToPlay(48000.0, 128);
    restored.setStateInformation(saved.getData(), (int) saved.getSize());
    REQUIRE(pump(restored.getEngine(), [&] { return restored.getEngine().getSlotStatus(dsg::SlotKind::pedal, 0).state == Status::loaded; }));
    REQUIRE(restored.getEngine().getSlotStatus(dsg::SlotKind::pedal, 0).file == imported("Captures", "A2.nam"));

    dsg::Preset preset;
    preset.capture[0] = { exampleModel("A2.nam").getFullPathName(), "123", "456", {} };
    preset.capture[2] = { exampleModel("lstm.nam").getFullPathName(), {}, {}, {} };
    const auto json = preset.toJson();
    REQUIRE(json.contains("\"capture\""));   // the first copy keeps the pre-milestone 9 name
    REQUIRE(json.contains("\"capture_3\""));
    const auto parsed = dsg::Preset::fromJson(json);
    REQUIRE(parsed.preset.has_value());
    REQUIRE(parsed.preset->capture == preset.capture);
    REQUIRE(dsg::Preset::fromJson(dsg::Preset().toJson()).preset->capture[0].isEmpty());
}

TEST_CASE("Each Copycat copy has its own capture, in the engine, the plugin state and presets", "[engine][capture][state][copies]")
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    juce::MemoryBlock saved;

    {
        dsg::PluginProcessor source;
        source.prepareToPlay(48000.0, 128);
        auto& engine = source.getEngine();
        engine.requestLoad(dsg::SlotKind::pedal, 0, exampleModel("A2.nam"));
        engine.requestLoad(dsg::SlotKind::pedal, 2, exampleModel("lstm.nam"));
        REQUIRE(pump(engine, [&] { return engine.getSlotStatus(dsg::SlotKind::pedal, 0).state == Status::loaded
                                       && engine.getSlotStatus(dsg::SlotKind::pedal, 2).state == Status::loaded; }));
        REQUIRE(engine.getSlotStatus(dsg::SlotKind::pedal, 1).state == Status::empty);
        REQUIRE(engine.getPedalboard().getCapture(0) != engine.getPedalboard().getCapture(2));
        source.getStateInformation(saved);
    }

    dsg::PluginProcessor restored;
    restored.prepareToPlay(48000.0, 128);
    restored.setStateInformation(saved.getData(), (int) saved.getSize());
    auto& engine = restored.getEngine();
    REQUIRE(pump(engine, [&] { return engine.getSlotStatus(dsg::SlotKind::pedal, 2).state == Status::loaded; }));
    REQUIRE(engine.getSlotStatus(dsg::SlotKind::pedal, 0).file == imported("Captures", "A2.nam"));
    REQUIRE(engine.getSlotStatus(dsg::SlotKind::pedal, 2).file == imported("Captures", "lstm.nam"));
    REQUIRE(engine.getSlotStatus(dsg::SlotKind::pedal, 1).state == Status::empty);
}

TEST_CASE("Space pedal: loads a stereo room IR, rings in stereo with no latency, keeps its tail when switched off", "[engine][space]")
{
    // A small stereo "room": decaying noise, different on each side, 0.6 s long.
    const juce::TemporaryFile roomFile(".wav");
    {
        juce::AudioBuffer<float> room(2, 28800);
        juce::Random random(7);

        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < room.getNumSamples(); ++i)
                room.setSample(c, i, (random.nextFloat() * 2.0f - 1.0f) * std::exp(-(float) i / 6000.0f) * (i == 0 ? 0.0f : 1.0f));

        room.setSample(0, 0, 1.0f); // the direct sound
        room.setSample(1, 0, 1.0f);
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> stream(roomFile.getFile().createOutputStream());
        auto writer = wav.createWriterFor(stream, juce::AudioFormatWriterOptions {}.withSampleRate(48000.0).withNumChannels(2).withBitsPerSample(24));
        REQUIRE(writer != nullptr);
        REQUIRE(writer->writeFromAudioSampleBuffer(room, 0, room.getNumSamples()));
    }

    const auto impulse = dsg::CabImpulse::loadSpace(roomFile.getFile(), 48000.0);
    REQUIRE(impulse.impulse != nullptr);
    REQUIRE(impulse.impulse->buffer.getNumChannels() == 2);

    dsg::Engine engine;
    dsg::BoardLayout layout;
    layout.place(dsg::PedalType::space, dsg::PedalZone::post, 0);
    engine.setBoardLayout(layout);
    engine.prepare(48000.0, 128);
    engine.requestLoad(dsg::SlotKind::space, 0, roomFile.getFile());
    REQUIRE(pump(engine, [&] { return engine.getSlotStatus(dsg::SlotKind::space, 0).state == Status::loaded; }));
    REQUIRE(engine.getLatencySamples() == 0);

    dsg::Engine::Settings settings;
    settings.gate.enabled = false;
    settings.pedals.on[(size_t) dsg::PedalType::space] = true;
    settings.pedals.set("space_mix", 100.0f);

    // A click, then silence: the room answers on both sides, differently.
    std::vector<float> left(48000, 0.0f), right(48000, 0.0f);
    left[2400] = 0.5f;

    // JUCE builds the convolution engine in the background: give it a moment of silence first.
    for (int k = 0; k < 200; ++k)
    {
        std::vector<float> l(128, 0.0f), r(128, 0.0f);
        engine.process(l.data(), r.data(), 128, settings);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    for (size_t offset = 0; offset < left.size(); offset += 128)
        engine.process(left.data() + offset, right.data() + offset, 128, settings);

    REQUIRE(dsg::test::allFinite(left));
    REQUIRE(dsg::test::allFinite(right));
    REQUIRE(dsg::test::rmsDb(left.data() + 4800, 9600) > -60.0f);  // the tail rings
    REQUIRE(dsg::test::maxAbsDifference(left, right) > 1.0e-4f); // in stereo

    // Switched off while ringing: the tail carries on.
    std::vector<float> l2(4800, 0.0f), r2(4800, 0.0f);
    l2[0] = 0.5f;

    for (size_t offset = 0; offset < l2.size(); offset += 128)
        engine.process(l2.data() + offset, r2.data() + offset, (int) std::min<size_t>(128, l2.size() - offset), settings);

    settings.pedals.on[(size_t) dsg::PedalType::space] = false;
    std::vector<float> l3(9600, 0.0f), r3(9600, 0.0f);

    for (size_t offset = 0; offset < l3.size(); offset += 128)
        engine.process(l3.data() + offset, r3.data() + offset, 128, settings);

    REQUIRE(dsg::test::rmsDb(l3.data() + 2400, 2400) > -70.0f);
}

TEST_CASE("Files from outside the support folder are gathered into Imported; paths inside it are stored relative", "[engine][imported]")
{
    const auto outside = juce::File::createTempFile("outside");
    outside.createDirectory();
    const auto a = outside.getChildFile("Amp.nam");
    const auto other = outside.getChildFile("other").getChildFile("Amp.nam");
    other.getParentDirectory().createDirectory();
    REQUIRE(a.replaceWithText("first"));
    REQUIRE(other.replaceWithText("a different capture"));

    // Copied in; the same file again reuses its copy; a different file with the same name gets its own.
    const auto copy = dsg::importIntoSupportFolder(a, dsg::SlotKind::amp);
    REQUIRE(copy == imported("Amps", "Amp.nam"));
    REQUIRE(copy.loadFileAsString() == "first");
    REQUIRE(a.existsAsFile()); // the original stays
    REQUIRE(dsg::importIntoSupportFolder(a, dsg::SlotKind::amp) == copy);
    REQUIRE(dsg::importIntoSupportFolder(other, dsg::SlotKind::amp) == imported("Amps", "Amp (2).nam"));
    REQUIRE(dsg::importIntoSupportFolder(copy, dsg::SlotKind::amp) == copy); // already inside

    // Relative to the support folder in files, absolute again when read.
    const auto stored = dsg::portablePath(copy.getFullPathName());
    REQUIRE(stored == "support:Imported/Amps/Amp.nam");
    REQUIRE(dsg::resolvePortablePath(stored) == copy.getFullPathName());
    REQUIRE(dsg::portablePath(a.getFullPathName()) == a.getFullPathName());

    dsg::Preset preset;
    preset.amps[0] = { a.getFullPathName(), {}, {}, {} };
    preset.cabs[1] = { outside.getChildFile("gone.wav").getFullPathName(), {}, {}, {} }; // missing: left as it is
    REQUIRE(dsg::importPresetFiles(preset));
    REQUIRE(preset.amps[0].path == copy.getFullPathName());
    REQUIRE(preset.cabs[1].path == outside.getChildFile("gone.wav").getFullPathName());
    REQUIRE(preset.toJson().contains("support:Imported/Amps/Amp.nam"));
    REQUIRE(dsg::Preset::fromJson(preset.toJson()).preset->amps[0].path == copy.getFullPathName());
    REQUIRE_FALSE(dsg::importPresetFiles(preset)); // nothing left to gather

    outside.deleteRecursively();
    dsg::importedFilesFolder().deleteRecursively();
}

TEST_CASE("Paths into the support folder of the old name (DsGuitarGear) resolve into the current one", "[engine][imported]")
{
    const auto relative = juce::String("Imported") + juce::File::getSeparatorString() + "Amps" + juce::File::getSeparatorString() + "old.nam";
    const auto stored = dsg::legacySupportFolder().getChildFile(relative).getFullPathName();

    // The old folder is gone (moved): the path is found in the current support folder.
    REQUIRE_FALSE(juce::File(stored).exists());
    CHECK(dsg::resolvePortablePath(stored) == dsg::supportFolder().getChildFile(relative).getFullPathName());

    // Other absolute paths are left alone.
    const auto elsewhere = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("elsewhere.nam").getFullPathName();
    CHECK(dsg::resolvePortablePath(elsewhere) == elsewhere);
}
