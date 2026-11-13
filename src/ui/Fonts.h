#pragma once

#include <juce_graphics/juce_graphics.h>

namespace dsg::ui
{

enum class Weight
{
    regular,
    medium,
    semibold,
    bold
};

/** Inter (SIL OFL 1.1), embedded in the plugin. `kerning` adds letter spacing (0.1 = 10% of the height). */
juce::Font font(float height, Weight weight = Weight::regular, float kerning = 0.0f);

/** Metal Mania (SIL OFL 1.1), embedded in the plugin: for our name only (the header, the amp and cab badges, the amp panel). */
juce::Font logoFont(float height, float kerning = 0.0f);

} // namespace dsg::ui
