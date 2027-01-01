#include "engine/Pedalboard.h"

namespace dsg
{

//==============================================================================
BoardLayout BoardLayout::defaultLayout()
{
    return {};
}

BoardLayout BoardLayout::allPedals()
{
    BoardLayout layout;

    for (auto type : { PedalType::dropTune, PedalType::wah, PedalType::envelopeFilter, PedalType::optoFilter, PedalType::attackDecay, PedalType::capture, PedalType::pitchShifter, PedalType::octaver, PedalType::compressor, PedalType::fuzz, PedalType::distortion,
                       PedalType::overdrive, PedalType::transparentDrive, PedalType::boost, PedalType::gate })
        layout.place(type, PedalZone::pre, numPedalUnits);

    for (auto type : { PedalType::volume, PedalType::graphicEq, PedalType::doubler, PedalType::chorus, PedalType::phaser,
                       PedalType::flanger, PedalType::vibrato, PedalType::tremolo, PedalType::tapeDelay, PedalType::analogDelay,
                       PedalType::digitalDelay, PedalType::reverb, PedalType::space, PedalType::looper })
        layout.place(type, PedalZone::post, numPedalUnits);

    return layout;
}

std::optional<PedalUnit> BoardLayout::freeCopy(PedalType type) const noexcept
{
    for (int copy = 0; copy < describe(type).maxCopies; ++copy)
        if (! contains({ type, copy }))
            return PedalUnit { type, copy };

    return std::nullopt;
}

int BoardLayout::countOf(PedalType type) const noexcept
{
    int count = 0;

    for (int copy = 0; copy < maxPedalCopies; ++copy)
        if (contains({ type, copy }))
            ++count;

    return count;
}

void BoardLayout::place(PedalUnit unit, PedalZone zone, int position) noexcept
{
    if (unitExists(unit))
        dark::BoardLayout::place(unit.index(), zone, position);
}

juce::var BoardLayout::toVar() const
{
    const auto names = [](std::span<const std::int8_t> list)
    {
        juce::Array<juce::var> result;

        for (auto u : list)
            result.add(unitInfo(PedalUnit::fromIndex(u)).key);

        return juce::var(result);
    };

    auto object = std::make_unique<juce::DynamicObject>();
    object->setProperty("pre", names(zone(PedalZone::pre)));
    object->setProperty("post", names(zone(PedalZone::post)));
    return juce::var(object.release());
}

BoardLayout BoardLayout::fromVar(const juce::var& value)
{
    if (value.getDynamicObject() == nullptr) // also catches arrays (older presets stored [])
        return defaultLayout();

    BoardLayout layout;

    for (auto zone : { PedalZone::pre, PedalZone::post })
    {
        const auto* list = value.getProperty(zone == PedalZone::pre ? "pre" : "post", {}).getArray();

        if (list == nullptr)
            continue;

        for (const auto& item : *list)
            if (const auto unit = pedalUnitFromKey(item.toString()); unit && ! layout.contains(*unit))
                layout.place(*unit, zone, numPedalUnits);
    }

    return layout;
}

//==============================================================================
Pedalboard::Settings Pedalboard::Settings::defaults()
{
    Settings settings;

    for (int u = 0; u < numPedalUnits; ++u)
    {
        const auto& pedal = describe(PedalUnit::fromIndex(u).type);

        for (size_t k = 0; k < pedal.parameters.size(); ++k)
            settings.values[(size_t) u][k] = pedal.parameters[k].defaultValue;
    }

    settings.on[(size_t) PedalType::looper] = true; // the looper is on whenever it is on the board

    return settings;
}

bool Pedalboard::Settings::set(const juce::String& parameterId, float plainValue)
{
    const auto ref = findPedalParameter(parameterId);

    if (! ref)
        return false;

    const auto u = (size_t) ref->unit.index();

    if (ref->control < 0)
        on[u] = plainValue > 0.5f;
    else
        values[u][(size_t) ref->control] = plainValue;

    return true;
}

//==============================================================================
Pedalboard::Pedalboard()
    : dark::Pedalboard(
          numPedalUnits,
          [](int u)
          {
              const auto unit = PedalUnit::fromIndex(u);
              return unitExists(unit) ? createPedal(unit.type) : nullptr;
          },
          BoardLayout::allPedals()),
      layout(BoardLayout::allPedals())
{
}

void Pedalboard::setLayout(const BoardLayout& newLayout)
{
    layout = newLayout;
    dark::Pedalboard::setLayout(newLayout);
}

} // namespace dsg
