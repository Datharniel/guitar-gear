#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <array>
#include <atomic>
#include <cstdint>

namespace dsg
{

/**
    One MIDI message as seen by the plugin. Plain data, so it can be copied
    between threads by value without allocating.
*/
struct MidiEvent
{
    enum class Type : std::uint8_t
    {
        noteOn,
        noteOff,
        controlChange,
        programChange,
        pitchBend,
        channelPressure,
        polyPressure,
        other
    };

    Type type = Type::other;
    std::uint8_t channel = 0;    // 1..16, or 0 when the message has no channel
    std::uint8_t number = 0;     // note number, CC number or program number
    std::uint16_t value = 0;     // velocity, CC value, pressure or 14-bit pitch bend
    std::int64_t sampleTime = 0; // sample position since prepareToPlay

    /** Real-time safe. */
    static MidiEvent fromMessage(const juce::MidiMessage& message, std::int64_t sampleTime) noexcept;

    /** Human-readable text for the monitor. Allocates: message thread only. */
    juce::String describe(bool programNumbersStartAtOne) const;
};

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
