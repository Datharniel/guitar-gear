#pragma once

#include "dsp/Biquad.h"

#include <juce_core/juce_core.h>

#include <array>
#include <atomic>
#include <vector>

namespace dsg
{

/**
    Audio-thread side of the tuner: low-pass filters the input, keeps every
    Nth sample (about 24 kHz), and writes it into a lock-free ring buffer
    that the message thread reads for pitch detection.
*/
class TunerInput
{
public:
    static constexpr int capacity = 8192; // about 0.34 s at 24 kHz

    void prepare(double sampleRate) noexcept;

    /** Audio thread. */
    void push(const float* samples, int numSamples) noexcept;

    /** Rate of the samples in the ring buffer. */
    double getDecimatedRate() const noexcept { return decimatedRate.load(std::memory_order_relaxed); }

    /**
        Message thread. Copies the most recent `numSamples` samples, oldest first.
        Returns false if fewer have been written since prepare().
    */
    bool readLatest(float* destination, int numSamples) const noexcept;

private:
    std::array<std::atomic<float>, capacity> ring {};
    std::atomic<std::uint64_t> written { 0 };
    std::atomic<double> decimatedRate { 24000.0 };
    int factor = 2;
    int phase = 0;
    Biquad antiAlias1, antiAlias2;
};

/**
    YIN pitch detector (de Cheveigne and Kawahara, 2002) with parabolic
    refinement. Works from 30 Hz (below an 8-string's E1) to about 1.5 kHz.
    Allocates in prepare() only. Message thread.
*/
class PitchDetector
{
public:
    struct Result
    {
        bool valid = false;
        float frequency = 0.0f;
        float clarity = 0.0f; // 0..1, higher is a cleaner periodic signal
    };

    static constexpr float minFrequency = 30.0f;
    static constexpr float maxFrequency = 1500.0f;

    void prepare(double sampleRate);

    /** How many of the most recent samples detect() needs (lags run up to maxLag + 1, for the sub-sample refinement). */
    int getRequiredSamples() const noexcept { return windowSize + maxLag + 1; }

    /** `samples` must hold getRequiredSamples() values, oldest first. */
    Result detect(const float* samples);

private:
    double rate = 24000.0;
    int windowSize = 1024;
    int minLag = 16;
    int maxLag = 800;
    std::vector<float> difference;    // normalised d'(tau)
    std::vector<float> rawDifference; // d(tau), used for sub-sample refinement
};

/** Note name and cents for a frequency, relative to a reference A4. */
struct TunerReading
{
    juce::String noteName; // "E", "F#"...
    int octave = 0;        // scientific pitch notation: E1 = 41.2 Hz at A4 = 440
    float cents = 0.0f;    // -50..+50
    int midiNote = 0;

    static TunerReading fromFrequency(float frequency, float referenceA4);
};

} // namespace dsg
