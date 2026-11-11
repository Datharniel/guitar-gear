#pragma once

#include "ui/Theme.h"

#include <juce_graphics/juce_graphics.h>

namespace dsg::ui
{

/**
    Procedural leopard print: no images (no copyright questions, sharp at any size).
    Rosettes are irregular, often open "C" shapes of 3-6 dark spots around a
    darker centre, packed with natural spacing, with small solid spots between.
*/
enum class LeopardVariant
{
    classic, // A: medium rosettes, mostly open
    dense,   // B: smaller rosettes packed tighter, more small spots
    large    // C: big chunky rosettes, fewer of them
};

void drawLeopard(juce::Graphics& g, juce::Rectangle<float> area, LeopardVariant variant, const Theme& theme,
                 juce::uint32 seed = 17, float scale = 1.0f);

/**
    The chosen knob (design sheet 1, style 2 + glow from style 3): fluted amp knob
    with a brushed metal cap and pointer, a 0-10 scale whose ticks light up in
    pink with a glow, and a thin glowing value arc. `value` is 0..1.
    Numbers are drawn when `showScale` is true and the knob is large enough.
*/
void drawKnob(juce::Graphics& g, juce::Rectangle<float> bounds, float value, const Theme& theme, bool showScale = true);

/** Metal stomp switch on a faceted hex nut (design sheet 1, style 1, refined). */
void drawFootswitch(juce::Graphics& g, juce::Rectangle<float> bounds, bool engaged, const Theme& theme);

/**
    A page panel (card): the theme's surface with a soft shadow, a lit top edge,
    a fine outline and, when given, a title with a pink tab in front of it and a
    fading rule under it.
*/
void drawPanel(juce::Graphics& g, juce::Rectangle<float> area, const juce::String& title = {}, float corner = 12.0f);

/** Round LED in a chrome bezel, glowing pink when on (design sheet 1, style 1). */
void drawLed(juce::Graphics& g, juce::Rectangle<float> bounds, bool on, const Theme& theme);

} // namespace dsg::ui
