#include "plugin/Parameters.h"

#include "dsp/CabStage.h"
#include "engine/PedalCatalog.h"

namespace dsg::params
{

namespace
{
using Float = juce::AudioParameterFloat;
using FloatAttributes = juce::AudioParameterFloatAttributes;

juce::ParameterID pid(const char* name)
{
    return { name, firstVersion };
}

/** A range whose centre sits at `centre` (useful for frequencies and times). */
juce::NormalisableRange<float> skewedRange(float start, float end, float interval, float centre)
{
    juce::NormalisableRange<float> range(start, end, interval);
    range.setSkewForCentre(centre);
    return range;
}

std::unique_ptr<Float> decibels(const char* name, const char* label, float min, float max, float defaultValue)
{
    return std::make_unique<Float>(pid(name), label, juce::NormalisableRange<float>(min, max, 0.1f), defaultValue,
                                   FloatAttributes().withLabel("dB"));
}

std::unique_ptr<Float> knob(const char* name, const char* label)
{
    return std::make_unique<Float>(pid(name), label, juce::NormalisableRange<float>(0.0f, 10.0f, 0.01f), 5.0f,
                                   FloatAttributes().withStringFromValueFunction(
                                       [](float value, int) { return juce::String(value, 1); }));
}

std::unique_ptr<juce::AudioParameterBool> toggle(const char* name, const char* label, bool defaultValue)
{
    return std::make_unique<juce::AudioParameterBool>(pid(name), label, defaultValue);
}

juce::String frequencyText(float hz)
{
    return hz >= 1000.0f ? juce::String(hz / 1000.0f, 2) + " kHz" : juce::String(juce::roundToInt(hz)) + " Hz";
}

juce::String valueText(PedalParameterSpec::Unit unit, float value)
{
    using Unit = PedalParameterSpec::Unit;

    switch (unit)
    {
        case Unit::knob: return juce::String(value, 1);
        case Unit::decibels: return juce::String(value, 1) + " dB";
        case Unit::percent: return juce::String(juce::roundToInt(value)) + "%";
        case Unit::hertz: return value < 10.0f ? juce::String(value, 2) + " Hz" : juce::String(value, 1) + " Hz";
        case Unit::milliseconds: return juce::String(juce::roundToInt(value)) + " ms";
        case Unit::seconds: return juce::String(value, 2) + " s";
        case Unit::bpm: return juce::String(value, 1) + " BPM";
        case Unit::none: break;
    }

    return juce::String(value);
}

std::unique_ptr<juce::RangedAudioParameter> pedalParameter(const PedalUnitInfo& info, int control, int versionHint)
{
    using Kind = PedalParameterSpec::Kind;
    const auto& spec = describe(info.unit.type).parameters[(size_t) control];
    const juce::ParameterID parameterId { info.parameterIds[control], versionHint };
    const auto name = info.typeName + " " + spec.name;

    if (spec.kind == Kind::toggle)
        return std::make_unique<juce::AudioParameterBool>(parameterId, name, spec.defaultValue > 0.5f);

    if (spec.kind == Kind::choice)
    {
        juce::StringArray options;

        for (const auto* option : spec.choices)
            options.add(option);

        return std::make_unique<juce::AudioParameterChoice>(parameterId, name, options, juce::roundToInt(spec.defaultValue));
    }

    juce::NormalisableRange<float> range(spec.minimum, spec.maximum, spec.interval);

    if (spec.centre > spec.minimum && spec.centre < spec.maximum)
        range.setSkewForCentre(spec.centre);

    const auto unit = spec.unit;
    return std::make_unique<Float>(parameterId, name, range, spec.defaultValue,
                                   FloatAttributes().withStringFromValueFunction(
                                       [unit](float value, int) { return valueText(unit, value); }));
}
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    // Input
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        pid(id::inputChannel), "Input Channel", juce::StringArray { "Input 1", "Input 2", "Inputs 1+2" },
        (int) InputChannel::first));
    layout.add(decibels(id::inputGain, "Input Gain", -24.0f, 24.0f, 0.0f));
    layout.add(toggle(id::calibrationOn, "Input Calibration", false));
    layout.add(std::make_unique<Float>(pid(id::calibrationInputDbu), "Interface Input Level",
                                       juce::NormalisableRange<float>(0.0f, 30.0f, 0.1f), 12.0f,
                                       FloatAttributes().withLabel("dBu")));

    // Input noise gate (off by default; the factory scenes switch it on for high gain)
    layout.add(toggle(id::gateOn, "Gate", false));
    layout.add(decibels(id::gateThreshold, "Gate Threshold", -96.0f, -20.0f, -60.0f));
    layout.add(std::make_unique<Float>(pid(id::gateRelease), "Gate Release", skewedRange(5.0f, 500.0f, 1.0f, 60.0f),
                                       60.0f, FloatAttributes().withLabel("ms")));
    layout.add(decibels(id::gateHysteresis, "Gate Hysteresis", 0.0f, 20.0f, 6.0f));

    // Amp
    layout.add(std::make_unique<juce::AudioParameterChoice>(pid(id::ampSlot), "Amp Slot", slotNames, 0));
    layout.add(decibels(id::ampGain, "Amp Gain", -24.0f, 24.0f, 0.0f));
    layout.add(knob(id::ampBass, "Amp Bass"));
    layout.add(knob(id::ampMiddle, "Amp Middle"));
    layout.add(knob(id::ampTreble, "Amp Treble"));
    layout.add(decibels(id::ampLevel, "Amp Level", -24.0f, 24.0f, 0.0f));
    layout.add(toggle(id::ampNormalise, "Amp Normalise", true));

    // Cab
    const auto highPassText = [](float hz, int) { return hz <= CabStage::highPassOffHz ? juce::String("Off") : frequencyText(hz); };
    const auto lowPassText = [](float hz, int) { return hz >= CabStage::lowPassOffHz ? juce::String("Off") : frequencyText(hz); };

    layout.add(std::make_unique<juce::AudioParameterChoice>(pid(id::cabSlot), "Cab Slot", slotNames, 0));
    layout.add(toggle(id::cabOn, "Cab", true));
    layout.add(std::make_unique<Float>(pid(id::cabHighPass), "Cab High-Pass",
                                       skewedRange(CabStage::highPassOffHz, 300.0f, 1.0f, 80.0f), CabStage::highPassOffHz,
                                       FloatAttributes().withStringFromValueFunction(highPassText)));
    layout.add(std::make_unique<Float>(pid(id::cabLowPass), "Cab Low-Pass",
                                       skewedRange(2000.0f, CabStage::lowPassOffHz, 10.0f, 7000.0f), CabStage::lowPassOffHz,
                                       FloatAttributes().withStringFromValueFunction(lowPassText)));
    layout.add(decibels(id::cabLevel, "Cab Level", -24.0f, 24.0f, 0.0f));

    // Output
    layout.add(decibels(id::outputVolume, "Output Volume", -60.0f, 12.0f, 0.0f));

    // Scenes
    layout.add(std::make_unique<juce::AudioParameterInt>(pid(id::scene), "Scene", 1, numScenes, 1,
                                                         juce::AudioParameterIntAttributes().withLabel("scene")));

    // Pedals: an on/off switch and the controls of each, in catalog order. Pedals added later go at the
    // end of the list (after the tuner), so the hosts' parameter order of older projects never shifts.
    // A pedal's own controls; those added to it after its release come at the very end (addLaterControls).
    const auto addPedal = [&layout](PedalUnit unit)
    {
        const auto& info = unitInfo(unit);
        const auto& pedal = describe(unit.type);
        const int versionHint = unit.copy == 0 ? pedal.versionHint : std::max(pedalCopiesVersionHint, pedal.versionHint);
        const bool onByDefault = unit.type == PedalType::looper; // the looper plays whenever it is on the board
        layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { info.onId, versionHint },
                                                              info.typeName + " On", onByDefault));

        for (int k = 0; k < info.parameterIds.size(); ++k)
            if (pedal.parameters[(size_t) k].versionHint <= versionHint)
                layout.add(pedalParameter(info, k, versionHint));
    };

    for (const auto& pedal : pedalCatalog())
        if (pedal.versionHint <= pedalsVersion)
            addPedal(pedal.type);

    // Tempo
    layout.add(std::make_unique<Float>(juce::ParameterID { id::tempo, pedalsVersion }, "Tempo",
                                       juce::NormalisableRange<float>(40.0f, 240.0f, 0.1f), 120.0f,
                                       FloatAttributes().withLabel("BPM")));
    layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { id::tempoFollowsHost, pedalsVersion },
                                                          "Follow Host Tempo", true));

    // Tuner
    layout.add(toggle(id::tunerOn, "Tuner", false));
    layout.add(toggle(id::tunerMute, "Tuner Mute", true));
    layout.add(std::make_unique<Float>(pid(id::tunerReference), "Tuner Reference",
                                       juce::NormalisableRange<float>(430.0f, 450.0f, 1.0f), 440.0f,
                                       FloatAttributes().withLabel("Hz")));

    // Milestone 7 pedals.
    for (const auto& pedal : pedalCatalog())
        if (pedal.versionHint > pedalsVersion && pedal.versionHint < pedalCopiesVersionHint)
            addPedal(pedal.type);

    // Milestone 9: the second and third copy of every pedal that has them, in catalog order.
    for (int copy = 1; copy < maxPedalCopies; ++copy)
        for (const auto& pedal : pedalCatalog())
            if (unitExists({ pedal.type, copy }) && pedal.versionHint < pedalCopiesVersionHint)
                addPedal({ pedal.type, copy });

    // Pedals added after the copies (milestone 10: the looper), each after everything before it.
    for (const auto& pedal : pedalCatalog())
        if (pedal.versionHint == looperVersionHint)
            addPedal(pedal.type);

    // Metronome (milestone 10).
    layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { id::metronomeOn, looperVersionHint }, "Metronome", false));
    layout.add(std::make_unique<Float>(juce::ParameterID { id::metronomeLevel, looperVersionHint }, "Metronome Level",
                                       juce::NormalisableRange<float>(-40.0f, 0.0f, 0.1f), -12.0f, FloatAttributes().withLabel("dB")));
    layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { id::metronomeAccent, looperVersionHint }, "Metronome Accent",
                                                            metronomeAccents, 3));

    // The amp's power switch (milestone 10), after everything else.
    layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { id::ampOn, looperVersionHint }, "Amp On", true));

    // The drum machine (milestone 11), after everything else.
    layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { id::drumsOn, drumsVersionHint }, "Drums", false));
    layout.add(std::make_unique<Float>(juce::ParameterID { id::drumsLevel, drumsVersionHint }, "Drums Level",
                                       juce::NormalisableRange<float>(-40.0f, 6.0f, 0.1f), -6.0f, FloatAttributes().withLabel("dB")));

    // Milestone 14: the new pedals, then their copies, then the controls added to older pedals (Savanna's
    // Infinite), each group after everything before it.
    for (const auto& pedal : pedalCatalog())
        if (pedal.versionHint == milestone14VersionHint)
            addPedal(pedal.type);

    for (int copy = 1; copy < maxPedalCopies; ++copy)
        for (const auto& pedal : pedalCatalog())
            if (pedal.versionHint == milestone14VersionHint && unitExists({ pedal.type, copy }))
                addPedal({ pedal.type, copy });

    // Controls added to pedals after their release, oldest additions first (0.3.2: Old Tom's Sync, Stalk's Loop).
    const auto addLaterControls = [&layout](int hint)
    {
        for (int u = 0; u < numPedalUnits; ++u)
        {
            const auto unit = PedalUnit::fromIndex(u);
            const auto& pedal = describe(unit.type);

            if (! unitExists(unit))
                continue;

            for (size_t k = 0; k < pedal.parameters.size(); ++k)
                if (pedal.parameters[k].versionHint == hint && pedal.versionHint < hint)
                    layout.add(pedalParameter(unitInfo(unit), (int) k, hint));
        }
    };

    for (int hint = milestone14VersionHint; hint <= version032Hint; ++hint)
        addLaterControls(hint);

    // January 2027: Slink and Shadow, then Hush's Hold and Range, then the amp's oversampling.
    for (const auto& pedal : pedalCatalog())
        if (pedal.versionHint == newestVersionHint)
            addPedal(pedal.type);

    addLaterControls(newestVersionHint);

    // Changing it loads the captures again, so hosts can't automate it.
    layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { id::ampOversampling, newestVersionHint }, "Amp Oversampling",
                                                            oversamplingChoices, 0,
                                                            juce::AudioParameterChoiceAttributes().withAutomatable(false)));

    return layout;
}

Scope scopeOf(const juce::String& parameterId)
{
    if (const auto ref = findPedalParameter(parameterId))
    {
        if (isLiveControl(parameterId))
            return Scope::rig; // played, not stored

        return ref->unit.type == PedalType::looper ? Scope::preset : Scope::scene; // the loop plays on across scenes
    }

    if (sceneParameterIds().contains(parameterId))
        return Scope::scene;

    if (presetParameterIds().contains(parameterId))
        return Scope::preset;

    return Scope::rig;
}

const juce::StringArray& sceneParameterIds()
{
    static const juce::StringArray ids = []
    {
        juce::StringArray result {
            id::gateOn, id::gateThreshold, id::gateRelease, id::gateHysteresis,
            id::ampOn, id::ampSlot, id::ampGain, id::ampBass, id::ampMiddle, id::ampTreble, id::ampLevel,
            id::cabSlot, id::cabOn, id::cabHighPass, id::cabLowPass, id::cabLevel
        };

        // Every pedal switch and control, of every copy, changes with the scene (the looper belongs to the preset).
        for (int u = 0; u < numPedalUnits; ++u)
        {
            const auto unit = PedalUnit::fromIndex(u);

            if (! unitExists(unit) || unit.type == PedalType::looper)
                continue;

            const auto& info = unitInfo(unit);
            result.add(info.onId);

            for (const auto& id : info.parameterIds)
                if (! isLiveControl(id))
                    result.add(id);
        }

        return result;
    }();
    return ids;
}

const juce::StringArray& presetParameterIds()
{
    static const juce::StringArray ids { id::inputGain, id::outputVolume, id::ampNormalise, id::tempo, "looper_on", "looper_level" };
    return ids;
}

} // namespace dsg::params
