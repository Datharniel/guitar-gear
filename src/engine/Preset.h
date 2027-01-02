#pragma once

#include "engine/MidiMapping.h"

#include <juce_core/juce_core.h>

#include <array>
#include <map>
#include <optional>

namespace dsg
{

/** One file in an amp or cab slot of a preset. */
struct SlotFile
{
    juce::String path;
    juce::String toneId, modelId; // TONE3000 identifiers (milestone 5), empty for files from disk
    juce::String look;            // how the gear is drawn ("4x12", "head", "combo 2x12"), chosen by the player; empty = guessed
    juce::String modelName {};     // instead of modelId in a factory preset: the model's name in its TONE3000 tone

    bool isEmpty() const { return path.isEmpty(); }
    bool operator==(const SlotFile&) const = default;
};

/** One scene: a name and a value for every scene-scope parameter. */
struct Scene
{
    juce::String name;
    std::map<juce::String, float> values; // parameter ID -> plain (denormalised) value
    juce::String expressionTarget;        // parameter the expression pedal drives in this scene; empty = Auto, expressionNone = none

    bool operator==(const Scene&) const = default;
};

struct PresetParseResult;

/**
    A preset: a complete rig. Saved as readable JSON with a format version.

    Loading is forgiving: unknown fields are ignored, missing ones keep their
    defaults, and a file from a newer version loads what it can with a warning.
*/
/**
    Scene::expressionTarget values besides a parameter ID. Empty (the default) is Auto: the
    expression pedal moves the treadle pedal (Wah, Yowl, Tiptoe) that is on, first in the chain.
*/
inline constexpr const char* expressionNone = "none";

struct Preset
{
    static constexpr int formatVersion = 1;
    static constexpr int numSlots = 4;
    static constexpr int numScenes = 8;
    static constexpr int numPedalCopies = 3; // maxPedalCopies (PedalCatalog.h)
    static constexpr const char* fileExtension = ".dsgpreset";

    juce::String name { "New Preset" };
    int number = -1; // position in the list, used by Program Change; -1 = not numbered yet
    std::map<juce::String, float> values; // preset-scope parameters
    std::array<Scene, numScenes> scenes;
    std::array<SlotFile, numSlots> amps, cabs;
    std::array<SlotFile, numPedalCopies> capture; // each Copycat copy's NAM capture
    std::array<SlotFile, numPedalCopies> space;   // each Alley copy's room IR

    /** The file of a slot: amps and cabs by index, then the Copycats' captures (SlotKind::pedal) and the Alleys' rooms (SlotKind::space), by copy. */
    SlotFile& slotFile(int kind, int index) { return kind == 0 ? amps[(size_t) index] : kind == 1 ? cabs[(size_t) index] : kind == 2 ? capture[(size_t) index] : space[(size_t) index]; }
    const SlotFile& slotFile(int kind, int index) const { return kind == 0 ? amps[(size_t) index] : kind == 1 ? cabs[(size_t) index] : kind == 2 ? capture[(size_t) index] : space[(size_t) index]; }
    double tempoBpm = 120.0;
    juce::var pedalboard; // pedal structure (BoardLayout::toVar); anything else means the default board
    std::vector<MidiMapping> midiMappings; // this preset's own footswitch mappings (knobs and switches); the global ones are in Settings.json

    juce::String toJson() const;

    static PresetParseResult fromJson(const juce::String& json);

    /**
        The first preset: the four starter amps and cabs in eight scenes (Distortion, Clean, Ambient Clean,
        Crunch, Chime, Lead, Funk and Swells). `version` 2 is the rig as 0.2 to 0.3.1 wrote it (six scenes,
        two spare), kept to tell whether a player's copy is still untouched.
    */
    static Preset starterRig(int version = 3);

    bool operator==(const Preset&) const = default;
};

struct PresetParseResult
{
    std::optional<Preset> preset; // empty when the text is not a preset at all
    juce::StringArray warnings;   // problems that did not stop the load
    juce::String error;
};

/**
    The preset folder on disk. Message thread only.

    Default location: ~/Library/Application Support/DarkProwler/Presets (Windows: %APPDATA%\\DarkProwler\\Presets), a
    folder macOS does not protect, so REAPER never asks for permission.
*/
class PresetLibrary
{
public:
    explicit PresetLibrary(juce::File folder = defaultFolder());

    static juce::File defaultFolder();

    const juce::File& getFolder() const noexcept { return folder; }

    /** Reads the folder again. Presets are ordered by number, then by name. */
    void rescan();

    int size() const noexcept { return (int) entries.size(); }
    const juce::File& fileAt(int index) const { return entries[(size_t) index].file; }
    const juce::String& nameAt(int index) const { return entries[(size_t) index].name; }
    int numberAt(int index) const { return entries[(size_t) index].number; }

    /** Index of the preset with this number (for Program Change), or -1. */
    int indexOfNumber(int number) const;
    int indexOfFile(const juce::File& file) const;

    PresetParseResult load(const juce::File& file) const;
    bool save(const Preset& preset, const juce::File& file, juce::String& error) const;

    /** A file name in the folder for a new preset, never overwriting an existing one. */
    juce::File fileForNewPreset(const juce::String& presetName) const;

    /** The next free number. */
    int nextNumber() const;

    /** Creates the folder and, if it has no presets, writes the starter rig. */
    void ensureStarterRig();

    /**
        Writes the factory presets (FactoryPresets.h) that are not in the folder yet, once per
        factory version (a hidden marker file remembers it): a preset deleted on purpose stays
        deleted. One an earlier version installed and nobody changed is replaced by the new one of its
        name; any other preset of the same name is never overwritten.
    */
    void installFactoryPresets();

    /**
        Replaces only the MIDI mappings in a preset file, leaving everything else as it is on disk
        (learning a footswitch must not save the other unsaved changes). False if the file is not a preset.
    */
    static bool writeMidiMappings(const juce::File& file, const std::vector<MidiMapping>& mappings);

private:
    struct Entry
    {
        juce::File file;
        juce::String name;
        int number = -1;
    };

    juce::File folder;
    std::vector<Entry> entries;
};

} // namespace dsg
