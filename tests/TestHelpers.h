#pragma once

#include <juce_audio_formats/juce_audio_formats.h>

#include <cmath>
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

} // namespace dsg::test
