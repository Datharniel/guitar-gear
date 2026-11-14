#include "plugin/PluginProcessor.h"

#include <catch2/catch_test_macros.hpp>

#include <cstdlib>

namespace
{
/** "id version" for every host parameter, in the order hosts see them. */
juce::StringArray currentOrder()
{
    dsg::PluginProcessor processor;
    juce::StringArray lines;

    for (auto* parameter : static_cast<juce::AudioProcessor&>(processor).getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*>(parameter))
            lines.add(ranged->getParameterID() + " " + juce::String(ranged->getVersionHint()));

    return lines;
}
} // namespace

// Hosts (REAPER's automation and parameter list, AU and VST3 identities) remember parameters by ID and by
// position. tests/data/parameter-order.txt is the order of a released version: every later version must start
// with exactly that list, so new parameters only ever come after it. To record a new release's order:
// DSG_WRITE_PARAMETER_ORDER=1 build/dsg_tests "[parameters]"
TEST_CASE("Released parameters keep their IDs, version hints and order; new ones come after them", "[parameters]")
{
    const auto file = juce::File(DSG_TEST_DATA_DIR).getChildFile("parameter-order.txt");
    const auto current = currentOrder();

    if (std::getenv("DSG_WRITE_PARAMETER_ORDER") != nullptr)
        REQUIRE(file.replaceWithText(current.joinIntoString("\n") + "\n"));

    juce::StringArray released;
    released.addLines(file.loadFileAsString());
    released.removeEmptyStrings();
    REQUIRE(released.size() > 100);
    REQUIRE(current.size() >= released.size());

    for (int i = 0; i < released.size(); ++i)
    {
        INFO("parameter " << i);
        REQUIRE(current[i] == released[i]);
    }
}
