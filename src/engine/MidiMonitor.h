#pragma once

#include "dark/midi/MidiEvent.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <array>
#include <atomic>
#include <cstdint>

namespace dsg
{

// MidiEvent lives in dark-common (dark/midi/MidiEvent.h), shared with Dark Pride: fix it there.
using MidiEvent = dark::MidiEvent;

/**
    Lock-free queue from the audio thread (single producer) to the message
    thread (single consumer). When it is full, new events are dropped and
    counted, never blocked on.
*/
class MidiMonitorQueue
{
public:
    static constexpr int capacity = 256;

    /** Audio thread. Returns false if the queue was full. */
    bool push(const MidiEvent& event) noexcept
    {
        const auto scope = fifo.write(1);

        if (scope.blockSize1 > 0)
            events[(size_t) scope.startIndex1] = event;
        else if (scope.blockSize2 > 0)
            events[(size_t) scope.startIndex2] = event;
        else
        {
            dropped.fetch_add(1, std::memory_order_relaxed);
            return false;
        }

        return true;
    }

    /** Message thread. Calls fn(const MidiEvent&) for each queued event, oldest first. */
    template <typename Fn>
    int popAll(Fn&& fn)
    {
        const auto scope = fifo.read(fifo.getNumReady());

        for (int i = 0; i < scope.blockSize1; ++i)
            fn(events[(size_t) (scope.startIndex1 + i)]);

        for (int i = 0; i < scope.blockSize2; ++i)
            fn(events[(size_t) (scope.startIndex2 + i)]);

        return scope.blockSize1 + scope.blockSize2;
    }

    std::uint32_t getDroppedCount() const noexcept { return dropped.load(std::memory_order_relaxed); }

private:
    juce::AbstractFifo fifo { capacity };
    std::array<MidiEvent, capacity> events {};
    std::atomic<std::uint32_t> dropped { 0 };
};

} // namespace dsg
