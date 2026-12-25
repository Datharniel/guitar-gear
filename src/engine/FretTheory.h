#pragma once

#include <juce_core/juce_core.h>

#include <array>
#include <optional>
#include <vector>

/**
    The music theory behind the FretMap page (milestone 13): intervals, chord types, scales, tunings,
    chord shapes in any tuning, scale positions (CAGED, 3 notes per string), arpeggio walks and chord
    naming. Pure functions, no UI; message thread (or tests).

    Ported from the FretMap web app (MIT, the same author as this plugin), with its music data kept as
    it was. Strings are numbered from the lowest: string index 0 is the lowest string, and a tuning is
    the MIDI note of each open string, lowest first.
*/
namespace dsg::fret
{

inline constexpr int minStrings = 3;
inline constexpr int maxStrings = 10;
inline constexpr int minFrets = 12;
inline constexpr int maxFrets = 27;

/** The flat and sharp signs used in every name (U+266D, U+266F). */
juce::String flatSign();
juce::String sharpSign();

//==============================================================================
/** An interval of a chord or scale: its key ("b3"), size, scale degree and name ("minor 3rd"). */
struct Interval
{
    const char* key;
    int semitones;
    int degree; // 1..13
    const char* name;
};

/** How a note colours on the neck: root, 3rd, 5th, 7th, or the rest (2nd, 4th, 6th and extensions). */
enum class Family
{
    root,
    third,
    fifth,
    seventh,
    other
};

/** Every interval, in a fixed order; chords and scales refer to them by index. */
const std::vector<Interval>& intervals();

/** The index of an interval key ("b3"), or -1. */
int intervalIndex(const juce::String& key);

Family familyOf(int interval);

/** "b3" as shown: "♭3". */
juce::String intervalLabel(int interval);

/** Semitones above the root, counting the 9th, 11th and 13th an octave up (the "frets up" column). */
int fretsUp(int interval);

//==============================================================================
struct ChordType
{
    juce::String key, symbol, name;
    std::vector<int> intervals;
    juce::String description;
    std::vector<int> optional; // the notes this chord lists as optional (empty: the usual rule)

    /** The notes a shape may leave out: the ones listed, else a perfect 5th in chords of 4 or more notes. */
    std::vector<int> optionalIntervals() const;
};

struct ScaleType
{
    juce::String key, name, alt;
    std::vector<int> intervals;
    juce::String description;
};

/** A named list of chord or scale keys, for the pickers. */
struct Group
{
    juce::String name;
    juce::StringArray keys;
};

const std::vector<ChordType>& chordTypes();
const std::vector<ScaleType>& scaleTypes();
const std::vector<Group>& chordGroups();
const std::vector<Group>& scaleGroups();

/** By key; the first one when the key is unknown. */
const ChordType& chordType(const juce::String& key);
const ScaleType& scaleType(const juce::String& key);

//==============================================================================
using Tuning = std::vector<int>; // MIDI note of each open string, lowest first

struct TuningPreset
{
    juce::String id, name, instrument;
    Tuning notes;
};

/** The factory tunings, grouped by instrument in menu order. */
const std::vector<TuningPreset>& tuningPresets();

/** The instruments in menu order ("6-string guitar", ..., "6-string bass"). */
const juce::StringArray& instruments();

/** By ID, or nullptr. */
const TuningPreset* findTuningPreset(const juce::String& id);

/** True when the instrument name is a bass. */
bool isBass(const juce::String& instrument);

//==============================================================================
enum class Accidentals
{
    flats,
    sharps
};

/** A root note: pitch class and letter (0 = C ... 6 = B), so E♭ and D♯ are spelled apart. */
struct Root
{
    int pc = 4;
    int letter = 2;

    bool operator==(const Root& other) const { return pc == other.pc && letter == other.letter; }
};

int mod12(int n);

/** "E♭" or "D♯" for a pitch class (the plugin's sharps or flats choice). */
juce::String pitchClassName(int pc, Accidentals accidentals);

/** A pitch class on a letter ("F♯" on F, "G♭" on G); double sharps and flats allowed, beyond that the plain name. */
juce::String spell(int pc, int letter, Accidentals accidentals);

/** The usual spelling of a root for the sharps or flats choice. */
Root rootFor(int pc, Accidentals accidentals);
juce::String rootName(Root root, Accidentals accidentals);

/** The note an interval above a root, spelled from the root's letter ("B♭" for a ♭3 above G). */
juce::String spellInterval(Root root, int interval, Accidentals accidentals);

/** "E2". */
juce::String midiName(int midi, Accidentals accidentals);

/** Pitch classes of intervals on a root, in order. */
std::vector<int> pitchClasses(const std::vector<int>& intervalList, int rootPc);

/** For each pitch class, the first interval that lands on it (-1 for none). */
std::array<int, 12> intervalMap(const std::vector<int>& intervalList, int rootPc);

//==============================================================================
/** A chord shape: the fret on each string (-1 muted, 0 open). */
struct Voicing
{
    std::vector<int> frets;
    int position = 0; // 0 for open shapes, else the lowest fretted fret
    double score = 0.0;
    int bassPc = 0;
};

struct VoicingOptions
{
    bool inversions = false; // another chord note in the bass
    bool stretch = false;    // 5-fret stretches (else 4)
};

/** Every playable shape of a chord in the tuning, by position, the best four at each. */
std::vector<Voicing> findVoicings(const Tuning& tuning, int numFrets, const ChordType& chord, int rootPc, VoicingOptions options);

/** Suggested fingers for a shape (1 index ... 4 pinky, 0 open, -1 not played) and a barre if one finger holds several strings. */
struct Fingering
{
    std::vector<int> fingers;

    struct Barre
    {
        int fret, lowString, highString;
    };

    std::optional<Barre> barre;
};

Fingering fingeringFor(const std::vector<int>& frets);

//==============================================================================
/**
    Where on the neck to show a scale or arpeggio: the whole neck, a fret range, one string,
    a CAGED box or a 3-notes-per-string position.
*/
enum class PositionMode
{
    neck,
    range,
    string,
    caged,
    threeNotesPerString
};

struct FretPosition
{
    int string = 0, fret = 0;
    bool operator==(const FretPosition& other) const { return string == other.string && fret == other.fret; }
};

struct Box
{
    enum class Kind
    {
        window, // every note between two frets (CAGED)
        notes,  // exactly these notes (3 per string)
        string  // one string
    };

    Kind kind = Kind::window;
    juce::String label;
    int low = 0, high = 0;
    int string = 0;                  // Kind::string
    std::vector<FretPosition> notes; // Kind::notes
};

/**
    The string the 6-string "low E" pattern starts from when the tuning has standard intervals
    (4ths, with a major 3rd before the top string; 6 strings or more), else -1.
*/
int standardReference(const Tuning& tuning);

std::vector<Box> cagedBoxes(const Tuning& tuning, int numFrets, const std::vector<int>& intervalList, int rootPc);
std::vector<Box> threeNotesPerStringBoxes(const Tuning& tuning, int numFrets, const std::vector<int>& intervalList, int rootPc);

struct PositionRequest
{
    PositionMode mode = PositionMode::neck;
    int boxIndex = 0;
    int string = 0;
    int rangeLow = 0, rangeHigh = 24;
    bool arpeggio = false; // arpeggios have no 3-notes-per-string positions
};

struct Positions
{
    PositionMode mode = PositionMode::neck; // what is shown (a mode that does not apply falls back to the whole neck)
    std::vector<Box> boxes;
    int index = 0;
    std::optional<Box> box;
    bool cagedAvailable = false, threeNotesAvailable = false;
    int rangeLow = 0, rangeHigh = 24;
};

Positions positionsFor(const Tuning& tuning, int numFrets, const std::vector<int>& intervalList, int rootPc, const PositionRequest& request,
                       Accidentals accidentals);

/** A note shown on the neck: faded (`dim`) when it lies outside the chosen box. */
struct Dot
{
    int string = 0, fret = 0;
    int interval = 0;
    int pc = 0;
    bool dim = false;
};

std::vector<Dot> scaleDots(const Tuning& tuning, int numFrets, const std::vector<int>& intervalList, int rootPc, const Positions& positions);

struct WalkNote
{
    int string = 0, fret = 0, midi = 0;
};

/**
    The notes in order, low to high and back down, one per pitch: what Play plays and Practice lights.
    On the whole neck or a fret range it starts from the lowest root and spans two octaves.
*/
std::vector<WalkNote> walkFor(const Tuning& tuning, int numFrets, const std::vector<int>& intervalList, int rootPc, const Positions& positions);

//==============================================================================
struct ChordMatch
{
    Root root;
    const ChordType* chord = nullptr;
    std::vector<int> missing; // the chord's intervals not played (optional ones)
    double score = 0.0;
    int bassPc = 0;
};

/** Names for the notes held (a fret per string, -1 none), most likely first. Two notes or more. */
std::vector<ChordMatch> nameChord(const Tuning& tuning, const std::vector<int>& picked, Accidentals accidentals);

/** The notes left out: "5th", "5th and 9th"; empty when none is. */
juce::String missingText(const ChordMatch& match);

/** "Am7/G". */
juce::String matchName(const ChordMatch& match, Accidentals accidentals);

//==============================================================================
struct DiatonicChord
{
    juce::String numeral; // "ii", "♭VII7", "vii°"
    Root root;
    const ChordType* chord = nullptr; // nullptr when the stack is not in the chord list
};

/** The chords of the key (7-note scales only; empty otherwise): triads, or 7th chords. */
std::vector<DiatonicChord> diatonicChords(const ScaleType& scale, Root root, bool sevenths);

/** The steps between the notes of a scale, in semitones, back to the octave. */
std::vector<int> scaleSteps(const ScaleType& scale);

/** "H", "W", "W+H", "2W". */
juce::String stepName(int semitones);

std::vector<const ScaleType*> scalesContaining(const ChordType& chord, int rootPc);
std::vector<const ChordType*> chordsInScale(const ScaleType& scale, int rootPc);

} // namespace dsg::fret
