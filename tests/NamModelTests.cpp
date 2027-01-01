#include "TestHelpers.h"

#include "dsp/NamModel.h"
#include "dsp/NamWeightCheck.h"

#include <juce_dsp/juce_dsp.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <iostream>

namespace
{

juce::File exampleModel(const char* name)
{
    return juce::File(DSG_NAM_EXAMPLES_DIR).getChildFile(name);
}

std::vector<float> exampleAudio48k()
{
    double rate = 0.0;
    auto audio = dsg::test::readMonoFile(juce::File(DSG_NAM_EXAMPLE_AUDIO), &rate);
    REQUIRE(! audio.empty());
    REQUIRE(rate == 48000.0);
    return audio;
}

std::unique_ptr<dsg::NamModel> loadOrFail(const char* name, double rate, int maxBlock)
{
    auto result = dsg::NamModel::load(exampleModel(name), rate, maxBlock);
    INFO(result.error.toStdString());
    REQUIRE(result.model != nullptr);
    REQUIRE(result.error.isEmpty());
    return std::move(result.model);
}

/** The weights of the model to damage: the top one, or (nested) the condition model or last submodel. */
nlohmann::json& weightsToDamage(nlohmann::json& model, bool nested)
{
    auto& config = model["config"];

    if (config.contains("submodels"))
        return weightsToDamage(config["submodels"].back()["model"], nested);

    if (nested && config.contains("condition_dsp") && ! config["condition_dsp"].is_null())
        return config["condition_dsp"]["weights"];

    return model["weights"];
}

/** Runs the whole input through the model in blocks of the given sizes (cycled). */
std::vector<float> render(dsg::NamModel& model, const std::vector<float>& input, const std::vector<int>& blockSizes)
{
    std::vector<float> output(input.size());
    size_t position = 0;
    size_t blockIndex = 0;

    while (position < input.size())
    {
        const auto block = std::min((size_t) blockSizes[blockIndex++ % blockSizes.size()], input.size() - position);
        REQUIRE(model.process(input.data() + position, output.data() + position, (int) block));
        position += block;
    }

    return output;
}

} // namespace

TEST_CASE("Every NAM architecture survives linking", "[nam]")
{
    juce::StringArray missing;
    INFO("Missing: " << missing.joinIntoString(", ").toStdString());
    REQUIRE(dsg::namArchitecturesRegistered(&missing));
}

TEST_CASE("Example captures load and play at 48 kHz without resampling", "[nam]")
{
    const char* name = GENERATE("wavenet_a1_standard.nam", "A2.nam", "lstm.nam", "wavenet.nam");
    INFO(name);

    auto model = loadOrFail(name, 48000.0, 128);
    REQUIRE_FALSE(model->isResampling());
    REQUIRE(model->getLatencySamples() == 0);
    REQUIRE(model->getMemorySamples() > 0);

    const auto input = exampleAudio48k();
    const auto output = render(*model, input, { 128 });

    REQUIRE(dsg::test::allFinite(output));
    REQUIRE(dsg::test::rmsDb(output) > -60.0f); // it makes sound
}

TEST_CASE("Capture metadata is read", "[nam]")
{
    SECTION("A1 standard has no sample rate and no loudness")
    {
        auto model = loadOrFail("wavenet_a1_standard.nam", 48000.0, 128);
        const auto& info = model->getInfo();
        REQUIRE(info.architecture == "WaveNet");
        REQUIRE_FALSE(info.sampleRateKnown);
        REQUIRE(info.modelSampleRate == 48000.0);
        REQUIRE_FALSE(info.loudnessDb.has_value());
    }

    SECTION("A2 is a slimmable container with loudness and input level")
    {
        auto model = loadOrFail("A2.nam", 48000.0, 128);
        const auto& info = model->getInfo();
        REQUIRE(info.architecture == "SlimmableContainer");
        REQUIRE(info.sampleRateKnown);
        REQUIRE(info.slimmable);
        REQUIRE(info.loudnessDb.has_value());
        REQUIRE(std::abs(*info.loudnessDb - (-26.38)) < 0.01);
        REQUIRE(info.inputLevelDbu.has_value());
    }

    SECTION("LSTM has full calibration metadata")
    {
        auto model = loadOrFail("lstm.nam", 48000.0, 128);
        const auto& info = model->getInfo();
        REQUIRE(info.architecture == "LSTM");
        REQUIRE(info.inputLevelDbu.has_value());
        REQUIRE(info.outputLevelDbu.has_value());
    }
}

TEST_CASE("Block size does not change the sound", "[nam]")
{
    const auto input = exampleAudio48k();

    auto reference = loadOrFail("A2.nam", 48000.0, 4096);
    const auto expected = render(*reference, input, { 64 });

    // Variable sizes, including blocks bigger than the internal chunk (2048).
    auto model = loadOrFail("A2.nam", 48000.0, 4096);
    const auto actual = render(*model, input, { 16, 37, 128, 1, 4096, 500, 3000 });

    REQUIRE(dsg::test::maxAbsDifference(expected, actual) < 1.0e-5f);
}

TEST_CASE("Blocks larger than prepared are split, not overrun", "[nam]")
{
    const auto input = exampleAudio48k();
    auto model = loadOrFail("wavenet_a1_standard.nam", 48000.0, 64); // host promised 64...
    const auto output = render(*model, input, { 4096, 1000 });        // ...and sends far more
    REQUIRE(dsg::test::allFinite(output));
    REQUIRE(dsg::test::rmsDb(output) > -60.0f);
}

TEST_CASE("Other session rates resample around the model and report latency", "[nam]")
{
    const double hostRate = GENERATE(44100.0, 88200.0, 96000.0);
    INFO("host rate " << hostRate);

    const auto input48 = exampleAudio48k();
    auto reference = loadOrFail("A2.nam", 48000.0, 512);
    const float referenceLevel = dsg::test::rmsDb(render(*reference, input48, { 512 }));

    auto model = loadOrFail("A2.nam", hostRate, 512);
    REQUIRE(model->isResampling());
    REQUIRE(model->getLatencySamples() > 0);
    REQUIRE(model->getLatencySamples() < (int) (0.002 * hostRate)); // under 2 ms

    const auto input = dsg::test::resampleLinear(input48, 48000.0, hostRate);
    const auto output = render(*model, input, { 512, 100, 333 });

    REQUIRE(dsg::test::allFinite(output));
    // Same capture, same input: the level must match the 48 kHz render closely.
    REQUIRE(std::abs(dsg::test::rmsDb(output) - referenceLevel) < 1.0f);
}

TEST_CASE("Preparing again for a new rate keeps the model working", "[nam]")
{
    const auto input = exampleAudio48k();
    auto model = loadOrFail("lstm.nam", 48000.0, 256);

    model->prepare(44100.0, 256);
    REQUIRE(model->isResampling());
    REQUIRE(dsg::test::allFinite(render(*model, dsg::test::resampleLinear(input, 48000.0, 44100.0), { 256 })));

    model->prepare(48000.0, 256);
    REQUIRE_FALSE(model->isResampling());
    REQUIRE(model->getLatencySamples() == 0);
    REQUIRE(dsg::test::rmsDb(render(*model, input, { 256 })) > -60.0f);
}

TEST_CASE("Silence clears the model's memory", "[nam]")
{
    const auto input = exampleAudio48k();
    auto played = loadOrFail("A2.nam", 48000.0, 128);
    auto fresh = loadOrFail("A2.nam", 48000.0, 128);

    // Play loud audio into one model, then clear its memory with silence.
    render(*played, input, { 128 });
    played->processSilence(played->getMemorySamples());

    // Both models must now answer a new note identically.
    const std::vector<float> note(input.begin(), input.begin() + 9600);
    REQUIRE(dsg::test::maxAbsDifference(render(*played, note, { 128 }), render(*fresh, note, { 128 })) < 1.0e-4f);
}

TEST_CASE("Every example capture has exactly the weights its config needs", "[nam]")
{
    // Proves the weight counts mirror NAM's layout for every architecture and option the examples use
    // (A2 fast path, slimmable WaveNet, FiLM, condition models, containers, LSTM).
    const char* name = GENERATE("A2.nam", "lstm.nam", "my_model.nam", "slimmable_container.nam", "slimmable_wavenet.nam",
                                "wavenet.nam", "wavenet_a1_standard.nam", "wavenet_a2_feature_test.nam",
                                "wavenet_condition_dsp.nam");
    INFO(name);

    const auto json = nlohmann::json::parse(exampleModel(name).loadFileAsString().toStdString());
    REQUIRE_NOTHROW(dsg::checkNamWeightCounts(json));
}

TEST_CASE("Bad files give a clear error and no model", "[nam]")
{
    const juce::TemporaryFile tempFile(".nam");
    const auto& file = tempFile.getFile();

    SECTION("Missing file")
    {
        auto result = dsg::NamModel::load(juce::File("/no/such/file.nam"), 48000.0, 128);
        REQUIRE(result.model == nullptr);
        REQUIRE(result.error.contains("not found"));
    }

    SECTION("Wrong extension")
    {
        auto result = dsg::NamModel::load(juce::File(DSG_NAM_EXAMPLE_AUDIO), 48000.0, 128);
        REQUIRE(result.model == nullptr);
        REQUIRE(result.error.contains(".nam"));
    }

    SECTION("Not JSON")
    {
        REQUIRE(file.replaceWithText("this is not a capture"));
        auto result = dsg::NamModel::load(file, 48000.0, 128);
        REQUIRE(result.model == nullptr);
        REQUIRE(result.error.isNotEmpty());
    }

    SECTION("JSON without the required fields")
    {
        REQUIRE(file.replaceWithText(R"({"version": "0.5.4", "architecture": "WaveNet"})"));
        auto result = dsg::NamModel::load(file, 48000.0, 128);
        REQUIRE(result.model == nullptr);
        REQUIRE(result.error.contains("config"));
    }

    SECTION("ConvNet is refused")
    {
        REQUIRE(file.replaceWithText(R"({"version": "0.5.4", "architecture": "ConvNet", "config": {}, "weights": []})"));
        auto result = dsg::NamModel::load(file, 48000.0, 128);
        REQUIRE(result.model == nullptr);
        REQUIRE(result.error.contains("ConvNet"));
    }

    SECTION("Truncated file")
    {
        auto json = exampleModel("wavenet.nam").loadFileAsString();
        REQUIRE(file.replaceWithText(json.substring(0, json.length() / 2)));
        auto result = dsg::NamModel::load(file, 48000.0, 128);
        REQUIRE(result.model == nullptr);
        REQUIRE(result.error.isNotEmpty());
    }

    // Valid JSON whose weights list does not match its config. NAM v0.6.0 would read past
    // the end of a short list (run under -DDSG_SANITIZER=address to see it stay in bounds).
    SECTION("Too few or too many weights")
    {
        const char* name = GENERATE("wavenet.nam", "lstm.nam", "A2.nam", "slimmable_wavenet.nam", "wavenet_condition_dsp.nam",
                                    "wavenet_a2_feature_test.nam", "slimmable_container.nam");
        const bool nested = GENERATE(false, true);
        const int change = GENERATE(-1, -50, 1, 50);
        INFO(name << (nested ? " (nested model)" : "") << ", weights changed by " << change);

        auto json = nlohmann::json::parse(exampleModel(name).loadFileAsString().toStdString());
        auto& weights = weightsToDamage(json, nested);
        REQUIRE(weights.size() > 50);

        if (change < 0)
            weights.erase(weights.end() + change, weights.end());
        else
            for (int i = 0; i < change; ++i)
                weights.push_back(0.0f);

        REQUIRE(file.replaceWithText(json.dump()));
        auto result = dsg::NamModel::load(file, 48000.0, 128);
        REQUIRE(result.model == nullptr);
        REQUIRE(result.error.contains("weights"));
    }

    SECTION("No weights at all")
    {
        auto json = nlohmann::json::parse(exampleModel("wavenet.nam").loadFileAsString().toStdString());
        json["weights"] = nlohmann::json::array();
        REQUIRE(file.replaceWithText(json.dump()));
        auto result = dsg::NamModel::load(file, 48000.0, 128);
        REQUIRE(result.model == nullptr);
        REQUIRE(result.error.contains("needs 131 weights but it has 0"));
    }

    SECTION("ConvNet inside a container is refused")
    {
        auto json = nlohmann::json::parse(exampleModel("slimmable_container.nam").loadFileAsString().toStdString());
        json["config"]["submodels"][0]["model"] =
            nlohmann::json::parse(R"({"version": "0.5.4", "architecture": "ConvNet", "config": {}, "weights": []})");
        REQUIRE(file.replaceWithText(json.dump()));
        auto result = dsg::NamModel::load(file, 48000.0, 128);
        REQUIRE(result.model == nullptr);
        REQUIRE(result.error.contains("ConvNet"));
    }
}

//==============================================================================
namespace
{
/** Level of everything that isn't a harmonic of `note`, against the harmonics, in dB (50 Hz to 16 kHz). */
double falseNotesDb(const std::vector<float>& x, double note)
{
    constexpr int order = 15, size = 1 << order;
    REQUIRE(x.size() >= (size_t) size + 24000);
    juce::dsp::FFT fft(order);
    std::vector<float> data((size_t) size * 2, 0.0f);

    for (int i = 0; i < size; ++i)
    {
        const double p = 2.0 * juce::MathConstants<double>::pi * i / size;
        data[(size_t) i] = x[(size_t) i + 24000] * (float) (0.35875 - 0.48829 * std::cos(p) + 0.14128 * std::cos(2.0 * p) - 0.01168 * std::cos(3.0 * p));
    }

    fft.performFrequencyOnlyForwardTransform(data.data());
    double harmonics = 0.0, others = 0.0;

    for (int k = 0; k < size / 2; ++k)
    {
        const double hz = k * 48000.0 / size;

        if (hz < 50.0 || hz > 16000.0)
            continue;

        const double distance = std::abs(hz - note * std::round(hz / note));
        (distance < 10.0 ? harmonics : others) += (double) data[(size_t) k] * data[(size_t) k];
    }

    return 10.0 * std::log10(others / harmonics);
}

std::vector<float> highNote(double note)
{
    std::vector<float> x(64000);

    for (size_t i = 0; i < x.size(); ++i)
        x[i] = 0.35f * (float) std::sin(2.0 * juce::MathConstants<double>::pi * note * (double) i / 48000.0);

    return x;
}

juce::File starterAmp(const char* name)
{
    return juce::File(DSG_TEST_DATA_DIR).getParentDirectory().getSiblingFile("assets").getChildFile("starter/amps").getChildFile(name);
}
} // namespace

TEST_CASE("Oversampling: a high-gain amp loses its false notes and keeps its sound", "[nam][oversampling]")
{
    const auto amp = starterAmp("Peavey 5150 - Block Letter.nam");
    const auto note = highNote(1319.1);
    double before = 0.0;
    const auto guitar = exampleAudio48k();
    std::vector<float> plain;

    for (const int factor : { 1, 2, 4 })
    {
        auto loaded = dsg::NamModel::load(amp, 48000.0, 128, factor);
        REQUIRE(loaded.model != nullptr);
        REQUIRE(loaded.model->getInfo().oversampling == factor);
        const double level = falseNotesDb(render(*loaded.model, note, { 128 }), 1319.1);
        std::cout << "  5150 at " << factor << "x: false notes " << level << " dB, latency " << loaded.model->getLatencySamples() << " samples\n";

        // The same guitar: as loud as without it.
        auto again = dsg::NamModel::load(amp, 48000.0, 128, factor);
        const auto out = render(*again.model, guitar, { 128 });
        double sum = 0.0;

        for (const float x : out)
            sum += (double) x * x;

        const double rms = 10.0 * std::log10(sum / (double) out.size());
        static double plainRms = 0.0;

        if (factor == 1)
        {
            before = level;
            plainRms = rms;
            REQUIRE(loaded.model->getLatencySamples() == 0);
        }
        else
        {
            CHECK(level < before - (factor == 2 ? 8.0 : 20.0));
            CHECK(std::abs(rms - plainRms) < 0.5);
            CHECK(loaded.model->getLatencySamples() < 12);
        }
    }
}

TEST_CASE("Oversampling: any block size gives the same sound, at other rates too", "[nam][oversampling]")
{
    const auto input = exampleAudio48k();

    for (const double rate : { 48000.0, 44100.0, 96000.0 })
    {
        auto a = dsg::NamModel::load(exampleModel("A2.nam"), rate, 512, 2);
        auto b = dsg::NamModel::load(exampleModel("A2.nam"), rate, 512, 2);
        REQUIRE(a.model != nullptr);
        REQUIRE(b.model != nullptr);
        const auto one = render(*a.model, input, { 512 });
        const auto two = render(*b.model, input, { 64, 1, 333, 512, 17 });
        float largest = 0.0f;

        for (size_t i = 0; i < one.size(); ++i)
            largest = std::max(largest, std::abs(one[i] - two[i]));

        INFO(rate);
        CHECK(largest < (rate == 48000.0 ? 1.0e-5f : 1.0e-3f));
    }
}

TEST_CASE("Oversampling: a capture with an LSTM plays as usual", "[nam][oversampling]")
{
    const auto input = exampleAudio48k();
    auto plain = dsg::NamModel::load(exampleModel("lstm.nam"), 48000.0, 128, 1);
    auto asked = dsg::NamModel::load(exampleModel("lstm.nam"), 48000.0, 128, 4);
    REQUIRE(asked.model != nullptr);
    CHECK(asked.model->getInfo().oversampling == 1);
    CHECK(asked.model->getLatencySamples() == 0);
    CHECK(render(*plain.model, input, { 128 }) == render(*asked.model, input, { 128 }));
}
