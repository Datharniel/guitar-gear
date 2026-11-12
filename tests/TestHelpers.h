#pragma once

#include <juce_audio_formats/juce_audio_formats.h>

#include <algorithm>
#include <cmath>
#include <random>
#include <vector>

namespace dsg::test
{

/** Reads channel 0 of an audio file. Returns an empty vector on failure. */
inline std::vector<float> readMonoFile(const juce::File& file, double* sampleRateOut = nullptr)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();

    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));

    if (reader == nullptr)
        return {};

    juce::AudioBuffer<float> buffer((int) reader->numChannels, (int) reader->lengthInSamples);
    reader->read(&buffer, 0, (int) reader->lengthInSamples, 0, true, true);

    if (sampleRateOut != nullptr)
        *sampleRateOut = reader->sampleRate;

    return { buffer.getReadPointer(0), buffer.getReadPointer(0) + buffer.getNumSamples() };
}

inline float rmsDb(const float* data, size_t numSamples)
{
    double sum = 0.0;

    for (size_t i = 0; i < numSamples; ++i)
        sum += (double) data[i] * (double) data[i];

    const double rms = numSamples > 0 ? std::sqrt(sum / (double) numSamples) : 0.0;
    return juce::Decibels::gainToDecibels((float) rms, -200.0f);
}

inline float rmsDb(const std::vector<float>& data, size_t start = 0)
{
    return start < data.size() ? rmsDb(data.data() + start, data.size() - start) : -200.0f;
}

inline bool allFinite(const std::vector<float>& data)
{
    for (auto v : data)
        if (! std::isfinite(v))
            return false;

    return true;
}

inline float maxAbsDifference(const std::vector<float>& a, const std::vector<float>& b)
{
    float worst = 0.0f;

    for (size_t i = 0; i < std::min(a.size(), b.size()); ++i)
        worst = std::max(worst, std::abs(a[i] - b[i]));

    return worst;
}

/** Linear resampling, good enough to feed test signals at another rate. */
inline std::vector<float> resampleLinear(const std::vector<float>& input, double fromRate, double toRate)
{
    const auto outputLength = (size_t) ((double) input.size() * toRate / fromRate);
    std::vector<float> output(outputLength);

    for (size_t i = 0; i < outputLength; ++i)
    {
        const double position = (double) i * fromRate / toRate;
        const auto index = (size_t) position;
        const auto frac = (float) (position - (double) index);
        const float a = input[std::min(index, input.size() - 1)];
        const float b = input[std::min(index + 1, input.size() - 1)];
        output[i] = a + frac * (b - a);
    }

    return output;
}

//==============================================================================
/**
    A plucked string (extended Karplus-Strong: a noise burst with the pick a seventh along the string,
    a damped loop, a two-pole pickup roll-off at 4.2 kHz), added to `out`. Roughly a guitar DI: for level
    and behaviour tests, not a real guitar. Adapted from the pedal review of 12 Nov 2026.
*/
inline void pluck(std::vector<float>& out, double rate, double startSeconds, double hz, double seconds, double t60, float level, float bright,
                  std::mt19937& random, double bendCents = 0.0)
{
    const int start = (int) (startSeconds * rate);
    const int total = (int) (seconds * rate);
    const double period = rate / hz;
    const int size = (int) period + 8;
    std::vector<double> line((size_t) size, 0.0);
    std::uniform_real_distribution<double> noise(-1.0, 1.0);

    std::vector<double> burst((size_t) std::ceil(period));
    double lowPassed = 0.0;

    for (auto& b : burst)
    {
        lowPassed += (noise(random) - lowPassed) * (0.08 + 0.5 * bright);
        b = lowPassed;
    }

    const int pick = std::max(1, (int) (period / 7.0));

    for (size_t i = 0; i < burst.size(); ++i)
        line[i % (size_t) size] = burst[i] - (i >= (size_t) pick ? 0.9 * burst[i - (size_t) pick] : 0.0);

    // No DC: the averaging loop keeps it forever, and on very high notes it is nearly all that would be left.
    double mean = 0.0;

    for (int i = 0; i < (int) period; ++i)
        mean += line[(size_t) i];

    mean /= std::max(1, (int) period);

    for (int i = 0; i < (int) period; ++i)
        line[(size_t) i] -= mean;

    double largest = 1.0e-9;

    for (auto v : line)
        largest = std::max(largest, std::abs(v));

    for (auto& v : line)
        v /= largest;

    const double loss = std::pow(10.0, -3.0 / (hz * t60));
    const double smoothing = 0.5 - 0.3 * bright;
    const double pickupCoefficient = 1.0 - std::exp(-2.0 * 3.14159265358979 * 4200.0 / rate);
    int write = (int) burst.size() % size;
    double previous = 0.0, pickup1 = 0.0, pickup2 = 0.0, dcIn = 0.0, dcOut = 0.0;
    const double dcPole = std::exp(-2.0 * 3.14159265358979 * 20.0 / rate); // a 20 Hz high-pass, as a guitar's output

    for (int i = 0; i < total && start + i < (int) out.size(); ++i)
    {
        const double bend = bendCents != 0.0 ? std::pow(2.0, bendCents * std::min(1.0, i / (0.35 * rate)) / 1200.0) : 1.0;
        double position = (double) write - (period / bend - 0.5);

        while (position < 0.0)
            position += size;

        const int i0 = (int) position;
        const double frac = position - i0;
        const double y = line[(size_t) (i0 % size)] * (1.0 - frac) + line[(size_t) ((i0 + 1) % size)] * frac;
        line[(size_t) write] = loss * ((1.0 - smoothing) * y + smoothing * previous);
        previous = y;
        write = (write + 1) % size;

        dcOut = y - dcIn + dcPole * dcOut;
        dcIn = y;
        pickup1 += (dcOut - pickup1) * pickupCoefficient;
        pickup2 += (pickup1 - pickup2) * pickupCoefficient;
        const double fade = std::min(1.0, (total - i) / (0.004 * rate));
        out[(size_t) (start + i)] += (float) (level * pickup2 * fade);
    }
}

/**
    16 s of guitar-like playing, as a DI (peaks about -7 dBFS, RMS about -26 dBFS, close to the player's own
    recordings): palm-muted F#1 sixteenths at 140 BPM, a ringing F#1 power chord, a B1 to D3 riff, a lead
    E4 to B4 with a bend, a clean arpeggio and a strummed chord.
*/
inline std::vector<float> guitarDi(double rate = 48000.0)
{
    std::vector<float> x((size_t) (16.0 * rate), 0.0f);
    std::mt19937 random(1234);
    const double fs1 = 46.249, b1 = 61.735, e2 = 82.407, a2 = 110.0, d3 = 146.83, g3 = 196.0, b3 = 246.94, e4 = 329.63;
    const float scale = 1.41f; // +3 dB
    double t = 0.25;
    const double sixteenth = 60.0 / 140.0 / 4.0;

    for (int i = 0; i < 16; ++i)
    {
        pluck(x, rate, t, fs1, sixteenth, 0.25, 0.30f * scale, 0.35f, random);

        if (i % 4 == 0)
            pluck(x, rate, t, fs1 * 1.4983, sixteenth, 0.25, 0.22f * scale, 0.35f, random);

        t += sixteenth;
    }

    t += 0.1;
    pluck(x, rate, t, fs1, 2.4, 6.0, 0.30f * scale, 0.6f, random);
    pluck(x, rate, t + 0.004, fs1 * 1.4983, 2.4, 5.0, 0.25f * scale, 0.6f, random);
    pluck(x, rate, t + 0.008, fs1 * 2.0, 2.4, 4.0, 0.22f * scale, 0.6f, random);
    t += 2.6;

    for (int repeat = 0; repeat < 2; ++repeat)
        for (double f : { b1, e2, a2, d3, a2, e2 })
        {
            pluck(x, rate, t, f, 0.26, 2.0, 0.32f * scale, 0.6f, random);
            t += 0.27;
        }

    t += 0.1;
    pluck(x, rate, t, e4, 0.5, 3.0, 0.28f * scale, 0.7f, random);
    pluck(x, rate, t + 0.5, 392.0, 0.7, 3.0, 0.28f * scale, 0.7f, random, 200.0);
    pluck(x, rate, t + 1.2, 440.0, 0.5, 3.0, 0.28f * scale, 0.7f, random);
    pluck(x, rate, t + 1.7, 493.88, 1.4, 4.0, 0.28f * scale, 0.7f, random);
    t += 3.2;

    int k = 0;

    for (double f : { e2, 123.47, e2 * 2.0, 185.0, g3, b3, e4, b3, g3, 185.0 })
        pluck(x, rate, t + 0.2 * k++, f, 1.8, 4.0, 0.2f * scale, 0.8f, random);

    t += 2.2;
    k = 0;

    for (double f : { e2, 123.47, e2 * 2.0, g3, b3, e4 })
        pluck(x, rate, t + 0.012 * k++, f, 2.4, 5.0, 0.16f * scale, 0.8f, random);

    return x;
}

} // namespace dsg::test
