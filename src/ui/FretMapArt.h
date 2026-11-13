#pragma once

#include "engine/FretTheory.h"

#include <juce_graphics/juce_graphics.h>

#include <optional>
#include <vector>

/**
    Drawing for the FretMap page (milestone 13): the neck (dark wood with its grain, nickel frets,
    pearl inlays, a bone nut, strings of real gauges, the wound ones with their windings), the notes
    as glowing LEDs, small chord charts, and the FretMap symbol for the page key. Our own designs.
*/
namespace dsg::ui
{

/** The colours of the interval families (root, 3rd, 5th, 7th, the rest): the plugin's pink, amber, violet, ice blue and silver. */
juce::Colour familyColour(fret::Family family);

/** Where everything is on the neck: shared by the drawing and the mouse. String 0 (the lowest) is at the bottom. */
struct NeckGeometry
{
    NeckGeometry() = default;
    NeckGeometry(juce::Rectangle<float> area, int numStrings, int numFrets, bool leftHanded);

    juce::Rectangle<float> area;
    int strings = 6, frets = 22;
    bool leftHanded = false;
    float boardTop = 0.0f, boardBottom = 0.0f, gap = 30.0f;
    float nutX = 0.0f;      // the nut's playing edge, before mirroring
    float labelRight = 0.0f; // the string names end here, before mirroring
    std::vector<float> wires; // fret wire x, before mirroring; wires[0] is the nut

    float mirror(float x) const { return leftHanded ? area.getX() + area.getRight() - x : x; }
    float stringY(int string) const { return boardBottom - 12.0f - (float) string * gap; }
    float wireX(int fret) const { return mirror(wires[(size_t) fret]); }

    /** The centre of a note: in the middle of its fret, or before the nut for an open string. */
    juce::Point<float> noteCentre(int string, int fret) const;

    float dotRadius() const { return std::min(12.0f, gap * 0.5f - 1.5f); }
    juce::Rectangle<float> board() const;

    /** The string and fret under a point (fret 0 before the nut), if any. */
    std::optional<fret::FretPosition> hit(juce::Point<float> p) const;
};

/** The neck that never changes while a tuning and fret count stay: wood, binding, frets, inlays, nut, strings, names and fret numbers. */
void drawNeck(juce::Graphics& g, const NeckGeometry& geometry, const fret::Tuning& tuning, fret::Accidentals accidentals);

/**
    A note as an LED set in the board: a lens with a hot core and a glow when lit (`dim`: off, only
    tinted), the root brighter with a ring. `emphasis` > 0 pops it (played or the practice note).
*/
void drawNoteLed(juce::Graphics& g, juce::Point<float> centre, float radius, juce::Colour colour, const juce::String& label, bool dim, bool root,
                 float emphasis);

/** The FretMap symbol: a small slice of neck with two frets and a dot. `lit` glows the dot. */
void drawFretMapSymbol(juce::Graphics& g, juce::Rectangle<float> area, bool lit);

/**
    A small chord chart: strings across (lowest on the left, or right when left-handed), frets down,
    × and ○ above, dots in the interval colours with finger numbers, and the barre.
*/
void drawChordChart(juce::Graphics& g, juce::Rectangle<float> area, const std::vector<int>& frets, const fret::Tuning& tuning, const std::array<int, 12>& intervals,
                    const fret::Fingering& fingering, bool leftHanded, juce::Colour ink);

} // namespace dsg::ui
