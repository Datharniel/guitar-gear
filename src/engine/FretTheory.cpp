#include "engine/FretTheory.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <set>
#include <unordered_set>

namespace dsg::fret
{

namespace
{
/** Data text with marks for the signs Inter lacks or the source keeps ASCII: {b} flat, {#} sharp, {1/2} one half. */
juce::String text(const char* ascii)
{
    return juce::String::fromUTF8(ascii).replace("{b}", flatSign()).replace("{#}", sharpSign()).replace("{1/2}", juce::String::fromUTF8("\xc2\xbd"));
}

constexpr int naturals[7] { 0, 2, 4, 5, 7, 9, 11 };
const char* const letters[7] { "C", "D", "E", "F", "G", "A", "B" };

std::vector<int> indices(std::initializer_list<const char*> keys)
{
    std::vector<int> out;

    for (const auto* key : keys)
    {
        const int index = intervalIndex(key);
        jassert(index >= 0);
        out.push_back(index);
    }

    return out;
}

bool contains(const std::vector<int>& list, int value)
{
    return std::find(list.begin(), list.end(), value) != list.end();
}

int semis(int interval) { return intervals()[(size_t) interval].semitones; }
int degree(int interval) { return intervals()[(size_t) interval].degree; }
} // namespace

juce::String flatSign() { return juce::String::fromUTF8("\xe2\x99\xad"); }
juce::String sharpSign() { return juce::String::fromUTF8("\xe2\x99\xaf"); }

int mod12(int n) { return ((n % 12) + 12) % 12; }

//==============================================================================
const std::vector<Interval>& intervals()
{
    static const std::vector<Interval> all {
        { "1", 0, 1, "root" },
        { "b2", 1, 2, "minor 2nd" },
        { "2", 2, 2, "major 2nd" },
        { "b3", 3, 3, "minor 3rd" },
        { "3", 4, 3, "major 3rd" },
        { "4", 5, 4, "perfect 4th" },
        { "#4", 6, 4, "augmented 4th" },
        { "b5", 6, 5, "diminished 5th" },
        { "5", 7, 5, "perfect 5th" },
        { "#5", 8, 5, "augmented 5th" },
        { "b6", 8, 6, "minor 6th" },
        { "6", 9, 6, "major 6th" },
        { "bb7", 9, 7, "diminished 7th" },
        { "b7", 10, 7, "minor 7th" },
        { "7", 11, 7, "major 7th" },
        { "b9", 1, 9, "flat 9th" },
        { "9", 2, 9, "9th (2nd up an octave)" },
        { "#9", 3, 9, "sharp 9th" },
        { "11", 5, 11, "11th" },
        { "#11", 6, 11, "sharp 11th" },
        { "13", 9, 13, "13th" },
    };
    return all;
}

int intervalIndex(const juce::String& key)
{
    const auto& all = intervals();

    for (size_t i = 0; i < all.size(); ++i)
        if (key == all[i].key)
            return (int) i;

    return -1;
}

Family familyOf(int interval)
{
    if (interval == 0)
        return Family::root;

    switch (degree(interval))
    {
        case 3: return Family::third;
        case 5: return Family::fifth;
        case 7: return Family::seventh;
        default: return Family::other;
    }
}

juce::String intervalLabel(int interval)
{
    return juce::String(intervals()[(size_t) interval].key).replace("b", flatSign()).replace("#", sharpSign());
}

int fretsUp(int interval)
{
    return semis(interval) + (degree(interval) > 7 ? 12 : 0);
}

//==============================================================================
std::vector<int> ChordType::optionalIntervals() const
{
    if (! optional.empty())
        return optional;

    const int fifth = intervalIndex("5");
    return intervals.size() >= 4 && contains(intervals, fifth) ? std::vector<int> { fifth } : std::vector<int> {};
}

const std::vector<ChordType>& chordTypes()
{
    static const std::vector<ChordType> all = []
    {
        struct Row
        {
            const char *key, *symbol, *name;
            std::initializer_list<const char*> intervals;
            const char* description;
            std::initializer_list<const char*> optional = std::initializer_list<const char*>(); // not {}: MSVC rejects it here (C2797)
        };

        const Row rows[] {
            { "maj", "", "major", { "1", "3", "5" }, "Bright and stable. A root, a major 3rd and a perfect 5th." },
            { "m", "m", "minor", { "1", "b3", "5" }, "Darker and more serious than major. Only the 3rd changes: it drops one fret." },
            { "5", "5", "power chord", { "1", "5" },
              "No 3rd, so it is neither major nor minor. Stays clear under heavy distortion, which is why rock and metal riffs live on it." },
            { "sus2", "sus2", "suspended 2nd", { "1", "2", "5" }, "The 3rd is swapped for the 2nd. Open, airy and unresolved." },
            { "sus4", "sus4", "suspended 4th", { "1", "4", "5" }, "The 3rd is swapped for the 4th. Tense, it wants to fall back to the major chord." },
            { "dim", "dim", "diminished", { "1", "b3", "b5" }, "Two minor 3rds stacked. Unstable and tense; often used as a passing chord." },
            { "aug", "aug", "augmented", { "1", "3", "#5" }, "Two major 3rds stacked. Dreamy and unsettled. The shape repeats every 4 frets." },
            { "6", "6", "major 6th", { "1", "3", "5", "6" }, "Sweet, vintage sound. Common in swing, surf and old rock and roll." },
            { "m6", "m6", "minor 6th", { "1", "b3", "5", "6" }, "Minor with a bittersweet, slightly mysterious colour." },
            { "7", "7", "dominant 7th", { "1", "3", "5", "b7" }, "Bluesy and restless. It pulls strongly toward the chord a 4th above it." },
            { "maj7", "maj7", "major 7th", { "1", "3", "5", "7" }, "Lush and soft. Soul, neo-soul and ballads." },
            { "m7", "m7", "minor 7th", { "1", "b3", "5", "b7" }, "A smoother, more relaxed minor." },
            { "mmaj7", "m(maj7)", "minor major 7th", { "1", "b3", "5", "7" }, "Dark and cinematic. The spy-movie chord." },
            { "m7b5", "m7{b}5", "half-diminished", { "1", "b3", "b5", "b7" }, "The ii chord of minor keys. Tense, but softer than a full diminished 7th." },
            { "dim7", "dim7", "diminished 7th", { "1", "b3", "b5", "bb7" }, "Every note is a minor 3rd apart, so the same shape repeats every 3 frets." },
            { "7sus4", "7sus4", "dominant 7th sus4", { "1", "4", "5", "b7" }, "A dominant 7th with the 4th instead of the 3rd. Funky and open." },
            { "add9", "add9", "add 9", { "1", "3", "5", "9" }, "Major with a shimmering 9th on top. Very common in pop and post-rock." },
            { "madd9", "m(add9)", "minor add 9", { "1", "b3", "5", "9" },
              "Minor with a 9th. Moody and atmospheric; a staple of clean metalcore and post-rock parts." },
            { "9", "9", "dominant 9th", { "1", "3", "5", "b7", "9" }, "A dominant 7th with a 9th added. Funk and blues." },
            { "maj9", "maj9", "major 9th", { "1", "3", "5", "7", "9" }, "A major 7th with a 9th added. Warm and jazzy." },
            { "m9", "m9", "minor 9th", { "1", "b3", "5", "b7", "9" }, "A minor 7th with a 9th added. Smooth and modern." },
            { "7s9", "7{#}9", "dominant 7{#}9", { "1", "3", "5", "b7", "#9" },
              "Has the major 3rd and the minor 3rd (as {#}9) at once. Gritty; known as the Hendrix chord." },
            { "maj7s5", "maj7{#}5", "augmented major 7th", { "1", "3", "#5", "7" },
              "An augmented triad with a major 7th. Shows up in harmonic and melodic minor." },
            { "majb5", "({b}5)", "major flat 5", { "1", "3", "b5" },
              "A major triad with a lowered 5th. Tense and unusual; it appears inside the double harmonic and Hungarian minor scales." },
            { "69", "6/9", "major 6/9", { "1", "3", "5", "6", "9" }, "A major chord with the 6th and the 9th, and no 7th. Open and sweet; a classic last chord in jazz, funk and swing." },
            { "m69", "m6/9", "minor 6/9", { "1", "b3", "5", "6", "9" }, "A minor chord with the 6th and the 9th. Cool and jazzy; it works as a home chord in minor." },
            { "add11", "add11", "add 11", { "1", "3", "5", "11" }, "Major with the 11th (the 4th, up an octave) and the 3rd kept. Ringing and folky; open strings make it easy." },
            { "9sus4", "9sus4", "dominant 9th sus4", { "1", "4", "5", "b7", "9" }, "A 9th chord with the 4th instead of the 3rd. Smooth and floating; soul, gospel and pop." },
            { "11", "11", "dominant 11th", { "1", "3", "5", "b7", "9", "11" }, "A 9th chord with the 11th on top. The 3rd clashes with the 11th, so guitarists usually leave it out, which makes it the same shape as 9sus4.", { "5", "3" } },
            { "m11", "m11", "minor 11th", { "1", "b3", "5", "b7", "9", "11" }, "A minor 7th with the 9th and the 11th. Wide and mellow; soul, jazz and ambient parts. The 5th and the 9th can be left out.", { "5", "9" } },
            { "13", "13", "dominant 13th", { "1", "3", "5", "b7", "9", "13" }, "A dominant 7th with the 9th and the 13th (the 6th, up an octave). Rich and funky. The 5th and the 9th can be left out; the 11th always is.", { "5", "9" } },
            { "maj13", "maj13", "major 13th", { "1", "3", "5", "7", "9", "13" }, "A major 7th with the 9th and the 13th. Lush and jazzy. The 5th and the 9th can be left out; the 11th always is.", { "5", "9" } },
            { "m13", "m13", "minor 13th", { "1", "b3", "5", "b7", "9", "13" }, "A minor 7th with the 9th and the 13th. The sound of the Dorian mode in one chord. The 5th and the 9th can be left out; the 11th always is.", { "5", "9" } },
            { "7b5", "7{b}5", "dominant 7{b}5", { "1", "3", "b5", "b7" }, "A dominant 7th with a lowered 5th. Tense; the same four notes also make the 7{b}5 chord a tritone away." },
            { "7s5", "7{#}5", "dominant 7{#}5", { "1", "3", "#5", "b7" }, "A dominant 7th with a raised 5th, also written aug7 or 7+. Pushes hard to the chord a 4th above; blues and jazz turnarounds." },
            { "7b9", "7{b}9", "dominant 7{b}9", { "1", "3", "5", "b7", "b9" }, "A dominant 7th with a flat 9th. Dark and dramatic; it leads to a minor chord. Without its root it is a diminished 7th chord." },
            { "7s11", "7{#}11", "dominant 7{#}11", { "1", "3", "5", "b7", "#11" }, "A dominant 7th with a raised 11th. Bright and edgy; jazz, fusion and film scores." },
            { "maj7s11", "maj7{#}11", "major 7{#}11", { "1", "3", "5", "7", "#11" }, "A major 7th with a raised 11th. The dreamy sound of the Lydian mode." },
        };

        std::vector<ChordType> list;

        for (const auto& row : rows)
            list.push_back({ row.key, text(row.symbol), text(row.name), indices(row.intervals), text(row.description), indices(row.optional) });

        return list;
    }();
    return all;
}

const std::vector<ScaleType>& scaleTypes()
{
    static const std::vector<ScaleType> all = []
    {
        struct Row
        {
            const char *key, *name, *alt;
            std::initializer_list<const char*> intervals;
            const char* description;
        };

        const Row rows[] {
            { "major", "major", "Ionian mode", { "1", "2", "3", "4", "5", "6", "7" },
              "The reference scale everything else is measured against. Happy and resolved." },
            { "minor", "minor", "natural minor, Aeolian mode", { "1", "2", "b3", "4", "5", "b6", "b7" },
              "Sad, dark and dramatic. The basis of most rock and metal written in minor keys." },
            { "minor_pent", "minor pentatonic", "5 notes", { "1", "b3", "4", "5", "b7" },
              "The natural minor without the 2nd and {b}6th. The first scale most guitarists learn and the core of blues and rock soloing." },
            { "major_pent", "major pentatonic", "5 notes", { "1", "2", "3", "5", "6" },
              "The major scale without the 4th and 7th. No half steps, so it is hard to hit a wrong note. Country, rock and pop." },
            { "blues", "blues", "minor pentatonic + {b}5", { "1", "b3", "4", "b5", "5", "b7" },
              "Minor pentatonic with the {b}5 \"blue note\" added. Bend into it or slide through it." },
            { "dorian", "Dorian", "minor with a major 6th", { "1", "2", "b3", "4", "5", "6", "b7" },
              "Minor with a raised 6th. Dark but with a hopeful lift. Funk, Santana, Pink Floyd." },
            { "phrygian", "Phrygian", "minor with a {b}2", { "1", "b2", "b3", "4", "5", "b6", "b7" },
              "Minor with a flat 2nd. That half step above the root sounds menacing, which makes it a metal favourite." },
            { "lydian", "Lydian", "major with a {#}4", { "1", "2", "3", "#4", "5", "6", "7" },
              "Major with a raised 4th. Floating and dreamy. Film scores, Satriani and Vai." },
            { "mixolydian", "Mixolydian", "major with a {b}7", { "1", "2", "3", "4", "5", "6", "b7" },
              "Major with a flat 7th. The sound of bluesy, rock-and-roll major." },
            { "locrian", "Locrian", "{b}2 and {b}5", { "1", "b2", "b3", "4", "b5", "b6", "b7" },
              "Flat 2nd and flat 5th, so even its home chord is diminished. Very unstable; used for dissonant, heavy riffs." },
            { "harm_minor", "harmonic minor", "minor with a major 7th", { "1", "2", "b3", "4", "5", "b6", "7" },
              "Natural minor with a raised 7th. Exotic and neoclassical; the wide gap between {b}6 and 7 is the signature sound." },
            { "mel_minor", "melodic minor", "minor with major 6th and 7th", { "1", "2", "b3", "4", "5", "6", "7" },
              "Minor with a raised 6th and 7th. Smooth, jazzy minor." },
            { "phryg_dom", "Phrygian dominant", "5th mode of harmonic minor", { "1", "b2", "3", "4", "5", "b6", "b7" },
              "Phrygian with a major 3rd. Middle-Eastern, flamenco and metal." },
            { "whole", "whole tone", "6 notes, all whole steps", { "1", "2", "3", "#4", "#5", "b7" },
              "Every step is a whole step. Floating and ambiguous, like a dream sequence." },
            { "dim_hw", "diminished (half-whole)", "8 notes, symmetrical", { "1", "b2", "b3", "3", "#4", "5", "6", "b7" },
              "Alternating half and whole steps. Repeats every 3 frets. Fits dominant 7{b}9 chords and sounds great in heavy, chromatic riffs." },
            { "double_harm", "double harmonic major", "Byzantine or Arabic scale", { "1", "b2", "3", "4", "5", "b6", "7" },
              "Two wide 1{1/2}-step gaps ({b}2 to 3 and {b}6 to 7) give it a strongly Middle-Eastern sound. Film scores, flamenco, and "
              "progressive and oriental metal." },
            { "hung_minor", "Hungarian minor", "double harmonic minor", { "1", "2", "b3", "#4", "5", "b6", "7" },
              "Harmonic minor with a raised 4th. Dark, dramatic and exotic. It is the 4th mode of double harmonic major." },
        };

        std::vector<ScaleType> list;

        for (const auto& row : rows)
            list.push_back({ row.key, text(row.name), text(row.alt), indices(row.intervals), text(row.description) });

        return list;
    }();
    return all;
}

const std::vector<Group>& chordGroups()
{
    static const std::vector<Group> all {
        { "Triads", { "maj", "m", "dim", "aug", "majb5" } },
        { "Power and suspended", { "5", "sus2", "sus4", "7sus4", "9sus4" } },
        { "6th and 7th chords", { "6", "m6", "69", "m69", "7", "maj7", "m7", "mmaj7", "m7b5", "dim7", "maj7s5" } },
        { "Added and extended", { "add9", "madd9", "add11", "9", "maj9", "m9", "11", "m11", "13", "maj13", "m13" } },
        { "Altered", { "7b5", "7s5", "7b9", "7s9", "7s11", "maj7s11" } },
    };
    return all;
}

const std::vector<Group>& scaleGroups()
{
    static const std::vector<Group> all {
        { "Major and its modes", { "major", "dorian", "phrygian", "lydian", "mixolydian", "minor", "locrian" } },
        { "Pentatonic and blues", { "minor_pent", "major_pent", "blues" } },
        { "Harmonic and melodic minor", { "harm_minor", "mel_minor", "phryg_dom" } },
        { "Exotic", { "double_harm", "hung_minor" } },
        { "Symmetrical", { "whole", "dim_hw" } },
    };
    return all;
}

const ChordType& chordType(const juce::String& key)
{
    for (const auto& c : chordTypes())
        if (c.key == key)
            return c;

    return chordTypes().front();
}

const ScaleType& scaleType(const juce::String& key)
{
    for (const auto& s : scaleTypes())
        if (s.key == key)
            return s;

    return scaleTypes().front();
}

//==============================================================================
const std::vector<TuningPreset>& tuningPresets()
{
    static const std::vector<TuningPreset> all = []
    {
        const auto g6 = "6-string guitar", g7 = "7-string guitar", g8 = "8-string guitar", g9 = "9-string guitar";
        const auto b4 = "4-string bass", b5 = "5-string bass", b6 = "6-string bass";

        std::vector<TuningPreset> list {
            { "e_std", "E standard", g6, { 40, 45, 50, 55, 59, 64 } },
            { "drop_d", "Drop D", g6, { 38, 45, 50, 55, 59, 64 } },
            { "eb_std", "E{b} standard", g6, { 39, 44, 49, 54, 58, 63 } },
            { "d_std", "D standard", g6, { 38, 43, 48, 53, 57, 62 } },
            { "drop_c", "Drop C", g6, { 36, 43, 48, 53, 57, 62 } },
            { "c_std", "C standard", g6, { 36, 41, 46, 51, 55, 60 } },
            { "drop_b", "Drop B", g6, { 35, 42, 47, 52, 56, 61 } },
            { "b_std6", "B standard", g6, { 35, 40, 45, 50, 54, 59 } },
            { "drop_as", "Drop A{#}", g6, { 34, 41, 46, 51, 55, 60 } },
            { "drop_a6", "Drop A", g6, { 33, 40, 45, 50, 54, 59 } },
            { "dadgad", "DADGAD", g6, { 38, 45, 50, 55, 57, 62 } },
            { "open_g", "Open G", g6, { 38, 43, 50, 55, 59, 62 } },
            { "open_d", "Open D", g6, { 38, 45, 50, 54, 57, 62 } },
            { "open_e", "Open E", g6, { 40, 47, 52, 56, 59, 64 } },
            { "b7", "B standard", g7, { 35, 40, 45, 50, 55, 59, 64 } },
            { "drop_a7", "Drop A", g7, { 33, 40, 45, 50, 55, 59, 64 } },
            { "a_std7", "A standard", g7, { 33, 38, 43, 48, 53, 57, 62 } },
            { "drop_g7", "Drop G", g7, { 31, 38, 43, 48, 53, 57, 62 } },
            { "fs8", "F{#} standard", g8, { 30, 35, 40, 45, 50, 55, 59, 64 } },
            { "drop_e8s", "Drop E", g8, { 28, 35, 40, 45, 50, 55, 59, 64 } },
            { "drop_e8", "Drop E variant", g8, { 28, 33, 40, 45, 50, 55, 59, 64 } },
            { "e_std8", "E standard", g8, { 28, 33, 38, 43, 48, 53, 57, 62 } },
            { "cs9", "C{#} standard", g9, { 25, 30, 35, 40, 45, 50, 55, 59, 64 } },
            { "drop_b9", "Drop B", g9, { 23, 30, 35, 40, 45, 50, 55, 59, 64 } },
            { "b_std9", "B standard", g9, { 23, 28, 33, 38, 43, 48, 53, 57, 62 } },
            { "bass_e", "E standard", b4, { 28, 33, 38, 43 } },
            { "bass_dropd", "Drop D", b4, { 26, 33, 38, 43 } },
            { "bass_d", "D standard", b4, { 26, 31, 36, 41 } },
            { "bass_bead", "BEAD", b4, { 23, 28, 33, 38 } },
            { "bass_5", "B standard", b5, { 23, 28, 33, 38, 43 } },
            { "bass_5a", "Drop A", b5, { 21, 28, 33, 38, 43 } },
            { "bass_6", "B standard", b6, { 23, 28, 33, 38, 43, 48 } },
        };

        for (auto& preset : list)
            preset.name = text(preset.name.toRawUTF8());

        return list;
    }();
    return all;
}

const juce::StringArray& instruments()
{
    static const juce::StringArray all = []
    {
        juce::StringArray names;

        for (const auto& preset : tuningPresets())
            names.addIfNotAlreadyThere(preset.instrument);

        return names;
    }();
    return all;
}

const TuningPreset* findTuningPreset(const juce::String& id)
{
    for (const auto& preset : tuningPresets())
        if (preset.id == id)
            return &preset;

    return nullptr;
}

bool isBass(const juce::String& instrument) { return instrument.containsIgnoreCase("bass"); }

//==============================================================================
juce::String pitchClassName(int pc, Accidentals accidentals)
{
    static const char* const sharps[12] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    static const char* const flats[12] { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };
    const juce::String name = (accidentals == Accidentals::flats ? flats : sharps)[mod12(pc)];
    return name.substring(0, 1) + name.substring(1).replace("b", flatSign()).replace("#", sharpSign());
}

juce::String spell(int pc, int letter, Accidentals accidentals)
{
    letter = ((letter % 7) + 7) % 7;
    int offset = mod12(pc - naturals[letter]);

    if (offset > 6)
        offset -= 12;

    if (std::abs(offset) > 2)
        return pitchClassName(pc, accidentals);

    juce::String name(letters[letter]);

    for (int i = 0; i < std::abs(offset); ++i)
        name << (offset > 0 ? sharpSign() : flatSign());

    return name;
}

Root rootFor(int pc, Accidentals accidentals)
{
    // The letter of each pitch class's usual spelling, with flats or with sharps.
    static constexpr int flatLetters[12] { 0, 1, 1, 2, 2, 3, 4, 4, 5, 5, 6, 6 };
    static constexpr int sharpLetters[12] { 0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6 };
    pc = mod12(pc);
    return { pc, (accidentals == Accidentals::flats ? flatLetters : sharpLetters)[pc] };
}

juce::String rootName(Root root, Accidentals accidentals) { return spell(root.pc, root.letter, accidentals); }

juce::String spellInterval(Root root, int interval, Accidentals accidentals)
{
    return spell(root.pc + semis(interval), (root.letter + degree(interval) - 1) % 7, accidentals);
}

juce::String midiName(int midi, Accidentals accidentals)
{
    return pitchClassName(midi, accidentals) + juce::String((int) std::floor(midi / 12.0) - 1);
}

std::vector<int> pitchClasses(const std::vector<int>& intervalList, int rootPc)
{
    std::vector<int> out;

    for (const int interval : intervalList)
        out.push_back(mod12(rootPc + semis(interval)));

    return out;
}

std::array<int, 12> intervalMap(const std::vector<int>& intervalList, int rootPc)
{
    std::array<int, 12> map;
    map.fill(-1);

    for (const int interval : intervalList)
    {
        auto& slot = map[(size_t) mod12(rootPc + semis(interval))];

        if (slot < 0)
            slot = interval;
    }

    return map;
}

//==============================================================================
std::vector<Voicing> findVoicings(const Tuning& tuning, int numFrets, const ChordType& chord, int rootPc, VoicingOptions options)
{
    const int numStrings = (int) tuning.size();
    rootPc = mod12(rootPc);
    const auto pcs = pitchClasses(chord.intervals, rootPc);
    std::array<bool, 12> inChord {};

    for (const int pc : pcs)
        inChord[(size_t) pc] = true;

    const auto optional = pitchClasses(chord.optionalIntervals(), rootPc);
    std::vector<int> required;

    for (const int pc : pcs)
        if (! contains(optional, pc) && ! contains(required, pc))
            required.push_back(pc);

    const int span = options.stretch ? 4 : 3;
    const int minStringsPlayed = std::max(2, (int) required.size());
    const int maxStringsPlayed = std::min(numStrings, 6);

    std::vector<Voicing> found;
    std::set<std::vector<int>> seen;
    std::vector<int> current((size_t) numStrings, -1);

    const auto check = [&]
    {
        std::array<bool, 12> have {};
        int played = 0, opens = 0, roots = 0, lowestMidi = 1000;
        int low = 1000, high = -1, fretted = 0;

        for (int i = 0; i < numStrings; ++i)
        {
            const int f = current[(size_t) i];

            if (f < 0)
                continue;

            const int midi = tuning[(size_t) i] + f;
            have[(size_t) mod12(midi)] = true;
            ++played;
            opens += f == 0 ? 1 : 0;
            roots += mod12(midi) == rootPc ? 1 : 0;
            lowestMidi = std::min(lowestMidi, midi);

            if (f > 0)
            {
                ++fretted;
                low = std::min(low, f);
                high = std::max(high, f);
            }
        }

        for (const int pc : required)
            if (! have[(size_t) pc])
                return;

        int fingers = 0;

        if (fretted > 0)
        {
            if (high - low > span)
                return;

            int atLowest = 0;

            for (const int f : current)
                atLowest += f == low ? 1 : 0;

            fingers = fretted;

            if (fingers > 4)
                fingers = atLowest >= 2 ? fretted - atLowest + 1 : fretted;

            if (fingers > 4)
                return;
        }
        else
        {
            low = high = 0;
        }

        if (! seen.insert(current).second)
            return;

        double score = played * 2.0 + opens * 1.2 - (high - low) * 0.4 - fingers * 0.3 + (roots > 1 ? 0.6 : 0.0);

        for (const int pc : optional)
            score += have[(size_t) pc] ? 0.5 : 0.0;

        if (opens > 0 && low > 7)
            score -= 3.0;

        Voicing v;
        v.frets = current;
        v.position = (fretted == 0 || (opens > 0 && high <= 4)) ? 0 : low;
        v.score = score;
        v.bassPc = mod12(lowestMidi);
        found.push_back(std::move(v));
    };

    std::vector<std::vector<int>> choices((size_t) numStrings);

    for (int window = 0; window < numFrets; ++window)
    {
        const int lo = std::max(1, window), hi = std::min(numFrets, lo + span);
        const bool allowOpen = window <= 7;

        for (int i = 0; i < numStrings; ++i)
        {
            auto& list = choices[(size_t) i];
            list.clear();
            const int open = tuning[(size_t) i];

            if (allowOpen && inChord[(size_t) mod12(open)])
                list.push_back(0);

            for (int f = lo; f <= hi; ++f)
                if (inChord[(size_t) mod12(open + f)])
                    list.push_back(f);
        }

        for (int first = 0; first < numStrings; ++first)
        {
            for (int last = first + minStringsPlayed - 1; last < numStrings && last - first + 1 <= maxStringsPlayed; ++last)
            {
                std::fill(current.begin(), current.end(), -1);

                std::function<void(int)> search = [&](int i)
                {
                    if (i > last)
                    {
                        check();
                        return;
                    }

                    for (const int f : choices[(size_t) i])
                    {
                        if (i == first && ! options.inversions && mod12(tuning[(size_t) i] + f) != rootPc)
                            continue;

                        current[(size_t) i] = f;
                        search(i + 1);
                    }

                    current[(size_t) i] = -1;
                };

                search(first);
            }
        }
    }

    // By position, the best four of each (ties keep the order they were found in).
    std::map<int, std::vector<Voicing>> byPosition;

    for (auto& v : found)
        byPosition[v.position].push_back(std::move(v));

    std::vector<Voicing> result;

    for (auto& [position, list] : byPosition)
    {
        std::stable_sort(list.begin(), list.end(), [](const Voicing& a, const Voicing& b) { return a.score > b.score; });

        for (size_t k = 0; k < list.size() && k < 4; ++k)
            result.push_back(list[k]);
    }

    return result;
}

Fingering fingeringFor(const std::vector<int>& frets)
{
    Fingering out;
    out.fingers.assign(frets.size(), -1);

    struct Note
    {
        int string, fret;
    };

    std::vector<Note> fretted;

    for (size_t i = 0; i < frets.size(); ++i)
    {
        if (frets[i] == 0)
            out.fingers[i] = 0;
        else if (frets[i] > 0)
            fretted.push_back({ (int) i, frets[i] });
    }

    if (fretted.empty())
        return out;

    std::stable_sort(fretted.begin(), fretted.end(), [](const Note& a, const Note& b) { return a.fret != b.fret ? a.fret < b.fret : a.string < b.string; });
    const int lowest = fretted.front().fret;
    std::vector<Note> rest = fretted;
    int start = 0;

    if (fretted.size() > 4)
    {
        std::vector<Note> bar;

        for (const auto& n : fretted)
            if (n.fret == lowest)
                bar.push_back(n);

        if (bar.size() >= 2)
        {
            int low = 1000, high = -1;

            for (const auto& n : bar)
            {
                out.fingers[(size_t) n.string] = 1;
                low = std::min(low, n.string);
                high = std::max(high, n.string);
            }

            rest.clear();

            for (const auto& n : fretted)
                if (n.fret != lowest)
                    rest.push_back(n);

            start = 1;
            out.barre = Fingering::Barre { lowest, low, high };
        }
    }

    std::vector<int> fingers;
    int previous = start;

    for (const auto& n : rest)
        fingers.push_back(previous = std::max(previous + 1, 1 + (n.fret - lowest)));

    if (std::any_of(fingers.begin(), fingers.end(), [](int f) { return f > 4; }))
    {
        previous = start;

        for (auto& f : fingers)
            f = previous = std::min(4, previous + 1);
    }

    for (size_t k = 0; k < rest.size(); ++k)
        out.fingers[(size_t) rest[k].string] = fingers[k];

    return out;
}

//==============================================================================
int standardReference(const Tuning& tuning)
{
    const int n = (int) tuning.size();

    if (n < 6)
        return -1;

    for (int i = 0; i < n - 1; ++i)
        if (tuning[(size_t) i + 1] - tuning[(size_t) i] != (i == n - 3 ? 4 : 5))
            return -1;

    return n - 6;
}

std::vector<Box> cagedBoxes(const Tuning& tuning, int numFrets, const std::vector<int>& intervalList, int rootPc)
{
    const int reference = standardReference(tuning);

    if (reference < 0)
        return {};

    const bool minor = contains(intervalList, intervalIndex("b3")) && ! contains(intervalList, intervalIndex("3"));
    const auto pentatonic = minor ? indices({ "1", "b3", "4", "5", "b7" }) : indices({ "1", "2", "3", "5", "6" });
    const char* const majorShapes[5] { "E", "D", "C", "A", "G" };
    const char* const minorShapes[5] { "Em", "Dm", "Cm", "Am", "Gm" };
    const auto pcs = pitchClasses(pentatonic, mod12(rootPc));
    std::array<bool, 12> inScale {};

    for (const int pc : pcs)
        inScale[(size_t) pc] = true;

    const int numStrings = (int) tuning.size();
    const int strings = numStrings - reference;
    std::vector<Box> out;

    for (size_t j = 0; j < pcs.size(); ++j)
    {
        const int startFret = mod12(pcs[j] - tuning[(size_t) reference]);

        for (const int base : { startFret, startFret + 12, startFret + 24 })
        {
            std::vector<int> sequence;

            for (int m = tuning[(size_t) reference] + base; (int) sequence.size() < 2 * strings; ++m)
                if (inScale[(size_t) mod12(m)])
                    sequence.push_back(m);

            int low = 99, high = -99;
            bool ok = true;

            for (int s = reference; s < numStrings; ++s)
            {
                for (int q = 0; q < 2; ++q)
                {
                    const int fret = sequence[(size_t) (2 * (s - reference) + q)] - tuning[(size_t) s];
                    ok = ok && fret >= 0;
                    low = std::min(low, fret);
                    high = std::max(high, fret);
                }
            }

            if (! ok)
                continue;

            if (high > numFrets)
                break;

            Box box;
            box.kind = Box::Kind::window;
            box.label = juce::String(minor ? minorShapes[j] : majorShapes[j]) + " shape";
            box.low = low;
            box.high = high;
            out.push_back(box);
        }
    }

    std::stable_sort(out.begin(), out.end(), [](const Box& a, const Box& b) { return a.low < b.low; });
    return out;
}

std::vector<Box> threeNotesPerStringBoxes(const Tuning& tuning, int numFrets, const std::vector<int>& intervalList, int rootPc)
{
    const int numStrings = (int) tuning.size();
    rootPc = mod12(rootPc);
    std::array<bool, 12> inScale {};

    for (const int pc : pitchClasses(intervalList, rootPc))
        inScale[(size_t) pc] = true;

    std::vector<Box> out;

    for (const int interval : intervalList)
    {
        const int pc = mod12(rootPc + semis(interval));
        const int startFret = mod12(pc - tuning[0]);

        for (const int base : { startFret, startFret + 12, startFret + 24 })
        {
            std::vector<int> sequence;

            for (int m = tuning[0] + base; (int) sequence.size() < 3 * numStrings; ++m)
                if (inScale[(size_t) mod12(m)])
                    sequence.push_back(m);

            Box box;
            box.kind = Box::Kind::notes;
            bool ok = true, over = false;

            for (int s = 0; s < numStrings; ++s)
            {
                for (int q = 0; q < 3; ++q)
                {
                    const int fret = sequence[(size_t) (3 * s + q)] - tuning[(size_t) s];
                    ok = ok && fret >= 0;
                    over = over || fret > numFrets;
                    box.notes.push_back({ s, fret });
                }
            }

            if (! ok)
                continue;

            if (over)
                break;

            box.low = 1000;
            box.high = -1000;

            for (const auto& n : box.notes)
            {
                box.low = std::min(box.low, n.fret);
                box.high = std::max(box.high, n.fret);
            }

            box.label = intervalLabel(interval); // the start, until the boxes are numbered below
            out.push_back(box);
        }
    }

    std::stable_sort(out.begin(), out.end(), [](const Box& a, const Box& b) { return a.low != b.low ? a.low < b.low : a.high < b.high; });

    for (size_t i = 0; i < out.size(); ++i)
        out[i].label = "Position " + juce::String((int) i + 1) + ", from " + out[i].label;

    return out;
}

Positions positionsFor(const Tuning& tuning, int numFrets, const std::vector<int>& intervalList, int rootPc, const PositionRequest& request,
                       Accidentals accidentals)
{
    Positions p;
    const int numStrings = (int) tuning.size();
    p.cagedAvailable = standardReference(tuning) >= 0;
    p.threeNotesAvailable = ! request.arpeggio && intervalList.size() >= 6;
    p.rangeLow = juce::jlimit(0, numFrets, std::min(request.rangeLow, request.rangeHigh));
    p.rangeHigh = juce::jlimit(0, numFrets, std::max(request.rangeLow, request.rangeHigh));
    p.mode = request.mode;

    if ((p.mode == PositionMode::caged && ! p.cagedAvailable) || (p.mode == PositionMode::threeNotesPerString && ! p.threeNotesAvailable))
        p.mode = PositionMode::neck;

    if (p.mode == PositionMode::caged)
        p.boxes = cagedBoxes(tuning, numFrets, intervalList, rootPc);
    else if (p.mode == PositionMode::threeNotesPerString)
        p.boxes = threeNotesPerStringBoxes(tuning, numFrets, intervalList, rootPc);

    if ((p.mode == PositionMode::caged || p.mode == PositionMode::threeNotesPerString) && p.boxes.empty())
        p.mode = PositionMode::neck;

    if (! p.boxes.empty())
    {
        p.index = juce::jlimit(0, (int) p.boxes.size() - 1, request.boxIndex);
        p.box = p.boxes[(size_t) p.index];
    }

    if (p.mode == PositionMode::string)
    {
        const int i = juce::jlimit(0, numStrings - 1, request.string);
        Box box;
        box.kind = Box::Kind::string;
        box.string = i;
        box.low = 0;
        box.high = numFrets;
        box.label = "string " + juce::String(numStrings - i) + " (" + pitchClassName(tuning[(size_t) i], accidentals) + ")";
        p.box = box;
    }

    return p;
}

std::vector<Dot> scaleDots(const Tuning& tuning, int numFrets, const std::vector<int>& intervalList, int rootPc, const Positions& positions)
{
    const auto map = intervalMap(intervalList, mod12(rootPc));
    const int numStrings = (int) tuning.size();
    std::vector<Dot> dots;

    const auto inside = [&](int i, int f)
    {
        if (! positions.box)
        {
            if (positions.mode == PositionMode::range)
                return f >= positions.rangeLow && f <= positions.rangeHigh;

            return true;
        }

        const auto& box = *positions.box;

        switch (box.kind)
        {
            case Box::Kind::string: return i == box.string;
            case Box::Kind::window: return f >= box.low && f <= box.high;
            case Box::Kind::notes: return std::find(box.notes.begin(), box.notes.end(), FretPosition { i, f }) != box.notes.end();
        }

        return true;
    };

    const bool hideOutside = ! positions.box || positions.box->kind == Box::Kind::string;

    for (int i = 0; i < numStrings; ++i)
    {
        for (int f = 0; f <= numFrets; ++f)
        {
            const int pc = mod12(tuning[(size_t) i] + f);
            const int interval = map[(size_t) pc];

            if (interval < 0)
                continue;

            const bool in = inside(i, f);

            if (hideOutside && ! in)
                continue;

            dots.push_back({ i, f, interval, pc, ! in });
        }
    }

    return dots;
}

std::vector<WalkNote> walkFor(const Tuning& tuning, int numFrets, const std::vector<int>& intervalList, int rootPc, const Positions& positions)
{
    std::vector<WalkNote> notes;

    for (const auto& d : scaleDots(tuning, numFrets, intervalList, rootPc, positions))
        if (! d.dim)
            notes.push_back({ d.string, d.fret, tuning[(size_t) d.string] + d.fret });

    std::stable_sort(notes.begin(), notes.end(), [](const WalkNote& a, const WalkNote& b) { return a.midi != b.midi ? a.midi < b.midi : a.string < b.string; });

    std::vector<WalkNote> up;

    for (const auto& n : notes)
        if (up.empty() || up.back().midi != n.midi)
            up.push_back(n);

    if (! positions.box)
    {
        const auto firstRoot = std::find_if(up.begin(), up.end(), [&](const WalkNote& n) { return mod12(n.midi) == mod12(rootPc); });

        if (firstRoot != up.end())
            up.erase(up.begin(), firstRoot);

        if (! up.empty())
        {
            const int top = up.front().midi + 24;
            up.erase(std::remove_if(up.begin(), up.end(), [top](const WalkNote& n) { return n.midi > top; }), up.end());
        }
    }

    if (up.size() > 1)
        for (size_t k = up.size() - 2; k >= 1; --k)
            up.push_back(up[k]);

    return up;
}

//==============================================================================
std::vector<ChordMatch> nameChord(const Tuning& tuning, const std::vector<int>& picked, Accidentals accidentals)
{
    std::vector<int> notes;

    for (size_t i = 0; i < picked.size() && i < tuning.size(); ++i)
        if (picked[i] >= 0)
            notes.push_back(tuning[i] + picked[i]);

    if (notes.size() < 2)
        return {};

    const int bass = mod12(*std::min_element(notes.begin(), notes.end()));
    std::vector<int> played; // pitch classes in the order the strings give them
    std::array<bool, 12> isPlayed {};

    for (const int m : notes)
    {
        if (! isPlayed[(size_t) mod12(m)])
            played.push_back(mod12(m));

        isPlayed[(size_t) mod12(m)] = true;
    }

    std::vector<ChordMatch> matches;

    for (const int r : played)
    {
        for (const auto& chord : chordTypes())
        {
            std::array<bool, 12> inChord {};
            const auto pcs = pitchClasses(chord.intervals, r);

            for (const int pc : pcs)
                inChord[(size_t) pc] = true;

            if (std::any_of(played.begin(), played.end(), [&](int pc) { return ! inChord[(size_t) pc]; }))
                continue;

            std::vector<int> missing;

            for (const int interval : chord.intervals)
                if (! isPlayed[(size_t) mod12(r + semis(interval))])
                    missing.push_back(interval);

            const auto optional = chord.optionalIntervals();

            if (std::any_of(missing.begin(), missing.end(), [&](int interval) { return ! contains(optional, interval); }))
                continue;

            const double score = (r == bass ? 10.0 : 0.0) + 3.0 - 3.0 * (double) missing.size() - (double) chord.intervals.size() * 0.6
                               - (chord.key == "aug" || chord.key == "dim7" ? 1.0 : 0.0);
            matches.push_back({ rootFor(r, accidentals), &chord, missing, score, bass });
        }
    }

    std::stable_sort(matches.begin(), matches.end(), [](const ChordMatch& a, const ChordMatch& b) { return a.score > b.score; });
    return matches;
}

juce::String missingText(const ChordMatch& match)
{
    juce::StringArray names;

    for (const int interval : match.missing)
        names.add(degree(interval) == 3 ? juce::String("3rd") : juce::String(degree(interval)) + "th");

    return names.joinIntoString(" and ");
}

juce::String matchName(const ChordMatch& match, Accidentals accidentals)
{
    auto name = rootName(match.root, accidentals) + match.chord->symbol;

    if (match.bassPc != match.root.pc)
    {
        const int interval = intervalMap(match.chord->intervals, match.root.pc)[(size_t) match.bassPc];
        name << "/" << (interval >= 0 ? spellInterval(match.root, interval, accidentals) : pitchClassName(match.bassPc, accidentals));
    }

    return name;
}

//==============================================================================
std::vector<DiatonicChord> diatonicChords(const ScaleType& scale, Root root, bool sevenths)
{
    if (scale.intervals.size() != 7)
        return {};

    static const char* const numerals[7] { "I", "II", "III", "IV", "V", "VI", "VII" };
    static const std::map<juce::String, std::pair<const char*, const char*>> stacks {
        { "4,7", { "maj", "" } },
        { "3,7", { "m", "" } },
        { "3,6", { "dim", "\xc2\xb0" } },
        { "4,8", { "aug", "+" } },
        { "4,7,11", { "maj7", "maj7" } },
        { "4,7,10", { "7", "7" } },
        { "3,7,10", { "m7", "7" } },
        { "3,7,11", { "mmaj7", "(maj7)" } },
        { "3,6,10", { "m7b5", "\xc3\xb8" "7" } },
        { "3,6,9", { "dim7", "\xc2\xb0" "7" } },
        { "4,8,11", { "maj7s5", "+maj7" } },
        { "4,6", { "majb5", "({b}5)" } },
    };

    std::vector<DiatonicChord> out;

    for (size_t i = 0; i < 7; ++i)
    {
        const int r = scale.intervals[i];
        const auto rel = [&](size_t j) { return mod12(semis(scale.intervals[(i + j) % 7]) - semis(r)); };
        juce::String signature = juce::String(rel(2)) + "," + juce::String(rel(4));

        if (sevenths)
            signature << "," << rel(6);

        DiatonicChord chord;
        chord.root = { mod12(root.pc + semis(r)), (root.letter + degree(r) - 1) % 7 };
        juce::String numeral = numerals[degree(r) - 1];

        if (signature.startsWith("3"))
            numeral = numeral.toLowerCase();

        const juce::String key = intervals()[(size_t) r].key;
        const juce::String prefix = key.startsWith("b") ? flatSign() : key.startsWith("#") ? sharpSign() : juce::String();
        numeral = prefix + numeral;

        if (const auto found = stacks.find(signature); found != stacks.end())
        {
            chord.chord = &chordType(found->second.first);
            numeral << text(found->second.second);
        }

        chord.numeral = numeral;
        out.push_back(chord);
    }

    return out;
}

std::vector<int> scaleSteps(const ScaleType& scale)
{
    std::vector<int> steps;

    for (size_t i = 0; i < scale.intervals.size(); ++i)
    {
        const int next = i + 1 < scale.intervals.size() ? semis(scale.intervals[i + 1]) : 12;
        steps.push_back(next - semis(scale.intervals[i]));
    }

    return steps;
}

juce::String stepName(int semitones)
{
    switch (semitones)
    {
        case 1: return "H";
        case 2: return "W";
        case 3: return "W+H";
        case 4: return "2W";
        default: return juce::String(semitones);
    }
}

std::vector<const ScaleType*> scalesContaining(const ChordType& chord, int rootPc)
{
    std::vector<const ScaleType*> out;
    const auto chordPcs = pitchClasses(chord.intervals, rootPc);

    for (const auto& scale : scaleTypes())
    {
        const auto scalePcs = pitchClasses(scale.intervals, rootPc);

        if (std::all_of(chordPcs.begin(), chordPcs.end(), [&](int pc) { return contains(scalePcs, pc); }))
            out.push_back(&scale);
    }

    return out;
}

std::vector<const ChordType*> chordsInScale(const ScaleType& scale, int rootPc)
{
    std::vector<const ChordType*> out;
    const auto scalePcs = pitchClasses(scale.intervals, rootPc);

    for (const auto& chord : chordTypes())
    {
        const auto chordPcs = pitchClasses(chord.intervals, rootPc);

        if (std::all_of(chordPcs.begin(), chordPcs.end(), [&](int pc) { return contains(scalePcs, pc); }))
            out.push_back(&chord);
    }

    return out;
}

} // namespace dsg::fret
