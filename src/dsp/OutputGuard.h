#pragma once

#include <algorithm>
#include <cmath>

namespace dsg
{

/**
    Last line of defence before the signal leaves the plugin.

    - If any sample is NaN or infinite, the whole block is silenced and the
      caller is told, so it can reset the stage that produced it and flag the
      error in the UI.
    - Every sample is clamped to +/- ceiling, so a DSP bug can never send a
      full-scale burst into headphones.

    Zero latency, no allocation, no state: safe on the audio thread.
    A proper safety limiter replaces the clamp in milestone 2; this guard stays
    behind it as the final protection.
*/
class OutputGuard
{
public:
    /** About -0.1 dBFS. */
    static constexpr float defaultCeiling = 0.989f;

    explicit OutputGuard(float ceilingToUse = defaultCeiling) noexcept
        : ceiling(ceilingToUse)
    {
    }

    /** Returns true if the block contained NaN or infinity (and was silenced). */
    bool process(float* samples, int numSamples) const noexcept
    {
        for (int i = 0; i < numSamples; ++i)
        {
            if (! std::isfinite(samples[i]))
            {
                std::fill(samples, samples + numSamples, 0.0f);
                return true;
            }
        }

        for (int i = 0; i < numSamples; ++i)
            samples[i] = std::clamp(samples[i], -ceiling, ceiling);

        return false;
    }

    float getCeiling() const noexcept { return ceiling; }

private:
    float ceiling;
};

} // namespace dsg
