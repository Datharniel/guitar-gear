#pragma once

#include <algorithm>
#include <array>
#include <optional>

namespace dsg
{

/**
    Turns taps into a tempo: the average of the last few intervals. A pause
    longer than two seconds starts a new count. Real-time safe.
*/
class TapTempo
{
public:
    static constexpr double resetSeconds = 2.0;
    static constexpr double minimumBpm = 40.0, maximumBpm = 240.0;

    /** A tap at `seconds` (any monotonic clock). Returns the tempo from the second tap on. */
    std::optional<double> tap(double seconds) noexcept
    {
        if (hasLast && (seconds - last > resetSeconds || seconds <= last))
        {
            count = 0;
            next = 0;
            hasLast = false;
        }

        if (hasLast)
        {
            intervals[(size_t) next % intervals.size()] = seconds - last;
            ++next;
            count = std::min(count + 1, (int) intervals.size());
        }

        last = seconds;
        hasLast = true;

        if (count == 0)
            return std::nullopt;

        double sum = 0.0;

        for (int i = 0; i < count; ++i)
            sum += intervals[(size_t) i];

        return std::clamp(60.0 * count / sum, minimumBpm, maximumBpm);
    }

private:
    std::array<double, 4> intervals {};
    int count = 0, next = 0;
    double last = 0.0;
    bool hasLast = false;
};

} // namespace dsg
