#pragma once

#include "dsp/pedals/Pedal.h"
#include "engine/MidiMonitor.h"

#include <juce_core/juce_core.h>

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace dsg
{

/** What a footswitch asks of the drum machine. */
enum class DrumCommand : std::uint8_t
{
    startStop,
    fill
};

/** Which incoming messages a mapping listens to. */
struct MidiSource
{
    enum class Type : std::uint8_t
    {
        programChange,
        controlChange,
        note
    };

    Type type = Type::programChange;
    std::uint8_t channel = 0; // 1..16, or 0 = any channel
    std::uint8_t number = 0;  // program, CC number or note number

    bool matches(const MidiEvent& event) const noexcept;

    /** The source a received message would create when learning (any channel by default). */
    static std::optional<MidiSource> fromEvent(const MidiEvent& event, bool anyChannel = true);

    juce::String describe(bool programNumbersStartAtOne) const;
    bool operator==(const MidiSource&) const = default;
};

/** What a mapping controls. */
struct MidiTarget
{
    enum class Kind : std::uint8_t
    {
        scene,          // select scene `index`
        nextScene,
        previousScene,
        nextPreset,
        previousPreset,
        parameter,      // any plugin parameter, by ID
        expression,     // the parameter the active scene assigns to the expression pedal
        tuner,
        tapTempo,
        looperRecord, // milestone 10: the looper's record / play / overdub footswitch
        looperStop,
        looperUndo,
        looperClear,
        drumsStartStop, // milestone 11: the drum machine
        drumsFill
    };

    Kind kind = Kind::scene;
    int index = 0;            // scene index for Kind::scene
    juce::String parameterId; // for Kind::parameter

    juce::String describe() const;
    bool operator==(const MidiTarget&) const = default;
};

/** How a message drives an on/off or one-shot target. */
enum class SwitchMode : std::uint8_t
{
    anyMessage,  // every message triggers (scenes, presets)
    onOff,       // value above 0 = on, 0 = off
    toggleEvery, // every message toggles
    togglePress  // toggles only on values above 0 (for pedals that send 127 on press and 0 on release)
};

struct MidiMapping
{
    MidiSource source;
    MidiTarget target;
    SwitchMode mode = SwitchMode::anyMessage;
    float minimum = 0.0f; // for continuous targets, normalised 0..1
    float maximum = 1.0f;
    bool invert = false;

    // Calibration of a continuous controller (an expression pedal that does not reach 0 and 127, or runs backwards):
    // the values it sends heel down and toe down. Its travel between them becomes the whole 0..1.
    std::uint8_t heelValue = 0;
    std::uint8_t toeValue = 127;

    bool isCalibrated() const noexcept { return heelValue != 0 || toeValue != 127; }

    bool operator==(const MidiMapping& other) const noexcept
    {
        const auto same = [](float a, float b) { return ! (a < b) && ! (a > b); };
        return source == other.source && target == other.target && mode == other.mode
            && same(minimum, other.minimum) && same(maximum, other.maximum) && invert == other.invert
            && heelValue == other.heelValue && toeValue == other.toeValue;
    }
};

/** A mapping list as JSON (Settings.json and presets use the same form). Unusable entries are skipped. */
juce::var mappingsToVar(const std::vector<MidiMapping>& mappings);
std::vector<MidiMapping> mappingsFromVar(const juce::var& list);

/**
    True for a mapping that belongs to a preset when learned: knobs and switches (Kind::parameter).
    Scenes, preset steps, the tuner, Tap and the expression pedal stay global, so a footswitch that
    steps through presets keeps working in every preset.
*/
inline bool learnsIntoPreset(const MidiTarget& target) noexcept { return target.kind == MidiTarget::Kind::parameter; }

/** The global mapping list and MIDI options; saved as JSON in Settings.json. Presets add their own mappings. */
struct MidiSettings
{
    std::vector<MidiMapping> mappings;
    bool programChangeSelectsPresets = false; // default: Program Change 0-7 selects scenes 1-8
    bool programNumbersStartAtOne = false;    // only changes how numbers are shown

    juce::var toVar() const;
    static MidiSettings fromVar(const juce::var& v);
    bool operator==(const MidiSettings&) const = default;
};

//==============================================================================
/**
    Audio-thread side of MIDI control. The message thread compiles MidiSettings
    into this fixed table (parameter IDs become indices), then hands it over
    lock-free; process() never allocates.
*/
class MidiRouter
{
public:
    static constexpr int maxEntries = 128;
    static constexpr double duplicateWindowMs = 100.0;

    struct Entry
    {
        MidiSource source;
        MidiTarget::Kind kind = MidiTarget::Kind::scene;
        int index = 0;          // scene index, or parameter index for Kind::parameter
        bool parameterIsSwitch = false; // bool/choice parameter: use the switch mode
        SwitchMode mode = SwitchMode::anyMessage;
        float minimum = 0.0f, maximum = 1.0f;
        bool invert = false;
        std::uint8_t heelValue = 0, toeValue = 127;
    };

    /** What a message asks the processor to do. */
    struct Action
    {
        enum class Type : std::uint8_t
        {
            selectScene,
            nextScene,
            previousScene,
            nextPreset,
            previousPreset,
            selectPreset,     // Program Change when it selects presets
            setParameter,     // index = parameter index, value = normalised
            toggleParameter,  // index = parameter index
            setExpression,    // value = normalised pedal position (after min/max/invert)
            toggleTuner,
            setTuner,         // value 0 or 1
            tapTempo,
            looper,           // index = LooperCommand
            drums             // index = DrumCommand
        };

        Type type = Type::selectScene;
        int index = 0;
        float value = 0.0f;
    };

    struct Table
    {
        std::array<Entry, maxEntries> entries {};
        int size = 0;
        bool programChangeSelectsPresets = false;
    };

    /**
        Message thread: builds a table. `parameterIndex` maps an ID to the processor's
        parameter index (or -1); `isSwitch` tells whether it is a bool/choice parameter.
    */
    template <typename IndexOf, typename IsSwitch>
    static Table compile(const MidiSettings& settings, IndexOf parameterIndex, IsSwitch isSwitch);

    /** Audio thread. */
    void setTable(const Table& newTable) noexcept { table = newTable; }

    /**
        Audio thread. Turns one message into actions (calls `act` for each).
        `timeMs` is a monotonic time used by the duplicate filter.
    */
    template <typename Act>
    void process(const MidiEvent& event, double timeMs, Act&& act) noexcept;

private:
    bool isDuplicate(const MidiEvent& event, double timeMs) noexcept;

    struct Recent
    {
        MidiEvent event;
        double timeMs = -1.0e9;
    };

    Table table;
    std::array<Recent, 16> recent {};
    int recentWrite = 0;
};

//==============================================================================
template <typename IndexOf, typename IsSwitch>
MidiRouter::Table MidiRouter::compile(const MidiSettings& settings, IndexOf parameterIndex, IsSwitch isSwitch)
{
    Table result;
    result.programChangeSelectsPresets = settings.programChangeSelectsPresets;

    for (const auto& mapping : settings.mappings)
    {
        if (result.size >= maxEntries)
            break;

        Entry entry;
        entry.source = mapping.source;
        entry.kind = mapping.target.kind;
        entry.index = mapping.target.index;
        entry.mode = mapping.mode;
        entry.minimum = mapping.minimum;
        entry.maximum = mapping.maximum;
        entry.invert = mapping.invert;
        entry.heelValue = mapping.heelValue;
        entry.toeValue = mapping.toeValue;

        if (entry.kind == MidiTarget::Kind::parameter)
        {
            entry.index = parameterIndex(mapping.target.parameterId);

            if (entry.index < 0)
                continue; // the parameter no longer exists

            entry.parameterIsSwitch = isSwitch(mapping.target.parameterId);
        }

        result.entries[(size_t) result.size++] = entry;
    }

    return result;
}

template <typename Act>
void MidiRouter::process(const MidiEvent& event, double timeMs, Act&& act) noexcept
{
    // The duplicate filter is for footswitches. A continuous controller (an expression pedal) can
    // send the same value again within 100 ms when it is rocked back and forth: never drop those.
    const bool duplicate = isDuplicate(event, timeMs);

    const bool isNoteOrCc = event.type == MidiEvent::Type::controlChange || event.type == MidiEvent::Type::noteOn
                         || event.type == MidiEvent::Type::noteOff;
    // Notes: on = its velocity (> 0), off = 0. CC: its value. Program Change: no value (treated as a press).
    const int value = event.type == MidiEvent::Type::noteOff ? 0 : event.type == MidiEvent::Type::programChange ? 127 : event.value;
    const bool pressed = value > 0;
    bool learnedProgramChange = false;

    for (int i = 0; i < table.size; ++i)
    {
        const auto& entry = table.entries[(size_t) i];

        if (! entry.source.matches(event))
            continue;

        const bool continuousControl = event.type == MidiEvent::Type::controlChange
                                    && (entry.kind == MidiTarget::Kind::expression
                                        || (entry.kind == MidiTarget::Kind::parameter && ! entry.parameterIsSwitch));

        if (duplicate && ! continuousControl)
            continue;

        if (event.type == MidiEvent::Type::programChange)
            learnedProgramChange = true;

        // One-shot targets: anyMessage fires on everything; other modes fire on presses only.
        const bool fire = entry.mode == SwitchMode::anyMessage || pressed;

        switch (entry.kind)
        {
            case MidiTarget::Kind::scene:
                if (fire) act(Action { Action::Type::selectScene, entry.index, 0.0f });
                break;
            case MidiTarget::Kind::nextScene:
                if (fire) act(Action { Action::Type::nextScene, 0, 0.0f });
                break;
            case MidiTarget::Kind::previousScene:
                if (fire) act(Action { Action::Type::previousScene, 0, 0.0f });
                break;
            case MidiTarget::Kind::nextPreset:
                if (fire) act(Action { Action::Type::nextPreset, 0, 0.0f });
                break;
            case MidiTarget::Kind::previousPreset:
                if (fire) act(Action { Action::Type::previousPreset, 0, 0.0f });
                break;

            case MidiTarget::Kind::tapTempo:
                if (fire) act(Action { Action::Type::tapTempo, 0, 0.0f });
                break;

            case MidiTarget::Kind::looperRecord:
                // The looper's one footswitch: with press and release (CC 127 / 0, notes) it knows holds too.
                if (entry.mode == SwitchMode::onOff && event.type != MidiEvent::Type::programChange)
                    act(Action { Action::Type::looper, pressed ? (int) LooperCommand::press : (int) LooperCommand::release, 0.0f });
                else if (fire)
                    act(Action { Action::Type::looper, (int) LooperCommand::recordPlayDub, 0.0f });
                break;

            case MidiTarget::Kind::looperStop:
            case MidiTarget::Kind::looperUndo:
            case MidiTarget::Kind::looperClear:
                if (fire)
                    act(Action { Action::Type::looper, (int) entry.kind - (int) MidiTarget::Kind::looperRecord, 0.0f });
                break;

            case MidiTarget::Kind::drumsStartStop:
            case MidiTarget::Kind::drumsFill:
                if (fire)
                    act(Action { Action::Type::drums,
                                 (int) (entry.kind == MidiTarget::Kind::drumsFill ? DrumCommand::fill : DrumCommand::startStop), 0.0f });
                break;

            case MidiTarget::Kind::tuner:
                if (entry.mode == SwitchMode::onOff)
                    act(Action { Action::Type::setTuner, 0, pressed ? 1.0f : 0.0f });
                else if (entry.mode == SwitchMode::toggleEvery || (entry.mode == SwitchMode::togglePress && pressed)
                         || entry.mode == SwitchMode::anyMessage)
                    act(Action { Action::Type::toggleTuner, 0, 0.0f });
                break;

            case MidiTarget::Kind::parameter:
            case MidiTarget::Kind::expression:
            {
                const bool continuous = isNoteOrCc && event.type == MidiEvent::Type::controlChange && ! entry.parameterIsSwitch;

                if (continuous || entry.kind == MidiTarget::Kind::expression)
                {
                    // The calibrated travel, heel to toe (either way round), stretched to 0..1.
                    float position = entry.heelValue == entry.toeValue
                                         ? (float) value / 127.0f
                                         : juce::jlimit(0.0f, 1.0f, ((float) value - (float) entry.heelValue)
                                                                        / ((float) entry.toeValue - (float) entry.heelValue));

                    if (entry.invert)
                        position = 1.0f - position;

                    const float mapped = entry.minimum + position * (entry.maximum - entry.minimum);

                    if (entry.kind == MidiTarget::Kind::expression)
                        act(Action { Action::Type::setExpression, 0, mapped });
                    else
                        act(Action { Action::Type::setParameter, entry.index, mapped });
                }
                else if (entry.mode == SwitchMode::onOff)
                {
                    act(Action { Action::Type::setParameter, entry.index, pressed ? entry.maximum : entry.minimum });
                }
                else if (entry.mode == SwitchMode::toggleEvery || entry.mode == SwitchMode::anyMessage
                         || (entry.mode == SwitchMode::togglePress && pressed))
                {
                    act(Action { Action::Type::toggleParameter, entry.index, 0.0f });
                }
                break;
            }
        }
    }

    // Default: Program Change 0-7 selects scenes 1-8 (or presets), unless a learned mapping uses it.
    if (event.type == MidiEvent::Type::programChange && ! learnedProgramChange && ! duplicate)
    {
        if (table.programChangeSelectsPresets)
            act(Action { Action::Type::selectPreset, event.number, 0.0f });
        else if (event.number < 8)
            act(Action { Action::Type::selectScene, event.number, 0.0f });
    }
}

} // namespace dsg
