#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <memory>
#include <vector>

namespace dsg
{

/**
    A cabinet impulse response, read from disk and ready for convolution at
    the session rate: mono, band-limited resampling with no added delay,
    length limited, energy normalised.
*/
struct CabImpulse
{
    /** Longer IRs (rooms, reverbs) are cut, with a short fade, to keep CPU predictable. */
    static constexpr double maxSeconds = 0.5;
    /** Files longer than this are rejected before decoding. */
    static constexpr double maxFileSeconds = 10.0;

    juce::AudioBuffer<float> buffer; // 1 channel at `sampleRate` (2 for a space)
    double sampleRate = 0.0;
    juce::File file;

    double fileSampleRate = 0.0;
    int fileChannels = 0;
    bool truncated = false;
    float normalisationGainDb = 0.0f;

    struct LoadResult
    {
        std::unique_ptr<CabImpulse> impulse; // null on failure
        juce::String error;                  // user-facing, English
    };

    /** Reads and prepares an IR file. Allocates: background thread. Never throws. */
    static LoadResult load(const juce::File& file, double sessionSampleRate, bool normalise = true);

    /** Rooms for the Space pedal: stereo (or mono, copied to both sides), up to this long. */
    static constexpr double maxSpaceSeconds = 8.0;

    /**
        Reads a room ("space") IR for the Space pedal: both channels (a mono file is
        used on both sides), up to maxSpaceSeconds, resampled, normalised to unit
        energy per side on average. Allocates: background thread. Never throws.
    */
    static LoadResult loadSpace(const juce::File& file, double sessionSampleRate);

    /** Builds an IR from samples already in memory (tests, presets). */
    static LoadResult fromSamples(const float* samples, int numSamples, double sourceRate,
                                  double sessionSampleRate, bool normalise = true);
};

/**
    Offline band-limited resampling (windowed sinc, centred: no added delay).
    Low-passes at the lower Nyquist when downsampling.
*/
std::vector<float> resampleImpulse(const float* input, int numSamples, double sourceRate, double targetRate);

} // namespace dsg
