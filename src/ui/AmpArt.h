#pragma once

#include <juce_graphics/juce_graphics.h>

#include <optional>
#include <vector>

/**
    The amp head and the speaker cab, drawn in vector with procedural textures
    (our own design, not a copy of any product): black tolex with pink
    piping, chrome corners, a leather handle, a perforated metal grille with
    glowing valves behind it, a brushed rose-gold faceplate with the
    controls, a pilot lamp, the input jack and its cable; and a matching 4x12
    cab with woven grille cloth.
*/
namespace dsg::ui
{

struct AmpKnobInfo
{
    juce::String label;
    float value = 0.5f; // 0..1
};

struct AmpHeadLook
{
    juce::String title;                // the capture's name, engraved on the nameplate
    std::vector<AmpKnobInfo> knobs;    // gain, bass, middle, treble, level
    int channel = 0;                   // lit channel button (0..3 = A..D)
    std::vector<bool> channelLoaded;   // which channels have a capture
    bool normalise = true;             // the small toggle
    bool on = true;                    // valves glow, pilot lamp lit
    bool power = true;                 // the power switch (up = on)
    std::optional<juce::Point<float>> cableEnd; // where the input cable leaves the picture, along the floor (none: just below the head)
    int speakers = 0;                  // 0: a head. Otherwise a combo: the amp and this many speakers in one box
    int speakerInches = 12;            // the combo's speakers: 10 or 12
};

/** Where the controls of the amp head sit, for drawing and for the mouse. */
struct AmpHeadParts
{
    juce::Rectangle<float> body, grille, faceplate;
    juce::Rectangle<float> cloth;      // combos: the speakers' grille cloth (a head has the valve grille instead)
    juce::Rectangle<float> screen;     // the glass screen on the panel, above the channel buttons: the capture's name
    std::vector<juce::Point<float>> knobs;
    float knobRadius = 0.0f;
    std::vector<juce::Rectangle<float>> channels; // A..D buttons
    juce::Point<float> normalise, power;
    float toggleSize = 0.0f;
};

/** `speakers` 0: a head; otherwise a combo with that many speakers. */
AmpHeadParts ampHeadParts(juce::Rectangle<float> bounds, size_t knobCount, int speakers = 0);

/** The amp (a head, or a combo when look.speakers is not 0): a box with real depth, seen a little from above. */
void drawAmpHead(juce::Graphics& g, juce::Rectangle<float> bounds, const AmpHeadLook& look);

/**
    The screen of an amp or cab slot, set into a panel: black glass with the slot's letter, the name of
    what is in it and a smaller line under it, glowing in `colour`.
*/
void drawSlotScreen(juce::Graphics& g, juce::Rectangle<float> area, const juce::String& letter, const juce::String& name, const juce::String& detail,
                    juce::Colour colour, juce::Colour detailColour, bool highlighted);

/** Width over height of the amp's bounds: a head, or a combo by its speakers. */
float ampAspect(int speakers, int inches);

struct CabLook
{
    juce::String title; // the IR's name (not drawn: the badge shows the size)
    bool on = true;
    int speakers = 4;   // 1, 2 or 4
    int inches = 12;    // 10 or 12
};

void drawSpeakerCab(juce::Graphics& g, juce::Rectangle<float> bounds, const CabLook& look);

/** Width over height of a cab's bounds, and its height next to a 4x12 (1 = as tall). */
float cabAspect(int speakers, int inches);
float cabScale(int speakers, int inches);

/** Where a cab of that size stands inside `room` (the place of a 4x12): on its floor, centred. */
juce::Rectangle<float> cabBounds(juce::Rectangle<float> room, int speakers, int inches);

/** Black tolex (vinyl with a pebbled grain), cached per size. */
juce::Image tolexSurface(int width, int height, juce::uint32 seed);

/** A pedalboard: an aluminium frame with slatted rails, for the pedals to sit on. */
void drawPedalboard(juce::Graphics& g, juce::Rectangle<float> bounds);

/** A screwed-on brushed rose-gold plate with a drop shadow (the amp's faceplate material). */
void drawRoseGoldPlate(juce::Graphics& g, juce::Rectangle<float> bounds, juce::uint32 seed);

/** Dark ink for labels printed on the rose-gold plate. */
juce::Colour plateInk();

/** A label printed on the rose-gold plate, centred on `centre`. */
void drawPlateLabel(juce::Graphics& g, const juce::String& text, juce::Point<float> centre, float height);

/**
    The room the gear stands in: a dark stage with a pink haze from above, a
    faint geometric sigil of our own behind the gear and a floor line. Light
    theme: a pale studio wall with the same haze.
*/
void drawStage(juce::Graphics& g, juce::Rectangle<float> bounds, float floorY, juce::uint32 seed);

/** Our sigil: thin concentric rings, a diamond, crossing lines and dots. */
void drawSigil(juce::Graphics& g, juce::Point<float> centre, float radius, juce::Colour colour);

} // namespace dsg::ui
