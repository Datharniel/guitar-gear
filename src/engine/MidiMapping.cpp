#include "engine/MidiMapping.h"

namespace dsg
{

namespace
{
const char* typeName(MidiSource::Type type)
{
    switch (type)
    {
        case MidiSource::Type::programChange: return "pc";
        case MidiSource::Type::controlChange: return "cc";
        case MidiSource::Type::note: return "note";
    }

    return "pc";
}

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
        case MidiTarget::Kind::tapTempo: return "tapTempo";
        case MidiTarget::Kind::looperRecord: return "looperRecord";
        case MidiTarget::Kind::looperStop: return "looperStop";
        case MidiTarget::Kind::looperUndo: return "looperUndo";
        case MidiTarget::Kind::looperClear: return "looperClear";
        case MidiTarget::Kind::drumsStartStop: return "drumsStartStop";
        case MidiTarget::Kind::drumsFill: return "drumsFill";
    }

    return "scene";
}

const char* modeName(SwitchMode mode)
{
    switch (mode)
    {
        case SwitchMode::anyMessage: return "any";
        case SwitchMode::onOff: return "onOff";
        case SwitchMode::toggleEvery: return "toggleEvery";
        case SwitchMode::togglePress: return "togglePress";
    }

    return "any";
}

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
bool MidiSource::matches(const MidiEvent& event) const noexcept
{
    if (channel != 0 && event.channel != channel)
        return false;

    switch (type)
    {
        case Type::programChange:
            return event.type == MidiEvent::Type::programChange && event.number == number;
        case Type::controlChange:
            return event.type == MidiEvent::Type::controlChange && event.number == number;
        case Type::note:
            return (event.type == MidiEvent::Type::noteOn || event.type == MidiEvent::Type::noteOff) && event.number == number;
    }

    return false;
}

std::optional<MidiSource> MidiSource::fromEvent(const MidiEvent& event, bool anyChannel)
{
    MidiSource source;
    source.channel = anyChannel ? 0 : event.channel;
    source.number = event.number;

    switch (event.type)
    {
        case MidiEvent::Type::programChange: source.type = Type::programChange; return source;
        case MidiEvent::Type::controlChange: source.type = Type::controlChange; return source;
        case MidiEvent::Type::noteOn:
        case MidiEvent::Type::noteOff: source.type = Type::note; return source;
        case MidiEvent::Type::pitchBend:
        case MidiEvent::Type::channelPressure:
        case MidiEvent::Type::polyPressure:
        case MidiEvent::Type::other: break;
    }

    return std::nullopt;
}

juce::String MidiSource::describe(bool programNumbersStartAtOne) const
{
    juce::String text;

    switch (type)
    {
        case Type::programChange: text = "PC " + juce::String(number + (programNumbersStartAtOne ? 1 : 0)); break;
        case Type::controlChange: text = "CC " + juce::String(number); break;
        case Type::note: text = "Note " + juce::MidiMessage::getMidiNoteName(number, true, true, 4); break;
    }

    return text + (channel == 0 ? ", any channel" : ", channel " + juce::String(channel));
}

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
        o->setProperty("type", typeName(m.source.type));
        o->setProperty("channel", (int) m.source.channel);
        o->setProperty("number", (int) m.source.number);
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

    static constexpr std::array types { MidiSource::Type::programChange, MidiSource::Type::controlChange, MidiSource::Type::note };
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
            m.source.type = parseName(item.getProperty("type", {}).toString(), types, typeName, MidiSource::Type::programChange);
            m.source.channel = (std::uint8_t) juce::jlimit(0, 16, (int) item.getProperty("channel", 0));
            m.source.number = (std::uint8_t) juce::jlimit(0, 127, (int) item.getProperty("number", 0));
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

//==============================================================================
bool MidiRouter::isDuplicate(const MidiEvent& event, double timeMs) noexcept
{
    // Same message, same value, within 100 ms: some controller modes send it twice per press.
    for (const auto& r : recent)
    {
        if (timeMs - r.timeMs < duplicateWindowMs && r.event.type == event.type && r.event.channel == event.channel
            && r.event.number == event.number && r.event.value == event.value)
            return true;
    }

    recent[(size_t) recentWrite] = { event, timeMs };
    recentWrite = (recentWrite + 1) % (int) recent.size();
    return false;
}

} // namespace dsg
