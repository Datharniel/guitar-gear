#pragma once

#include "dsp/pedals/Pedal.h"

#include <juce_core/juce_core.h>

#include <array>
#include <map>
#include <memory>
#include <optional>
#include <span>

namespace dsg
{

/** One instance of each pedal type (the plan keeps the parameter list fixed). Never reorder: values are saved. */
enum class PedalType : int
{
    compressor,
    boost,
    overdrive,
    distortion,
    fuzz,
    wah,
    gate,
    chorus,
    phaser,
    flanger,
    tremolo,
    vibrato,
    digitalDelay,
    tapeDelay,
    reverb,
    graphicEq,
    volume,
    octaver, // milestone 7; new types go at the end, never in between
    pitchShifter,
    capture,
    space,
    looper,           // milestone 10
    transparentDrive, // milestone 14
    analogDelay,
    envelopeFilter,
    optoFilter,
    attackDecay
};

inline constexpr int numPedalTypes = 27;

enum class PedalZone
{
    pre, // before the amp, mono
    post // after the cab, stereo
};

/** One control of a pedal. Becomes a plugin parameter. */
struct PedalParameterSpec
{
    enum class Kind
    {
        number,
        choice,
        toggle
    };

    enum class Unit
    {
        knob,      // 0..10
        decibels,
        percent,
        hertz,
        milliseconds,
        seconds,
        bpm,
        none
    };

    const char* id;   // full parameter ID, saved in projects and presets: never rename
    const char* name; // short name shown on the pedal ("Drive")
    Kind kind = Kind::number;
    Unit unit = Unit::knob;
    float minimum = 0.0f, maximum = 10.0f, defaultValue = 5.0f;
    float interval = 0.01f;
    float centre = -1.0f; // value at the middle of the knob travel (skewed range), or -1 for linear
    std::span<const char* const> choices {};

    // A control added to a pedal after its release: this version hint, and its host parameter goes after every
    // older one (so hosts' parameter order never shifts). 0 = the pedal's own.
    int versionHint = 0;

    // Played live, not stored (Savanna's Infinite): kept out of scenes, like a footswitch held down.
    bool live = false;
};

struct PedalDescriptor
{
    PedalType type;
    const char* key;         // name in preset files ("overdrive")
    const char* typeName;    // generic name, used in host parameter names ("Overdrive")
    const char* displayName; // the pedal's own invented name ("Purr Drive")
    const char* onId;        // the on/off switch parameter ID
    PedalZone defaultZone;
    std::span<const PedalParameterSpec> parameters;
    int versionHint = 2; // of its parameters: 2 for the first 17 pedals, 3 for the milestone 7 pedals, 5 for the looper
    int maxCopies = 3;   // how many of it a board can hold (the looper: one)
};

/** Every pedal, indexed by PedalType. */
const std::array<PedalDescriptor, numPedalTypes>& pedalCatalog();

inline const PedalDescriptor& describe(PedalType type)
{
    return pedalCatalog()[(size_t) type];
}

std::optional<PedalType> pedalTypeFromKey(const juce::String& key);

/** A new, unprepared pedal of this type. */
std::unique_ptr<Pedal> createPedal(PedalType type);

//==============================================================================
/** Copies of each pedal a board can hold (milestone 9). Copy 0 is the original. */
inline constexpr int maxPedalCopies = 3;

/** Every copy of every pedal. */
inline constexpr int numPedalUnits = numPedalTypes * maxPedalCopies;

/** Version hint of the parameters of copies 2 and 3. */
inline constexpr int pedalCopiesVersionHint = 4;

/** Version hint of the looper's parameters (milestone 10), after the copies. */
inline constexpr int looperVersionHint = 5;

/** Version hint of the milestone 14 pedals, their copies and the controls added to older pedals then. */
inline constexpr int milestone14VersionHint = 7;

/** Version hint of the controls added in 0.3.2 (Old Tom's Sync, Stalk's Loop). The newest hint in use. */
inline constexpr int newestVersionHint = 8;

/**
    One pedal on the board: a type and which of its copies. Its index is
    copy * numPedalTypes + type, so the original (copy 0) has the type's own
    index and everything saved before milestone 9 keeps its meaning.
*/
struct PedalUnit
{
    PedalType type = PedalType::compressor;
    int copy = 0;

    constexpr PedalUnit() = default;
    constexpr PedalUnit(PedalType t, int c = 0) : type(t), copy(c) {} // NOLINT: a type is its original

    constexpr int index() const noexcept { return copy * numPedalTypes + (int) type; }
    static constexpr PedalUnit fromIndex(int index) noexcept { return { (PedalType) (index % numPedalTypes), index / numPedalTypes }; }

    constexpr bool operator==(const PedalUnit&) const = default;
};

/** The names and parameter IDs of one copy. Copy 0 uses the catalog's; copies 2 and 3 add "_2" and "_3". */
struct PedalUnitInfo
{
    PedalUnit unit;
    juce::String key;         // in preset files: "overdrive", "overdrive_2"
    juce::String typeName;    // in host parameter names: "Overdrive", "Overdrive 2"
    juce::String displayName; // on the pedal: "Purr Drive", "Purr Drive 2"
    juce::String onId;
    juce::StringArray parameterIds; // in catalog order
};

/** Indexed by PedalUnit::index(). */
const PedalUnitInfo& unitInfo(PedalUnit unit);

/** False for copies a type does not have (the looper has one): no parameters, no pedal. */
inline bool unitExists(PedalUnit unit) { return unit.copy < describe(unit.type).maxCopies; }

/** "od_drive" for copy 0, "od_drive_2" for copy 1, "od_drive_3" for copy 2. */
juce::String copyParameterId(const char* baseId, int copy);

std::optional<PedalUnit> pedalUnitFromKey(const juce::String& key);

/** The unit and control index (-1 for the on switch) of a pedal parameter ID, if it is one. */
struct PedalParameterRef
{
    PedalUnit unit;
    int control = -1;
};

std::optional<PedalParameterRef> findPedalParameter(const juce::String& parameterId);

/** The control a foot treadle moves (Wah, Yowl, Tiptoe), for the expression pedal's Auto target; nullptr for other pedals. */
const char* treadleParameter(PedalType type) noexcept;

/** True for a control that is played, not stored (kept out of scenes). */
bool isLiveControl(const juce::String& parameterId);

/** Sets every switch (off) and control (catalog default) of every copy of every scene pedal (all but the looper and live controls). */
void addPedalDefaults(std::map<juce::String, float>& values);

} // namespace dsg
