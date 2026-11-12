#include "TestHelpers.h"

#include "engine/FretMapSession.h"
#include "engine/FretTheory.h"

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

TEST_CASE("FretMap data: 17 scales, 24 chord types, 32 tunings, every group key exists", "[fretmap]")
{
    CHECK(scaleTypes().size() == 17);
    CHECK(chordTypes().size() == 24);
    CHECK(tuningPresets().size() == 32);
    CHECK(instruments().size() == 7);

    for (const auto& g : chordGroups())
        for (const auto& key : g.keys)
            CHECK(chordType(key).key == key);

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
            out.push_back(ascii(matchName(m, Accidentals::flats)) + (m.noFifth ? " no5" : ""));

        return out;
    };

    CHECK(names(standard, { -1, 3, 2, 0, 1, 0 }) == std::vector<juce::String> { "C" });
    CHECK(names(standard, { 0, 3, 2, 0, 1, 0 }) == std::vector<juce::String> { "C/E" });
    CHECK(names(standard, { 3, 0, 2, 0, 1, 0 }) == std::vector<juce::String> { "Am7/G", "C6/G" });
    CHECK(names(standard, { 0, 2, -1, -1, -1, -1 }) == std::vector<juce::String> { "E5" });
    CHECK(names(standard, { 3, -1, 3, 4, -1, -1 }) == std::vector<juce::String> { "G7 no5" });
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
