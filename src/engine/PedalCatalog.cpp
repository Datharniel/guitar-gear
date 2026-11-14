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

constexpr Spec knob(const char* id, const char* name, float defaultValue)
{
    return { id, name, Kind::number, Unit::knob, 0.0f, 10.0f, defaultValue, 0.01f, -1.0f, {} };
}

constexpr Spec decibels(const char* id, const char* name, float minimum, float maximum, float defaultValue)
{
    return { id, name, Kind::number, Unit::decibels, minimum, maximum, defaultValue, 0.1f, -1.0f, {} };
}

constexpr Spec percent(const char* id, const char* name, float defaultValue, float maximum = 100.0f)
{
    return { id, name, Kind::number, Unit::percent, 0.0f, maximum, defaultValue, 1.0f, -1.0f, {} };
}

constexpr Spec skewed(const char* id, const char* name, Unit unit, float minimum, float maximum, float defaultValue,
                      float centre, float interval)
{
    return { id, name, Kind::number, unit, minimum, maximum, defaultValue, interval, centre, {} };
}

constexpr Spec choice(const char* id, const char* name, std::span<const char* const> options, int defaultIndex)
{
    return { id, name, Kind::choice, Unit::none, 0.0f, (float) options.size() - 1.0f, (float) defaultIndex, 1.0f, -1.0f, options };
}

constexpr Spec toggle(const char* id, const char* name, bool defaultValue)
{
    return { id, name, Kind::toggle, Unit::none, 0.0f, 1.0f, defaultValue ? 1.0f : 0.0f, 1.0f, -1.0f, {} };
}

/** A control added to a released pedal (its host parameter goes after every older one); `live`: kept out of scenes. */
constexpr Spec addedLater(Spec spec, int versionHint, bool live = false)
{
    spec.versionHint = versionHint;
    spec.live = live;
    return spec;
}

// Must match pedal::syncBeats() in dsp/pedals/PedalDsp.h.
constexpr const char* syncChoices[] { "Free", "1/2", "1/4", "1/4 dotted", "1/4 triplet", "1/8", "1/8 dotted", "1/8 triplet", "1/16" };
constexpr const char* wahModes[] { "Expression", "Auto" };
constexpr const char* phaserStages[] { "4", "6", "8", "10", "12" };
constexpr const char* tremoloWaves[] { "Sine", "Triangle", "Square" };
constexpr const char* whammyIntervals[] { "+2 Oct", "+1 Oct", "+5th", "+4th", "-2nd", "-4th", "-5th", "-1 Oct", "-2 Oct" };
constexpr const char* reverbModes[] { "Room", "Hall", "Plate", "Shimmer", "Spring", "Reverse", "Flerb", "Echo" }; // new modes only at the end

// Each list is in the order the pedal's setParameters() expects.
constexpr Spec compressor[] {
    knob("comp_sustain", "Sustain", 5.0f),
    skewed("comp_attack", "Attack", Unit::milliseconds, 1.0f, 50.0f, 10.0f, 10.0f, 0.1f),
    decibels("comp_level", "Level", -12.0f, 12.0f, 0.0f),
    percent("comp_blend", "Blend", 80.0f),
};

constexpr Spec boost[] {
    decibels("boost_gain", "Gain", 0.0f, 20.0f, 6.0f),
    knob("boost_tone", "Tone", 5.0f),
};

constexpr Spec overdrive[] {
    knob("od_drive", "Drive", 4.0f),
    knob("od_tone", "Tone", 5.0f),
    decibels("od_level", "Level", -24.0f, 12.0f, 0.0f),
};

constexpr Spec distortion[] {
    knob("dist_gain", "Gain", 5.0f),
    knob("dist_tone", "Tone", 5.0f),
    decibels("dist_level", "Level", -24.0f, 12.0f, 0.0f),
};

constexpr Spec fuzz[] {
    knob("fuzz_fuzz", "Fuzz", 7.0f),
    knob("fuzz_tone", "Tone", 5.0f),
    decibels("fuzz_level", "Level", -24.0f, 12.0f, 0.0f),
};

constexpr Spec wah[] {
    percent("wah_position", "Position", 50.0f),
    knob("wah_q", "Q", 5.0f),
    choice("wah_mode", "Mode", wahModes, 0),
    knob("wah_sensitivity", "Sensitivity", 5.0f),
};

constexpr Spec gate[] {
    decibels("xgate_threshold", "Threshold", -90.0f, -20.0f, -55.0f),
    skewed("xgate_release", "Release", Unit::milliseconds, 5.0f, 500.0f, 80.0f, 60.0f, 1.0f),
};

constexpr Spec chorus[] {
    skewed("chorus_rate", "Rate", Unit::hertz, 0.05f, 5.0f, 0.6f, 0.8f, 0.01f),
    knob("chorus_depth", "Depth", 5.0f),
    percent("chorus_mix", "Mix", 50.0f),
};

constexpr Spec phaser[] {
    skewed("phaser_rate", "Rate", Unit::hertz, 0.05f, 8.0f, 0.5f, 0.8f, 0.01f),
    knob("phaser_depth", "Depth", 6.0f),
    percent("phaser_feedback", "Feedback", 30.0f, 95.0f),
    choice("phaser_stages", "Stages", phaserStages, 0),
};

constexpr Spec flanger[] {
    skewed("flanger_rate", "Rate", Unit::hertz, 0.05f, 5.0f, 0.25f, 0.6f, 0.01f),
    knob("flanger_depth", "Depth", 6.0f),
    percent("flanger_feedback", "Feedback", 50.0f, 95.0f),
    knob("flanger_manual", "Manual", 4.0f),
};

constexpr Spec tremolo[] {
    skewed("trem_rate", "Rate", Unit::hertz, 0.5f, 15.0f, 5.0f, 4.0f, 0.01f),
    percent("trem_depth", "Depth", 50.0f),
    choice("trem_wave", "Wave", tremoloWaves, 0),
    toggle("trem_stereo", "Pan", false),
};

constexpr Spec vibrato[] {
    skewed("vib_rate", "Rate", Unit::hertz, 0.5f, 10.0f, 5.0f, 4.0f, 0.01f),
    knob("vib_depth", "Depth", 4.0f),
};

constexpr Spec digitalDelay[] {
    skewed("delay_time", "Time", Unit::milliseconds, 20.0f, 2000.0f, 400.0f, 400.0f, 1.0f),
    choice("delay_sync", "Sync", syncChoices, 0),
    percent("delay_feedback", "Feedback", 35.0f),
    percent("delay_mix", "Mix", 30.0f),
    knob("delay_filter", "Filter", 6.0f),
    toggle("delay_pingpong", "Ping-Pong", false),
};

constexpr Spec tapeDelay[] {
    skewed("tape_time", "Time", Unit::milliseconds, 20.0f, 2000.0f, 350.0f, 400.0f, 1.0f),
    choice("tape_sync", "Sync", syncChoices, 0),
    percent("tape_feedback", "Feedback", 40.0f),
    percent("tape_mix", "Mix", 30.0f),
    knob("tape_wow", "Wow", 4.0f),
    knob("tape_saturation", "Saturation", 4.0f),
};

constexpr Spec reverb[] {
    choice("reverb_mode", "Mode", reverbModes, 1),
    skewed("reverb_decay", "Decay", Unit::seconds, 0.2f, 10.0f, 2.0f, 2.0f, 0.01f),
    skewed("reverb_predelay", "Pre-Delay", Unit::milliseconds, 0.0f, 200.0f, 10.0f, 40.0f, 1.0f),
    knob("reverb_damping", "Damping", 5.0f),
    percent("reverb_mix", "Mix", 25.0f),
    addedLater(toggle("reverb_infinite", "Infinite", false), milestone14VersionHint, true), // milestone 14
};

constexpr Spec transparentDrive[] { // milestone 14
    knob("sphinx_gain", "Gain", 4.0f),
    knob("sphinx_treble", "Treble", 5.0f),
    decibels("sphinx_output", "Output", -24.0f, 12.0f, 0.0f),
};

constexpr const char* analogDelayRates[] { "Chorus", "Medium", "Vibrato" };

constexpr Spec analogDelay[] { // milestone 14
    skewed("oldtom_delay", "Delay", Unit::milliseconds, 30.0f, 550.0f, 300.0f, 200.0f, 1.0f),
    percent("oldtom_feedback", "Feedback", 35.0f),
    percent("oldtom_blend", "Blend", 40.0f),
    knob("oldtom_depth", "Depth", 3.0f),
    choice("oldtom_rate", "Rate", analogDelayRates, 0),
    toggle("oldtom_square", "Square", false),
    addedLater(toggle("oldtom_sync", "Sync", false), newestVersionHint), // 0.3.2
};

constexpr const char* envelopeModes[] { "LP", "BP", "HP", "Mix" };
constexpr const char* optoFilterModes[] { "Low", "Band", "High" };

constexpr Spec envelopeFilter[] { // milestone 14
    knob("snarl_gain", "Gain", 5.0f),
    knob("snarl_peak", "Peak", 7.0f),
    choice("snarl_mode", "Mode", envelopeModes, 1),
    toggle("snarl_range", "Hi", false),
    toggle("snarl_down", "Down", false),
    toggle("snarl_boost", "Boost", false),
};

constexpr Spec optoFilter[] { // milestone 14
    knob("meow_gain", "Gain", 5.0f),
    knob("meow_peak", "Peak", 6.0f),
    decibels("meow_level", "Level", -12.0f, 12.0f, 0.0f),
    choice("meow_filter", "Filter", optoFilterModes, 1),
    toggle("meow_range", "Hi", true),
    toggle("meow_down", "Down", false),
};

constexpr Spec attackDecay[] { // milestone 14
    skewed("stalk_attack", "Attack", Unit::milliseconds, 5.0f, 3000.0f, 300.0f, 300.0f, 1.0f),
    skewed("stalk_decay", "Decay", Unit::milliseconds, 30.0f, 8000.0f, 1500.0f, 1000.0f, 1.0f),
    knob("stalk_sensitivity", "Sensitivity", 5.0f),
    percent("stalk_blend", "Blend", 100.0f),
    decibels("stalk_volume", "Volume", -24.0f, 12.0f, 0.0f),
    knob("stalk_fuzz", "Gain", 5.0f), // the fuzz's
    knob("stalk_tone", "Tone", 5.0f),
    toggle("stalk_poly", "Poly", false),
    toggle("stalk_fuzz_on", "Fuzz", false),
    addedLater(toggle("stalk_loop", "Loop", false), newestVersionHint), // 0.3.2
};

constexpr Spec graphicEq[] {
    decibels("geq_100", "100 Hz", -12.0f, 12.0f, 0.0f),
    decibels("geq_200", "200 Hz", -12.0f, 12.0f, 0.0f),
    decibels("geq_400", "400 Hz", -12.0f, 12.0f, 0.0f),
    decibels("geq_800", "800 Hz", -12.0f, 12.0f, 0.0f),
    decibels("geq_1600", "1.6 kHz", -12.0f, 12.0f, 0.0f),
    decibels("geq_3200", "3.2 kHz", -12.0f, 12.0f, 0.0f),
    decibels("geq_6400", "6.4 kHz", -12.0f, 12.0f, 0.0f),
    decibels("geq_level", "Level", -12.0f, 12.0f, 0.0f),
};

constexpr Spec volume[] {
    percent("vol_volume", "Volume", 100.0f),
};

constexpr Spec octaver[] {
    percent("oct_down", "Oct Down", 50.0f),
    percent("oct_up", "Oct Up", 0.0f),
    percent("oct_dry", "Dry", 100.0f),
};

constexpr Spec pitchShifter[] {
    percent("yowl_position", "Position", 0.0f), // the treadle: heel = the guitar, toe = the interval
    choice("yowl_interval", "Interval", whammyIntervals, 1),
    percent("yowl_mix", "Mix", 100.0f),
};

constexpr Spec capture[] {
    decibels("cap_gain", "Gain", -24.0f, 24.0f, 0.0f),
    decibels("cap_level", "Level", -24.0f, 24.0f, 0.0f),
};

constexpr Spec space[] {
    percent("space_mix", "Mix", 30.0f),
    decibels("space_level", "Level", -24.0f, 12.0f, 0.0f),
};

constexpr Spec looper[] {
    decibels("looper_level", "Level", -24.0f, 6.0f, 0.0f), // the loop's playback level
};

const std::array<PedalDescriptor, numPedalTypes> catalog { {
    { PedalType::compressor, "compressor", "Compressor", "Velvet Paw", "comp_on", PedalZone::pre, compressor },
    { PedalType::boost, "boost", "Boost", "Pounce Boost", "boost_on", PedalZone::pre, boost },
    { PedalType::overdrive, "overdrive", "Overdrive", "Purr Drive", "od_on", PedalZone::pre, overdrive },
    { PedalType::distortion, "distortion", "Distortion", "Claw", "dist_on", PedalZone::pre, distortion },
    { PedalType::fuzz, "fuzz", "Fuzz", "Hairball", "fuzz_on", PedalZone::pre, fuzz },
    { PedalType::wah, "wah", "Wah", "Prowl Wah", "wah_on", PedalZone::pre, wah },
    { PedalType::gate, "gate", "Gate", "Hush", "xgate_on", PedalZone::pre, gate },
    { PedalType::chorus, "chorus", "Chorus", "Pride Chorus", "chorus_on", PedalZone::post, chorus },
    { PedalType::phaser, "phaser", "Phaser", "Rosette", "phaser_on", PedalZone::post, phaser },
    { PedalType::flanger, "flanger", "Flanger", "Whisker", "flanger_on", PedalZone::post, flanger },
    { PedalType::tremolo, "tremolo", "Tremolo", "Tail Swish", "trem_on", PedalZone::post, tremolo },
    { PedalType::vibrato, "vibrato", "Vibrato", "Nine Lives", "vib_on", PedalZone::post, vibrato },
    { PedalType::digitalDelay, "digitalDelay", "Digital Delay", "Echo Den", "delay_on", PedalZone::post, digitalDelay },
    { PedalType::tapeDelay, "tapeDelay", "Tape Delay", "Scratch Tape", "tape_on", PedalZone::post, tapeDelay },
    { PedalType::reverb, "reverb", "Reverb", "Savanna", "reverb_on", PedalZone::post, reverb },
    { PedalType::graphicEq, "graphicEq", "Graphic EQ", "Stripes", "geq_on", PedalZone::post, graphicEq },
    { PedalType::volume, "volume", "Volume", "Tiptoe", "vol_on", PedalZone::post, volume },
    { PedalType::octaver, "octaver", "Octaver", "Litter", "oct_on", PedalZone::pre, octaver, 3 },
    { PedalType::pitchShifter, "pitchShifter", "Pitch Shifter", "Yowl", "yowl_on", PedalZone::pre, pitchShifter, 3 },
    { PedalType::capture, "capture", "NAM Capture", "Copycat", "cap_on", PedalZone::pre, capture, 3 },
    { PedalType::space, "space", "Space", "Alley", "space_on", PedalZone::post, space, 3 },
    { PedalType::looper, "looper", "Looper", "Tail Chaser", "looper_on", PedalZone::post, looper, looperVersionHint, 1 },
    { PedalType::transparentDrive, "transparentDrive", "Transparent Drive", "Sphinx", "sphinx_on", PedalZone::pre, transparentDrive,
      milestone14VersionHint },
    { PedalType::analogDelay, "analogDelay", "Analog Delay", "Old Tom", "oldtom_on", PedalZone::post, analogDelay, milestone14VersionHint },
    { PedalType::envelopeFilter, "envelopeFilter", "Envelope Filter", "Snarl", "snarl_on", PedalZone::pre, envelopeFilter, milestone14VersionHint },
    { PedalType::optoFilter, "optoFilter", "Opto Filter", "Meow", "meow_on", PedalZone::pre, optoFilter, milestone14VersionHint },
    { PedalType::attackDecay, "attackDecay", "Attack Decay", "Stalk", "stalk_on", PedalZone::pre, attackDecay, milestone14VersionHint },
} };
} // namespace

const std::array<PedalDescriptor, numPedalTypes>& pedalCatalog()
{
    return catalog;
}

std::optional<PedalType> pedalTypeFromKey(const juce::String& key)
{
    for (const auto& descriptor : catalog)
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
