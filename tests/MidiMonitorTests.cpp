#include "engine/MidiMonitor.h"

#include <catch2/catch_test_macros.hpp>

#include <vector>

using dsg::MidiEvent;

TEST_CASE("MidiEvent decodes channel messages", "[midi]")
{
    SECTION("Program Change keeps the 0-based number")
    {
        const auto e = MidiEvent::fromMessage(juce::MidiMessage::programChange(1, 0), 10);
        REQUIRE(e.type == MidiEvent::Type::programChange);
        REQUIRE(e.channel == 1);
        REQUIRE(e.number == 0);
        REQUIRE(e.sampleTime == 10);
        REQUIRE(e.describe(false).contains("Program   0"));
        REQUIRE(e.describe(true).contains("Program   1"));
    }

    SECTION("Control Change with value 0 is kept as a CC")
    {
        const auto e = MidiEvent::fromMessage(juce::MidiMessage::controllerEvent(16, 24, 0), 0);
        REQUIRE(e.type == MidiEvent::Type::controlChange);
        REQUIRE(e.channel == 16);
        REQUIRE(e.number == 24);
        REQUIRE(e.value == 0);
    }

    SECTION("Note On and Note Off")
    {
        const auto on = MidiEvent::fromMessage(juce::MidiMessage::noteOn(3, 28, (juce::uint8) 100), 0);
        REQUIRE(on.type == MidiEvent::Type::noteOn);
        REQUIRE(on.channel == 3);
        REQUIRE(on.number == 28);
        REQUIRE(on.value == 100);

        const auto off = MidiEvent::fromMessage(juce::MidiMessage::noteOff(3, 28), 0);
        REQUIRE(off.type == MidiEvent::Type::noteOff);

        // Note On with velocity 0 means Note Off.
        const auto zero = MidiEvent::fromMessage(juce::MidiMessage::noteOn(3, 28, (juce::uint8) 0), 0);
        REQUIRE(zero.type == MidiEvent::Type::noteOff);
    }

    SECTION("Pitch bend keeps the 14-bit value")
    {
        const auto e = MidiEvent::fromMessage(juce::MidiMessage::pitchWheel(1, 16383), 0);
        REQUIRE(e.type == MidiEvent::Type::pitchBend);
        REQUIRE(e.value == 16383);
    }
}

TEST_CASE("MidiMonitorQueue keeps order and counts drops when full", "[midi]")
{
    dsg::MidiMonitorQueue queue;

    // The queue holds capacity - 1 items (one slot separates read and write positions).
    int accepted = 0;

    for (int i = 0; i < dsg::MidiMonitorQueue::capacity + 10; ++i)
    {
        MidiEvent e;
        e.type = MidiEvent::Type::controlChange;
        e.number = (std::uint8_t) (i % 128);
        e.sampleTime = i;

        if (queue.push(e))
            ++accepted;
    }

    REQUIRE(accepted == dsg::MidiMonitorQueue::capacity - 1);
    REQUIRE(queue.getDroppedCount() == (std::uint32_t) (dsg::MidiMonitorQueue::capacity + 10 - accepted));

    std::vector<std::int64_t> times;
    queue.popAll([&](const MidiEvent& e) { times.push_back(e.sampleTime); });

    REQUIRE((int) times.size() == accepted);

    for (size_t i = 0; i < times.size(); ++i)
        REQUIRE(times[i] == (std::int64_t) i);

    // Empty after reading, and it accepts new events again (wrap-around).
    REQUIRE(queue.popAll([](const MidiEvent&) {}) == 0);
    REQUIRE(queue.push(MidiEvent {}));
    REQUIRE(queue.popAll([](const MidiEvent&) {}) == 1);
}
