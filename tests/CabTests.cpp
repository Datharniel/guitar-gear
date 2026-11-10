#include "TestHelpers.h"

#include "dsp/CabImpulse.h"
#include "dsp/CabStage.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <numbers>
#include <thread>

namespace
{

/** A simple cab-like IR: decaying, low-passed noise with a clear peak at the start. */
std::vector<float> makeTestIr(double rate, double seconds, unsigned seed = 7)
{
    juce::Random random((juce::int64) seed);
    std::vector<float> ir((size_t) (rate * seconds));
    float lowPassed = 0.0f;

    for (size_t i = 0; i < ir.size(); ++i)
    {
        lowPassed += 0.3f * ((random.nextFloat() * 2.0f - 1.0f) - lowPassed);
        ir[i] = lowPassed * std::exp(-(float) i / (float) (rate * 0.01));
    }

    ir[0] = 1.0f;
    return ir;
}

double magnitudeAt(const std::vector<float>& ir, double rate, double frequency)
{
    double re = 0.0, im = 0.0;

    for (size_t n = 0; n < ir.size(); ++n)
    {
        const double phase = 2.0 * std::numbers::pi * frequency * (double) n / rate;
        re += ir[n] * std::cos(phase);
        im -= ir[n] * std::sin(phase);
    }

    return 20.0 * std::log10(std::sqrt(re * re + im * im));
}

/** Runs silence so JUCE's loader thread can install pending IRs and finish its own crossfade. */
void settle(dsg::CabStage& cab, double rate, int milliseconds = 400)
{
    std::vector<float> silence((size_t) (rate * 0.002));

    for (int t = 0; t < milliseconds; t += 2)
    {
        std::fill(silence.begin(), silence.end(), 0.0f);
        cab.process(silence.data(), (int) silence.size());
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
}

std::vector<float> impulseResponseOf(dsg::CabStage& cab, int length, int blockSize = 128)
{
    std::vector<float> signal((size_t) length, 0.0f);
    signal[0] = 1.0f;

    for (int offset = 0; offset < length; offset += blockSize)
        cab.process(signal.data() + offset, std::min(blockSize, length - offset));

    return signal;
}

void install(dsg::CabStage& cab, int slot, const std::vector<float>& ir, double irRate, double sessionRate, bool normalise = false)
{
    auto loaded = dsg::CabImpulse::fromSamples(ir.data(), (int) ir.size(), irRate, sessionRate, normalise);
    REQUIRE(loaded.impulse != nullptr);
    cab.installImpulse(slot, *loaded.impulse);
}

} // namespace

//==============================================================================
TEST_CASE("IR resampling keeps the response and the timing", "[cab]")
{
    const double fromRate = GENERATE(44100.0, 48000.0, 96000.0);
    const double toRate = GENERATE(44100.0, 48000.0, 96000.0);
    INFO(fromRate << " -> " << toRate);

    SECTION("IR with the usual silence before the first reflection keeps its exact timing")
    {
        // 1 ms of silence (microphone distance), then a smooth pulse peaking at 2 ms.
        std::vector<float> ir((size_t) (fromRate * 0.05), 0.0f);

        for (size_t i = 0; i < ir.size(); ++i)
        {
            const double t = (double) i / fromRate - 0.002;
            ir[i] = (float) std::exp(-t * t / (2.0 * 0.0002 * 0.0002));
        }

        const auto resampled = dsg::resampleImpulse(ir.data(), (int) ir.size(), fromRate, toRate);
        const auto peak = std::max_element(resampled.begin(), resampled.end());
        const double peakTime = (double) std::distance(resampled.begin(), peak) / toRate;
        REQUIRE(std::abs(peakTime - 0.002) <= 1.0 / toRate);

        for (double f : { 40.0, 100.0, 1000.0 })
            REQUIRE(magnitudeAt(resampled, toRate, f) == Catch::Approx(magnitudeAt(ir, fromRate, f)).margin(0.05));
    }

    SECTION("IR cut right at the peak keeps its response and shifts by a fraction of a millisecond at most")
    {
        const auto ir = makeTestIr(fromRate, 0.05);
        const auto resampled = dsg::resampleImpulse(ir.data(), (int) ir.size(), fromRate, toRate);
        REQUIRE(resampled.size() <= (size_t) std::ceil((double) ir.size() * toRate / fromRate) + (size_t) (0.0004 * toRate));

        for (double f : { 40.0, 100.0, 1000.0, 5000.0 })
            REQUIRE(magnitudeAt(resampled, toRate, f) == Catch::Approx(magnitudeAt(ir, fromRate, f)).margin(0.1));
    }
}

TEST_CASE("IR preparation rejects bad data and limits length", "[cab]")
{
    std::vector<float> silent(4800, 0.0f);
    REQUIRE(dsg::CabImpulse::fromSamples(silent.data(), 4800, 48000.0, 48000.0).impulse == nullptr);

    std::vector<float> broken(4800, 0.1f);
    broken[10] = std::numeric_limits<float>::quiet_NaN();
    REQUIRE(dsg::CabImpulse::fromSamples(broken.data(), 4800, 48000.0, 48000.0).impulse == nullptr);

    REQUIRE(dsg::CabImpulse::fromSamples(nullptr, 0, 48000.0, 48000.0).impulse == nullptr);
    REQUIRE(dsg::CabImpulse::fromSamples(broken.data(), 10, 1000.0, 48000.0).impulse == nullptr);

    const auto longIr = makeTestIr(48000.0, 2.0);
    auto result = dsg::CabImpulse::fromSamples(longIr.data(), (int) longIr.size(), 48000.0, 48000.0);
    REQUIRE(result.impulse != nullptr);
    REQUIRE(result.impulse->truncated);
    REQUIRE(result.impulse->buffer.getNumSamples() == (int) (dsg::CabImpulse::maxSeconds * 48000.0));
    REQUIRE(result.impulse->buffer.getSample(0, result.impulse->buffer.getNumSamples() - 1) == 0.0f); // faded out

    // Normalised to unit energy.
    double energy = 0.0;

    for (int i = 0; i < result.impulse->buffer.getNumSamples(); ++i)
        energy += std::pow(result.impulse->buffer.getSample(0, i), 2.0);

    REQUIRE(energy == Catch::Approx(1.0).margin(1.0e-3));
}

TEST_CASE("IR files load from disk, including stereo and other rates", "[cab]")
{
    const juce::TemporaryFile temp(".wav");
    const auto ir = makeTestIr(44100.0, 0.1);

    {
        juce::AudioBuffer<float> stereo(2, (int) ir.size());
        stereo.copyFrom(0, 0, ir.data(), (int) ir.size());
        stereo.copyFrom(1, 0, ir.data(), (int) ir.size(), 0.5f);

        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> stream(temp.getFile().createOutputStream());
        REQUIRE(stream != nullptr);
        auto writer = wav.createWriterFor(stream, juce::AudioFormatWriterOptions {}
                                                      .withSampleRate(44100.0)
                                                      .withNumChannels(2)
                                                      .withBitsPerSample(24));
        REQUIRE(writer != nullptr);
        REQUIRE(writer->writeFromAudioSampleBuffer(stereo, 0, stereo.getNumSamples()));
    }

    auto result = dsg::CabImpulse::load(temp.getFile(), 48000.0, false);
    INFO(result.error.toStdString());
    REQUIRE(result.impulse != nullptr);
    REQUIRE(result.impulse->fileChannels == 2);
    REQUIRE(result.impulse->fileSampleRate == 44100.0);
    REQUIRE(result.impulse->sampleRate == 48000.0);

    // The left channel is used, resampled to 48 kHz with its response intact.
    std::vector<float> loaded(result.impulse->buffer.getReadPointer(0),
                              result.impulse->buffer.getReadPointer(0) + result.impulse->buffer.getNumSamples());
    REQUIRE(magnitudeAt(loaded, 48000.0, 1000.0) == Catch::Approx(magnitudeAt(ir, 44100.0, 1000.0)).margin(0.2));

    auto missing = dsg::CabImpulse::load(juce::File("/no/such/cab.wav"), 48000.0);
    REQUIRE(missing.impulse == nullptr);
    REQUIRE(missing.error.contains("not found"));

    const juce::TemporaryFile notAudio(".wav");
    REQUIRE(notAudio.getFile().replaceWithText("not audio"));
    auto garbage = dsg::CabImpulse::load(notAudio.getFile(), 48000.0);
    REQUIRE(garbage.impulse == nullptr);
    REQUIRE(garbage.error.isNotEmpty());
}

//==============================================================================
TEST_CASE("Cab stage convolves with zero latency", "[cab]")
{
    constexpr double rate = 48000.0;
    dsg::CabStage cab;
    cab.prepare(rate, 128);

    const auto ir = makeTestIr(rate, 0.02);
    install(cab, 0, ir, rate, rate);
    cab.setSettings({}); // slot A, filters off, 0 dB
    settle(cab, rate);
    cab.reset();

    // Filters off: the response must be the IR itself, starting on sample 0.
    const auto response = impulseResponseOf(cab, (int) ir.size());
    REQUIRE(dsg::test::maxAbsDifference(response, ir) < 1.0e-4f);
}

TEST_CASE("Cab off or empty slot passes the signal dry", "[cab]")
{
    constexpr double rate = 48000.0;
    dsg::CabStage cab;
    cab.prepare(rate, 256);
    cab.setSettings({ 1, true, dsg::CabStage::highPassOffHz, dsg::CabStage::lowPassOffHz, 0.0f }); // slot B is empty
    settle(cab, rate, 50);

    auto signal = std::vector<float>(256);

    for (size_t i = 0; i < signal.size(); ++i)
        signal[i] = 0.3f * (float) std::sin(0.05 * (double) i);

    auto processed = signal;
    cab.process(processed.data(), (int) processed.size());
    REQUIRE(processed == signal);
    REQUIRE(cab.getAudibleSource() == -1);
}

TEST_CASE("Switching cab slots crossfades without clicks", "[cab][clicks]")
{
    constexpr double rate = 48000.0;
    constexpr int block = 128;
    dsg::CabStage cab;
    cab.prepare(rate, block);

    install(cab, 0, makeTestIr(rate, 0.03, 1), rate, rate, true);
    install(cab, 1, makeTestIr(rate, 0.03, 2), rate, rate, true);
    cab.setSettings({ 0, true, 20.0f, 20000.0f, 0.0f });
    settle(cab, rate);

    // A continuous 110 Hz tone; switch A -> B -> A -> off -> A mid-stream.
    const int total = (int) (rate * 1.0);
    std::vector<float> output((size_t) total);
    double phase = 0.0;
    int switches = 0;

    for (int offset = 0; offset < total; offset += block)
    {
        if (offset % (int) (rate * 0.2) == 0 && offset > 0)
        {
            const int step = ++switches;
            cab.setSettings({ step % 2, step != 3, 20.0f, 20000.0f, 0.0f });
        }

        for (int i = 0; i < block; ++i)
        {
            output[(size_t) (offset + i)] = 0.3f * (float) std::sin(phase);
            phase += 2.0 * std::numbers::pi * 110.0 / rate;
        }

        cab.process(output.data() + offset, block);
    }

    REQUIRE(dsg::test::allFinite(output));

    // The biggest sample-to-sample step must stay close to what the tone itself produces.
    float steadyMaxStep = 0.0f, overallMaxStep = 0.0f;

    for (size_t i = 1; i < output.size(); ++i)
    {
        const float step = std::abs(output[i] - output[i - 1]);
        overallMaxStep = std::max(overallMaxStep, step);

        if (i < (size_t) (rate * 0.19))
            steadyMaxStep = std::max(steadyMaxStep, step);
    }

    INFO("steady " << steadyMaxStep << ", overall " << overallMaxStep);
    REQUIRE(overallMaxStep < steadyMaxStep * 2.0f);
}
