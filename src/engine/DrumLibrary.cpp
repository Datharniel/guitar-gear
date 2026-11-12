#include "engine/DrumLibrary.h"

#include <algorithm>

namespace dsg
{

namespace
{
using V = DrumVoice;

struct LaneText
{
    V voice;
    const char* text;
};

int stepsInText(const char* text)
{
    int count = 0;

    for (const char* c = text; *c != 0; ++c)
        if (*c != ' ' && *c != '|')
            ++count;

    return count;
}

bool factoryWellFormed = true;

NamedDrumPattern make(const char* style, const char* name, int beats, int perBeat, float swing, std::initializer_list<LaneText> groove,
                      std::initializer_list<LaneText> fill)
{
    NamedDrumPattern result;
    result.name = name;
    result.style = style;
    result.pattern.beatsPerBar = beats;
    result.pattern.stepsPerBeat = perBeat;
    result.pattern.swing = swing;

    const auto fillPart = [&](int part, std::initializer_list<LaneText> lanes)
    {
        for (const auto& lane : lanes)
        {
            factoryWellFormed = factoryWellFormed && stepsInText(lane.text) == beats * perBeat;
            result.pattern.parts[(size_t) part][(size_t) lane.voice] = laneFromText(lane.text);
        }
    };

    fillPart(DrumPattern::groove, groove);
    fillPart(DrumPattern::fill, fill);
    return result;
}

std::vector<NamedDrumPattern> makeFactory()
{
    std::vector<NamedDrumPattern> all;

    //==========================================================================
    // Metal
    all.push_back(make("Metal", "Thrash Beat", 4, 2, 0.0f,
                       { { V::ride, "X. x. x. x." }, { V::snare, ".X .X .X .X" }, { V::kick, "x. x. x. x." } },
                       { { V::snare, "xx xx .. .." }, { V::highTom, ".. .. xx .." }, { V::floorTom, ".. .. .. XX" },
                         { V::kick, "x. x. x. x." } }));

    all.push_back(make("Metal", "Double Bass", 4, 4, 0.0f,
                       { { V::ride, "X... x... X... x..." }, { V::snare, ".... X... .... X..." }, { V::kick, "xxxx xxxx xxxx xxxx" } },
                       { { V::ride, "X... x... .... ...." }, { V::snare, ".... X... XxXx ...." }, { V::highTom, ".... .... .... Xx.." },
                         { V::midTom, ".... .... .... ..X." }, { V::floorTom, ".... .... .... ...X" }, { V::kick, "xxxx xxxx xxxx xxxx" } }));

    all.push_back(make("Metal", "Blast Beat", 4, 4, 0.0f,
                       { { V::ride, "x.x. x.x. x.x. x.x." }, { V::snare, ".x.x .x.x .x.x .x.x" }, { V::kick, "x.x. x.x. x.x. x.x." } },
                       { { V::snare, "xxxx xxxx .... ...." }, { V::highTom, ".... .... xx.. ...." }, { V::midTom, ".... .... ..xx ...." },
                         { V::floorTom, ".... .... .... XXXX" }, { V::kick, "x.x. x.x. x.x. x.x." } }));

    all.push_back(make("Metal", "Gallop", 4, 4, 0.0f,
                       { { V::closedHat, "X... x... X... x..." }, { V::snare, ".... X... .... X..." }, { V::kick, "x.xx x.xx x.xx x.xx" } },
                       { { V::closedHat, "X... x... .... ...." }, { V::snare, ".... X... .... ...." }, { V::highTom, ".... .... x.xx ...." },
                         { V::floorTom, ".... .... .... X.XX" }, { V::kick, "x.xx x.xx x.xx x.xx" } }));

    all.push_back(make("Metal", "Breakdown", 4, 4, 0.0f,
                       { { V::china, "X... X... X... X..." }, { V::snare, ".... .... X... ...." }, { V::kick, "x..x ..x. .... x.x." } },
                       { { V::china, "X... X... .... ...." }, { V::snare, ".... .... X.x. X..." }, { V::floorTom, ".... .... .... ..XX" },
                         { V::kick, "x..x ..x. x... x..." } }));

    all.push_back(make("Metal", "Metalcore", 4, 4, 0.0f,
                       { { V::closedHat, "X.x. X.x. X.x. X.x." }, { V::snare, ".... X... .... X..." }, { V::kick, "x.xx ..xx x.xx ..x." } },
                       { { V::closedHat, "X.x. X.x. .... ...." }, { V::snare, ".... X... .... ...." }, { V::highTom, ".... .... xx.. ...." },
                         { V::midTom, ".... .... ..xx ...." }, { V::floorTom, ".... .... .... XXXX" }, { V::kick, "xxxx xxxx xxxx ...." } }));

    //==========================================================================
    // Rock
    all.push_back(make("Rock", "Rock Beat", 4, 4, 0.0f,
                       { { V::closedHat, "X.x. X.x. X.x. X.x." }, { V::snare, ".... X... .... X..." }, { V::kick, "x... ..x. x.x. ...." } },
                       { { V::closedHat, "X.x. X.x. .... ...." }, { V::snare, ".... X... XxXx ...." }, { V::highTom, ".... .... .... Xx.." },
                         { V::midTom, ".... .... .... ..x." }, { V::floorTom, ".... .... .... ...X" }, { V::kick, "x... ..x. x... x..." } }));

    all.push_back(make("Rock", "Ride Rock", 4, 4, 0.0f,
                       { { V::ride, "X.x. X.x. X.x. X.x." }, { V::snare, ".... X... .... X..." }, { V::kick, "x... ..x. x... ..x." } },
                       { { V::ride, "X.x. X.x. .... ...." }, { V::snare, ".... X... .x.x XxXx" }, { V::kick, "x... ..x. x... ...." } }));

    all.push_back(make("Rock", "Four on the Floor", 4, 4, 0.0f,
                       { { V::closedHat, "x... x... x... x..." }, { V::openHat, "..x. ..x. ..x. ..x." }, { V::snare, ".... X... .... X..." },
                         { V::kick, "x... x... x... x..." } },
                       { { V::closedHat, "x... x... .... ...." }, { V::openHat, "..x. ..x. .... ...." }, { V::snare, ".... X... xxxx XxXx" },
                         { V::kick, "x... x... x... x..." } }));

    all.push_back(make("Rock", "Half-Time", 4, 4, 0.0f,
                       { { V::closedHat, "X.x. x.x. X.x. x.x." }, { V::snare, ".... .... X... ...." }, { V::kick, "x... ...x ..x. ...." } },
                       { { V::closedHat, "X.x. x.x. .... ...." }, { V::snare, ".... .... X.x. ...." }, { V::highTom, ".... .... .... XX.." },
                         { V::midTom, ".... .... .... ..X." }, { V::floorTom, ".... .... .... ...X" }, { V::kick, "x... ...x .... ...." } }));

    all.push_back(make("Rock", "Punk", 4, 2, 0.0f,
                       { { V::closedHat, "xx xx xx xx" }, { V::snare, ".X .X .X .X" }, { V::kick, "x. x. x. x." } },
                       { { V::snare, "xx xx .. .." }, { V::highTom, ".. .. XX .." }, { V::floorTom, ".. .. .. XX" }, { V::kick, "x. x. x. x." } }));

    //==========================================================================
    // Blues (shuffles on a triplet grid: three steps per beat)
    all.push_back(make("Blues", "Shuffle", 4, 3, 0.0f,
                       { { V::closedHat, "X.x X.x X.x X.x" }, { V::snare, "..g X.. ..g X.." }, { V::kick, "x.. ... x.. ..x" } },
                       { { V::closedHat, "X.x X.x ... ..." }, { V::snare, "..g X.. x.x ..." }, { V::highTom, "... ... ... X.." },
                         { V::floorTom, "... ... ... ..X" }, { V::kick, "x.. ... x.. ..x" } }));

    all.push_back(make("Blues", "Slow Blues 12/8", 4, 3, 0.0f,
                       { { V::ride, "Xxx Xxx Xxx Xxx" }, { V::snare, "... X.. ... X.." }, { V::kick, "x.. ..x x.. ..." } },
                       { { V::ride, "Xxx Xxx ... ..." }, { V::snare, "... X.. xxx ..." }, { V::highTom, "... ... ... Xx." },
                         { V::floorTom, "... ... ... ..X" }, { V::kick, "x.. ..x x.. ..." } }));

    all.push_back(make("Blues", "Texas Shuffle", 4, 3, 0.0f,
                       { { V::closedHat, "x.x x.x x.x x.x" }, { V::snare, "..g X.g ..g X.g" }, { V::kick, "x.. ... x.. ..." } },
                       { { V::closedHat, "x.x x.x ... ..." }, { V::snare, "..g X.g ... ..." }, { V::highTom, "... ... x.x ..." },
                         { V::floorTom, "... ... ... X.X" }, { V::kick, "x.. ... x.. ..." } }));

    all.push_back(make("Blues", "Boogie", 4, 2, 0.667f, // swing 0.667: the off-beat on the third triplet
                       { { V::closedHat, "Xx Xx Xx Xx" }, { V::snare, ".. X. .. X." }, { V::kick, "x. .x x. .." } },
                       { { V::closedHat, "Xx Xx .. .." }, { V::snare, ".. X. xx xx" }, { V::kick, "x. .x x. .." } }));

    return all;
}
} // namespace

const juce::StringArray& drumVoiceIds()
{
    static const juce::StringArray ids { "kick", "snare", "hat", "openHat", "ride", "crash", "china", "tom1", "tom2", "floorTom" };
    return ids;
}

const juce::StringArray& drumVoiceNames()
{
    static const juce::StringArray names { "Kick", "Snare", "Hi-Hat", "Open Hat", "Ride", "Crash", "China", "Tom 1", "Tom 2", "Floor Tom" };
    return names;
}

const juce::StringArray& drumStyles()
{
    static const juce::StringArray styles { "Metal", "Rock", "Blues", NamedDrumPattern::userStyle };
    return styles;
}

juce::String laneToText(const DrumPattern::Lane& lane, int numSteps)
{
    juce::String text;

    for (int s = 0; s < std::min(numSteps, DrumPattern::maxSteps); ++s)
    {
        switch (lane[(size_t) s])
        {
            case DrumHit::off: text << '.'; break;
            case DrumHit::ghost: text << 'g'; break;
            case DrumHit::normal: text << 'x'; break;
            case DrumHit::accent: text << 'X'; break;
        }
    }

    return text;
}

DrumPattern::Lane laneFromText(const juce::String& text)
{
    DrumPattern::Lane lane {};
    int step = 0;

    for (auto chars = text.getCharPointer(); ! chars.isEmpty();)
    {
        const auto c = chars.getAndAdvance();

        if (c == ' ' || c == '|')
            continue;

        if (step >= DrumPattern::maxSteps)
            break;

        lane[(size_t) step++] = c == 'X' ? DrumHit::accent : c == 'x' ? DrumHit::normal : c == 'g' ? DrumHit::ghost : DrumHit::off;
    }

    return lane;
}

juce::var drumPatternToVar(const NamedDrumPattern& named)
{
    const auto& p = named.pattern;
    auto o = std::make_unique<juce::DynamicObject>();
    o->setProperty("name", named.name);
    o->setProperty("style", named.style);
    o->setProperty("beats", p.beatsPerBar);
    o->setProperty("stepsPerBeat", p.stepsPerBeat);
    o->setProperty("swing", (double) p.swing);

    for (const auto* partName : { "groove", "fill" })
    {
        const int part = juce::String(partName) == "groove" ? DrumPattern::groove : DrumPattern::fill;
        auto lanes = std::make_unique<juce::DynamicObject>();

        for (int v = 0; v < numDrumVoices; ++v)
        {
            const auto& lane = p.parts[(size_t) part][(size_t) v];

            bool used = false;

            for (int s = 0; s < p.numSteps(); ++s)
                used = used || lane[(size_t) s] != DrumHit::off;

            if (used)
                lanes->setProperty(drumVoiceIds()[v], laneToText(lane, p.numSteps()));
        }

        o->setProperty(partName, juce::var(lanes.release()));
    }

    return juce::var(o.release());
}

std::optional<NamedDrumPattern> drumPatternFromVar(const juce::var& v)
{
    if (! v.isObject())
        return std::nullopt;

    NamedDrumPattern result;
    result.name = v.getProperty("name", {}).toString().trim();
    result.style = v.getProperty("style", NamedDrumPattern::userStyle).toString();

    if (result.name.isEmpty())
        return std::nullopt;

    auto& p = result.pattern;
    p.beatsPerBar = juce::jlimit(1, DrumPattern::maxBeatsPerBar, (int) v.getProperty("beats", 4));
    p.stepsPerBeat = juce::jlimit(1, DrumPattern::maxStepsPerBeat, (int) v.getProperty("stepsPerBeat", 4));
    p.swing = juce::jlimit(0.0f, 1.0f, (float) (double) v.getProperty("swing", 0.0));

    for (const auto* partName : { "groove", "fill" })
    {
        const int part = juce::String(partName) == "groove" ? DrumPattern::groove : DrumPattern::fill;
        const auto lanes = v.getProperty(partName, {});

        for (int voice = 0; voice < numDrumVoices; ++voice)
        {
            auto lane = laneFromText(lanes.getProperty(drumVoiceIds()[voice], {}).toString());

            for (int s = p.numSteps(); s < DrumPattern::maxSteps; ++s)
                lane[(size_t) s] = DrumHit::off; // nothing past the bar

            p.parts[(size_t) part][(size_t) voice] = lane;
        }
    }

    return result;
}

const std::vector<NamedDrumPattern>& factoryDrumPatterns()
{
    static const auto all = makeFactory();
    return all;
}

bool factoryDrumPatternsAreWellFormed()
{
    factoryDrumPatterns();
    return factoryWellFormed;
}

const NamedDrumPattern& defaultDrumPattern()
{
    for (const auto& p : factoryDrumPatterns())
        if (p.name == "Rock Beat")
            return p;

    return factoryDrumPatterns().front();
}

//==============================================================================
DrumLibrary::DrumLibrary(juce::File fileToUse) : file(std::move(fileToUse))
{
    reload();
}

void DrumLibrary::reload()
{
    user.clear();

    if (! file.existsAsFile())
        return;

    const auto parsed = juce::JSON::parse(file.loadFileAsString());
    lastKit = parsed.getProperty("kit", {}).toString();

    if (const auto* list = parsed.getProperty("patterns", {}).getArray())
    {
        for (const auto& item : *list)
        {
            if (auto pattern = drumPatternFromVar(item))
            {
                pattern->style = NamedDrumPattern::userStyle;
                user.push_back(std::move(*pattern));
            }
        }
    }
}

bool DrumLibrary::write(juce::String& error) const
{
    juce::Array<juce::var> list;

    for (const auto& pattern : user)
        list.add(drumPatternToVar(pattern));

    auto root = std::make_unique<juce::DynamicObject>();
    root->setProperty("version", 1);
    root->setProperty("kit", lastKit);
    root->setProperty("patterns", list);

    if (! file.getParentDirectory().createDirectory().wasOk()
        || ! file.replaceWithText(juce::JSON::toString(juce::var(root.release()))))
    {
        error = "Could not write " + file.getFullPathName();
        return false;
    }

    return true;
}

bool DrumLibrary::save(NamedDrumPattern pattern, juce::String& error)
{
    reload(); // another instance may have written since
    pattern.style = NamedDrumPattern::userStyle;
    pattern.name = pattern.name.trim();

    if (pattern.name.isEmpty())
    {
        error = "A pattern needs a name.";
        return false;
    }

    const auto same = std::find_if(user.begin(), user.end(), [&](const auto& p) { return p.name.equalsIgnoreCase(pattern.name); });

    if (same != user.end())
        *same = pattern;
    else
        user.push_back(pattern);

    return write(error);
}

void DrumLibrary::setLastKit(const juce::String& folderName)
{
    reload();

    if (folderName == lastKit)
        return;

    lastKit = folderName;
    juce::String ignored; // only a convenience for new instances
    write(ignored);
}

bool DrumLibrary::remove(const juce::String& name, juce::String& error)
{
    reload();
    const auto before = user.size();
    user.erase(std::remove_if(user.begin(), user.end(), [&](const auto& p) { return p.name.equalsIgnoreCase(name); }), user.end());
    return user.size() == before || write(error);
}

//==============================================================================
DrumSession::DrumSession(juce::File libraryFile, std::function<void(const DrumPattern&)> publishToUse)
    : library(std::move(libraryFile)), publish(std::move(publishToUse)), current(defaultDrumPattern()), kitFolder(library.getLastKit())
{
    changed();
}

void DrumSession::changed()
{
    ++version;

    if (publish)
        publish(current.pattern);
}

void DrumSession::select(const NamedDrumPattern& pattern)
{
    current = pattern;
    modified = false;
    changed();
}

void DrumSession::edit(const DrumPattern& pattern)
{
    if (pattern == current.pattern)
        return;

    current.pattern = pattern;
    modified = true;
    changed();
}

bool DrumSession::save(juce::String& error)
{
    if (! current.isUser())
    {
        error = "Factory patterns cannot be changed: use Save as.";
        return false;
    }

    if (! library.save(current, error))
        return false;

    modified = false;
    changed();
    return true;
}

bool DrumSession::saveAs(const juce::String& name, juce::String& error)
{
    auto copy = current;
    copy.name = name.trim();
    copy.style = NamedDrumPattern::userStyle;

    if (! library.save(copy, error))
        return false;

    current = copy;
    modified = false;
    changed();
    return true;
}

bool DrumSession::removeCurrent(juce::String& error)
{
    if (! current.isUser())
    {
        error = "Factory patterns cannot be deleted.";
        return false;
    }

    if (! library.remove(current.name, error))
        return false;

    modified = true; // still playing, but no longer in the library
    changed();
    return true;
}

void DrumSession::setKitFolder(const juce::String& folderName)
{
    if (folderName == kitFolder)
        return;

    kitFolder = folderName;
    library.setLastKit(folderName);
    ++version;
}

juce::var DrumSession::toVar() const
{
    auto o = std::make_unique<juce::DynamicObject>();
    o->setProperty("pattern", drumPatternToVar(current));
    o->setProperty("modified", modified);
    o->setProperty("kit", kitFolder);
    return juce::var(o.release());
}

void DrumSession::fromVar(const juce::var& v)
{
    if (auto pattern = drumPatternFromVar(v.getProperty("pattern", {})))
    {
        current = *pattern;
        modified = (bool) v.getProperty("modified", false);
        changed();
    }

    if (v.hasProperty("kit"))
    {
        kitFolder = v.getProperty("kit", {}).toString(); // the project's kit; not made the default for new instances
        ++version;
    }
}

} // namespace dsg
