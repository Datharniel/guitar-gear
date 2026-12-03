#include "engine/MidiMapping.h"

#include "dark/midi/ProwlerFootswitches.h"

namespace dsg
{

namespace
{
// The shared footswitches' names come from dark-common: Dark Pride reads them from Settings.json.
const char* kindName(MidiTarget::Kind kind)
{
    switch (kind)
    {
        case MidiTarget::Kind::scene: return "scene";
        case MidiTarget::Kind::nextScene: return "nextScene";
        case MidiTarget::Kind::previousScene: return "previousScene";
        case MidiTarget::Kind::nextPreset: return "nextPreset";
        case MidiTarget::Kind::previousPreset: return "previousPreset";
        case MidiTarget::Kind::parameter: return "parameter";
        case MidiTarget::Kind::expression: return "expression";
        case MidiTarget::Kind::tuner: return "tuner";
        case MidiTarget::Kind::tapTempo: return dark::prowler::targetId(dark::prowler::Target::tapTempo);
        case MidiTarget::Kind::looperRecord: return dark::prowler::targetId(dark::prowler::Target::looperRecord);
        case MidiTarget::Kind::looperStop: return dark::prowler::targetId(dark::prowler::Target::looperStop);
        case MidiTarget::Kind::looperUndo: return dark::prowler::targetId(dark::prowler::Target::looperUndo);
        case MidiTarget::Kind::looperClear: return dark::prowler::targetId(dark::prowler::Target::looperClear);
        case MidiTarget::Kind::drumsStartStop: return dark::prowler::targetId(dark::prowler::Target::drumsStartStop);
        case MidiTarget::Kind::drumsFill: return dark::prowler::targetId(dark::prowler::Target::drumsFill);
    }

    return "scene";
}

const char* modeName(SwitchMode mode) { return dark::switchModeId(mode); }

template <typename Enum, size_t N>
Enum parseName(const juce::String& text, const std::array<Enum, N>& values, const char* (*nameOf)(Enum), Enum fallback)
{
    for (auto value : values)
        if (text == nameOf(value))
            return value;

    return fallback;
}
} // namespace

//==============================================================================
juce::String MidiTarget::describe() const
{
    switch (kind)
    {
        case Kind::scene: return "Scene " + juce::String(index + 1);
        case Kind::nextScene: return "Next scene";
        case Kind::previousScene: return "Previous scene";
        case Kind::nextPreset: return "Next preset";
        case Kind::previousPreset: return "Previous preset";
        case Kind::parameter: return parameterId;
        case Kind::expression: return "Expression pedal";
        case Kind::tuner: return "Tuner";
        case Kind::tapTempo: return "Tap tempo";
        case Kind::looperRecord: return "Looper footswitch";
        case Kind::looperStop: return "Looper: Stop";
        case Kind::looperUndo: return "Looper: Undo";
        case Kind::looperClear: return "Looper: Clear";
        case Kind::drumsStartStop: return "Drums: Start/Stop";
        case Kind::drumsFill: return "Drums: Fill";
    }

    return {};
}

//==============================================================================
juce::var mappingsToVar(const std::vector<MidiMapping>& mappings)
{
    juce::Array<juce::var> list;

    for (const auto& m : mappings)
    {
        auto o = std::make_unique<juce::DynamicObject>();
        m.source.writeTo(*o);
        o->setProperty("target", kindName(m.target.kind));
        o->setProperty("index", m.target.index);

        if (m.target.parameterId.isNotEmpty())
            o->setProperty("parameter", m.target.parameterId);

        o->setProperty("mode", modeName(m.mode));
        o->setProperty("min", (double) m.minimum);
        o->setProperty("max", (double) m.maximum);
        o->setProperty("invert", m.invert);

        if (m.isCalibrated())
        {
            o->setProperty("heel", (int) m.heelValue);
            o->setProperty("toe", (int) m.toeValue);
        }

        list.add(juce::var(o.release()));
    }

    return list;
}

std::vector<MidiMapping> mappingsFromVar(const juce::var& list)
{
    std::vector<MidiMapping> result;

    static constexpr std::array kinds { MidiTarget::Kind::scene, MidiTarget::Kind::nextScene, MidiTarget::Kind::previousScene,
                                        MidiTarget::Kind::nextPreset, MidiTarget::Kind::previousPreset, MidiTarget::Kind::parameter,
                                        MidiTarget::Kind::expression, MidiTarget::Kind::tuner, MidiTarget::Kind::tapTempo,
                                        MidiTarget::Kind::looperRecord, MidiTarget::Kind::looperStop, MidiTarget::Kind::looperUndo,
                                        MidiTarget::Kind::looperClear, MidiTarget::Kind::drumsStartStop, MidiTarget::Kind::drumsFill };
    static constexpr std::array modes { SwitchMode::anyMessage, SwitchMode::onOff, SwitchMode::toggleEvery, SwitchMode::togglePress };

    if (const auto* items = list.getArray())
    {
        for (const auto& item : *items)
        {
            MidiMapping m;
            m.source = MidiSource::readFrom(item, MidiSource::Type::programChange);
            m.target.kind = parseName(item.getProperty("target", {}).toString(), kinds, kindName, MidiTarget::Kind::scene);
            m.target.index = juce::jlimit(0, 7, (int) item.getProperty("index", 0));
            m.target.parameterId = item.getProperty("parameter", {}).toString();
            m.mode = parseName(item.getProperty("mode", {}).toString(), modes, modeName, SwitchMode::anyMessage);
            m.minimum = juce::jlimit(0.0f, 1.0f, (float) (double) item.getProperty("min", 0.0));
            m.maximum = juce::jlimit(0.0f, 1.0f, (float) (double) item.getProperty("max", 1.0));
            m.invert = item.getProperty("invert", false);
            m.heelValue = (std::uint8_t) juce::jlimit(0, 127, (int) item.getProperty("heel", 0));
            m.toeValue = (std::uint8_t) juce::jlimit(0, 127, (int) item.getProperty("toe", 127));

            if (m.target.kind == MidiTarget::Kind::parameter && m.target.parameterId.isEmpty())
                continue;

            result.push_back(m);
        }
    }

    return result;
}

juce::var MidiSettings::toVar() const
{
    auto root = std::make_unique<juce::DynamicObject>();
    root->setProperty("mappings", mappingsToVar(mappings));
    root->setProperty("programChangeSelectsPresets", programChangeSelectsPresets);
    root->setProperty("programNumbersStartAtOne", programNumbersStartAtOne);
    return juce::var(root.release());
}

MidiSettings MidiSettings::fromVar(const juce::var& v)
{
    MidiSettings settings;
    settings.programChangeSelectsPresets = v.getProperty("programChangeSelectsPresets", false);
    settings.programNumbersStartAtOne = v.getProperty("programNumbersStartAtOne", false);

    settings.mappings = mappingsFromVar(v.getProperty("mappings", {}));
    return settings;
}

} // namespace dsg
