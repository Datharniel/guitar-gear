#include "engine/MidiMonitor.h"

#include <catch2/catch_test_macros.hpp>

#include <vector>

using dsg::MidiEvent;

// MidiEvent's decoding is tested in dark-common (tests/MidiTests.cpp).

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
