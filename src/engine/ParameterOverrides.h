#pragma once

#include "engine/SpscQueue.h"

#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

namespace dsg
{

/**
    Lets the audio thread change parameters at once (a MIDI footswitch must
    switch the scene on the next block) while the message thread updates the
    real parameters, so the host and the UI see the change.

    Audio thread: set() records an override that readers use immediately and
    queues the change. Message thread: drain() applies queued changes to the
    parameters and marks them applied; the audio thread then drops overrides
    whose change has been applied (the parameter now holds the same value).
*/
class ParameterOverrides
{
public:
    struct Change
    {
        int index = 0;
        float normalised = 0.0f;
        std::uint32_t sequence = 0;
    };

    /** Allocates. Call before audio starts. */
    void resize(int numParameters)
    {
        plain.assign((size_t) numParameters, 0.0f);
        sequence.assign((size_t) numParameters, 0u);
        applied = std::make_unique<std::atomic<std::uint32_t>[]>((size_t) numParameters);

        for (int i = 0; i < numParameters; ++i)
            applied[(size_t) i].store(0u);
    }

    /** Audio thread. */
    void set(int index, float plainValue, float normalisedValue) noexcept
    {
        plain[(size_t) index] = plainValue;
        sequence[(size_t) index] = ++counter;

        if (! pending.push({ index, normalisedValue, counter }))
            overflowed.store(true, std::memory_order_relaxed); // the override still holds; the UI catches up later
    }

    /** Audio thread. True (and the value) while an override is active. */
    bool get(int index, float& plainValue) const noexcept
    {
        const auto s = sequence[(size_t) index];

        if (s == 0u || applied[(size_t) index].load(std::memory_order_acquire) >= s)
            return false;

        plainValue = plain[(size_t) index];
        return true;
    }

    bool isActive(int index) const noexcept
    {
        float unused;
        return get(index, unused);
    }

    /** Message thread: applies queued changes with `apply(index, normalised)`. */
    template <typename Apply>
    bool drain(Apply&& apply)
    {
        bool any = false;

        while (auto change = pending.pop())
        {
            apply(change->index, change->normalised);
            applied[(size_t) change->index].store(change->sequence, std::memory_order_release);
            any = true;
        }

        return any;
    }

    bool hasPending() const noexcept { return ! pending.isEmpty(); }

private:
    std::vector<float> plain;
    std::vector<std::uint32_t> sequence;
    std::unique_ptr<std::atomic<std::uint32_t>[]> applied;
    std::uint32_t counter = 0;
    SpscQueue<Change, 1024> pending;
    std::atomic<bool> overflowed { false };
};

} // namespace dsg
