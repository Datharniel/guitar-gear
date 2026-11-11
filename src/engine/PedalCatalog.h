#pragma once

#include "dsp/pedals/Pedal.h"

#include <juce_core/juce_core.h>

#include <array>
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
    space
};

inline constexpr int numPedalTypes = 21;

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
    int versionHint = 2; // of its parameters: 2 for the first 17 pedals, 3 for the milestone 7 pedals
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

} // namespace dsg
