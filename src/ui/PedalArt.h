#pragma once

#include <juce_graphics/juce_graphics.h>

#include <vector>

/**
    Realistic pedals, drawn in vector with procedural textures (no images):
    a painted, worn enclosure with depth and a cast shadow, black knurled
    knobs, a chrome stomp switch on a hex nut, a jewel LED, screen-printed
    labels and a brush-stroke icon. Our own designs and names; the finish
    level follows the player's references (10 Nov 2026), not their looks.
*/
namespace dsg::ui
{

enum class PedalIcon
{
    catHead,  // Purr Drive
    claw,     // Claw
    paw,      // Velvet Paw
    hairball, // Hairball
    pounce,   // Pounce Boost
    prowl,    // Prowl Wah
    hush,     // Hush
    mane,     // Pride Chorus
    rosette,  // Rosette
    whiskers, // Whisker
    tail,     // Tail Swish
    nine,     // Nine Lives
    echo,     // Echo Den
    tape,     // Scratch Tape
    sun,      // Savanna
    stripes,  // Stripes
    tiptoe    // Tiptoe
};

struct PedalFinish
{
    juce::Colour paint;  // enclosure colour
    juce::Colour ink;    // labels and icon
    float wear = 0.5f;   // 0 = new, 1 = road-worn
    juce::uint32 seed = 1;
};

struct PedalKnobInfo
{
    juce::String label;
    float value = 0.5f; // 0..1
};

struct PedalLook
{
    juce::String name;      // printed under the switch, e.g. "PURR"
    PedalIcon icon = PedalIcon::catHead;
    PedalFinish finish;
    std::vector<PedalKnobInfo> knobs; // 1 to 4 drawn on the face
    bool on = false;
};

/** The enclosure's face area inside `bounds` (the rest is depth and shadow room). */
juce::Rectangle<float> pedalFace(juce::Rectangle<float> bounds);

/** A whole pedal. `bounds` has room for the shadow; keep it about 0.62 wide for 1 high. */
void drawPedal(juce::Graphics& g, juce::Rectangle<float> bounds, const PedalLook& look);

/** A black knurled pedal knob with a white pointer dot. `value` 0..1. */
void drawPedalKnob(juce::Graphics& g, juce::Point<float> centre, float radius, float value);

/** Chrome stomp switch on a hex nut, seen from above. */
void drawStompSwitch(juce::Graphics& g, juce::Point<float> centre, float radius, bool pressed);

/** A small jewel LED in a chrome ring; pink glow when on. */
void drawJewelLed(juce::Graphics& g, juce::Point<float> centre, float radius, bool on, juce::Colour glow);

/** The brush-stroke icon of a pedal. */
void drawPedalIcon(juce::Graphics& g, juce::Rectangle<float> area, PedalIcon icon, juce::Colour ink, juce::Colour paint,
                   juce::uint32 seed);

/** Painted metal: base colour, mottling, grain, scratches and edge wear. Cached per size and seed. */
juce::Image paintedSurface(int width, int height, juce::Colour paint, float wear, juce::uint32 seed);

} // namespace dsg::ui
