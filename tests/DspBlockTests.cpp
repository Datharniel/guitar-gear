#include "dsp/Metronome.h"
#include "TestHelpers.h"

#include "dsp/Biquad.h"
#include "dsp/NoiseGate.h"
#include "dsp/SmallBlocks.h"
#include "dsp/ToneStack.h"
#include "dsp/Tuner.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <numbers>

namespace
{

std::vector<float> sine(double frequency, double sampleRate, int numSamples, float amplitude = 0.5f)
{
    std::vector<float> s((size_t) numSamples);

    for (int i = 0; i < numSamples; ++i)
        s[(size_t) i] = amplitude * (float) std::sin(2.0 * std::numbers::pi * frequency * i / sampleRate);

    return s;
}

/** Guitar-like tone: weak fundamental, strong harmonics (a low string through a pickup). */
std::vector<float> harmonicTone(double fundamental, double sampleRate, int numSamples)
{
    std::vector<float> s((size_t) numSamples, 0.0f);
    const float amplitudes[] = { 0.15f, 0.5f, 0.35f, 0.25f, 0.15f, 0.1f };

    for (int h = 0; h < 6; ++h)
        for (int i = 0; i < numSamples; ++i)
            s[(size_t) i] += amplitudes[h] * (float) std::sin(2.0 * std::numbers::pi * fundamental * (h + 1) * i / sampleRate + h);

    return s;
}

float centsBetween(float measured, float expected)
{
    return 1200.0f * std::log2(measured / expected);
}

} // namespace

//==============================================================================
TEST_CASE("Biquad designs have the expected response", "[dsp][biquad]")
{
    constexpr double fs = 48000.0;

    const auto shelf = dsg::Biquad::lowShelf(fs, 150.0, 0.707, 6.0);
    REQUIRE(dsg::Biquad::magnitudeDb(shelf, fs, 20.0) == Catch::Approx(6.0).margin(0.2));
    REQUIRE(dsg::Biquad::magnitudeDb(shelf, fs, 10000.0) == Catch::Approx(0.0).margin(0.1));

    const auto highPass = dsg::Biquad::highPass(fs, 100.0);
    REQUIRE(dsg::Biquad::magnitudeDb(highPass, fs, 100.0) == Catch::Approx(-3.01).margin(0.05));
    REQUIRE(dsg::Biquad::magnitudeDb(highPass, fs, 5000.0) == Catch::Approx(0.0).margin(0.01));

    const auto lowPass = dsg::Biquad::lowPass(fs, 5000.0);
    REQUIRE(dsg::Biquad::magnitudeDb(lowPass, fs, 5000.0) == Catch::Approx(-3.01).margin(0.05));

    const auto peak = dsg::Biquad::peak(fs, 425.0, 0.7, -9.0);
    REQUIRE(dsg::Biquad::magnitudeDb(peak, fs, 425.0) == Catch::Approx(-9.0).margin(0.01));
}

TEST_CASE("Tone stack is transparent at noon and reaches its ranges", "[dsp][tone]")
{
    const double fs = GENERATE(44100.0, 48000.0, 96000.0);

    dsg::ToneStack tone;
    tone.prepare(fs);
    auto signal = sine(220.0, fs, 4096);
    const auto original = signal;
    tone.process(signal.data(), (int) signal.size());
    REQUIRE(dsg::test::maxAbsDifference(signal, original) < 1.0e-5f);

    REQUIRE(dsg::ToneStack::bassGainDb(10.0f) == 20.0);
    REQUIRE(dsg::ToneStack::middleGainDb(0.0f) == -15.0);
    REQUIRE(dsg::ToneStack::trebleGainDb(10.0f) == 10.0);

    // Turning the knobs reaches the new setting smoothly and stays finite.
    tone.setKnobs(10.0f, 0.0f, 10.0f);
    auto moving = sine(100.0, fs, (int) fs);
    tone.process(moving.data(), (int) moving.size());
    REQUIRE(dsg::test::allFinite(moving));
}

TEST_CASE("DC blocker removes offset and keeps low E", "[dsp]")
{
    constexpr double fs = 48000.0;
    dsg::DcBlocker blocker;
    blocker.prepare(fs);

    std::vector<float> dc((size_t) fs, 0.5f);
    blocker.process(dc.data(), (int) dc.size());
    REQUIRE(std::abs(dc.back()) < 1.0e-3f);

    blocker.reset();
    auto lowE = sine(41.2, fs, (int) fs);
    const float before = dsg::test::rmsDb(lowE, 24000);
    blocker.process(lowE.data(), (int) lowE.size());
    REQUIRE(dsg::test::rmsDb(lowE, 24000) == Catch::Approx(before).margin(0.1));
}

TEST_CASE("Smoothed gain and crossfade never jump", "[dsp]")
{
    dsg::SmoothedGain gain;
    gain.prepare(48000.0, 0.02, 1.0f);
    gain.setTarget(0.0f);

    float previous = 1.0f;
    int steps = 0;

    while (gain.isMoving())
    {
        const float value = gain.next();
        REQUIRE(previous - value <= 1.0f / 960.0f + 1.0e-6f);
        previous = value;
        ++steps;
    }

    REQUIRE(steps == 960);
    REQUIRE(gain.getCurrent() == 0.0f);

    dsg::EqualPowerCrossfade fade;
    fade.prepare(48000.0, 0.025);
    fade.start();
    REQUIRE(fade.isActive());

    std::pair<float, float> last {};

    for (int i = 0; i < fade.getLengthSamples() + 10; ++i)
    {
        last = fade.nextGains();
        REQUIRE(last.first * last.first + last.second * last.second == Catch::Approx(1.0f).margin(1.0e-5));
    }

    REQUIRE_FALSE(fade.isActive());
    REQUIRE(last.first == Catch::Approx(0.0f).margin(1.0e-6));
    REQUIRE(last.second == Catch::Approx(1.0f));
}

//==============================================================================
TEST_CASE("Noise gate stays shut on silence and opens fast", "[dsp][gate]")
{
    constexpr double fs = 48000.0;
    dsg::NoiseGate gate;
    gate.prepare(fs);
    gate.setSettings({ true, -50.0f, 60.0f, 6.0f });

    // It starts open and closes over the release time when only noise arrives.
    std::vector<float> noise(9600);
    juce::Random random(1);

    for (auto& s : noise)
        s = (random.nextFloat() * 2.0f - 1.0f) * 0.0005f; // about -72 dBFS

    gate.process(noise.data(), noise.data(), (int) noise.size());
    REQUIRE_FALSE(gate.isOpen());
    REQUIRE(dsg::test::rmsDb(noise, 4800) < -120.0f); // silent after 100 ms

    auto note = sine(110.0, fs, 4800, 0.3f);
    gate.process(note.data(), note.data(), (int) note.size());
    REQUIRE(gate.isOpen());
    // Fully open within about one millisecond.
    REQUIRE(std::abs(note[100]) <= 0.3f);
    REQUIRE(gate.getCurrentGain() == 1.0f);
}

TEST_CASE("Noise gate does not chatter on a sustained low E1", "[dsp][gate]")
{
    const double fs = GENERATE(44100.0, 48000.0, 96000.0);
    dsg::NoiseGate gate;
    gate.prepare(fs);
    gate.setSettings({ true, -50.0f, 60.0f, 6.0f });

    // A 30 Hz note at -30 dBFS for one second: the gate must stay fully open.
    auto note = sine(30.0, fs, (int) fs, 0.0316f);
    const auto original = note;
    gate.process(note.data(), note.data(), (int) note.size());

    const auto settle = (size_t) (0.005 * fs);

    for (size_t i = settle; i < note.size(); ++i)
        REQUIRE(note[i] == original[i]);
}

TEST_CASE("Noise gate closes after the note ends, and hysteresis holds it", "[dsp][gate]")
{
    constexpr double fs = 48000.0;
    dsg::NoiseGate gate;
    gate.prepare(fs);
    gate.setSettings({ true, -50.0f, 50.0f, 10.0f });

    auto note = sine(82.4, fs, 9600, 0.1f);
    gate.process(note.data(), note.data(), (int) note.size());
    REQUIRE(gate.isOpen());

    // Decaying into the hysteresis band (-55 dBFS: below threshold, above threshold - hysteresis): stays open.
    auto tail = sine(82.4, fs, 9600, 0.00178f);
    gate.process(tail.data(), tail.data(), (int) tail.size());
    REQUIRE(gate.isOpen());

    // Silence: closes within hold + decay + release (well under 200 ms).
    std::vector<float> silence((size_t) (0.2 * fs), 0.0f);
    gate.process(silence.data(), silence.data(), (int) silence.size());
    REQUIRE_FALSE(gate.isOpen());
    REQUIRE(gate.getCurrentGain() == 0.0f);

    // A level inside the hysteresis band does not reopen a closed gate.
    auto quiet = sine(82.4, fs, 9600, 0.00178f);
    gate.process(quiet.data(), quiet.data(), (int) quiet.size());
    REQUIRE_FALSE(gate.isOpen());

    // Switching the gate off lets the signal through again within a millisecond, without a jump.
    gate.setSettings({ false, -50.0f, 50.0f, 10.0f });
    std::vector<float> ones(96, 1.0f);
    gate.process(ones.data(), ones.data(), (int) ones.size());
    REQUIRE(ones.back() == 1.0f);

    for (size_t i = 1; i < ones.size(); ++i)
        REQUIRE(ones[i] - ones[i - 1] < 0.1f);
}

TEST_CASE("Safety limiter keeps peaks under -1 dBFS and leaves normal levels alone", "[dsp][limiter]")
{
    constexpr double fs = 48000.0;
    dsg::SafetyLimiter limiter;
    limiter.prepare(fs);

    auto loud = sine(1000.0, fs, 4800, 2.0f); // +6 dBFS
    float* channels[] = { loud.data() };
    limiter.process(channels, 1, (int) loud.size());

    for (auto s : loud)
        REQUIRE(std::abs(s) <= 0.8912510f);

    limiter.reset();
    auto normal = sine(1000.0, fs, 4800, 0.5f);
    const auto original = normal;
    float* normalChannels[] = { normal.data() };
    limiter.process(normalChannels, 1, (int) normal.size());
    REQUIRE(normal == original);
    REQUIRE(limiter.getGainReductionDb() == 0.0f);
}

//==============================================================================
TEST_CASE("Tuner detects pure tones from 30 Hz to 1 kHz within 1 cent", "[dsp][tuner]")
{
    const double fs = GENERATE(44100.0, 48000.0, 96000.0);
    const double frequency = GENERATE(30.0, 41.2034, 55.0, 82.4069, 110.0, 196.0, 329.628, 440.0, 987.767);
    INFO("rate " << fs << ", frequency " << frequency);

    dsg::TunerInput input;
    input.prepare(fs);
    const auto tone = sine(frequency, fs, (int) (0.3 * fs));
    input.push(tone.data(), (int) tone.size());

    dsg::PitchDetector detector;
    detector.prepare(input.getDecimatedRate());
    std::vector<float> window((size_t) detector.getRequiredSamples());
    REQUIRE(input.readLatest(window.data(), (int) window.size()));

    const auto result = detector.detect(window.data());
    REQUIRE(result.valid);
    REQUIRE(std::abs(centsBetween(result.frequency, (float) frequency)) < 1.0f);
}

TEST_CASE("Tuner finds the fundamental of a harmonic-rich low string", "[dsp][tuner]")
{
    const double fs = GENERATE(44100.0, 48000.0);
    const double frequency = GENERATE(41.2034, 61.7354, 82.4069); // E1 (8-string), B1 (7-string), E2

    dsg::TunerInput input;
    input.prepare(fs);
    const auto tone = harmonicTone(frequency, fs, (int) (0.3 * fs));
    input.push(tone.data(), (int) tone.size());

    dsg::PitchDetector detector;
    detector.prepare(input.getDecimatedRate());
    std::vector<float> window((size_t) detector.getRequiredSamples());
    REQUIRE(input.readLatest(window.data(), (int) window.size()));

    const auto result = detector.detect(window.data());
    REQUIRE(result.valid);
    REQUIRE(std::abs(centsBetween(result.frequency, (float) frequency)) < 2.0f); // no octave error
}

TEST_CASE("Tuner ignores silence and needs enough audio", "[dsp][tuner]")
{
    dsg::TunerInput input;
    input.prepare(48000.0);

    dsg::PitchDetector detector;
    detector.prepare(input.getDecimatedRate());
    std::vector<float> window((size_t) detector.getRequiredSamples());
    REQUIRE_FALSE(input.readLatest(window.data(), (int) window.size())); // nothing written yet

    std::vector<float> silence(48000, 0.0f);
    input.push(silence.data(), (int) silence.size());
    REQUIRE(input.readLatest(window.data(), (int) window.size()));
    REQUIRE_FALSE(detector.detect(window.data()).valid);
}

TEST_CASE("Tuner names notes and cents against the reference", "[dsp][tuner]")
{
    auto a4 = dsg::TunerReading::fromFrequency(440.0f, 440.0f);
    REQUIRE(a4.noteName == "A");
    REQUIRE(a4.octave == 4);
    REQUIRE(a4.cents == Catch::Approx(0.0f).margin(0.01));

    auto lowE = dsg::TunerReading::fromFrequency(41.2034f, 440.0f);
    REQUIRE(lowE.noteName == "E");
    REQUIRE(lowE.octave == 1);
    REQUIRE(lowE.cents == Catch::Approx(0.0f).margin(0.05));

    // A 440 Hz tone is about +31.8 cents sharp of A4 when the reference is 432 Hz.
    auto sharp = dsg::TunerReading::fromFrequency(440.0f, 432.0f);
    REQUIRE(sharp.noteName == "A");
    REQUIRE(sharp.cents == Catch::Approx(31.77f).margin(0.05));

    auto flatF = dsg::TunerReading::fromFrequency(87.0f, 440.0f); // F2 is 87.31 Hz
    REQUIRE(flatF.noteName == "F");
    REQUIRE(flatF.cents < 0.0f);
}

TEST_CASE("Metronome follows the host's beats: no click mid-beat, accents on the bar", "[metronome]")
{
    dsg::Metronome metronome;
    metronome.prepare(48000.0);

    // The host plays from ppq 0.5 (mid-beat) at 120 BPM: the first click is at ppq 1, 0.25 s later.
    dsg::Metronome::Transport transport;
    transport.bpm = 120.0;
    transport.lastBarPpq = 0.0;
    std::vector<float> left(512, 0.0f);
    double ppq = 0.5;
    int firstClick = -1, clicks = 0;
    bool accentSeen = false;

    for (int block = 0; block < 400; ++block) // a little over 4 s
    {
        std::fill(left.begin(), left.end(), 0.0f);
        transport.ppq = ppq;
        transport.lastBarPpq = std::floor(ppq / 4.0) * 4.0;
        const int before = metronome.getBeatCount();
        metronome.process(left.data(), nullptr, (int) left.size(), transport, 4, 1.0f);

        if (metronome.getBeatCount() != before)
        {
            ++clicks;

            if (firstClick < 0)
                firstClick = block * (int) left.size() + (int) (std::find_if(left.begin(), left.end(), [](float s) { return s != 0.0f; }) - left.begin());

            accentSeen = accentSeen || metronome.lastWasAccent();
        }

        ppq += 512.0 / 48000.0 * 2.0; // 2 beats per second
    }

    REQUIRE(firstClick == Catch::Approx(12000).margin(2)); // 0.25 s
    REQUIRE(clicks == 9);                                  // ppq 0.5 to 9.03: beats 1 to 9
    REQUIRE(accentSeen);                                   // ppq 4 and 8 start bars
}
