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
    The knob stands on the panel and is seen a little from above: its fluted
    wall shows below its top, and it casts a long shadow down and to the right,
    past `bounds`. The body is traced once per size (Rendered.h) and cached;
    only the scale and the pointer are drawn live.
*/
void drawKnob(juce::Graphics& g, juce::Rectangle<float> bounds, float value, const Theme& theme, bool showScale = true);

/**
    A key you press: a cap standing off the panel, seen like everything else from the
    front and a little from above, so its front wall shows under its top; lit
    from the top left (a bevel all round: light above and left, shade below and
    right) with a shadow down and to the right. Pressed, it sinks most of its height.
*/
struct KeycapLook
{
    juce::Colour colour;        // the cap
    float corner = 7.0f;
    float height = 3.5f;        // how far it stands off the panel
    bool pressed = false;
    bool hover = false;
    bool enabled = true;
    bool darkPanel = true;      // what it stands on (the shadow is fainter on a light panel)
    juce::Colour glow {};       // a lit key: its light on the panel and a glossy top (transparent: not lit)
    juce::Colour rim {};        // a coloured line round the top (transparent: a dark edge)
};

/** Draws the key in `bounds` and returns its top face, where the legend goes. */
juce::Rectangle<float> drawKeycap(juce::Graphics& g, juce::Rectangle<float> bounds, const KeycapLook& look);

/** Metal stomp switch on a faceted hex nut (design sheet 1, style 1, refined). */
void drawFootswitch(juce::Graphics& g, juce::Rectangle<float> bounds, bool engaged, const Theme& theme);

/**
    A page panel (card): the theme's surface with a soft shadow, a lit top edge,
    a fine outline and, when given, a title with a pink tab in front of it and a
    fading rule under it.
*/
void drawPanel(juce::Graphics& g, juce::Rectangle<float> area, const juce::String& title = {}, float corner = 12.0f);

/** A slotted screw head in its countersink (rack or panel screw), lit from the top left. `seed` turns the slot. */
void drawScrew(juce::Graphics& g, juce::Point<float> centre, float radius, juce::uint32 seed);

/**
    A pocket milled into a panel: a darker floor, the shadow of its top and left
    walls, and light catching its bottom lip. Lists, fields and trays sit in one.
    Follows the current theme; `hardware` keeps it dark (rack panels, the drum machine).
*/
void drawRecess(juce::Graphics& g, juce::Rectangle<float> area, float corner, bool hardware = false);

/**
    A soft shadow under a raised part (a panel, a key, a pad), falling down and to
    the right as the light comes from the top left. `height` is how far the part
    stands off the surface, in pixels; `strength` 0..1.
*/
void drawCastShadow(juce::Graphics& g, juce::Rectangle<float> part, float corner, float height, float strength);

/**
    The chassis everything is mounted on: powder-coated steel with a fine speckle
    (black in the dark theme, off-white in the light one). Cached as a tile.
*/
void drawPowderCoat(juce::Graphics& g, juce::Rectangle<float> area, const Theme& theme);

/**
    A 1/4" jack socket seen from the front: a serrated washer, a chrome hex nut
    with each facet lit on its own, the threaded sleeve and the dark bore with a
    glint on its contact.
*/
void drawJackSocket(juce::Graphics& g, juce::Point<float> centre, float radius);

/**
    A hardware screen: black glass set in a bezel, faint LCD pixel rows and a
    reflection across the top half. The same in both themes (it is hardware).
    The tuner, the Copycat and Alley screens and the MIDI monitor use it.
*/
void drawGlassScreen(juce::Graphics& g, juce::Rectangle<float> area, float corner, bool pixelRows = true);

/** Text glowing on a glass screen (a soft halo, then the text). */
void drawScreenText(juce::Graphics& g, const juce::String& text, juce::Rectangle<float> area, juce::Justification justification,
                    juce::Colour colour, bool glow = true);

/** Round LED in a chrome bezel, glowing pink when on (design sheet 1, style 1). */
void drawLed(juce::Graphics& g, juce::Rectangle<float> bounds, bool on, const Theme& theme);

} // namespace dsg::ui
