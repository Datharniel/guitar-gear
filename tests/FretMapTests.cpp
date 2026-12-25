#include "TestHelpers.h"

#include "engine/FretMapAudio.h"
#include "engine/FretMapSession.h"
#include "engine/FretTheory.h"
#include "engine/GuitarSampleLibrary.h"
#include "plugin/PluginProcessor.h"
#include "ui/Fonts.h"
#include "ui/MusicText.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <set>

// Expected values come from the FretMap web app (the code this page was ported from), run in Node on
// the same inputs, so the port is checked against the original as well as against guitar sense.

namespace
{
using namespace dsg::fret;

const Tuning standard { 40, 45, 50, 55, 59, 64 };
const Tuning dropD { 38, 45, 50, 55, 59, 64 };
const Tuning sevenString { 35, 40, 45, 50, 55, 59, 64 };
const Tuning nineString { 23, 28, 33, 38, 43, 48, 53, 57, 62 };
const Tuning bass { 28, 33, 38, 43 };

/** "x,3,2,0,1,0", lowest string first, as the web app writes shapes. */
juce::String shape(const std::vector<int>& frets)
{
    juce::StringArray parts;

    for (const int f : frets)
        parts.add(f < 0 ? juce::String("x") : juce::String(f));

    return parts.joinIntoString(",");
}

juce::String ascii(juce::String s)
{
    return s.replace(flatSign(), "b").replace(sharpSign(), "#").replace(juce::String::fromUTF8("\xc2\xb0"), "o").replace(juce::String::fromUTF8("\xc3\xb8"), "0");
}

std::vector<juce::String> firstShapes(const std::vector<Voicing>& voicings, size_t count)
{
    std::vector<juce::String> out;

    for (size_t i = 0; i < count && i < voicings.size(); ++i)
        out.push_back(shape(voicings[i].frets));

    return out;
}

} // namespace

TEST_CASE("FretMap data: 17 scales, 38 chord types, 32 tunings, every group key exists", "[fretmap]")
{
    CHECK(scaleTypes().size() == 17);
    CHECK(chordTypes().size() == 38);
    CHECK(tuningPresets().size() == 32);
    CHECK(instruments().size() == 7);

    for (const auto& g : chordGroups())
        for (const auto& key : g.keys)
            CHECK(chordType(key).key == key);

    // Every chord is in one group, so the pickers reach it; its optional notes are its own.
    for (const auto& c : chordTypes())
    {
        int groups = 0;

        for (const auto& g : chordGroups())
            groups += g.keys.contains(c.key) ? 1 : 0;

        INFO(c.key);
        CHECK(groups == 1);

        for (const int interval : c.optionalIntervals())
            CHECK(std::find(c.intervals.begin(), c.intervals.end(), interval) != c.intervals.end());
    }

    for (const auto& g : scaleGroups())
        for (const auto& key : g.keys)
            CHECK(scaleType(key).key == key);

    for (const auto& c : chordTypes())
        CHECK(! c.description.isEmpty());

    CHECK(familyOf(intervalIndex("1")) == Family::root);
    CHECK(familyOf(intervalIndex("b3")) == Family::third);
    CHECK(familyOf(intervalIndex("#5")) == Family::fifth);
    CHECK(familyOf(intervalIndex("bb7")) == Family::seventh);
    CHECK(familyOf(intervalIndex("9")) == Family::other);
    CHECK(fretsUp(intervalIndex("9")) == 14);
}

TEST_CASE("FretMap spelling: letters follow the root, sharps or flats as chosen", "[fretmap]")
{
    CHECK(ascii(spell(3, 1, Accidentals::sharps)) == "D#");
    CHECK(ascii(spell(3, 2, Accidentals::sharps)) == "Eb");
    CHECK(ascii(spell(6, 3, Accidentals::sharps)) == "F#");
    CHECK(ascii(spell(6, 4, Accidentals::sharps)) == "Gb");
    CHECK(ascii(spellInterval({ 7, 4 }, intervalIndex("b3"), Accidentals::sharps)) == "Bb");
    CHECK(ascii(spellInterval({ 1, 0 }, intervalIndex("3"), Accidentals::sharps)) == "E#");
    CHECK(ascii(spellInterval({ 3, 1 }, intervalIndex("3"), Accidentals::sharps)) == "F##");
    CHECK(ascii(rootName(rootFor(10, Accidentals::flats), Accidentals::flats)) == "Bb");
    CHECK(ascii(rootName(rootFor(10, Accidentals::sharps), Accidentals::sharps)) == "A#");
    CHECK(ascii(midiName(40, Accidentals::flats)) == "E2");
    CHECK(ascii(midiName(61, Accidentals::flats)) == "Db4");
}

TEST_CASE("FretMap voicings: C major and E minor in standard tuning", "[fretmap]")
{
    const auto c = findVoicings(standard, 22, chordType("maj"), 0, {});
    CHECK(c.size() == 37);
    REQUIRE(c.size() >= 6);
    CHECK(firstShapes(c, 6) == std::vector<juce::String> { "x,3,2,0,1,0", "x,3,2,0,1,3", "x,3,2,0,1,x", "x,3,2,0,x,x", "x,3,2,0,5,0", "x,3,2,0,5,3" });
    CHECK(c[0].position == 0);
    CHECK(c[0].score == Catch::Approx(11.3));
    CHECK(c[4].position == 2);

    const auto em = findVoicings(standard, 22, chordType("m"), 4, {});
    CHECK(em.size() == 38);
    CHECK(firstShapes(em, 4) == std::vector<juce::String> { "0,2,2,0,0,0", "0,2,2,0,0,3", "0,2,2,0,0,x", "0,2,2,4,0,3" });

    // Every shape holds every note of the chord and nothing else, within the stretch.
    for (const auto& v : em)
    {
        std::set<int> pcs;
        int low = 99, high = -1;

        for (size_t i = 0; i < v.frets.size(); ++i)
        {
            if (v.frets[i] < 0)
                continue;

            pcs.insert(mod12(standard[i] + v.frets[i]));

            if (v.frets[i] > 0)
            {
                low = std::min(low, v.frets[i]);
                high = std::max(high, v.frets[i]);
            }
        }

        CHECK(pcs == std::set<int> { 4, 7, 11 });
        CHECK((high < 0 || high - low <= 3));
    }

    // Inversions add shapes with another chord note in the bass.
    CHECK(findVoicings(standard, 22, chordType("m7"), 9, { true, false }).size() == 55);
}

TEST_CASE("FretMap voicings: a drop tuning, a 7-string, a 9-string and a bass", "[fretmap]")
{
    const auto d5 = findVoicings(dropD, 22, chordType("5"), 2, {});
    CHECK(d5.size() == 26);
    CHECK(firstShapes(d5, 3) == std::vector<juce::String> { "0,0,0,2,3,x", "0,0,0,2,x,x", "0,0,0,x,x,x" });

    const auto bm = findVoicings(sevenString, 22, chordType("m"), 11, {});
    CHECK(bm.size() == 36);
    CHECK(firstShapes(bm, 3) == std::vector<juce::String> { "0,2,2,0,4,0,x", "0,2,2,0,4,3,x", "0,2,2,4,4,3,x" });

    CHECK(findVoicings(nineString, 22, chordType("maj7"), 4, { false, true }).size() == 69);

    const auto a5 = findVoicings(bass, 22, chordType("5"), 9, {});
    CHECK(a5.size() == 13);
    CHECK(firstShapes(a5, 4) == std::vector<juce::String> { "x,0,2,2", "x,0,2,x", "5,0,2,2", "5,0,2,x" });
}

TEST_CASE("FretMap voicings: extended and altered chords", "[fretmap]")
{
    const auto shapes = [](const char* key, size_t count) { return firstShapes(findVoicings(standard, 22, chordType(key), 0, {}), count); };
    const auto number = [](const char* key) { return findVoicings(standard, 22, chordType(key), 0, {}).size(); };

    CHECK(number("69") == 36);
    CHECK(shapes("69", 2) == std::vector<juce::String> { "x,3,0,2,1,0", "x,3,0,2,3,0" });
    CHECK(number("9sus4") == 28);
    CHECK(number("11") == 31);
    CHECK(shapes("11", 2) == std::vector<juce::String> { "x,3,3,3,3,0", "x,3,0,3,1,1" }); // with and without the 3rd
    CHECK(number("m11") == 32);
    CHECK(number("13") == 23);
    CHECK(shapes("13", 2) == std::vector<juce::String> { "x,3,0,3,5,5", "x,3,5,3,5,5" });
    CHECK(number("7s5") == 12);
    CHECK(number("7b9") == 11);

    // Every chord has shapes on a 6-string in standard tuning, whatever the root.
    for (const auto& c : chordTypes())
    {
        for (int root = 0; root < 12; ++root)
        {
            INFO(c.key << " on " << root);
            CHECK_FALSE(findVoicings(standard, 22, c, root, {}).empty());
        }
    }
}

TEST_CASE("FretMap fingering: barres and finger numbers", "[fretmap]")
{
    const auto f = fingeringFor({ 1, 3, 3, 2, 1, 1 });
    CHECK(f.fingers == std::vector<int> { 1, 3, 4, 2, 1, 1 });
    REQUIRE(f.barre.has_value());
    CHECK(f.barre->fret == 1);
    CHECK(f.barre->lowString == 0);
    CHECK(f.barre->highString == 5);

    const auto c = fingeringFor({ -1, 3, 2, 0, 1, 0 });
    CHECK(c.fingers == std::vector<int> { -1, 3, 2, 0, 1, 0 });
    CHECK(! c.barre.has_value());

    const auto bm = fingeringFor({ -1, 2, 4, 4, 3, 2 });
    CHECK(bm.fingers == std::vector<int> { -1, 1, 3, 4, 2, 1 });
    REQUIRE(bm.barre.has_value());
    CHECK(bm.barre->lowString == 1);
    CHECK(bm.barre->highString == 5);
}

TEST_CASE("FretMap positions: CAGED boxes and 3 notes per string", "[fretmap]")
{
    const auto labels = [](const std::vector<Box>& boxes)
    {
        std::vector<juce::String> out;

        for (const auto& b : boxes)
            out.push_back(ascii(b.label) + " " + juce::String(b.low) + "-" + juce::String(b.high));

        return out;
    };

    const auto minorPentatonic = scaleType("minor_pent").intervals;
    const std::vector<juce::String> amCaged { "Am shape 0-3",  "Gm shape 2-5",   "Em shape 5-8",   "Dm shape 7-10", "Cm shape 9-13",
                                              "Am shape 12-15", "Gm shape 14-17", "Em shape 17-20", "Dm shape 19-22" };
    CHECK(labels(cagedBoxes(standard, 22, minorPentatonic, 9)) == amCaged);
    CHECK(labels(cagedBoxes(sevenString, 22, minorPentatonic, 9)) == amCaged); // the six top strings of a 7-string
    CHECK(labels(cagedBoxes(standard, 22, scaleType("major").intervals, 9))
          == std::vector<juce::String> { "G shape 2-5", "E shape 4-7", "D shape 6-10", "C shape 9-12", "A shape 11-14", "G shape 14-17", "E shape 16-19",
                                         "D shape 18-22" });
    CHECK(cagedBoxes(dropD, 22, minorPentatonic, 9).empty()); // not standard intervals
    CHECK(standardReference(sevenString) == 1);
    CHECK(standardReference(bass) == -1);

    const auto nps = threeNotesPerStringBoxes(standard, 22, scaleType("minor").intervals, 9);
    REQUIRE(nps.size() == 11);
    CHECK(labels(nps).front() == "Position 1, from 5 0-5");
    CHECK(labels(nps)[1] == "Position 2, from b6 1-7");
    CHECK(labels(nps).back() == "Position 11, from 1 17-22");

    juce::StringArray first;

    for (const auto& n : nps.front().notes)
        first.add(juce::String(n.string) + ":" + juce::String(n.fret));

    CHECK(first.joinIntoString(" ") == "0:0 0:1 0:3 1:0 1:2 1:3 2:0 2:2 2:3 3:0 3:2 3:4 4:1 4:3 4:5 5:1 5:3 5:5");

    // Positions fall back to the whole neck where they do not apply.
    PositionRequest request;
    request.mode = PositionMode::caged;
    CHECK(positionsFor(dropD, 22, minorPentatonic, 9, request, Accidentals::flats).mode == PositionMode::neck);
    request.mode = PositionMode::threeNotesPerString;
    CHECK(positionsFor(standard, 22, minorPentatonic, 9, request, Accidentals::flats).mode == PositionMode::neck); // 5 notes
    request.arpeggio = true;
    CHECK(positionsFor(standard, 22, scaleType("minor").intervals, 9, request, Accidentals::flats).mode == PositionMode::neck);
}

TEST_CASE("FretMap walks: what Play plays and Practice lights", "[fretmap]")
{
    const auto minorPentatonic = scaleType("minor_pent").intervals;
    PositionRequest request;
    request.mode = PositionMode::caged;
    request.boxIndex = 1;
    const auto caged = positionsFor(standard, 22, minorPentatonic, 9, request, Accidentals::flats);
    juce::StringArray notes;

    for (const auto& n : walkFor(standard, 22, minorPentatonic, 9, caged))
        notes.add(juce::String(n.string) + ":" + juce::String(n.fret));

    CHECK(notes.joinIntoString(" ") == "0:3 0:5 1:3 1:5 2:2 2:5 3:2 3:5 4:3 4:5 5:3 5:5 5:3 4:5 4:3 3:5 3:2 2:5 2:2 1:5 1:3 0:5");

    request.mode = PositionMode::neck;
    juce::StringArray midi;

    for (const auto& n : walkFor(standard, 22, minorPentatonic, 9, positionsFor(standard, 22, minorPentatonic, 9, request, Accidentals::flats)))
        midi.add(juce::String(n.midi));

    CHECK(midi.joinIntoString(" ") == "45 48 50 52 55 57 60 62 64 67 69 67 64 62 60 57 55 52 50 48");

    request.mode = PositionMode::string;
    request.string = 2;
    juce::StringArray frets;

    for (const auto& n : walkFor(standard, 22, minorPentatonic, 9, positionsFor(standard, 22, minorPentatonic, 9, request, Accidentals::flats)))
        frets.add(juce::String(n.fret));

    CHECK(frets.joinIntoString(" ") == "0 2 5 7 10 12 14 17 19 22 19 17 14 12 10 7 5 2");
}

TEST_CASE("FretMap names chords, inversions included", "[fretmap]")
{
    const auto names = [](const Tuning& tuning, std::vector<int> picked)
    {
        std::vector<juce::String> out;

        for (const auto& m : nameChord(tuning, picked, Accidentals::flats))
            out.push_back(ascii(matchName(m, Accidentals::flats)) + (m.missing.empty() ? juce::String() : " no " + missingText(m)));

        return out;
    };

    CHECK(names(standard, { -1, 3, 2, 0, 1, 0 }) == std::vector<juce::String> { "C" });
    CHECK(names(standard, { 0, 3, 2, 0, 1, 0 }) == std::vector<juce::String> { "C/E" });
    CHECK(names(standard, { 3, 0, 2, 0, 1, 0 }) == std::vector<juce::String> { "Am7/G", "C6/G" });
    CHECK(names(standard, { 0, 2, -1, -1, -1, -1 }) == std::vector<juce::String> { "E5" });
    CHECK(names(standard, { 3, -1, 3, 4, -1, -1 }) == std::vector<juce::String> { "G7 no 5th" });
    CHECK(names(standard, { 3, -1, 3, 4, 5, -1 }) == std::vector<juce::String> { "G13 no 5th and 9th" });
    CHECK(names(standard, { 1, -1, 1, 2, 3, 3 }) == std::vector<juce::String> { "F13 no 5th" });
    CHECK(names(standard, { -1, 3, 2, 2, 3, 3 }) == std::vector<juce::String> { "C6/9", "D9sus4/C", "Am11/C no 9th", "D11/C no 3rd" });
    CHECK(names(standard, { -1, 3, 3, 3, 3, 3 }).front() == "C9sus4");
    CHECK(names(Tuning { 26, 33, 38, 43 }, { 0, 0, 0, -1 }) == std::vector<juce::String> { "D5" }); // drop D bass
    CHECK(names(standard, { 0, -1, -1, -1, -1, -1 }).empty()); // one note is not a chord
}

TEST_CASE("FretMap keys: chords of a scale, and what fits what", "[fretmap]")
{
    const auto numerals = [](const ScaleType& scale, Root root, bool sevenths)
    {
        std::vector<juce::String> out;

        for (const auto& d : diatonicChords(scale, root, sevenths))
            out.push_back(ascii(d.numeral + " " + rootName(d.root, Accidentals::flats) + (d.chord != nullptr ? d.chord->symbol : juce::String())));

        return out;
    };

    CHECK(numerals(scaleType("minor"), { 9, 5 }, false) == std::vector<juce::String> { "i Am", "iio Bdim", "bIII C", "iv Dm", "v Em", "bVI F", "bVII G" });
    CHECK(numerals(scaleType("major"), { 0, 0 }, true)
          == std::vector<juce::String> { "Imaj7 Cmaj7", "ii7 Dm7", "iii7 Em7", "IVmaj7 Fmaj7", "V7 G7", "vi7 Am7", "vii07 Bm7b5" });
    CHECK(numerals(scaleType("phryg_dom"), { 4, 2 }, false)
          == std::vector<juce::String> { "I E", "bII F", "iiio G#dim", "iv Am", "vo Bdim", "bVI+ Caug", "bvii Dm" });
    CHECK(diatonicChords(scaleType("minor_pent"), { 4, 2 }, false).empty());

    juce::StringArray scales;

    for (const auto* s : scalesContaining(chordType("m"), 4))
        scales.add(s->key);

    CHECK(scales.joinIntoString(",") == "minor,minor_pent,blues,dorian,phrygian,harm_minor,mel_minor,dim_hw,hung_minor");

    juce::StringArray chords;

    for (const auto* c : chordsInScale(scaleType("minor_pent"), 4))
        chords.add(c->key);

    CHECK(chords.joinIntoString(",") == "m,5,sus4,m7,7sus4");
    CHECK(scaleSteps(scaleType("major")) == std::vector<int> { 2, 2, 1, 2, 2, 2, 1 });
    CHECK(stepName(3) == "W+H");
}

TEST_CASE("FretMap session: state round trip, saved tunings and defaults for new instances", "[fretmap]")
{
    const auto folder = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("dsg-fretmap-" + juce::String(juce::Random::getSystemRandom().nextInt64()));
    const auto file = folder.getChildFile("FretMap.json");

    {
        dsg::FretMapSession session(file);
        CHECK(session.getState().tuning == standard);
        CHECK(session.getState().mode == dsg::FretMapMode::chords);

        session.selectTuning("drop_a7");
        CHECK(session.getState().instrument == "7-string guitar");
        CHECK(session.getState().tuning.size() == 7);
        CHECK(session.getState().picked.size() == 7);

        session.change([](dsg::FretMapState& s)
        {
            s.mode = dsg::FretMapMode::scales;
            s.scale = "phryg_dom";
            s.root = { 11, 6 };
            s.tuning.push_back(69); // an 8th string: now an 8-string, custom
            s.tuningId = "custom";
            s.positionMode = PositionMode::caged;
            s.frets = 99; // out of range
        });
        CHECK(session.getState().instrument == "8-string guitar");
        CHECK(session.getState().frets == maxFrets);

        juce::String error;
        REQUIRE(session.saveTuning("  My drop  ", error));
        CHECK(session.getState().tuningId.startsWith("s_"));
        CHECK(session.tuningName() == "My drop");
        session.writeDefaultsIfChanged();

        // The plugin state round trip.
        const auto copy = dsg::FretMapState::fromVar(juce::JSON::parse(juce::JSON::toString(session.toVar())));
        CHECK(juce::JSON::toString(copy.toVar()) == juce::JSON::toString(session.toVar()));
    }

    {
        // A new instance starts where the last one left off, and sees the saved tuning.
        dsg::FretMapSession session(file);
        CHECK(session.getState().mode == dsg::FretMapMode::scales);
        CHECK(session.getState().scale == "phryg_dom");
        CHECK(session.getState().tuning.size() == 8);
        REQUIRE(session.getSavedTunings().size() == 1);
        CHECK(session.getSavedTunings().front().name == "My drop");

        juce::String error;
        REQUIRE(session.deleteSelectedTuning(error));
        CHECK(session.getSavedTunings().empty());
        CHECK(session.getState().tuningId == "custom");
        CHECK(session.tuningName() == "Custom");
    }

    // Unknown or damaged values fall back to defaults.
    const auto damaged = dsg::FretMapState::fromVar(juce::JSON::parse(R"({"mode":"nope","chord":"zzz","tuning":[1],"root":40,"notesPerBeat":9})"));
    CHECK(damaged.mode == dsg::FretMapMode::chords);
    CHECK(damaged.chord == "maj");
    CHECK(damaged.tuning == standard);
    CHECK(damaged.root.pc == 4);
    CHECK(damaged.notesPerBeat == 4);

    folder.deleteRecursively();
}

TEST_CASE("FretMap player: a plucked note at the right pitch, delayed notes sample-exact", "[fretmap]")
{
    constexpr double sr = 48000.0;
    dsg::FretMapPlayer player;
    player.prepare(sr);

    // A2 (110 Hz) 1000 samples in, and render a second in odd blocks.
    player.pluck(45, 0.8f, 1, 1000);
    std::vector<float> out(48000, 0.0f);

    for (int pos = 0; pos < (int) out.size(); pos += 97)
        player.process(out.data() + pos, nullptr, std::min(97, (int) out.size() - pos), -1, 24000.0, 1.0f);

    for (int i = 0; i < 1000; ++i)
        REQUIRE(out[(size_t) i] == 0.0f);

    float peak = 0.0f;

    for (const float s : out)
    {
        REQUIRE(std::isfinite(s));
        peak = std::max(peak, std::abs(s));
    }

    CHECK(peak > 0.05f);
    CHECK(peak < 1.0f);

    // The pitch, by autocorrelation over 0.2 s from 0.3 s on: the best lag near a 110 Hz period (436.4 samples).
    const auto correlation = [&](double lag)
    {
        double sum = 0.0;
        const int whole = (int) lag;
        const double frac = lag - whole;

        for (int i = 14400; i < 24000; ++i)
            sum += out[(size_t) i] * ((1.0 - frac) * out[(size_t) (i + whole)] + frac * out[(size_t) (i + whole + 1)]);

        return sum;
    };

    double bestLag = 0.0, best = -1.0e9;

    for (double lag = 380.0; lag < 500.0; lag += 0.05)
    {
        if (const double c = correlation(lag); c > best)
        {
            best = c;
            bestLag = lag;
        }
    }

    const double cents = 1200.0 * std::log2((sr / bestLag) / 110.0);
    CHECK(std::abs(cents) < 3.0);
}

TEST_CASE("FretMap player: the recorded guitar, in tune at any session rate and note", "[fretmap]")
{
    const juce::SharedResourcePointer<dsg::GuitarSampleLibrary> library;
    REQUIRE(library->waitUntilLoaded(20000));
    const auto* samples = library->get();
    CHECK(samples->nearest(20).midi == 40);
    CHECK(samples->nearest(41).midi == 40);
    CHECK(samples->nearest(42).midi == 43);
    CHECK(samples->nearest(90).midi == 74);

    for (const double sr : { 44100.0, 48000.0, 96000.0 })
    {
        for (const int midi : { 28, 40, 45, 57, 64, 76, 86 })
        {
            INFO(midi << " at " << sr);
            dsg::FretMapPlayer player;
            player.prepare(sr);
            player.setSamples(samples);
            player.pluck(midi, 0.8f, 1, 0);
            std::vector<float> out((size_t) (0.8 * sr), 0.0f);

            for (int pos = 0; pos < (int) out.size(); pos += 97)
                player.process(out.data() + pos, nullptr, std::min(97, (int) out.size() - pos), -1, sr, 1.0f);

            float peak = 0.0f;

            for (const float s : out)
                peak = std::max(peak, std::isfinite(s) ? std::abs(s) : 1000.0f);

            CHECK(peak > 0.03f);
            CHECK(peak < 1.0f);

            // The best lag within a semitone of the note's period, over 0.15 s from 0.3 s on. Several
            // periods for high notes, whose single period is too short to measure cents with.
            const double frequency = 440.0 * std::pow(2.0, (midi - 69) / 12.0);
            const int periods = std::max(1, (int) (frequency / 80.0));
            const double period = sr / frequency * periods;
            const double step = period * 0.0002;
            double bestLag = 0.0, best = -1.0e9;

            for (double lag = period * (1.0 - 0.03 / periods); lag < period * (1.0 + 0.03 / periods); lag += step)
            {
                double sum = 0.0;
                const auto whole = (size_t) lag;
                const double frac = lag - (double) whole;

                for (auto i = (size_t) (0.3 * sr); i < (size_t) (0.45 * sr); ++i)
                    sum += out[i] * ((1.0 - frac) * out[i + whole] + frac * out[i + whole + 1]);

                if (sum > best)
                {
                    best = sum;
                    bestLag = lag;
                }
            }

            CHECK(std::abs(1200.0 * std::log2(period / bestLag)) < 8.0);
        }
    }

    // A note ends with its recording, and stopAll() fades what sounds.
    dsg::FretMapPlayer player;
    player.prepare(48000.0);
    player.setSamples(samples);
    std::vector<float> left(4800), right(4800);
    player.pluck(74, 0.8f, -1, 0);
    player.process(left.data(), right.data(), 4800, -1, 24000.0, 1.0f);
    CHECK(player.activeVoices() == 1);

    for (int b = 0; b < 40; ++b) // 4 s: the D5 recording is 3.2 s long
        player.process(left.data(), right.data(), 4800, -1, 24000.0, 1.0f);

    CHECK(player.activeVoices() == 0);
    player.pluck(40, 0.8f, 0, 0);
    player.process(left.data(), right.data(), 4800, -1, 24000.0, 1.0f);
    player.stopAll();
    player.process(left.data(), right.data(), 4800, -1, 24000.0, 1.0f);
    CHECK(player.activeVoices() == 0);
}

TEST_CASE("FretMap player: the practice walk moves with the beat, two notes per beat", "[fretmap]")
{
    dsg::FretMapPlayer player;
    player.prepare(48000.0);
    dsg::FretMapPlayer::Walk walk;
    walk.length = 3;
    walk.midi[0] = 40;
    walk.midi[1] = 43;
    walk.midi[2] = 45;
    walk.string[2] = 1;
    walk.id = 7;
    player.setWalk(walk);
    player.setPractice({ true, true, 2 });

    std::vector<float> block(128, 0.0f);
    CHECK(player.getWalkPosition() == -1);
    CHECK(player.getWalkId() == 7);

    player.process(block.data(), nullptr, 128, -1, 1000.0, 1.0f); // no beat: nothing moves
    CHECK(player.getWalkPosition() == -1);

    player.process(block.data(), nullptr, 128, 10, 1000.0, 1.0f); // a beat: the first note
    CHECK(player.getWalkPosition() == 0);
    CHECK(player.activeVoices() == 1);

    for (int b = 0; b < 3; ++b) // 384 samples later: past half a beat (500), the second note
        player.process(block.data(), nullptr, 128, -1, 1000.0, 1.0f);

    CHECK(player.getWalkPosition() == 1);

    for (int b = 0; b < 10; ++b) // no more beats: it waits
        player.process(block.data(), nullptr, 128, -1, 1000.0, 1.0f);

    CHECK(player.getWalkPosition() == 1);
    player.process(block.data(), nullptr, 128, 0, 1000.0, 1.0f);
    CHECK(player.getWalkPosition() == 2);
    CHECK(player.getWalkSteps() == 3);

    player.restartWalk();
    CHECK(player.getWalkPosition() == -1);
    player.stopAll();

    for (int b = 0; b < 10; ++b)
        player.process(block.data(), nullptr, 128, -1, 1000.0, 1.0f);

    CHECK(player.activeVoices() == 0);
}

TEST_CASE("FretMap: the page's state is saved with the plugin's state", "[fretmap]")
{
    juce::MemoryBlock saved;

    {
        dsg::PluginProcessor processor;
        processor.getFretMap().change([](dsg::FretMapState& s)
        {
            s.mode = dsg::FretMapMode::practice;
            s.chord = "m7b5";
            s.leftHanded = true;
        }, false);
        processor.getStateInformation(saved);
    }

    dsg::PluginProcessor processor;
    processor.setStateInformation(saved.getData(), (int) saved.getSize());
    CHECK(processor.getFretMap().getState().mode == dsg::FretMapMode::practice);
    CHECK(processor.getFretMap().getState().chord == "m7b5");
    CHECK(processor.getFretMap().getState().leftHanded);

    // The page's notes go through the processor (and stay finite).
    processor.prepareToPlay(48000.0, 256);
    processor.getFretMapAudio().pluck(52, 2, 0.0f);
    juce::AudioBuffer<float> buffer(2, 256);
    juce::MidiBuffer midi;
    float peak = 0.0f;

    for (int b = 0; b < 20; ++b)
    {
        buffer.clear();
        processor.processBlock(buffer, midi);
        peak = std::max(peak, buffer.getMagnitude(0, 0, 256));
    }

    CHECK(peak > 0.01f);
}

TEST_CASE("FretMap: flat and sharp signs are drawn as shapes, in the space they take", "[fretmap]")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    const auto font = dsg::ui::font(20.0f);

    CHECK(dsg::ui::hasAccidentals(flatSign()));
    CHECK(dsg::ui::hasAccidentals("F" + sharpSign() + "m"));
    CHECK_FALSE(dsg::ui::hasAccidentals("Fm"));

    // Plain text measures as JUCE measures it; a sign adds a little less than a capital's height.
    CHECK(dsg::ui::musicTextWidth(font, "Am7") == Catch::Approx(juce::GlyphArrangement::getStringWidth(font, "Am7")));
    const float e = dsg::ui::musicTextWidth(font, "E"), eFlat = dsg::ui::musicTextWidth(font, "E" + flatSign());
    CHECK(eFlat > e + font.getAscent() * 0.3f);
    CHECK(eFlat < e + font.getAscent() * 0.6f);

    // Drawn, the sign leaves ink right of the letter and inside the measured width.
    juce::Image image(juce::Image::ARGB, 80, 40, true);
    {
        juce::Graphics g(image);
        g.setFont(font);
        g.setColour(juce::Colours::white);
        dsg::ui::drawMusicText(g, "E" + sharpSign(), juce::Rectangle<float>(0.0f, 0.0f, 80.0f, 40.0f), juce::Justification::centredLeft);
    }

    int inkRight = -1;

    for (int x = 0; x < image.getWidth(); ++x)
        for (int y = 0; y < image.getHeight(); ++y)
            if (image.getPixelAt(x, y).getAlpha() > 64)
                inkRight = x;

    CHECK(inkRight > (int) e + 2);
    CHECK(inkRight <= (int) std::ceil(dsg::ui::musicTextWidth(font, "E" + sharpSign())) + 1);
}
