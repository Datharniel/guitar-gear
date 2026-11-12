#pragma once

#include "dsp/drums/DrumPattern.h"

#include <juce_core/juce_core.h>

#include <functional>
#include <optional>
#include <vector>

namespace dsg
{

/** A drum pattern with its name and style ("Metal", "Rock", "Blues", or "User" for the player's own). */
struct NamedDrumPattern
{
    juce::String name, style;
    DrumPattern pattern;

    bool isUser() const { return style == userStyle; }
    static constexpr const char* userStyle = "User";
};

/** Lane IDs in files ("kick", "snare", ...) and names on screen ("Kick", "Snare", ...), by DrumVoice. */
const juce::StringArray& drumVoiceIds();
const juce::StringArray& drumVoiceNames();

/**
    One lane as text, a character per step: '.' off, 'g' ghost, 'x' hit, 'X' accent.
    Spaces and '|' are ignored when reading (they make factory patterns readable).
*/
juce::String laneToText(const DrumPattern::Lane& lane, int numSteps);
DrumPattern::Lane laneFromText(const juce::String& text);

/** JSON form: name, style, beats, steps per beat, swing, and the groove and fill lanes as text. */
juce::var drumPatternToVar(const NamedDrumPattern& pattern);
std::optional<NamedDrumPattern> drumPatternFromVar(const juce::var& v);

/** The factory patterns, by style (Metal, Rock, Blues). */
const std::vector<NamedDrumPattern>& factoryDrumPatterns();

/** True when every factory lane has exactly one character per step (for the tests). */
bool factoryDrumPatternsAreWellFormed();

/** The factory pattern a new instance starts with. */
const NamedDrumPattern& defaultDrumPattern();

/** The styles in menu order, the user's last. */
const juce::StringArray& drumStyles();

//==============================================================================
/**
    the player's own patterns: DrumPatterns.json in the support folder, shared by every instance.
    Message thread only. The file is read again on every reload(), so two instances stay in step.
*/
class DrumLibrary
{
public:
    explicit DrumLibrary(juce::File file);

    void reload();
    const std::vector<NamedDrumPattern>& getUserPatterns() const noexcept { return user; }

    /** Adds the pattern, or replaces the one with the same name. */
    bool save(NamedDrumPattern pattern, juce::String& error);
    bool remove(const juce::String& name, juce::String& error);

    const juce::File& getFile() const noexcept { return file; }

    /** The recorded kit chosen last (its folder in DrumKits; empty = the synthesized kit), for new instances. */
    const juce::String& getLastKit() const noexcept { return lastKit; }
    void setLastKit(const juce::String& folderName);

private:
    bool write(juce::String& error) const;

    juce::File file;
    std::vector<NamedDrumPattern> user;
    juce::String lastKit;
};

//==============================================================================
/**
    What the drum machine plays: a pattern (factory or the player's), maybe edited and not saved yet.
    Saved with the plugin's state, so a project or the app reopens with the same groove.
    Every change goes to the audio thread through `publish`. Message thread only.
*/
class DrumSession
{
public:
    DrumSession(juce::File libraryFile, std::function<void(const DrumPattern&)> publish);

    const NamedDrumPattern& getCurrent() const noexcept { return current; }
    bool isModified() const noexcept { return modified; }

    /** Plays another pattern (unsaved edits to the current one are dropped). */
    void select(const NamedDrumPattern& pattern);

    /** An edit on the grid: plays at once, saved only with save() or saveAs(). */
    void edit(const DrumPattern& pattern);

    /** Writes the current pattern over the player's pattern of the same name (only for his own). */
    bool save(juce::String& error);

    /** Saves the current pattern as one of the player's, under a new name, and goes on with it. */
    bool saveAs(const juce::String& name, juce::String& error);

    /** Deletes the player's current pattern from the library (it keeps playing, as unsaved). */
    bool removeCurrent(juce::String& error);

    /** The recorded kit (its folder in DrumKits), or empty for the synthesized one. Saved with the state. */
    const juce::String& getKitFolder() const noexcept { return kitFolder; }
    void setKitFolder(const juce::String& folderName);

    DrumLibrary& getLibrary() noexcept { return library; }

    /** Increases on every change (for the UI). */
    int getVersion() const noexcept { return version; }

    juce::var toVar() const;
    void fromVar(const juce::var& v);

private:
    void changed();

    DrumLibrary library;
    std::function<void(const DrumPattern&)> publish;
    NamedDrumPattern current;
    juce::String kitFolder;
    bool modified = false;
    int version = 0;
};

} // namespace dsg
