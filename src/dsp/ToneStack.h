#pragma once

#include "dsp/Biquad.h"
#include "dsp/SmallBlocks.h"

#include <algorithm>
#include <cmath>

namespace dsg
{

/**
    Bass, Middle and Treble after the amp capture, on 0-10 knobs with 5 = flat.

    Same voicing as the official NAM plugin, so the knobs feel familiar:
    - Bass: low shelf at 150 Hz, 4 dB per step (+/- 20 dB).
    - Middle: peak at 425 Hz, 3 dB per step (+/- 15 dB), narrower when cutting.
    - Treble: high shelf at 1800 Hz, 2 dB per step (+/- 10 dB).

    Real-time safe. Knob changes are smoothed and the coefficients are
    recomputed every few samples while a knob moves, so there is no zipper noise.
*/
class ToneStack
{
public:
    static constexpr float flat = 5.0f;

    void prepare(double newSampleRate) noexcept
    {
        sampleRate = newSampleRate;
        current = target;
        updateCoefficients();
        reset();
    }

    void reset() noexcept
    {
        bass.reset();
        middle.reset();
        treble.reset();
    }

    /** Knob positions 0..10. Call at the start of each block. */
    void setKnobs(float bassKnob, float middleKnob, float trebleKnob) noexcept
    {
        target = { bassKnob, middleKnob, trebleKnob };
    }

    void process(float* samples, int numSamples) noexcept
    {
        int done = 0;

        while (done < numSamples)
        {
            const bool moving = ! sameFloat(current.bass, target.bass) || ! sameFloat(current.middle, target.middle)
                             || ! sameFloat(current.treble, target.treble);

            if (moving)
            {
                current.bass = approach(current.bass, target.bass);
                current.middle = approach(current.middle, target.middle);
                current.treble = approach(current.treble, target.treble);
                updateCoefficients();
            }

            const int count = moving ? std::min(updateInterval, numSamples - done) : numSamples - done;

            for (int i = done; i < done + count; ++i)
                samples[i] = treble.processSample(middle.processSample(bass.processSample(samples[i])));

            done += count;
        }
    }

    static double bassGainDb(float knob) noexcept { return 4.0 * ((double) knob - flat); }
    static double middleGainDb(float knob) noexcept { return 3.0 * ((double) knob - flat); }
    static double trebleGainDb(float knob) noexcept { return 2.0 * ((double) knob - flat); }

private:
    struct Knobs
    {
        float bass = flat, middle = flat, treble = flat;
    };

    static constexpr int updateInterval = 16;     // samples between coefficient updates while moving
    static constexpr float maxStepPerUpdate = 0.05f; // knob units: a full turn takes about 70 ms at 48 kHz

    static float approach(float value, float goal) noexcept
    {
        if (std::abs(goal - value) <= maxStepPerUpdate)
            return goal;

        return value + (goal > value ? maxStepPerUpdate : -maxStepPerUpdate);
    }

    void updateCoefficients() noexcept
    {
        const double middleDb = middleGainDb(current.middle);
        bass.setCoefficients(Biquad::lowShelf(sampleRate, 150.0, 0.707, bassGainDb(current.bass)));
        middle.setCoefficients(Biquad::peak(sampleRate, 425.0, middleDb < 0.0 ? 1.5 : 0.7, middleDb));
        treble.setCoefficients(Biquad::highShelf(sampleRate, 1800.0, 0.707, trebleGainDb(current.treble)));
    }

    double sampleRate = 48000.0;
    Knobs current, target;
    Biquad bass, middle, treble;
};

} // namespace dsg
