#pragma once

#include "engine/Pedalboard.h"
#include "engine/Preset.h"
#include "plugin/Parameters.h"

#include <array>
#include <initializer_list>
#include <map>
#include <utility>

/** How the factory presets are written down: shared by FactoryPresets.cpp and RetiredFactoryPresets.cpp only. */
namespace dsg::factory
{

using Values = std::initializer_list<std::pair<const char*, float>>;

/** A TONE3000 model, by ids only. */
inline SlotFile tone(int toneId, int modelId)
{
    return { {}, juce::String(toneId), juce::String(modelId), {} };
}

/** The same by the model's name: the app finds its id when it downloads it. */
inline SlotFile tone(int toneId, const char* modelName)
{
    return { {}, juce::String(toneId), {}, {}, modelName };
}

/** Every scene parameter at its neutral value (pedals off at their catalog defaults), then `changes`. */
inline Scene scene(const char* name, Values changes)
{
    namespace id = params::id;
    std::map<juce::String, float> v {
        { id::gateOn, 0.0f }, { id::gateThreshold, -60.0f }, { id::gateRelease, 60.0f }, { id::gateHysteresis, 6.0f },
        { id::ampOn, 1.0f }, { id::ampSlot, 0.0f }, { id::ampGain, 0.0f }, { id::ampBass, 5.0f }, { id::ampMiddle, 5.0f }, { id::ampTreble, 5.0f },
        { id::ampLevel, 0.0f }, { id::cabSlot, 0.0f }, { id::cabOn, 1.0f }, { id::cabHighPass, 20.0f }, { id::cabLowPass, 20000.0f },
        { id::cabLevel, 0.0f },
    };

    addPedalDefaults(v);

    for (const auto& [key, value] : changes)
    {
        jassert(v.count(key) > 0); // a misspelt id
        v[key] = value;
    }

    return { name, v, {} };
}

inline Preset rig(const char* name, int number, std::array<SlotFile, Preset::numSlots> amps, std::array<SlotFile, Preset::numSlots> cabs,
           std::initializer_list<PedalType> pre, std::initializer_list<PedalType> post, std::initializer_list<Scene> scenes,
           float outputVolumeDb = -10.0f)
{
    Preset p;
    p.name = name;
    p.number = number;
    p.values = { { params::id::inputGain, 0.0f }, { params::id::outputVolume, outputVolumeDb }, { params::id::ampNormalise, 1.0f },
                 { params::id::tempo, 120.0f } };
    p.tempoBpm = 120.0;
    p.amps = amps;
    p.cabs = cabs;

    int i = 0;

    for (const auto& s : scenes)
        p.scenes[(size_t) i++] = s;

    for (; i < Preset::numScenes; ++i)
        p.scenes[(size_t) i] = { "Scene " + juce::String(i + 1), p.scenes[0].values, {} };

    BoardLayout layout;

    for (auto t : pre)
        layout.place(t, PedalZone::pre, numPedalUnits);

    for (auto t : post)
        layout.place(t, PedalZone::post, numPedalUnits);

    p.pedalboard = layout.toVar();
    return p;
}

} // namespace dsg::factory
