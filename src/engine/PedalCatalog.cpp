#include "engine/PedalCatalog.h"

#include "engine/CapturePedal.h"
#include "engine/SpacePedal.h"

#include "dsp/pedals/Pedals.h"

#include <map>

namespace dsg
{

namespace
{
using Spec = PedalParameterSpec;
using Kind = Spec::Kind;
using Unit = Spec::Unit;

// The shared pedals' controls are in dark-common (dark/pedals/PedalCatalog.cpp); Copycat's and Alley's stay here.
constexpr Spec decibels(const char* id, const char* name, float minimum, float maximum, float defaultValue)
{
    return { id, name, Kind::number, Unit::decibels, minimum, maximum, defaultValue, 0.1f, -1.0f, {} };
}

constexpr Spec percent(const char* id, const char* name, float defaultValue, float maximum = 100.0f)
{
    return { id, name, Kind::number, Unit::percent, 0.0f, maximum, defaultValue, 1.0f, -1.0f, {} };
}

constexpr Spec capture[] {
    decibels("cap_gain", "Gain", -24.0f, 24.0f, 0.0f),
    decibels("cap_level", "Level", -24.0f, 24.0f, 0.0f),
};

constexpr Spec space[] {
    percent("space_mix", "Mix", 30.0f),
    decibels("space_level", "Level", -24.0f, 12.0f, 0.0f),
};

/**
    A pedal from dark-common: its names, switch, controls and factory are there (Dark Prowler's, shared); its
    place in this app (type, zone, version hint, copies) is here.
*/
PedalDescriptor shared(PedalType type, const char* key, PedalZone zone, int versionHint = 2, int maxCopies = 3)
{
    const auto* info = dark::pedals::find(key);
    jassert(info != nullptr); // the dark-common tests list every shared key
    return { type, info->key, info->typeName, info->displayName, info->onId, zone, info->parameters, versionHint, maxCopies };
}

/** Built on first use (it reads dark-common's tables, which another file initialises). */
const std::array<PedalDescriptor, numPedalTypes>& catalogTable()
{
    static const std::array<PedalDescriptor, numPedalTypes> table { {
        shared(PedalType::compressor, "compressor", PedalZone::pre),
        shared(PedalType::boost, "boost", PedalZone::pre),
        shared(PedalType::overdrive, "overdrive", PedalZone::pre),
        shared(PedalType::distortion, "distortion", PedalZone::pre),
        shared(PedalType::fuzz, "fuzz", PedalZone::pre),
        shared(PedalType::wah, "wah", PedalZone::pre),
        shared(PedalType::gate, "gate", PedalZone::pre),
        shared(PedalType::chorus, "chorus", PedalZone::post),
        shared(PedalType::phaser, "phaser", PedalZone::post),
        shared(PedalType::flanger, "flanger", PedalZone::post),
        shared(PedalType::tremolo, "tremolo", PedalZone::post),
        shared(PedalType::vibrato, "vibrato", PedalZone::post),
        shared(PedalType::digitalDelay, "digitalDelay", PedalZone::post),
        shared(PedalType::tapeDelay, "tapeDelay", PedalZone::post),
        shared(PedalType::reverb, "reverb", PedalZone::post),
        shared(PedalType::graphicEq, "graphicEq", PedalZone::post),
        shared(PedalType::volume, "volume", PedalZone::post),
        shared(PedalType::octaver, "octaver", PedalZone::pre, 3),
        shared(PedalType::pitchShifter, "pitchShifter", PedalZone::pre, 3),
        { PedalType::capture, "capture", "NAM Capture", "Copycat", "cap_on", PedalZone::pre, capture, 3 },
        { PedalType::space, "space", "Space", "Alley", "space_on", PedalZone::post, space, 3 },
        shared(PedalType::looper, "looper", PedalZone::post, looperVersionHint, 1),
        shared(PedalType::transparentDrive, "transparentDrive", PedalZone::pre, milestone14VersionHint),
        shared(PedalType::analogDelay, "analogDelay", PedalZone::post, milestone14VersionHint),
        shared(PedalType::envelopeFilter, "envelopeFilter", PedalZone::pre, milestone14VersionHint),
        shared(PedalType::optoFilter, "optoFilter", PedalZone::pre, milestone14VersionHint),
        shared(PedalType::attackDecay, "attackDecay", PedalZone::pre, milestone14VersionHint),
        shared(PedalType::dropTune, "dropTune", PedalZone::pre, newestVersionHint, 1),
        shared(PedalType::doubler, "doubler", PedalZone::post, newestVersionHint, 1),
    } };

    return table;
}
} // namespace

const std::array<PedalDescriptor, numPedalTypes>& pedalCatalog()
{
    return catalogTable();
}

std::optional<PedalType> pedalTypeFromKey(const juce::String& key)
{
    for (const auto& descriptor : pedalCatalog())
        if (key == descriptor.key)
            return descriptor.type;

    return std::nullopt;
}

std::unique_ptr<Pedal> createPedal(PedalType type)
{
    switch (type)
    {
        case PedalType::compressor: return pedals::makeCompressor();
        case PedalType::boost: return pedals::makeBoost();
        case PedalType::overdrive: return pedals::makeOverdrive();
        case PedalType::distortion: return pedals::makeDistortion();
        case PedalType::fuzz: return pedals::makeFuzz();
        case PedalType::wah: return pedals::makeWah();
        case PedalType::gate: return pedals::makeGate();
        case PedalType::chorus: return pedals::makeChorus();
        case PedalType::phaser: return pedals::makePhaser();
        case PedalType::flanger: return pedals::makeFlanger();
        case PedalType::tremolo: return pedals::makeTremolo();
        case PedalType::vibrato: return pedals::makeVibrato();
        case PedalType::digitalDelay: return pedals::makeDigitalDelay();
        case PedalType::tapeDelay: return pedals::makeTapeDelay();
        case PedalType::reverb: return pedals::makeReverb();
        case PedalType::graphicEq: return pedals::makeGraphicEq();
        case PedalType::volume: return pedals::makeVolume();
        case PedalType::octaver: return pedals::makeOctaver();
        case PedalType::pitchShifter: return pedals::makePitchShifter();
        case PedalType::capture: return makeCapturePedal();
        case PedalType::space: return makeSpacePedal();
        case PedalType::looper: return pedals::makeLooper();
        case PedalType::transparentDrive: return pedals::makeTransparentDrive();
        case PedalType::analogDelay: return pedals::makeAnalogDelay();
        case PedalType::envelopeFilter: return pedals::makeEnvelopeFilter();
        case PedalType::optoFilter: return pedals::makeOptoFilter();
        case PedalType::attackDecay: return pedals::makeAttackDecay();
        case PedalType::dropTune: return pedals::makeDropTune();
        case PedalType::doubler: return pedals::makeDoubler();
    }

    return nullptr;
}

//==============================================================================
juce::String copyParameterId(const char* baseId, int copy)
{
    return copy == 0 ? juce::String(baseId) : juce::String(baseId) + "_" + juce::String(copy + 1);
}

namespace
{
const std::array<PedalUnitInfo, numPedalUnits>& unitTable()
{
    static const auto table = []
    {
        std::array<PedalUnitInfo, numPedalUnits> result;

        for (int i = 0; i < numPedalUnits; ++i)
        {
            const auto unit = PedalUnit::fromIndex(i);
            const auto& d = describe(unit.type);
            const auto suffix = unit.copy == 0 ? juce::String() : " " + juce::String(unit.copy + 1);
            auto& info = result[(size_t) i];
            info.unit = unit;
            info.key = unit.copy == 0 ? juce::String(d.key) : juce::String(d.key) + "_" + juce::String(unit.copy + 1);
            info.typeName = juce::String(d.typeName) + suffix;
            info.displayName = juce::String(d.displayName) + suffix;
            info.onId = copyParameterId(d.onId, unit.copy);

            for (const auto& spec : d.parameters)
                info.parameterIds.add(copyParameterId(spec.id, unit.copy));
        }

        return result;
    }();
    return table;
}

const std::map<juce::String, PedalParameterRef>& parameterTable()
{
    static const auto table = []
    {
        std::map<juce::String, PedalParameterRef> result;

        for (const auto& info : unitTable())
        {
            if (! unitExists(info.unit))
                continue;

            result[info.onId] = { info.unit, -1 };

            for (int k = 0; k < info.parameterIds.size(); ++k)
                result[info.parameterIds[k]] = { info.unit, k };
        }

        return result;
    }();
    return table;
}
} // namespace

const PedalUnitInfo& unitInfo(PedalUnit unit)
{
    return unitTable()[(size_t) unit.index()];
}

std::optional<PedalUnit> pedalUnitFromKey(const juce::String& key)
{
    for (const auto& info : unitTable())
        if (key == info.key && unitExists(info.unit))
            return info.unit;

    return std::nullopt;
}

const char* treadleParameter(PedalType type) noexcept
{
    if (type == PedalType::wah)
        return "wah_position";

    if (type == PedalType::pitchShifter)
        return "yowl_position";

    return type == PedalType::volume ? "vol_volume" : nullptr;
}

void addPedalDefaults(std::map<juce::String, float>& values)
{
    for (const auto& info : unitTable())
    {
        // Every pedal of the scenes: the looper belongs to the preset, not to scenes.
        if (! unitExists(info.unit) || info.unit.type == PedalType::looper)
            continue;

        const auto& pedal = describe(info.unit.type);
        values[info.onId] = 0.0f;

        for (size_t k = 0; k < pedal.parameters.size(); ++k)
            if (! pedal.parameters[k].live)
                values[info.parameterIds[(int) k]] = pedal.parameters[k].defaultValue;
    }
}

bool isLiveControl(const juce::String& parameterId)
{
    const auto ref = findPedalParameter(parameterId);
    return ref.has_value() && ref->control >= 0 && describe(ref->unit.type).parameters[(size_t) ref->control].live;
}

std::optional<PedalParameterRef> findPedalParameter(const juce::String& parameterId)
{
    const auto& table = parameterTable();

    if (const auto it = table.find(parameterId); it != table.end())
        return it->second;

    return std::nullopt;
}

} // namespace dsg
