#include "dsp/OutputGuard.h"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <limits>

TEST_CASE("OutputGuard leaves normal audio untouched", "[dsp][guard]")
{
    dsg::OutputGuard guard;
    std::array<float, 5> samples { 0.0f, 0.25f, -0.5f, 0.9f, -0.9f };
    const auto original = samples;

    REQUIRE_FALSE(guard.process(samples.data(), (int) samples.size()));
    REQUIRE(samples == original);
}

TEST_CASE("OutputGuard clamps samples above the ceiling", "[dsp][guard]")
{
    dsg::OutputGuard guard;
    std::array<float, 4> samples { 2.0f, -3.0f, 1.0f, -1.0f };

    REQUIRE_FALSE(guard.process(samples.data(), (int) samples.size()));

    for (auto s : samples)
        REQUIRE(std::abs(s) <= dsg::OutputGuard::defaultCeiling);

    REQUIRE(samples[0] == dsg::OutputGuard::defaultCeiling);
    REQUIRE(samples[1] == -dsg::OutputGuard::defaultCeiling);
}

TEST_CASE("OutputGuard silences a block that contains NaN or infinity", "[dsp][guard]")
{
    dsg::OutputGuard guard;

    for (const float bad : { std::numeric_limits<float>::quiet_NaN(),
                             std::numeric_limits<float>::infinity(),
                             -std::numeric_limits<float>::infinity() })
    {
        std::array<float, 6> samples { 0.1f, 0.2f, 0.3f, bad, 0.5f, 0.6f };

        REQUIRE(guard.process(samples.data(), (int) samples.size()));

        for (auto s : samples)
            REQUIRE(s == 0.0f);
    }
}

TEST_CASE("OutputGuard handles empty blocks", "[dsp][guard]")
{
    dsg::OutputGuard guard;
    REQUIRE_FALSE(guard.process(nullptr, 0));
}
