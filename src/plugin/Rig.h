#pragma once

#include "engine/GearLook.h"
#include "engine/MidiMapping.h"
#include "engine/Pedalboard.h"
#include "engine/SlotLoader.h"
#include "engine/Preset.h"
#include "t3k/Library.h"
#include "t3k/Service.h"

#include <juce_data_structures/juce_data_structures.h>

namespace dsg
{

class PluginProcessor;

/**
    The current preset, its scenes and the global MIDI settings. Message thread only.

    - Loading a preset sets its parameters, loads its slot files and scene 1.
    - Selecting a scene sets its stored values (unsaved changes to the previous
      scene are discarded, as the player asked; the Save button makes that obvious).
    - Save stores the live values of the active scene, the preset values and
      the slot files, and writes the preset file.
    - MIDI settings are global (not in presets), in Settings.json next to the
      preset folder.
*/
class Rig
{
public:
    static const juce::Identifier stateType;

    explicit Rig(PluginProcessor& processor);
    ~Rig();

    /** Loads the global settings and the preset numbered 0 (or the built-in starter rig). */
    void initialiseForNewInstance();

    /** ~/Library/Application Support/DarkProwler (or $DSG_SUPPORT_FOLDER, used by the tests). */
    static juce::File supportFolder();

    //==========================================================================
    const Preset& getPreset() const noexcept { return preset; }
    const juce::File& getPresetFile() const noexcept { return presetFile; }

    /** The preset folder, rescanned. */
    PresetLibrary& getLibrary();

    bool loadPresetFile(const juce::File& file, juce::String& error);
    void loadPreset(const Preset& newPreset, const juce::File& file);
    void stepPreset(int delta);
    void selectPresetNumber(int number);

    /** Stores the active scene, the preset values and the slots, and writes the preset file. */
    bool save(juce::String& error);
    bool saveAsNew(const juce::String& name, juce::String& error);

    /** Something differs from the saved preset (active scene, preset values or slot files). */
    bool isModified() const;
    bool isSceneModified() const;
    bool isLayoutModified() const;

    /**
        Loads a file the player picked (or dropped) into a slot: a file from outside the support folder is
        copied into Imported first and used from there (ImportedFiles.h).
    */
    void loadSlotFile(SlotKind kind, int slot, const juce::File& file);

    /**
        How an amp or cab slot is drawn on the stage: the player's choice for the file in it (saved in the
        preset), or a guess from the file's and its TONE3000 tone's names (GearLook.h). A new file in the
        slot goes back to the guess.
    */
    GearLook getSlotLook(SlotKind kind, int slot) const;
    GearLook guessSlotLook(SlotKind kind, int slot) const; // what the names alone say
    bool hasSlotFile(SlotKind kind, int slot) const;       // a look can only be chosen for a file
    bool isSlotLookChosen(SlotKind kind, int slot) const;
    void setSlotLook(SlotKind kind, int slot, std::optional<GearLook> look); // nothing: back to the guess

    /** Copies the files every preset uses from outside the support folder into Imported, and points the presets at the copies. */
    void gatherPresetFiles();

    /** The pedal structure (part of the preset; saved with Save). */
    void setBoardLayout(const BoardLayout& layout);
    const BoardLayout& getBoardLayout() const;

    //==========================================================================
    int getActiveScene() const;
    void selectScene(int scene);
    void copyScene(int from, int to);

    /**
        Moves a scene to another position; the scenes in between shift by one. MIDI that selects
        scene N keeps selecting position N. The active scene stays active (and keeps unsaved changes).
    */
    void moveScene(int from, int to);
    void renameScene(int scene, const juce::String& name);
    void setExpressionTarget(int scene, const juce::String& parameterId); // empty = Auto, expressionNone = none

    /**
        The parameter the expression pedal moves in a scene right now: its own choice, or with Auto
        the treadle pedal (Wah, Yowl, Tiptoe) that is on, first in the chain. Empty when none.
        The active scene uses the live switches (a footswitch may have changed them); others their stored values.
    */
    juce::String expressionTargetNow(int scene) const { return expressionTargetNow(scene, scene == getActiveScene()); }
    juce::String expressionTargetNow(int scene, bool liveSwitches) const;

    //==========================================================================
    /** The global MIDI options and mappings (Settings.json). The preset's own mappings are in getPreset().midiMappings. */
    const MidiSettings& getMidiSettings() const noexcept { return midiSettings; }
    void setMidiSettings(const MidiSettings& settings);

    /**
        A learned message becomes a mapping: of this preset for knobs and switches (learnsIntoPreset),
        global for everything else. A preset mapping is written to the preset file at once, alone.
    */
    void addLearnedMapping(const MidiTarget& target, const MidiEvent& event);
    void removeMappings(const MidiTarget& target);
    std::vector<MidiMapping> mappingsFor(const MidiTarget& target) const; // this preset's, then the global ones

    struct ListedMapping
    {
        MidiMapping mapping;
        bool inPreset = false;
    };

    /** Every mapping in effect: this preset's first, then the global ones. */
    std::vector<ListedMapping> allMappings() const;
    bool isInPreset(const MidiMapping& mapping) const;

    /** Changes (or with nullopt removes) one mapping, wherever it is. */
    void updateMapping(const MidiMapping& old, const std::optional<MidiMapping>& updated);

    /** Moves a mapping between this preset only and every preset. */
    void setMappingInPreset(const MidiMapping& mapping, bool inPreset);

    /** Gives other presets this preset's mappings (replacing theirs). Returns how many files were written. */
    int copyMappingsTo(const juce::Array<juce::File>& presetFiles);

    //==========================================================================
    // TONE3000

    /** State of a slot whose file is missing but came from TONE3000. */
    struct Recovery
    {
        enum class State
        {
            none,
            downloading,
            failed,          // see message (for example: not connected)
            needsReplacement // private or deleted on TONE3000: Load Tone can offer a replacement
        };

        State state = State::none;
        int toneId = 0;
        juce::String message;
    };

    Recovery getRecovery(SlotKind kind, int slot) const;

    /** Downloads again the TONE3000 models of missing slot files. Called after loading a preset or a project. */
    void recoverMissingModels();

    /** The library of downloaded TONE3000 models (for credits and lookups). */
    const t3k::Library& getTone3000Library() const noexcept { return tone3000Library; }

    /** The process-wide TONE3000 service, created on first use. */
    t3k::Service& getTone3000();

    /** First use: no amp in the preset and nothing loaded, so the setup wizard should show. */
    bool needsSetup() const;

    /** The welcome wizard was closed in this session. */
    bool setupWizardDismissed = false;

    /** Message thread, about 50 times a second. True when something the UI shows changed. */
    bool update();

    juce::ValueTree toState() const;
    void fromState(const juce::ValueTree& state);

private:
    float livePlain(const juce::String& id) const;
    void setPlain(const juce::String& id, float plain);
    void applyScene(int scene);
    void applyPresetValues();
    void requestSlots();
    void captureLive(int scene);
    void publishSceneTable();
    void publishMidi();          // the global mappings plus this preset's, to the audio thread
    void storePresetMappings(); // writes this preset's mappings to its file (only them)
    void updateLatencyCompensation();
    void loadGlobalSettings();
    void saveGlobalSettings() const;
    bool slotsDiffer() const;

    PluginProcessor& processor;
    Preset preset;
    juce::File presetFile;
    PresetLibrary library;
    MidiSettings midiSettings;

    bool lastModified = false;
    bool scenesEdited = false; // scenes renamed, copied, moved or given another expression target, or a slot's look chosen, since the last save
    int lastScene = -1;

    t3k::Library tone3000Library;
    std::unique_ptr<juce::SharedResourcePointer<t3k::Service>> tone3000;
    std::array<Recovery, Preset::numSlots> ampRecovery, cabRecovery;
    std::array<Recovery, maxPedalCopies> captureRecovery, spaceRecovery;

    /** Points slots with TONE3000 ids at the model in this computer's library (or at a path that downloads it). */
    void resolveSlotFiles();
    std::optional<juce::File> findInLibrary(const SlotFile& slot) const; // a TONE3000 slot's model, if it was downloaded
    juce::File slotFileInEngine(SlotKind kind, int slot) const; // loading: the file coming in
    void syncSlotFile(SlotKind kind, int slot);                  // the preset's slot follows the engine's file
    Recovery& recoveryFor(SlotKind kind, int slot)
    {
        return kind == SlotKind::amp ? ampRecovery[(size_t) slot] : kind == SlotKind::cab ? cabRecovery[(size_t) slot] : kind == SlotKind::pedal ? captureRecovery[(size_t) slot] : spaceRecovery[(size_t) slot];
    }
    std::shared_ptr<int> recoveryGeneration = std::make_shared<int>(0); // a newer preset cancels older recoveries
    bool recoveryChanged = false;
};

} // namespace dsg
