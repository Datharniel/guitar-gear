#include "dsp/CabImpulse.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <array>
#include <cmath>
#include <numbers>

namespace dsg
{

namespace
{
constexpr int sincHalfWidth = 16;           // taps on each side, at the lower of the two rates
constexpr double fadeOutSeconds = 0.010;    // when an IR is cut to maxSeconds
constexpr float silenceThreshold = 1.0e-6f; // an IR quieter than this is empty

double blackman(double x) // x in [-1, 1]
{
    const double a = (x + 1.0) * 0.5; // 0..1
    return 0.42 - 0.5 * std::cos(2.0 * std::numbers::pi * a) + 0.08 * std::cos(4.0 * std::numbers::pi * a);
}

double sinc(double x)
{
    if (std::abs(x) < 1.0e-12)
        return 1.0;

    const double px = std::numbers::pi * x;
    return std::sin(px) / px;
}
} // namespace

std::vector<float> resampleImpulse(const float* input, int numSamples, double sourceRate, double targetRate)
{
    if (numSamples <= 0)
        return {};

    if (std::abs(sourceRate - targetRate) < 0.5)
        return { input, input + numSamples };

    const double step = sourceRate / targetRate;                 // source samples per output sample
    const double cutoff = std::min(1.0, targetRate / sourceRate); // relative to the source Nyquist
    const double halfWidth = sincHalfWidth / cutoff;             // kernel half-width, in source samples

    // A band-limited IR that starts abruptly has a little pre-ringing before t = 0.
    // Compute it too (from n = -lead), or low frequencies lose level; drop it again
    // below only where it is silent.
    const int lead = (int) std::ceil(halfWidth / step);
    const int outputLength = (int) std::ceil(numSamples / step);
    std::vector<float> full((size_t) (lead + outputLength));
    float peak = 0.0f;

    for (int n = -lead; n < outputLength; ++n)
    {
        const double centre = n * step;
        const int first = std::max(0, (int) std::ceil(centre - halfWidth));
        const int last = std::min(numSamples - 1, (int) std::floor(centre + halfWidth));

        double sum = 0.0;

        for (int k = first; k <= last; ++k)
        {
            const double distance = (double) k - centre;
            sum += (double) input[k] * cutoff * sinc(distance * cutoff) * blackman(distance / halfWidth);
        }

        // Scaling by the rate ratio keeps the filter's frequency response (e.g. its DC gain)
        // unchanged: the same response at a higher rate is spread over more samples.
        const auto value = (float) (sum * step);
        full[(size_t) (n + lead)] = value;
        peak = std::max(peak, std::abs(value));
    }

    // Keep timing exact when the IR has its usual few samples of silence at the start
    // (microphone distance); otherwise the IR shifts by at most `lead` samples.
    int silentLead = 0;

    while (silentLead < lead && std::abs(full[(size_t) silentLead]) <= peak * 1.0e-4f)
        ++silentLead;

    return { full.begin() + silentLead, full.end() };
}

CabImpulse::LoadResult CabImpulse::fromSamples(const float* samples, int numSamples, double sourceRate,
                                               double sessionRate, bool normalise)
{
    LoadResult result;

    if (numSamples <= 0 || sourceRate < 8000.0 || sourceRate > 384000.0)
    {
        result.error = "The impulse response is empty or has an unsupported sample rate.";
        return result;
    }

    float peak = 0.0f;

    for (int i = 0; i < numSamples; ++i)
    {
        if (! std::isfinite(samples[i]))
        {
            result.error = "The impulse response contains invalid samples.";
            return result;
        }

        peak = std::max(peak, std::abs(samples[i]));
    }

    if (peak < silenceThreshold)
    {
        result.error = "The impulse response is silent.";
        return result;
    }

    auto resampled = resampleImpulse(samples, numSamples, sourceRate, sessionRate);

    auto impulse = std::make_unique<CabImpulse>();
    impulse->sampleRate = sessionRate;
    impulse->fileSampleRate = sourceRate;

    const auto maxLength = (size_t) std::lround(maxSeconds * sessionRate);

    if (resampled.size() > maxLength)
    {
        resampled.resize(maxLength);
        impulse->truncated = true;

        const auto fadeLength = std::min(maxLength, (size_t) std::lround(fadeOutSeconds * sessionRate));

        for (size_t i = 0; i < fadeLength; ++i)
            resampled[maxLength - 1 - i] *= (float) i / (float) fadeLength;
    }

    if (normalise)
    {
        // Unit energy: white noise keeps its power through the cab, so IRs of
        // different loudness land at a similar level when switching slots.
        double energy = 0.0;

        for (auto s : resampled)
            energy += (double) s * s;

        const auto gain = (float) (1.0 / std::sqrt(energy));

        for (auto& s : resampled)
            s *= gain;

        impulse->normalisationGainDb = juce::Decibels::gainToDecibels(gain);
    }

    impulse->buffer.setSize(1, (int) resampled.size());
    std::copy(resampled.begin(), resampled.end(), impulse->buffer.getWritePointer(0));

    result.impulse = std::move(impulse);
    return result;
}

CabImpulse::LoadResult CabImpulse::loadSpace(const juce::File& fileToLoad, double sessionRate)
{
    LoadResult result;

    if (! fileToLoad.existsAsFile())
    {
        result.error = "File not found: " + fileToLoad.getFullPathName();
        return result;
    }

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(fileToLoad));

    if (reader == nullptr)
    {
        result.error = "Could not read " + fileToLoad.getFileName() + " as audio (WAV, AIFF or FLAC).";
        return result;
    }

    if (reader->sampleRate < 8000.0 || reader->sampleRate > 384000.0 || reader->numChannels < 1
        || reader->lengthInSamples <= 0 || (double) reader->lengthInSamples > 60.0 * reader->sampleRate)
    {
        result.error = fileToLoad.getFileName() + " is not a room impulse response this pedal can use.";
        return result;
    }

    const int channels = (int) std::min(2u, reader->numChannels);
    const int length = (int) reader->lengthInSamples;
    juce::AudioBuffer<float> fileBuffer(channels, length);

    if (! reader->read(&fileBuffer, 0, length, 0, true, channels > 1))
    {
        result.error = "Could not read the audio data in " + fileToLoad.getFileName() + ".";
        return result;
    }

    auto impulse = std::make_unique<CabImpulse>();
    impulse->sampleRate = sessionRate;
    impulse->fileSampleRate = reader->sampleRate;
    impulse->fileChannels = (int) reader->numChannels;
    impulse->file = fileToLoad;

    const auto maxLength = (size_t) std::lround(maxSpaceSeconds * sessionRate);
    std::array<std::vector<float>, 2> sides;
    double energy = 0.0;
    float peak = 0.0f;

    for (int c = 0; c < channels; ++c)
    {
        const float* samples = fileBuffer.getReadPointer(c);

        for (int i = 0; i < length; ++i)
        {
            if (! std::isfinite(samples[i]))
            {
                result.error = fileToLoad.getFileName() + ": the impulse response contains invalid samples.";
                return result;
            }

            peak = std::max(peak, std::abs(samples[i]));
        }

        auto resampled = resampleImpulse(samples, length, reader->sampleRate, sessionRate);

        if (resampled.size() > maxLength)
        {
            // Long rooms are cut with a 200 ms fade, so the tail never stops dead.
            resampled.resize(maxLength);
            impulse->truncated = true;
            const auto fadeLength = std::min(maxLength, (size_t) std::lround(0.2 * sessionRate));

            for (size_t i = 0; i < fadeLength; ++i)
                resampled[maxLength - 1 - i] *= (float) i / (float) fadeLength;
        }

        for (auto s : resampled)
            energy += (double) s * s;

        sides[(size_t) c] = std::move(resampled);
    }

    if (peak < silenceThreshold || energy <= 0.0)
    {
        result.error = fileToLoad.getFileName() + ": the impulse response is silent.";
        return result;
    }

    if (channels == 1)
        sides[1] = sides[0];

    // Unit energy per side on average: rooms of any loudness land at a similar level.
    const auto gain = (float) (1.0 / std::sqrt(energy / channels));
    impulse->normalisationGainDb = juce::Decibels::gainToDecibels(gain);
    const auto size = std::max(sides[0].size(), sides[1].size());
    impulse->buffer.setSize(2, (int) size);
    impulse->buffer.clear();

    for (int c = 0; c < 2; ++c)
        for (size_t i = 0; i < sides[(size_t) c].size(); ++i)
            impulse->buffer.setSample(c, (int) i, sides[(size_t) c][i] * gain);

    result.impulse = std::move(impulse);
    return result;
}

CabImpulse::LoadResult CabImpulse::load(const juce::File& fileToLoad, double sessionRate, bool normalise)
{
    LoadResult result;

    if (! fileToLoad.existsAsFile())
    {
        result.error = "File not found: " + fileToLoad.getFullPathName();
        return result;
    }

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(fileToLoad));

    if (reader == nullptr)
    {
        result.error = "Could not read " + fileToLoad.getFileName() + " as audio (WAV, AIFF or FLAC).";
        return result;
    }

    if (reader->sampleRate < 8000.0 || reader->sampleRate > 384000.0 || reader->numChannels < 1)
    {
        result.error = fileToLoad.getFileName() + " has an unsupported format ("
                       + juce::String(reader->sampleRate) + " Hz, " + juce::String(reader->numChannels) + " channels).";
        return result;
    }

    if ((double) reader->lengthInSamples > maxFileSeconds * reader->sampleRate || reader->lengthInSamples <= 0)
    {
        result.error = fileToLoad.getFileName() + " is not a cabinet impulse response (it is empty or longer than "
                       + juce::String((int) maxFileSeconds) + " seconds).";
        return result;
    }

    // Stereo IRs: the first channel is used (the cab stage is mono, before the stereo effects).
    juce::AudioBuffer<float> fileBuffer(1, (int) reader->lengthInSamples);

    if (! reader->read(&fileBuffer, 0, (int) reader->lengthInSamples, 0, true, false))
    {
        result.error = "Could not read the audio data in " + fileToLoad.getFileName() + ".";
        return result;
    }

    result = fromSamples(fileBuffer.getReadPointer(0), fileBuffer.getNumSamples(), reader->sampleRate,
                         sessionRate, normalise);

    if (result.impulse != nullptr)
    {
        result.impulse->file = fileToLoad;
        result.impulse->fileChannels = (int) reader->numChannels;
    }
    else
    {
        result.error = fileToLoad.getFileName() + ": " + result.error;
    }

    return result;
}

} // namespace dsg
