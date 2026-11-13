#include "plugin/GearLookMenu.h"

#include "plugin/PluginProcessor.h"
#include "plugin/Rig.h"

namespace dsg
{

std::vector<GearLookChoice> gearLookChoicesFor(const Rig& rig, SlotKind kind, int slot)
{
    const bool chosen = rig.isSlotLookChosen(kind, slot);
    const auto current = rig.getSlotLook(kind, slot);
    std::vector<GearLookChoice> choices;
    choices.push_back({ "Guess from the name (" + gearLookLabel(rig.guessSlotLook(kind, slot), kind) + ")", std::nullopt, ! chosen });

    for (const auto& look : gearLookChoices(kind))
        choices.push_back({ gearLookLabel(look, kind), look, chosen && look == current });

    return choices;
}

void chooseGearLook(Rig& rig, SlotKind kind, int slot, int index)
{
    const auto choices = gearLookChoicesFor(rig, kind, slot);

    if (index >= 0 && index < (int) choices.size())
        rig.setSlotLook(kind, slot, choices[(size_t) index].look);
}

bool canChooseGearLook(const Rig& rig, SlotKind kind, int slot)
{
    return rig.hasSlotFile(kind, slot);
}

int addGearLookItems(juce::PopupMenu& menu, const Rig& rig, SlotKind kind, int slot, int firstId)
{
    const auto choices = gearLookChoicesFor(rig, kind, slot);
    const bool enabled = canChooseGearLook(rig, kind, slot);

    for (size_t i = 0; i < choices.size(); ++i)
    {
        menu.addItem(firstId + (int) i, choices[i].label, enabled, enabled && choices[i].ticked);

        if (i == 0)
            menu.addSeparator();
    }

    return (int) choices.size();
}

} // namespace dsg
