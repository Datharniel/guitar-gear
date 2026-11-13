#pragma once

#include "engine/GearLook.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <optional>
#include <vector>

namespace dsg
{

class Rig;

/** One line of the "Looks like" choices of an amp or cab slot. */
struct GearLookChoice
{
    juce::String label;
    std::optional<GearLook> look; // nothing: guess from the names
    bool ticked = false;
};

/**
    What a slot can look like: first "Guess from the name (<what the guess is>)", ticked while nothing
    is chosen, then every look of that kind (GearLook.h), the chosen one ticked.
*/
std::vector<GearLookChoice> gearLookChoicesFor(const Rig& rig, SlotKind kind, int slot);

/** Applies the choice at `index` of gearLookChoicesFor (out of range: nothing happens). */
void chooseGearLook(Rig& rig, SlotKind kind, int slot, int index);

/** A slot with no file has no look to choose (the choice belongs to the file in it). */
bool canChooseGearLook(const Rig& rig, SlotKind kind, int slot);

/**
    Adds the choices to a menu, with ids from `firstId` on (disabled for an empty slot). Returns how
    many ids it used: a result r in [firstId, firstId + count) is chooseGearLook(..., r - firstId).
*/
int addGearLookItems(juce::PopupMenu& menu, const Rig& rig, SlotKind kind, int slot, int firstId);

} // namespace dsg
