#pragma once

#include <juce_graphics/juce_graphics.h>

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
};

/** Where the controls of the amp head sit, for drawing and for the mouse. */
struct AmpHeadParts
{
    juce::Rectangle<float> body, grille, faceplate;
    std::vector<juce::Point<float>> knobs;
    float knobRadius = 0.0f;
    std::vector<juce::Rectangle<float>> channels; // A..D buttons
    juce::Point<float> normalise;
    float toggleSize = 0.0f;
};

AmpHeadParts ampHeadParts(juce::Rectangle<float> bounds, size_t knobCount);
void drawAmpHead(juce::Graphics& g, juce::Rectangle<float> bounds, const AmpHeadLook& look);

struct CabLook
{
    juce::String title; // the IR's name, on the badge plate
    bool on = true;
};

void drawSpeakerCab(juce::Graphics& g, juce::Rectangle<float> bounds, const CabLook& look);

/** Black tolex (vinyl with a pebbled grain), cached per size. */
juce::Image tolexSurface(int width, int height, juce::uint32 seed);

/** A pedalboard: an aluminium frame with slatted rails, for the pedals to sit on. */
void drawPedalboard(juce::Graphics& g, juce::Rectangle<float> bounds);

/** A patch cable between two jacks (a short sagging cable with right-angle plugs). */
void drawPatchCable(juce::Graphics& g, juce::Point<float> from, juce::Point<float> to, juce::Colour colour);

} // namespace dsg::ui
