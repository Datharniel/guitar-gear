#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace dsg::params
{

/**
    Parameter IDs are saved in REAPER projects and presets: never rename one.
    IDs stay at or under 31 characters (JUCE asserts on longer ones).
*/
namespace id
{
// Input
inline constexpr const char* inputChannel = "input_channel";
inline constexpr const char* inputGain = "input_gain";
inline constexpr const char* calibrationOn = "cal_on";
inline constexpr const char* calibrationInputDbu = "cal_input_dbu";

// Input noise gate
inline constexpr const char* gateOn = "gate_on";
inline constexpr const char* gateThreshold = "gate_threshold";
inline constexpr const char* gateRelease = "gate_release";
inline constexpr const char* gateHysteresis = "gate_hysteresis";

// Amp
inline constexpr const char* ampSlot = "amp_slot";
inline constexpr const char* ampGain = "amp_gain";
inline constexpr const char* ampBass = "amp_bass";
inline constexpr const char* ampMiddle = "amp_middle";
inline constexpr const char* ampTreble = "amp_treble";
inline constexpr const char* ampLevel = "amp_level";
inline constexpr const char* ampNormalise = "amp_normalise";
inline constexpr const char* ampOversampling = "amp_oversampling"; // January 2027: rig scope
inline constexpr const char* ampOn = "amp_on"; // milestone 10: the amp's power switch (bypass), per scene

// Cab
inline constexpr const char* cabSlot = "cab_slot";
inline constexpr const char* cabOn = "cab_on";
inline constexpr const char* cabHighPass = "cab_high_pass";
inline constexpr const char* cabLowPass = "cab_low_pass";
inline constexpr const char* cabLevel = "cab_level";

// Output
inline constexpr const char* outputVolume = "out_volume";

// Scenes
inline constexpr const char* scene = "scene"; // active scene, 1..8 (automatable, works with REAPER's Learn)

// Tempo (delays in sync, tap tempo)
inline constexpr const char* tempo = "tempo";
inline constexpr const char* tempoFollowsHost = "tempo_host";

// Tuner
inline constexpr const char* tunerOn = "tuner_on";
inline constexpr const char* tunerMute = "tuner_mute";
inline constexpr const char* tunerReference = "tuner_reference";

// Metronome (milestone 10): rig scope, and always off when the plugin opens
inline constexpr const char* metronomeOn = "metro_on";
inline constexpr const char* metronomeLevel = "metro_level";
inline constexpr const char* metronomeAccent = "metro_accent";

// Drum machine (milestone 11): rig scope, and always stopped when the plugin opens
inline constexpr const char* drumsOn = "drum_on";
inline constexpr const char* drumsLevel = "drum_level";
} // namespace id

/** Version hint for the drum machine's parameters (milestone 11). */
inline constexpr int drumsVersionHint = 6;

/** Oversampling of the amp captures: 1x, 2x or 4x (the factor is 1 << index). */
inline const juce::StringArray oversamplingChoices { "Off", "2x", "4x" };

/** Metronome accent choices: none, or every 2 to 7 beats. */
inline const juce::StringArray metronomeAccents { "None", "Every 2", "Every 3", "Every 4", "Every 5", "Every 6", "Every 7" };

/**
    Version hint for parameters added in plugin version 1. Parameters added
    later use a higher number, so AU hosts keep a stable parameter order.
*/
inline constexpr int firstVersion = 1;

/** Version hint for the pedal and tempo parameters (milestone 4). */
inline constexpr int pedalsVersion = 2;

// Pedal parameter IDs come from engine/PedalCatalog.cpp (one on/off switch and the controls of each pedal).

/** Which interface input carries the guitar. */
enum class InputChannel
{
    first = 0, // input 1 (left)
    second,    // input 2 (right)
    both       // average of inputs 1 and 2
};

juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

/** Number of scenes in a preset. */
inline constexpr int numScenes = 8;

/**
    Where a parameter's value lives:
    - rig: belongs to the setup (input channel, calibration, tuner); never changed by presets or scenes;
    - preset: one value for the whole preset;
    - scene: one value per scene (gate, amp, cab and every pedal).
*/
enum class Scope
{
    rig,
    preset,
    scene
};

Scope scopeOf(const juce::String& parameterId);

/** IDs of every scene-scope parameter, in a fixed order. */
const juce::StringArray& sceneParameterIds();

/** IDs of every preset-scope parameter, in a fixed order. */
const juce::StringArray& presetParameterIds();

/** Slot letters shown for amp_slot and cab_slot. */
inline const juce::StringArray slotNames { "A", "B", "C", "D" };

} // namespace dsg::params
