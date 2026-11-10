#pragma once

#include "ui/Theme.h"

#include <juce_graphics/juce_graphics.h>

namespace dsg::ui
{

/** Procedural leopard print: no images, so no copyright questions and any size stays sharp. */
enum class LeopardVariant
{
    rosettes, // A: classic broken rings with tinted centres
    bold,     // B: larger, heavier rosettes, fewer of them
    fine      // C: small dense spots, for thin bands and frames
};

void drawLeopard(juce::Graphics& g, juce::Rectangle<float> area, LeopardVariant variant, const Theme& theme,
                 juce::uint32 seed = 17, float scale = 1.0f);

/** Knob styles. `value` is 0..1. All vector, no images. */
enum class KnobStyle
{
    ring,  // 1: solid body, pink value ring around it, pointer line
    ticks, // 2: skirted body, pink pointer dot, ticks that light up to the value
    glow   // 3: no body, thick glowing arc, value in the middle
};

void drawKnob(juce::Graphics& g, juce::Rectangle<float> bounds, float value, KnobStyle style, const Theme& theme,
              const juce::String& centreText = {});

enum class FootswitchStyle
{
    stomp, // 1: metal stomp switch on a hex nut
    pad    // 2: soft rubber pad
};

void drawFootswitch(juce::Graphics& g, juce::Rectangle<float> bounds, bool engaged, FootswitchStyle style,
                    const Theme& theme);

enum class LedStyle
{
    dot,  // 1: round LED with glow
    ring, // 2: lit ring
    bar   // 3: short pill
};

void drawLed(juce::Graphics& g, juce::Rectangle<float> bounds, bool on, LedStyle style, const Theme& theme);

} // namespace dsg::ui
