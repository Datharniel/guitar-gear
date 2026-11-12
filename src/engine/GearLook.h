#pragma once

#include "engine/SlotLoader.h"

#include <juce_core/juce_core.h>

#include <optional>
#include <vector>

namespace dsg
{

/** The speakers of a cab (or of a combo amp): how many and how big. Only how the gear is drawn; the sound is the file's. */
enum class CabShape
{
    fourTwelve,
    twoTwelve,
    oneTwelve,
    fourTen,
    twoTen,
    oneTen
};

/**
    How an amp or a cab slot is drawn on the stage. Cabs: their speakers. Amps: a head (on its own) or a
    combo (the amp and its speakers in one box). Guessed from the file's and the TONE3000 tone's names
    (guessGearLook) unless the player chose one, which the preset keeps (SlotFile::look).
*/
struct GearLook
{
    bool combo = false;                       // amps only
    CabShape speakers = CabShape::fourTwelve; // cabs, and combos

    bool operator==(const GearLook&) const = default;

    int speakerCount() const noexcept;
    int speakerInches() const noexcept;
};

/** "4x12" for a cab; "head" or "combo 2x12" for an amp. What presets store. */
juce::String gearLookToText(const GearLook& look, SlotKind kind);
std::optional<GearLook> gearLookFromText(const juce::String& text, SlotKind kind);

/** For menus: "4x12 cabinet", "Head", "Combo 1x12". */
juce::String gearLookLabel(const GearLook& look, SlotKind kind);

/** The choices offered for a kind of slot (amps: head and combos; cabs: the six cabinets). */
std::vector<GearLook> gearLookChoices(SlotKind kind);

/**
    A guess from names: the file name, the TONE3000 tone and model names, joined. Explicit sizes win
    ("4x12", "2 x 10", "412", "212 cab"), then well-known amps (Twin 2x12, Deluxe 1x12, AC30 2x12,
    Princeton 1x10, Bassman 4x10...). Amps are combos when a name says "combo", is a known combo, or
    the capture includes its cab (`capturedWithCab`, TONE3000 "amp + cab") with a combo-sized speaker
    count; otherwise a head. Cabs with no hint are 4x12.
*/
GearLook guessGearLook(SlotKind kind, const juce::String& names, bool capturedWithCab = false);

} // namespace dsg
