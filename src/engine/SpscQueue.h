#pragma once

#include <juce_core/juce_core.h>

#include <array>
#include <optional>

namespace dsg
{

/**
    Fixed-capacity, lock-free single-producer single-consumer queue of small
    copyable items. push() and pop() never allocate or block.
*/
template <typename T, int Capacity>
class SpscQueue
{
public:
    /** Producer thread. Returns false when full. */
    bool push(const T& item) noexcept
    {
        const auto scope = fifo.write(1);

        if (scope.blockSize1 > 0)
            items[(size_t) scope.startIndex1] = item;
        else if (scope.blockSize2 > 0)
            items[(size_t) scope.startIndex2] = item;
        else
            return false;

        return true;
    }

    /** Consumer thread. */
    std::optional<T> pop() noexcept
    {
        const auto scope = fifo.read(1);

        if (scope.blockSize1 > 0)
            return items[(size_t) scope.startIndex1];

        if (scope.blockSize2 > 0)
            return items[(size_t) scope.startIndex2];

        return std::nullopt;
    }

    bool isEmpty() const noexcept { return fifo.getNumReady() == 0; }

private:
    juce::AbstractFifo fifo { Capacity };
    std::array<T, Capacity> items {};
};

} // namespace dsg
