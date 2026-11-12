#pragma once

#include "engine/FretTheory.h"

#include <juce_core/juce_core.h>

#include <vector>

namespace dsg
{

/** What the FretMap page shows: its tabs. */
enum class FretMapMode
{
    chords,
    scales,
    arpeggios,
    nameChord,
    practice,
    tuner
};

/** Everything the FretMap page remembers: saved with the plugin's state, and the default for new instances. */
struct FretMapState
{
    FretMapMode mode = FretMapMode::chords;
    fret::Root root { 4, 2 }; // E
    juce::String chord = "m", scale = "minor_pent";

    juce::String instrument = "6-string guitar";
    juce::String tuningId = "e_std"; // a factory tuning, a saved one ("s_..."), or "custom"
    fret::Tuning tuning { 40, 45, 50, 55, 59, 64 };
    int frets = 22;

    bool intervalLabels = false; // note names, or intervals
    fret::Accidentals accidentals = fret::Accidentals::flats;
    bool leftHanded = false;

    // Chords
    int voicing = 0;
    bool showAll = true, fingers = false, stretch = false, inversions = false;

    // Scales and arpeggios
    fret::PositionMode positionMode = fret::PositionMode::neck;
    int boxIndex = 0, positionString = 0;
    int rangeLow = 5, rangeHigh = 9;
    bool sevenths = false; // chords of the key: triads or 7th chords

    // Name a chord: the fret held on each string (-1: none)
    std::vector<int> picked;

    // Practice: one note per beat of the plugin's metronome or drums
    bool practiceLight = true, practicePlay = false;
    int notesPerBeat = 1;
    bool trainerOn = false;
    int trainerStep = 5, trainerBars = 4, trainerTop = 160;

    // Tuner: the string to tune to (-1: the nearest)
    int tunerTarget = -1;

    // The level of the notes the page plays, in dB
    float levelDb = -6.0f;

    /** Keeps every value in range (after loading, or after the tuning changed). */
    void sanitise();

    juce::var toVar() const;
    static FretMapState fromVar(const juce::var& v);
};

/** A tuning the player saved. */
struct SavedTuning
{
    juce::String id, name;
    fret::Tuning notes;
};

/**
    The FretMap page's state and the player's saved tunings.

    FretMap.json in the support folder holds the saved tunings (shared by every instance) and the page's
    last state, which new instances start from. The current state is also saved with the plugin's state,
    so a project reopens on the same page. Message thread only.
*/
class FretMapSession
{
public:
    explicit FretMapSession(juce::File file);

    const FretMapState& getState() const noexcept { return state; }

    /**
        Changes the state (the change is sanitised and counted). A change the player made becomes the
        default for new instances (`remember`); one made for them (a project loading, a snapshot) does not.
    */
    template <typename Function>
    void change(Function&& function, bool remember = true)
    {
        function(state);
        state.sanitise();
        ++version;
        defaultsDirty = defaultsDirty || remember;
    }

    /** Increases on every change (for the UI). */
    int getVersion() const noexcept { return version; }

    //==========================================================================
    /** Selects a factory or saved tuning by ID; unknown IDs are ignored. */
    void selectTuning(const juce::String& id);

    /** Every tuning shown for an instrument: its factory tunings, then the saved ones with as many strings. */
    const std::vector<SavedTuning>& getSavedTunings() const noexcept { return saved; }

    /** Saves the current tuning under a name (a new entry each time), and selects it. */
    bool saveTuning(const juce::String& name, juce::String& error);

    /** Deletes the selected saved tuning (the notes stay, as a custom tuning). */
    bool deleteSelectedTuning(juce::String& error);

    /** The name of the current tuning ("E standard", a saved name, or "Custom"). */
    juce::String tuningName() const;

    /** Message thread: writes the state as the default for new instances, if it changed since the last write. */
    void writeDefaultsIfChanged();

    /** Re-reads the saved tunings (another instance may have saved one). */
    void reload();

    juce::var toVar() const { return state.toVar(); }
    void fromVar(const juce::var& v);

    const juce::File& getFile() const noexcept { return file; }

private:
    bool write(juce::String& error) const;

    juce::File file;
    FretMapState state;
    std::vector<SavedTuning> saved;
    juce::var defaults;
    int version = 0;
    bool defaultsDirty = false;
};

} // namespace dsg
