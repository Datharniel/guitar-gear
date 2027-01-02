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
    tiptoe,   // Tiptoe
    litter,   // Litter (octaver, milestone 7)
    yowl,     // Yowl (pitch shifter, milestone 7)
    copycat,  // Copycat (NAM capture, milestone 7)
    alley,    // Alley (Space: a room IR, milestone 7)
    sphinx,   // Sphinx (transparent overdrive, milestone 14)
    pocketWatch, // Old Tom (analog delay)
    fangs,    // Snarl (envelope filter)
    meow,     // Meow (opto envelope filter)
    eyes,     // Stalk (attack and decay swells)
    slink,    // Slink (drop tune)
    shadow    // Shadow (stereo doubler)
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

/** An on/off switch: a bat toggle switch, up = on. Its printed name never changes (choices go on a display). */
struct PedalToggleInfo
{
    juce::String label;       // "PAN"
    int position = 0;         // 0 = up, 1 = middle (3 positions) or down, 2 = down
    int positions = 2;
};

/**
    A choice (mode, sync, wave...): a small glass screen shows it, its name is printed above, and two
    push buttons beside it step through the choices. Printed paint never changes; only a screen can.
*/
struct PedalDisplayInfo
{
    juce::String label; // "SYNC"
    juce::String text;  // "1/4 D", as the screen shows it
};

enum class PedalForm
{
    stomp,     // a stompbox
    expression // a treadle pedal (wah, volume)
};

struct PedalLook
{
    juce::String name;      // printed under the switch, e.g. "PURR"
    PedalIcon icon = PedalIcon::catHead;
    PedalFinish finish;
    std::vector<PedalKnobInfo> knobs;     // 1 to 4 drawn on the face
    std::vector<PedalToggleInfo> toggles; // 0 to 2
    std::vector<PedalDisplayInfo> displays; // 0 or 1
    std::vector<PedalKnobInfo> sliders;   // faders instead of knobs (graphic EQ)
    PedalForm form = PedalForm::stomp;
    float treadle = 0.5f;                 // expression pedals: 0 = heel down, 1 = toe down
    bool on = false;
    std::vector<juce::String> buttons;    // small push buttons in place of the icon (the looper: Stop, Undo, Clear)
    bool stompDown = false;               // the footswitch is held down (it springs back; the LED shows on and off)
    int pressedButton = -1;               // the push button held down, or -1
    int pressedStep = -1;                 // the display step button held down (display * 2 + 1 for next), or -1
};

/** Where each control of a pedal sits, for drawing and for the mouse. */
struct PedalParts
{
    struct Knob
    {
        juce::Point<float> centre;
        float radius = 0.0f; // the skirt; the glowing scale reaches radius / 0.735
        bool labelAbove = true;
    };

    juce::Rectangle<float> face;
    juce::Rectangle<float> treadle; // expression pedals only
    std::vector<Knob> knobs;        // one per look.knobs
    std::vector<juce::Point<float>> toggles;
    float toggleSize = 0.0f;
    std::vector<juce::Rectangle<float>> sliders; // one per look.sliders
    juce::Point<float> stomp;
    float stompRadius = 0.0f;
    std::vector<juce::Point<float>> buttons; // one per look.buttons
    float buttonRadius = 0.0f;

    struct Display
    {
        juce::Rectangle<float> screen;
        juce::Point<float> previous, next; // the push buttons
    };

    std::vector<Display> displays; // one per look.displays
    float displayButtonRadius = 0.0f;
};

PedalParts pedalParts(juce::Rectangle<float> bounds, const PedalLook& look);

/** The enclosure's face area inside `bounds` (the rest is depth and shadow room). */
juce::Rectangle<float> pedalFace(juce::Rectangle<float> bounds);

/** A whole pedal. `bounds` has room for the shadow; keep it about 0.62 wide for 1 high. */
void drawPedal(juce::Graphics& g, juce::Rectangle<float> bounds, const PedalLook& look);

/** A black knurled pedal knob with a white pointer dot. `value` 0..1. */
void drawPedalKnob(juce::Graphics& g, juce::Point<float> centre, float radius, float value);

/** A small black rubber push button on a chrome bezel. */
void drawPushButton(juce::Graphics& g, juce::Point<float> centre, float radius, bool pressed = false);

/** Chrome stomp switch on a hex nut, seen from above. */
void drawStompSwitch(juce::Graphics& g, juce::Point<float> centre, float radius, bool pressed);

/** A bat toggle switch on a small nut, seen from above. `position` 0..positions-1, top to bottom. */
void drawToggleSwitch(juce::Graphics& g, juce::Point<float> centre, float size, int position, int positions);

/** A fader in a slot; `value` 0..1 bottom to top. */
void drawFader(juce::Graphics& g, juce::Rectangle<float> slot, float value, juce::Colour ink);

/** A small jewel LED in a chrome ring; pink glow when on. */
void drawJewelLed(juce::Graphics& g, juce::Point<float> centre, float radius, bool on, juce::Colour glow);

/** The brush-stroke icon of a pedal. */
void drawPedalIcon(juce::Graphics& g, juce::Rectangle<float> area, PedalIcon icon, juce::Colour ink, juce::Colour paint,
                   juce::uint32 seed);

/** Painted metal: base colour, mottling, grain, scratches and edge wear. Cached per size and seed. */
juce::Image paintedSurface(int width, int height, juce::Colour paint, float wear, juce::uint32 seed);

} // namespace dsg::ui
