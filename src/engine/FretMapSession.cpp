#include "engine/FretMapSession.h"

namespace dsg
{

namespace
{
const char* const modeIds[] { "chords", "scales", "arps", "identify", "practice", "tuner" };
const char* const positionIds[] { "neck", "range", "string", "caged", "3nps" };

template <size_t N>
int indexOf(const char* const (&ids)[N], const juce::String& id, int fallback)
{
    for (size_t i = 0; i < N; ++i)
        if (id == ids[i])
            return (int) i;

    return fallback;
}

juce::var notesToVar(const fret::Tuning& notes)
{
    juce::Array<juce::var> list;

    for (const int n : notes)
        list.add(n);

    return list;
}

fret::Tuning notesFromVar(const juce::var& v)
{
    fret::Tuning notes;

    if (const auto* list = v.getArray())
        for (const auto& n : *list)
            notes.push_back((int) n);

    return notes;
}

/** "6-string guitar", "5-string bass": an instrument with this many strings, a bass if the old one was. */
juce::String instrumentFor(int numStrings, const juce::String& previous)
{
    if (previous.getIntValue() == numStrings)
        return previous;

    const bool bass = fret::isBass(previous);
    const juce::String wanted[] { juce::String(numStrings) + (bass ? "-string bass" : "-string guitar"), juce::String(numStrings) + "-string guitar",
                                  juce::String(numStrings) + "-string bass" };

    for (const auto& name : wanted)
        if (fret::instruments().contains(name))
            return name;

    return wanted[0];
}
} // namespace

//==============================================================================
void FretMapState::sanitise()
{
    if ((int) tuning.size() < fret::minStrings)
        tuning = { 40, 45, 50, 55, 59, 64 };

    if ((int) tuning.size() > fret::maxStrings)
        tuning.resize((size_t) fret::maxStrings);

    for (auto& n : tuning)
        n = juce::jlimit(12, 96, n);

    const int numStrings = (int) tuning.size();
    instrument = instrumentFor(numStrings, instrument);
    frets = juce::jlimit(fret::minFrets, fret::maxFrets, frets);
    root.pc = fret::mod12(root.pc);
    root.letter = ((root.letter % 7) + 7) % 7;
    chord = fret::chordType(chord).key;
    scale = fret::scaleType(scale).key;
    voicing = std::max(0, voicing);
    boxIndex = std::max(0, boxIndex);
    positionString = juce::jlimit(0, numStrings - 1, positionString);
    rangeLow = juce::jlimit(0, frets, rangeLow);
    rangeHigh = juce::jlimit(0, frets, rangeHigh);

    if (rangeLow > rangeHigh)
        std::swap(rangeLow, rangeHigh);

    picked.resize((size_t) numStrings, -1);

    for (auto& f : picked)
        f = f < 0 || f > frets ? -1 : f;

    notesPerBeat = juce::jlimit(1, 4, notesPerBeat);
    trainerStep = juce::jlimit(1, 40, trainerStep);
    trainerBars = juce::jlimit(1, 32, trainerBars);
    trainerTop = juce::jlimit(40, 300, trainerTop);
    tunerTarget = juce::jlimit(-1, numStrings - 1, tunerTarget);
    levelDb = juce::jlimit(-40.0f, 0.0f, levelDb);
}

juce::var FretMapState::toVar() const
{
    auto o = std::make_unique<juce::DynamicObject>();
    o->setProperty("version", 1);
    o->setProperty("mode", modeIds[(int) mode]);
    o->setProperty("root", root.pc);
    o->setProperty("rootLetter", root.letter);
    o->setProperty("chord", chord);
    o->setProperty("scale", scale);
    o->setProperty("instrument", instrument);
    o->setProperty("tuningId", tuningId);
    o->setProperty("tuning", notesToVar(tuning));
    o->setProperty("frets", frets);
    o->setProperty("labels", intervalLabels ? "intervals" : "notes");
    o->setProperty("accidentals", accidentals == fret::Accidentals::flats ? "flats" : "sharps");
    o->setProperty("leftHanded", leftHanded);
    o->setProperty("voicing", voicing);
    o->setProperty("showAll", showAll);
    o->setProperty("fingers", fingers);
    o->setProperty("stretch", stretch);
    o->setProperty("inversions", inversions);
    o->setProperty("positions", positionIds[(int) positionMode]);
    o->setProperty("box", boxIndex);
    o->setProperty("positionString", positionString);
    o->setProperty("rangeLow", rangeLow);
    o->setProperty("rangeHigh", rangeHigh);
    o->setProperty("sevenths", sevenths);
    o->setProperty("picked", notesToVar(picked));
    o->setProperty("practiceLight", practiceLight);
    o->setProperty("practicePlay", practicePlay);
    o->setProperty("notesPerBeat", notesPerBeat);
    o->setProperty("trainerOn", trainerOn);
    o->setProperty("trainerStep", trainerStep);
    o->setProperty("trainerBars", trainerBars);
    o->setProperty("trainerTop", trainerTop);
    o->setProperty("tunerTarget", tunerTarget);
    o->setProperty("level", levelDb);
    return juce::var(o.release());
}

FretMapState FretMapState::fromVar(const juce::var& v)
{
    FretMapState s;

    if (! v.isObject())
        return s;

    const auto get = [&v](const char* name, const juce::var& fallback) { return v.hasProperty(name) ? v.getProperty(name, fallback) : fallback; };

    s.mode = (FretMapMode) indexOf(modeIds, get("mode", "chords").toString(), 0);
    s.root = { (int) get("root", s.root.pc), (int) get("rootLetter", s.root.letter) };
    s.chord = get("chord", s.chord).toString();
    s.scale = get("scale", s.scale).toString();
    s.instrument = get("instrument", s.instrument).toString();
    s.tuningId = get("tuningId", s.tuningId).toString();

    if (const auto notes = notesFromVar(get("tuning", {})); ! notes.empty())
        s.tuning = notes;

    s.frets = (int) get("frets", s.frets);
    s.intervalLabels = get("labels", "notes").toString() == "intervals";
    s.accidentals = get("accidentals", "flats").toString() == "sharps" ? fret::Accidentals::sharps : fret::Accidentals::flats;
    s.leftHanded = (bool) get("leftHanded", s.leftHanded);
    s.voicing = (int) get("voicing", s.voicing);
    s.showAll = (bool) get("showAll", s.showAll);
    s.fingers = (bool) get("fingers", s.fingers);
    s.stretch = (bool) get("stretch", s.stretch);
    s.inversions = (bool) get("inversions", s.inversions);
    s.positionMode = (fret::PositionMode) indexOf(positionIds, get("positions", "neck").toString(), 0);
    s.boxIndex = (int) get("box", s.boxIndex);
    s.positionString = (int) get("positionString", s.positionString);
    s.rangeLow = (int) get("rangeLow", s.rangeLow);
    s.rangeHigh = (int) get("rangeHigh", s.rangeHigh);
    s.sevenths = (bool) get("sevenths", s.sevenths);
    s.picked = notesFromVar(get("picked", {}));
    s.practiceLight = (bool) get("practiceLight", s.practiceLight);
    s.practicePlay = (bool) get("practicePlay", s.practicePlay);
    s.notesPerBeat = (int) get("notesPerBeat", s.notesPerBeat);
    s.trainerOn = (bool) get("trainerOn", s.trainerOn);
    s.trainerStep = (int) get("trainerStep", s.trainerStep);
    s.trainerBars = (int) get("trainerBars", s.trainerBars);
    s.trainerTop = (int) get("trainerTop", s.trainerTop);
    s.tunerTarget = (int) get("tunerTarget", s.tunerTarget);
    s.levelDb = (float) (double) get("level", s.levelDb);
    s.sanitise();
    return s;
}

//==============================================================================
FretMapSession::FretMapSession(juce::File fileToUse) : file(std::move(fileToUse))
{
    reload();

    if (defaults.isObject())
        state = FretMapState::fromVar(defaults);

    state.sanitise();
}

void FretMapSession::reload()
{
    saved.clear();

    if (! file.existsAsFile())
        return;

    const auto parsed = juce::JSON::parse(file.loadFileAsString());
    defaults = parsed.getProperty("defaults", {});

    if (const auto* list = parsed.getProperty("tunings", {}).getArray())
    {
        for (const auto& item : *list)
        {
            SavedTuning t { item.getProperty("id", {}).toString(), item.getProperty("name", {}).toString().trim(), notesFromVar(item.getProperty("notes", {})) };

            if (t.id.isNotEmpty() && t.name.isNotEmpty() && (int) t.notes.size() >= fret::minStrings && (int) t.notes.size() <= fret::maxStrings)
                saved.push_back(std::move(t));
        }
    }
}

bool FretMapSession::write(juce::String& error) const
{
    juce::Array<juce::var> list;

    for (const auto& t : saved)
    {
        auto o = std::make_unique<juce::DynamicObject>();
        o->setProperty("id", t.id);
        o->setProperty("name", t.name);
        o->setProperty("notes", notesToVar(t.notes));
        list.add(juce::var(o.release()));
    }

    auto root = std::make_unique<juce::DynamicObject>();
    root->setProperty("version", 1);
    root->setProperty("tunings", list);
    root->setProperty("defaults", defaults);

    if (! file.getParentDirectory().createDirectory().wasOk() || ! file.replaceWithText(juce::JSON::toString(juce::var(root.release()))))
    {
        error = "Could not write " + file.getFullPathName();
        return false;
    }

    return true;
}

void FretMapSession::writeDefaultsIfChanged()
{
    if (! defaultsDirty)
        return;

    defaultsDirty = false;
    reload(); // keep tunings another instance saved since
    defaults = state.toVar();
    juce::String ignored; // only a convenience for new instances
    write(ignored);
}

void FretMapSession::selectTuning(const juce::String& id)
{
    fret::Tuning notes;
    juce::String instrument;

    if (const auto* preset = fret::findTuningPreset(id))
    {
        notes = preset->notes;
        instrument = preset->instrument;
    }
    else
    {
        reload();
        const auto found = std::find_if(saved.begin(), saved.end(), [&](const SavedTuning& t) { return t.id == id; });

        if (found == saved.end())
            return;

        notes = found->notes;
    }

    change([&](FretMapState& s)
    {
        s.tuningId = id;
        s.tuning = notes;

        if (instrument.isNotEmpty())
            s.instrument = instrument;

        s.picked.assign(notes.size(), -1);
        s.voicing = 0;
        s.boxIndex = 0;
        s.tunerTarget = -1;
    });
}

bool FretMapSession::saveTuning(const juce::String& name, juce::String& error)
{
    const auto trimmed = name.trim().substring(0, 40);

    if (trimmed.isEmpty())
    {
        error = "A tuning needs a name.";
        return false;
    }

    reload();
    const auto id = "s_" + juce::String(juce::Time::currentTimeMillis());
    saved.push_back({ id, trimmed, state.tuning });

    if (! write(error))
        return false;

    change([&](FretMapState& s) { s.tuningId = id; });
    return true;
}

bool FretMapSession::deleteSelectedTuning(juce::String& error)
{
    reload();
    const auto before = saved.size();
    saved.erase(std::remove_if(saved.begin(), saved.end(), [&](const SavedTuning& t) { return t.id == state.tuningId; }), saved.end());

    if (saved.size() == before)
        return true;

    if (! write(error))
        return false;

    change([](FretMapState& s) { s.tuningId = "custom"; });
    return true;
}

juce::String FretMapSession::tuningName() const
{
    if (const auto* preset = fret::findTuningPreset(state.tuningId))
        return preset->name;

    for (const auto& t : saved)
        if (t.id == state.tuningId)
            return t.name;

    return "Custom";
}

void FretMapSession::fromVar(const juce::var& v)
{
    state = FretMapState::fromVar(v);
    ++version;
}

} // namespace dsg
