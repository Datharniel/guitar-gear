#include "engine/FactoryPresets.h"

#include "engine/Pedalboard.h"
#include "engine/StarterPack.h"
#include "plugin/Parameters.h"

#include <initializer_list>
#include <utility>

namespace dsg
{

namespace
{
using Values = std::initializer_list<std::pair<const char*, float>>;

/** A TONE3000 model, by ids only. */
SlotFile tone(int toneId, int modelId)
{
    return { {}, juce::String(toneId), juce::String(modelId), {} };
}

/** The same by the model's name: the app finds its id when it downloads it. */
SlotFile tone(int toneId, const char* modelName)
{
    return { {}, juce::String(toneId), {}, {}, modelName };
}

/** Every scene parameter at its neutral value (pedals off at their catalog defaults), then `changes`. */
Scene scene(const char* name, Values changes)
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

Preset rig(const char* name, int number, std::array<SlotFile, Preset::numSlots> amps, std::array<SlotFile, Preset::numSlots> cabs,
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

//==============================================================================
// Modern metal (Sleep Token, Bring Me The Horizon, Bad Omens territory). Amps: EVH 5150 III Stealth (petrc),
// 1971 Fender Twin Reverb (dahmanmusic), Mesa Dual Rectifier 2025 (Deathblossomaudio). Cabs: Mesa Oversized
// 4x12 V30 (jpisoutoftune), Matchless 2x12 G12H30 (wendycabs), Mesa OS 4x12 (scottcorgan).
Preset modernMetal(bool eightString)
{
    using T = PedalType;
    const float hp = eightString ? 65.0f : 80.0f;
    const float bass = eightString ? 4.0f : 4.5f;
    const float low = eightString ? -1.5f : 0.0f;
    const float gate = eightString ? -50.0f : -54.0f;
    const float release = eightString ? 40.0f : 50.0f;

    return rig(eightString ? "Modern Metal 8-String" : "Modern Metal 6-String", eightString ? 1 : 2,
               { tone(44339, 382641), tone(6106, 418996), tone(45026, 382707), tone(44339, 382620) },
               { tone(26222, 98914), tone(1873, 79481), tone(1612, 81565), tone(26222, 98915) },
               { T::compressor, T::overdrive }, { T::graphicEq, T::chorus, T::digitalDelay, T::tapeDelay, T::reverb },
               {
                   scene("Rhythm", { { "amp_bass", bass }, { "amp_middle", 5.5f }, { "amp_treble", 5.5f }, { "cab_high_pass", hp },
                                     { "cab_low_pass", eightString ? 9500.0f : 10000.0f }, { "gate_on", 1 }, { "gate_threshold", gate },
                                     { "gate_release", release }, { "geq_on", 1 }, { "geq_100", low }, { "geq_200", -1 }, { "geq_400", -1.5f },
                                     { "geq_1600", 1 }, { "geq_6400", -1.5f }, { "reverb_on", 1 }, { "reverb_mode", 0 },
                                     { "reverb_decay", 0.8f }, { "reverb_mix", 10 } }),
                   scene("Chug", { { "amp_bass", bass - 0.5f }, { "amp_middle", 6 }, { "amp_treble", 5.5f }, { "cab_slot", eightString ? 3.0f : 0.0f },
                                   { "cab_high_pass", hp + 10.0f }, { "cab_low_pass", eightString ? 9000.0f : 9500.0f }, { "gate_on", 1 },
                                   { "gate_threshold", eightString ? -46.0f : -50.0f }, { "gate_release", 25 }, { "gate_hysteresis", 8 },
                                   { "geq_on", 1 }, { "geq_100", low - 1.5f }, { "geq_200", -1.5f }, { "geq_400", -1.5f }, { "geq_800", 0.5f },
                                   { "geq_1600", 1 }, { "geq_6400", -2 } }),
                   scene("Lead", { { "amp_slot", 2 }, { "cab_slot", 2 }, { "amp_bass", bass }, { "amp_middle", 6.5f }, { "amp_treble", 5.5f },
                                   { "amp_level", 3 }, { "cab_high_pass", hp }, { "cab_low_pass", 10000 }, { "gate_on", 1 },
                                   { "gate_threshold", -62 }, { "gate_release", 80 }, { "delay_on", 1 }, { "delay_sync", 6 },
                                   { "delay_feedback", 30 }, { "delay_mix", 22 }, { "delay_filter", 5 }, { "reverb_on", 1 }, { "reverb_mode", 1 },
                                   { "reverb_decay", 3 }, { "reverb_predelay", 30 }, { "reverb_damping", 6 }, { "reverb_mix", 22 } }),
                   scene("Clean", { { "amp_slot", 1 }, { "cab_slot", 1 }, { "amp_bass", bass }, { "amp_treble", 5.5f }, { "amp_level", -1 },
                                    { "cab_high_pass", hp - 5.0f }, { "cab_low_pass", 12000 }, { "comp_on", 1 }, { "comp_level", 3 }, { "comp_sustain", 4 },
                                    { "comp_attack", 15 }, { "comp_blend", 60 }, { "chorus_on", 1 }, { "chorus_rate", 0.4f }, { "chorus_depth", 4 },
                                    { "chorus_mix", 30 }, { "reverb_on", 1 }, { "reverb_mode", 1 }, { "reverb_decay", 2.5f },
                                    { "reverb_predelay", 20 }, { "reverb_mix", 25 } }),
                   scene("Ambient Clean", { { "amp_slot", 1 }, { "cab_slot", 1 }, { "amp_bass", bass }, { "amp_treble", 6 }, { "amp_level", -6.5f },
                                            { "cab_high_pass", hp - 5.0f }, { "cab_low_pass", 12000 }, { "comp_on", 1 }, { "comp_level", 3 }, { "comp_sustain", 5 },
                                            { "comp_attack", 20 }, { "comp_blend", 70 }, { "chorus_on", 1 }, { "chorus_rate", 0.3f },
                                            { "chorus_depth", 6 }, { "chorus_mix", 45 }, { "delay_on", 1 }, { "delay_sync", 6 },
                                            { "delay_feedback", 45 }, { "delay_mix", 30 }, { "delay_filter", 5 }, { "delay_pingpong", 1 },
                                            { "reverb_on", 1 }, { "reverb_mode", 1 }, { "reverb_decay", 7 }, { "reverb_predelay", 40 },
                                            { "reverb_damping", 6 }, { "reverb_mix", 40 } }),
                   scene("Heavy Ambient", { { "amp_bass", bass }, { "amp_middle", 5.5f }, { "amp_level", -5 }, { "cab_high_pass", hp },
                                            { "cab_low_pass", 9000 }, { "gate_on", 1 }, { "gate_threshold", -56 }, { "gate_release", 120 },
                                            { "tape_on", 1 }, { "tape_sync", 2 }, { "tape_feedback", 35 }, { "tape_mix", 18 }, { "tape_wow", 3 },
                                            { "reverb_on", 1 }, { "reverb_mode", 2 }, { "reverb_decay", 5 }, { "reverb_predelay", 20 },
                                            { "reverb_mix", 28 } }),
                   scene("Crunch", { { "amp_slot", 3 }, { "amp_bass", bass }, { "amp_middle", 6 }, { "amp_treble", 5.5f }, { "cab_high_pass", hp },
                                     { "cab_low_pass", 10500 }, { "gate_on", 1 }, { "gate_threshold", -58 }, { "od_on", 1 }, { "od_drive", 1 },
                                     { "od_tone", 6 }, { "od_level", 12 }, { "reverb_on", 1 }, { "reverb_mode", 0 }, { "reverb_decay", 1 },
                                     { "reverb_mix", 12 } }),
                   scene("Atmos Lead", { { "amp_slot", 2 }, { "cab_slot", 2 }, { "amp_bass", bass }, { "amp_middle", 6.5f }, { "amp_level", 4.5f },
                                         { "cab_high_pass", hp }, { "cab_low_pass", 9500 }, { "gate_on", 1 }, { "gate_threshold", -62 },
                                         { "gate_release", 100 }, { "chorus_on", 1 }, { "chorus_rate", 0.3f }, { "chorus_depth", 3 },
                                         { "chorus_mix", 25 }, { "tape_on", 1 }, { "tape_sync", 3 }, { "tape_feedback", 40 }, { "tape_mix", 28 },
                                         { "tape_wow", 3 }, { "tape_saturation", 3 }, { "reverb_on", 1 }, { "reverb_mode", 1 },
                                         { "reverb_decay", 6 }, { "reverb_predelay", 40 }, { "reverb_damping", 6 }, { "reverb_mix", 35 } }),
               },
               -6.5f); // the same loudness as the other factory presets
}

//==============================================================================
// Classic rock. Amps: Marshall Plexi Super Lead 1959 (diogodamin, mid and high drive), 1971 Fender Twin Reverb
// (dahmanmusic), Vox AC30HW (bhindman, Top Boost). Cabs: Marshall 1960TV 4x12 Greenback (OutmodedElectronics),
// Matchless 2x12 G12H30 (wendycabs).
Preset classicRock()
{
    using T = PedalType;
    return rig("Classic Rock", 3,
               { tone(44190, 390682), tone(6106, 418996), tone(44190, 390683), tone(6580, 381023) },
               { tone(45022, 239238), tone(1873, 79481), {}, {} },
               { T::compressor, T::boost, T::overdrive }, { T::chorus, T::tapeDelay, T::digitalDelay, T::reverb },
               {
                   scene("Crunch", { { "amp_level", -1.6f }, { "amp_middle", 6 }, { "amp_treble", 5.5f }, { "cab_high_pass", 70 }, { "cab_low_pass", 11000 },
                                     { "gate_on", 1 }, { "gate_threshold", -64 }, { "gate_release", 80 }, { "reverb_on", 1 }, { "reverb_mode", 0 },
                                     { "reverb_decay", 1 }, { "reverb_mix", 14 } }),
                   scene("Lead", { { "amp_slot", 2 }, { "amp_middle", 6.5f }, { "amp_level", -4.8f }, { "cab_high_pass", 70 }, { "cab_low_pass", 10500 },
                                   { "gate_on", 1 }, { "gate_threshold", -66 }, { "gate_release", 100 }, { "od_on", 1 }, { "od_drive", 2 },
                                   { "od_tone", 6 }, { "od_level", 11 }, { "delay_on", 1 }, { "delay_sync", 2 }, { "delay_feedback", 25 },
                                   { "delay_mix", 18 }, { "delay_filter", 5 }, { "reverb_on", 1 }, { "reverb_mode", 1 }, { "reverb_decay", 2.2f },
                                   { "reverb_mix", 18 } }),
                   scene("Clean", { { "amp_slot", 1 }, { "cab_slot", 1 }, { "amp_treble", 5.5f }, { "amp_level", -2.6f }, { "cab_high_pass", 60 },
                                    { "cab_low_pass", 12000 }, { "comp_on", 1 }, { "comp_level", 3 }, { "comp_sustain", 4 }, { "comp_attack", 15 }, { "comp_blend", 55 },
                                    { "reverb_on", 1 }, { "reverb_mode", 4 }, { "reverb_decay", 2.5f }, { "reverb_mix", 22 } }),
                   scene("Jangle", { { "amp_level", 11 }, { "amp_slot", 3 }, { "cab_slot", 1 }, { "amp_treble", 5.5f }, { "cab_high_pass", 70 }, { "cab_low_pass", 12000 },
                                     { "comp_on", 1 }, { "comp_level", 3 }, { "comp_sustain", 5 }, { "comp_blend", 60 }, { "chorus_on", 1 }, { "chorus_rate", 0.6f },
                                     { "chorus_depth", 3 }, { "chorus_mix", 25 }, { "reverb_on", 1 }, { "reverb_mode", 4 }, { "reverb_decay", 2 },
                                     { "reverb_mix", 18 } }),
                   scene("Rhythm Boost", { { "amp_level", -5.7f }, { "amp_middle", 6 }, { "amp_treble", 5.5f }, { "cab_high_pass", 75 }, { "cab_low_pass", 11000 },
                                           { "gate_on", 1 }, { "gate_threshold", -62 }, { "boost_on", 1 }, { "boost_gain", 8 }, { "boost_tone", 6 },
                                           { "reverb_on", 1 }, { "reverb_mode", 0 }, { "reverb_decay", 1 }, { "reverb_mix", 12 } }),
                   scene("Solo Echo", { { "amp_slot", 2 }, { "amp_middle", 6.5f }, { "amp_level", -1.7f }, { "cab_high_pass", 70 }, { "cab_low_pass", 10500 },
                                        { "gate_on", 1 }, { "gate_threshold", -66 }, { "gate_release", 120 }, { "od_on", 1 }, { "od_drive", 2 },
                                        { "od_tone", 6 }, { "od_level", 11 }, { "tape_on", 1 }, { "tape_sync", 3 }, { "tape_feedback", 35 },
                                        { "tape_mix", 25 }, { "tape_wow", 3 }, { "reverb_on", 1 }, { "reverb_mode", 2 }, { "reverb_decay", 2.5f },
                                        { "reverb_mix", 20 } }),
               });
}

//==============================================================================
// Hard rock. Amps: Marshall JCM800 2203 with an OD808 boost (scottcorgan, amp gain 5 and 7), 1971 Fender Twin Reverb,
// Marshall Plexi (high drive). Cabs: Marshall 1960TV 4x12 Greenback, Matchless 2x12 G12H30.
Preset hardRock()
{
    using T = PedalType;
    Preset p = rig("Hard Rock", 4,
               { tone(684, 433183), tone(6106, 418996), tone(684, 433189), tone(44190, 390683) },
               { tone(45022, 239238), tone(1873, 79481), {}, {} },
               { T::wah, T::compressor, T::overdrive }, { T::graphicEq, T::chorus, T::digitalDelay, T::reverb },
               {
                   scene("Rhythm", { { "amp_level", 5.9f }, { "amp_middle", 5.5f }, { "amp_treble", 5.5f }, { "cab_high_pass", 80 }, { "cab_low_pass", 10500 },
                                     { "gate_on", 1 }, { "gate_threshold", -60 }, { "reverb_on", 1 }, { "reverb_mode", 0 }, { "reverb_decay", 0.9f },
                                     { "reverb_mix", 10 } }),
                   scene("Lead", { { "amp_slot", 2 }, { "amp_middle", 6.5f }, { "amp_level", 8.4f }, { "cab_high_pass", 80 }, { "cab_low_pass", 10500 },
                                   { "gate_on", 1 }, { "gate_threshold", -64 }, { "gate_release", 100 }, { "delay_on", 1 }, { "delay_sync", 6 },
                                   { "delay_feedback", 30 }, { "delay_mix", 20 }, { "delay_filter", 5 }, { "reverb_on", 1 }, { "reverb_mode", 1 },
                                   { "reverb_decay", 2.5f }, { "reverb_mix", 18 } }),
                   scene("Clean", { { "amp_slot", 1 }, { "cab_slot", 1 }, { "amp_treble", 5.5f }, { "amp_level", 1.4f }, { "cab_high_pass", 70 },
                                    { "cab_low_pass", 12000 }, { "comp_on", 1 }, { "comp_level", 3 }, { "comp_sustain", 4 }, { "comp_blend", 60 }, { "chorus_on", 1 },
                                    { "chorus_rate", 0.5f }, { "chorus_depth", 4 }, { "chorus_mix", 30 }, { "reverb_on", 1 }, { "reverb_mode", 1 },
                                    { "reverb_decay", 2.5f }, { "reverb_mix", 22 } }),
                   scene("Plexi", { { "amp_level", 1.2f }, { "amp_slot", 3 }, { "amp_middle", 6 }, { "cab_high_pass", 75 }, { "cab_low_pass", 11000 }, { "gate_on", 1 },
                                    { "gate_threshold", -62 }, { "reverb_on", 1 }, { "reverb_mode", 0 }, { "reverb_decay", 1.2f }, { "reverb_mix", 14 } }),
                   scene("Wah Solo", { { "amp_slot", 2 }, { "amp_middle", 6 }, { "amp_level", 5.2f }, { "cab_high_pass", 80 }, { "cab_low_pass", 10500 },
                                       { "gate_on", 1 }, { "gate_threshold", -64 }, { "wah_on", 1 }, { "delay_on", 1 }, { "delay_sync", 2 },
                                       { "delay_feedback", 25 }, { "delay_mix", 16 }, { "reverb_on", 1 }, { "reverb_mode", 1 },
                                       { "reverb_decay", 2 }, { "reverb_mix", 16 } }),
                   scene("Big Rhythm", { { "amp_level", 6.8f }, { "amp_middle", 5 }, { "amp_treble", 5.5f }, { "cab_high_pass", 85 }, { "cab_low_pass", 10000 },
                                         { "gate_on", 1 }, { "gate_threshold", -58 }, { "gate_release", 40 }, { "geq_on", 1 }, { "geq_100", 1 },
                                         { "geq_400", -2 }, { "geq_800", 1.5f }, { "geq_3200", 1 }, { "reverb_on", 1 }, { "reverb_mode", 0 },
                                         { "reverb_decay", 0.8f }, { "reverb_mix", 10 } }),
               });
    p.scenes[4].expressionTarget = "wah_position"; // Wah Solo: the expression pedal rocks the wah
    return p;
}

//==============================================================================
// Blues. Amps: Fender '65 Deluxe Reverb, plain and with a Klon (payday), 1976 Deluxe Reverb with the Dumble ODS
// mod (dahmanmusic: ODS and the sweet spot). Cabs: 1966 Deluxe Reverb 1x12 (guayabo2225), Matchless 2x12 G12H30.
Preset blues()
{
    using T = PedalType;
    Preset p = rig("Blues", 5,
                   { tone(73656, 620045), tone(73656, 620043), tone(6004, 424426), tone(6004, 424424) },
                   { tone(6728, 49036), tone(1873, 79481), {}, {} },
                   { T::wah, T::compressor, T::overdrive }, { T::tremolo, T::tapeDelay, T::reverb },
                   {
                       scene("Clean Blues", { { "amp_level", -0.6f }, { "amp_treble", 5.5f }, { "cab_high_pass", 60 }, { "cab_low_pass", 12000 }, { "comp_on", 1 }, { "comp_level", 3 },
                                              { "comp_sustain", 3 }, { "comp_attack", 20 }, { "comp_blend", 50 }, { "reverb_on", 1 },
                                              { "reverb_mode", 4 }, { "reverb_decay", 2 }, { "reverb_mix", 20 } }),
                       scene("Edge", { { "amp_slot", 3 }, { "amp_middle", 5.5f }, { "cab_high_pass", 65 }, { "cab_low_pass", 11500 }, { "reverb_on", 1 },
                                       { "reverb_mode", 4 }, { "reverb_decay", 2 }, { "reverb_mix", 18 } }),
                       scene("Lead", { { "amp_slot", 1 }, { "amp_middle", 6 }, { "amp_level", 3.7f }, { "cab_high_pass", 65 }, { "cab_low_pass", 11000 },
                                       { "tape_on", 1 }, { "tape_time", 380 }, { "tape_feedback", 25 }, { "tape_mix", 18 }, { "tape_wow", 3 },
                                       { "reverb_on", 1 }, { "reverb_mode", 4 }, { "reverb_decay", 2.2f }, { "reverb_mix", 20 } }),
                       scene("Dumble", { { "amp_slot", 2 }, { "amp_middle", 6 }, { "amp_level", 2.3f }, { "cab_high_pass", 65 }, { "cab_low_pass", 11000 },
                                         { "tape_on", 1 }, { "tape_sync", 2 }, { "tape_feedback", 20 }, { "tape_mix", 12 }, { "reverb_on", 1 },
                                         { "reverb_mode", 2 }, { "reverb_decay", 1.8f }, { "reverb_mix", 16 } }),
                       scene("Slapback", { { "amp_level", 1 }, { "amp_treble", 5.5f }, { "cab_high_pass", 60 }, { "cab_low_pass", 12000 }, { "tape_on", 1 },
                                           { "tape_time", 110 }, { "tape_feedback", 5 }, { "tape_mix", 22 }, { "tape_wow", 2 }, { "reverb_on", 1 },
                                           { "reverb_mode", 4 }, { "reverb_decay", 1.5f }, { "reverb_mix", 15 } }),
                       scene("Trem Clean", { { "amp_level", 2.3f }, { "amp_treble", 5.5f }, { "cab_high_pass", 60 }, { "cab_low_pass", 12000 }, { "trem_on", 1 },
                                             { "trem_rate", 5 }, { "trem_depth", 50 }, { "reverb_on", 1 }, { "reverb_mode", 4 }, { "reverb_decay", 2.5f },
                                             { "reverb_mix", 25 } }),
                   });
    return p;
}

//==============================================================================
/** The starter tones, as the Starter Rig has them: A Peavey 5150, B Fender Twin Reverb, C Vox AC15, D Marshall JVM. */
std::array<SlotFile, Preset::numSlots> starterSlots(bool cabs)
{
    std::array<SlotFile, Preset::numSlots> slots;

    for (size_t i = 0; i < slots.size(); ++i)
        slots[i] = { cabs ? starter::cabPath(starter::cabs[i]) : starter::ampPath(starter::amps[i]), {}, {}, {} };

    return slots;
}

// Funk and fusion on the starter tones: the two envelope filters (Snarl, Meow), the Sphinx and Old Tom.
Preset funkMachine()
{
    using T = PedalType;
    return rig("Funk Machine", 6, starterSlots(false), starterSlots(true),
               { T::compressor, T::envelopeFilter, T::optoFilter, T::transparentDrive }, { T::phaser, T::analogDelay, T::reverb },
               {
                   scene("Quack", { { "amp_slot", 1 }, { "cab_slot", 1 }, { "amp_treble", 5.5f }, { "comp_on", 1 }, { "comp_sustain", 5 }, { "comp_attack", 15 },
                                    { "meow_on", 1 }, { "meow_gain", 6 }, { "meow_peak", 7 }, { "meow_filter", 1 }, { "meow_range", 1 }, { "meow_level", 4 },
                                    { "reverb_on", 1 }, { "reverb_mode", 0 }, { "reverb_decay", 0.9f }, { "reverb_mix", 12 } }),
                   scene("Chewy", { { "amp_slot", 1 }, { "cab_slot", 1 }, { "amp_level", 2 }, { "snarl_on", 1 }, { "snarl_gain", 6 }, { "snarl_peak", 7 }, { "snarl_mode", 1 },
                                    { "snarl_range", 0 }, { "snarl_down", 1 }, { "snarl_boost", 1 },
                                    { "reverb_on", 1 }, { "reverb_mode", 0 }, { "reverb_decay", 0.9f }, { "reverb_mix", 12 } }),
                   scene("Thump", { { "amp_slot", 1 }, { "cab_slot", 1 }, { "amp_bass", 5.5f }, { "comp_on", 1 }, { "comp_sustain", 4 },
                                    { "snarl_on", 1 }, { "snarl_gain", 5.5f }, { "snarl_peak", 5 }, { "snarl_mode", 0 }, { "snarl_range", 0 },
                                    { "reverb_on", 1 }, { "reverb_mode", 0 }, { "reverb_decay", 0.8f }, { "reverb_mix", 10 } }),
                   scene("Phase Funk", { { "amp_slot", 2 }, { "cab_slot", 2 }, { "cab_high_pass", 60 }, { "cab_low_pass", 12000 }, { "comp_on", 1 }, { "comp_sustain", 5 },
                                         { "phaser_on", 1 }, { "phaser_rate", 0.9f }, { "phaser_depth", 6 }, { "phaser_feedback", 35 },
                                         { "reverb_on", 1 }, { "reverb_mode", 4 }, { "reverb_decay", 1.6f }, { "reverb_mix", 14 } }),
                   scene("Sphinx Crunch", { { "amp_slot", 2 }, { "cab_slot", 2 }, { "cab_high_pass", 60 }, { "cab_low_pass", 12000 },
                                            { "sphinx_on", 1 }, { "sphinx_gain", 6 }, { "sphinx_treble", 5.5f }, { "sphinx_output", 0 },
                                            { "reverb_on", 1 }, { "reverb_mode", 0 }, { "reverb_decay", 1.1f }, { "reverb_mix", 14 } }),
                   scene("Dirty Funk", { { "amp_slot", 3 }, { "cab_slot", 3 }, { "cab_high_pass", 60 }, { "cab_low_pass", 11000 }, { "gate_on", 1 }, { "gate_threshold", -62 },
                                         { "meow_on", 1 }, { "meow_gain", 5 }, { "meow_peak", 6 }, { "meow_filter", 0 }, { "meow_range", 1 },
                                         { "reverb_on", 1 }, { "reverb_mode", 0 }, { "reverb_decay", 1.0f }, { "reverb_mix", 12 } }),
                   scene("Wah Lead", { { "amp_slot", 3 }, { "cab_slot", 3 }, { "amp_middle", 6 }, { "cab_high_pass", 60 }, { "cab_low_pass", 11000 }, { "gate_on", 1 },
                                       { "gate_threshold", -62 }, { "sphinx_on", 1 }, { "sphinx_gain", 3 }, { "sphinx_output", 3 },
                                       { "snarl_on", 1 }, { "snarl_gain", 6 }, { "snarl_peak", 6 }, { "snarl_mode", 3 }, { "snarl_range", 1 },
                                       { "oldtom_on", 1 }, { "oldtom_delay", 360 }, { "oldtom_feedback", 30 }, { "oldtom_blend", 22 }, { "oldtom_depth", 2 },
                                       { "reverb_on", 1 }, { "reverb_mode", 1 }, { "reverb_decay", 2.2f }, { "reverb_mix", 16 } }),
                   scene("Slap Clean", { { "amp_slot", 1 }, { "cab_slot", 1 }, { "amp_treble", 5.5f }, { "comp_on", 1 }, { "comp_sustain", 5 }, { "comp_attack", 20 },
                                         { "oldtom_on", 1 }, { "oldtom_delay", 115 }, { "oldtom_feedback", 8 }, { "oldtom_blend", 28 }, { "oldtom_depth", 1 },
                                         { "reverb_on", 1 }, { "reverb_mode", 4 }, { "reverb_decay", 1.5f }, { "reverb_mix", 14 } }),
               },
               -6.5f);
}

// Ambient on the starter tones: Stalk's swells, Savanna's Reverse, Flerb, Echo and Shimmer, Old Tom.
Preset dreamMachine()
{
    using T = PedalType;
    return rig("Dream Machine", 7, starterSlots(false), starterSlots(true),
               { T::attackDecay, T::compressor, T::transparentDrive }, { T::chorus, T::analogDelay, T::reverb },
               {
                   scene("Swell Pad", { { "amp_slot", 1 }, { "cab_slot", 1 }, { "amp_treble", 6 }, { "stalk_on", 1 }, { "stalk_attack", 500 }, { "stalk_decay", 5000 },
                                        { "stalk_sensitivity", 6 }, { "oldtom_on", 1 }, { "oldtom_delay", 420 }, { "oldtom_feedback", 45 }, { "oldtom_blend", 30 },
                                        { "oldtom_depth", 4 }, { "reverb_on", 1 }, { "reverb_mode", 1 }, { "reverb_decay", 7 }, { "reverb_predelay", 20 },
                                        { "reverb_mix", 42 } }),
                   scene("Backwards", { { "amp_slot", 1 }, { "cab_slot", 1 }, { "amp_level", -3 }, { "comp_on", 1 }, { "comp_sustain", 4 }, { "reverb_on", 1 }, { "reverb_mode", 5 },
                                        { "reverb_decay", 3 }, { "reverb_predelay", 0 }, { "reverb_mix", 48 } }),
                   scene("Flerb", { { "amp_slot", 2 }, { "cab_slot", 2 }, { "amp_level", -1 }, { "cab_high_pass", 60 }, { "cab_low_pass", 12000 }, { "reverb_on", 1 }, { "reverb_mode", 6 },
                                    { "reverb_decay", 5 }, { "reverb_predelay", 15 }, { "reverb_mix", 40 } }),
                   scene("Old Tom", { { "amp_slot", 1 }, { "cab_slot", 1 }, { "oldtom_on", 1 }, { "oldtom_delay", 380 }, { "oldtom_feedback", 45 }, { "oldtom_blend", 38 },
                                      { "oldtom_depth", 6 }, { "oldtom_rate", 0 }, { "reverb_on", 1 }, { "reverb_mode", 0 }, { "reverb_decay", 1.4f },
                                      { "reverb_mix", 16 } }),
                   scene("Poly Clouds", { { "amp_slot", 1 }, { "cab_slot", 1 }, { "amp_treble", 6 }, { "stalk_on", 1 }, { "stalk_poly", 1 }, { "stalk_attack", 700 },
                                          { "stalk_decay", 6000 }, { "stalk_sensitivity", 6 }, { "chorus_on", 1 }, { "chorus_rate", 0.4f }, { "chorus_mix", 35 },
                                          { "reverb_on", 1 }, { "reverb_mode", 3 }, { "reverb_decay", 6 }, { "reverb_mix", 40 } }),
                   scene("Violin Fuzz", { { "amp_slot", 1 }, { "cab_slot", 1 }, { "cab_low_pass", 9000 }, { "stalk_on", 1 }, { "stalk_fuzz_on", 1 }, { "stalk_fuzz", 6 },
                                          { "stalk_tone", 4 }, { "stalk_attack", 250 }, { "stalk_decay", 3500 }, { "stalk_volume", -5 },
                                          { "oldtom_on", 1 }, { "oldtom_delay", 450 }, { "oldtom_feedback", 40 }, { "oldtom_blend", 28 }, { "oldtom_depth", 3 },
                                          { "reverb_on", 1 }, { "reverb_mode", 1 }, { "reverb_decay", 4 }, { "reverb_mix", 30 } }),
                   scene("Pulse", { { "amp_slot", 1 }, { "cab_slot", 1 }, { "stalk_on", 1 }, { "stalk_loop", 1 }, { "stalk_attack", 60 }, { "stalk_decay", 260 },
                                    { "reverb_on", 1 }, { "reverb_mode", 7 }, { "reverb_decay", 2.5f }, { "reverb_damping", 6 }, { "reverb_mix", 28 } }),
                   scene("Sphinx Lead", { { "amp_slot", 3 }, { "cab_slot", 3 }, { "amp_middle", 6 }, { "cab_high_pass", 60 }, { "cab_low_pass", 11000 }, { "gate_on", 1 },
                                          { "gate_threshold", -62 }, { "sphinx_on", 1 }, { "sphinx_gain", 3 }, { "sphinx_treble", 5.5f }, { "sphinx_output", 4 },
                                          { "oldtom_on", 1 }, { "oldtom_delay", 400 }, { "oldtom_feedback", 35 }, { "oldtom_blend", 25 }, { "oldtom_depth", 3 },
                                          { "reverb_on", 1 }, { "reverb_mode", 1 }, { "reverb_decay", 3 }, { "reverb_mix", 22 } }),
               },
               -6.5f);
}

//==============================================================================
// A2 captures (January 2027): the most downloaded tones on TONE3000, each a whole rig (amp, cab and microphones), so
// the cab is off in every scene. They also show Slink and Shadow.

// High gain. Mesa Dual Rectifier Rev F with an OD808 (AmalgamAudio), Peavey 5150 with a Maxon into a Mesa 4x12
// (jpisoutoftune), Randall Satan 50 (olaenglund), Roland JC-120 (TONE3000).
Preset a2HighGain()
{
    using T = PedalType;
    return rig("A2 High Gain", 8,
               { tone(106343, "MES DRECF RD Gain2 BAL O808 CAB"), tone(32868, "Full Rig Peavey 5150 Maxon Mesa OS SM57 - jp_is_out_of_tune"),
                 tone(87919, "Randall SATAN 50 Mic Center"), tone(10912, "Roland JC 120B Jazz Chorus: Bright On, SM57") },
               {}, { T::dropTune, T::compressor }, { T::graphicEq, T::doubler, T::chorus, T::digitalDelay, T::reverb },
               {
                   scene("Recto Rhythm", { { "cab_on", 0 }, { "cab_high_pass", 75 }, { "cab_low_pass", 12000 }, { "gate_on", 1 }, { "gate_threshold", -54 },
                                           { "gate_release", 50 }, { "reverb_on", 1 }, { "reverb_mode", 0 }, { "reverb_decay", 0.8f }, { "reverb_mix", 8 } }),
                   scene("5150 Chug", { { "amp_slot", 1 }, { "cab_on", 0 }, { "cab_high_pass", 85 }, { "cab_low_pass", 11500 }, { "gate_on", 1 },
                                        { "gate_threshold", -50 }, { "gate_release", 25 }, { "gate_hysteresis", 8 }, { "geq_on", 1 }, { "geq_200", -1 },
                                        { "geq_400", -1.5f }, { "geq_1600", 1 } }),
                   scene("Satan", { { "amp_slot", 2 }, { "cab_on", 0 }, { "cab_high_pass", 75 }, { "cab_low_pass", 12000 }, { "gate_on", 1 },
                                    { "gate_threshold", -52 }, { "gate_release", 35 } }),
                   scene("Down a Tone", { { "cab_on", 0 }, { "cab_high_pass", 70 }, { "cab_low_pass", 12000 }, { "gate_on", 1 }, { "gate_threshold", -54 },
                                          { "gate_release", 45 }, { "slink_on", 1 }, { "slink_semitones", -2 }, { "reverb_on", 1 }, { "reverb_mode", 0 },
                                          { "reverb_decay", 0.8f }, { "reverb_mix", 8 } }),
                   scene("Down Two Tones", { { "amp_slot", 1 }, { "cab_on", 0 }, { "cab_high_pass", 60 }, { "cab_low_pass", 11500 }, { "gate_on", 1 },
                                             { "gate_threshold", -50 }, { "gate_release", 30 }, { "slink_on", 1 }, { "slink_semitones", -4 },
                                             { "geq_on", 1 }, { "geq_100", -1 }, { "geq_200", -1.5f }, { "geq_1600", 1.5f } }),
                   scene("Wide Rhythm", { { "amp_slot", 2 }, { "cab_on", 0 }, { "cab_high_pass", 80 }, { "cab_low_pass", 12000 }, { "gate_on", 1 },
                                          { "gate_threshold", -52 }, { "gate_release", 40 }, { "shadow_on", 1 }, { "shadow_time", 16 }, { "shadow_wander", 4 } }),
                   scene("Lead", { { "amp_middle", 6 }, { "amp_level", -2.3f }, { "cab_on", 0 }, { "cab_high_pass", 80 }, { "cab_low_pass", 10500 },
                                   { "gate_on", 1 }, { "gate_threshold", -62 }, { "gate_release", 90 }, { "delay_on", 1 }, { "delay_sync", 6 },
                                   { "delay_feedback", 30 }, { "delay_mix", 20 }, { "delay_filter", 5 }, { "reverb_on", 1 }, { "reverb_mode", 1 },
                                   { "reverb_decay", 2.8f }, { "reverb_predelay", 30 }, { "reverb_mix", 20 } }),
                   scene("Glass Clean", { { "amp_slot", 3 }, { "cab_on", 0 }, { "cab_high_pass", 70 }, { "comp_on", 1 }, { "comp_sustain", 4 }, { "comp_attack", 15 },
                                          { "comp_level", 2 }, { "comp_blend", 60 }, { "chorus_on", 1 }, { "chorus_rate", 0.45f }, { "chorus_depth", 4 },
                                          { "chorus_mix", 32 }, { "delay_on", 1 }, { "delay_sync", 6 }, { "delay_feedback", 30 }, { "delay_mix", 15 },
                                          { "reverb_on", 1 }, { "reverb_mode", 1 }, { "reverb_decay", 3.5f }, { "reverb_mix", 26 } }),
               },
               -6.5f);
}

// Rock. Marshall JCM800 into a 1960 V30 4x12 (flaviospanker), 1975 Marshall JMP 2203 (AmalgamAudio), 1964 Vox AC30 Top
// Boost and 1965 Fender Super Reverb, both on the edge (AmalgamAudio).
Preset a2Rock()
{
    using T = PedalType;
    return rig("A2 Rock", 9,
               { tone(87735, "Jcm800"), tone(98643, "MRSH JC800 Hi Lead2 BAL2 CAB"), tone(82521, "VX TB30 BR Edge0 BAL2 CAB FREE"),
                 tone(88775, "FNDR BFSR VB Edge WRM2 CAB FREE") },
               {}, { T::dropTune, T::compressor, T::overdrive }, { T::doubler, T::tremolo, T::tapeDelay, T::digitalDelay, T::reverb },
               {
                   scene("800 Crunch", { { "cab_on", 0 }, { "cab_high_pass", 70 }, { "gate_on", 1 }, { "gate_threshold", -62 }, { "gate_release", 80 },
                                         { "reverb_on", 1 }, { "reverb_mode", 0 }, { "reverb_decay", 1 }, { "reverb_mix", 12 } }),
                   scene("2203 Lead", { { "amp_slot", 1 }, { "amp_middle", 6 }, { "amp_level", -1 }, { "cab_on", 0 }, { "cab_high_pass", 75 }, { "cab_low_pass", 11000 },
                                        { "gate_on", 1 }, { "gate_threshold", -65 }, { "gate_release", 100 }, { "delay_on", 1 }, { "delay_sync", 2 },
                                        { "delay_feedback", 25 }, { "delay_mix", 18 }, { "delay_filter", 5 }, { "reverb_on", 1 }, { "reverb_mode", 1 },
                                        { "reverb_decay", 2.2f }, { "reverb_mix", 18 } }),
                   scene("AC30 Chime", { { "amp_slot", 2 }, { "cab_on", 0 }, { "cab_high_pass", 65 }, { "comp_on", 1 }, { "comp_sustain", 4 }, { "comp_blend", 50 },
                                         { "reverb_on", 1 }, { "reverb_mode", 4 }, { "reverb_decay", 2 }, { "reverb_mix", 18 } }),
                   scene("Super Edge", { { "amp_slot", 3 }, { "cab_on", 0 }, { "cab_high_pass", 60 }, { "reverb_on", 1 }, { "reverb_mode", 4 },
                                         { "reverb_decay", 2.2f }, { "reverb_mix", 20 } }),
                   scene("Half Step Down", { { "cab_on", 0 }, { "cab_high_pass", 65 }, { "gate_on", 1 }, { "gate_threshold", -62 }, { "gate_release", 70 },
                                             { "slink_on", 1 }, { "slink_semitones", -1 }, { "reverb_on", 1 }, { "reverb_mode", 0 }, { "reverb_decay", 1 },
                                             { "reverb_mix", 12 } }),
                   scene("Two Guitars", { { "amp_slot", 1 }, { "cab_on", 0 }, { "cab_high_pass", 75 }, { "gate_on", 1 }, { "gate_threshold", -62 }, { "gate_release", 70 },
                                          { "shadow_on", 1 }, { "shadow_time", 18 }, { "shadow_wander", 5 }, { "reverb_on", 1 }, { "reverb_mode", 0 },
                                          { "reverb_decay", 0.9f }, { "reverb_mix", 8 } }),
                   scene("Surf Trem", { { "amp_slot", 3 }, { "amp_level", -1.4f }, { "cab_on", 0 }, { "cab_high_pass", 60 }, { "trem_on", 1 }, { "trem_rate", 5.5f }, { "trem_depth", 55 },
                                        { "reverb_on", 1 }, { "reverb_mode", 4 }, { "reverb_decay", 3 }, { "reverb_mix", 30 } }),
                   scene("Solo Echo", { { "amp_middle", 6.5f }, { "amp_level", -2.5f }, { "cab_on", 0 }, { "cab_high_pass", 75 }, { "cab_low_pass", 11000 },
                                        { "gate_on", 1 }, { "gate_threshold", -66 }, { "gate_release", 120 }, { "od_on", 1 }, { "od_drive", 2 }, { "od_tone", 5.5f },
                                        { "od_level", 6 }, { "tape_on", 1 }, { "tape_sync", 3 }, { "tape_feedback", 35 }, { "tape_mix", 24 }, { "tape_wow", 3 },
                                        { "reverb_on", 1 }, { "reverb_mode", 2 }, { "reverb_decay", 2.5f }, { "reverb_mix", 18 } }),
               },
               -6.5f);
}

// Cleans. Two-Rock SSS (AmalgamAudio), Fender '65 Deluxe Reverb reissue (gindabestari), 1977 Fender Super Reverb and
// Roland JC-120 (TONE3000).
Preset a2Cleans()
{
    using T = PedalType;
    return rig("A2 Cleans", 10,
               { tone(104093, "AATR SX3 Clean BAL3 CAB"), tone(51649, "NEW VERSION | Fender DRRI | Clean | SM57 + Royer R-121 (No Room) | Full Rig"),
                 tone(19, "Fender Super Reverb: EQ Flat, Volume 3, sm57 and AKG 414"), tone(10912, "Roland JC 120B Jazz Chorus: Bright Off - SM57 & Royer 101") },
               {}, { T::compressor, T::transparentDrive }, { T::doubler, T::chorus, T::tremolo, T::tapeDelay, T::digitalDelay, T::reverb },
               {
                   scene("Boutique", { { "cab_on", 0 }, { "cab_high_pass", 60 }, { "comp_on", 1 }, { "comp_sustain", 3 }, { "comp_attack", 20 }, { "comp_blend", 50 },
                                       { "reverb_on", 1 }, { "reverb_mode", 2 }, { "reverb_decay", 2.2f }, { "reverb_mix", 18 } }),
                   scene("Deluxe Spring", { { "amp_slot", 1 }, { "cab_on", 0 }, { "cab_high_pass", 60 }, { "reverb_on", 1 }, { "reverb_mode", 4 },
                                            { "reverb_decay", 2.5f }, { "reverb_mix", 24 } }),
                   scene("Super Country", { { "amp_slot", 2 }, { "amp_level", 1 }, { "cab_on", 0 }, { "cab_high_pass", 65 }, { "comp_on", 1 }, { "comp_sustain", 6 }, { "comp_attack", 12 },
                                            { "comp_blend", 75 }, { "tape_on", 1 }, { "tape_time", 115 }, { "tape_feedback", 6 }, { "tape_mix", 22 }, { "tape_wow", 2 },
                                            { "reverb_on", 1 }, { "reverb_mode", 4 }, { "reverb_decay", 1.6f }, { "reverb_mix", 14 } }),
                   scene("Jazz Chorus", { { "amp_slot", 3 }, { "cab_on", 0 }, { "cab_high_pass", 60 }, { "chorus_on", 1 }, { "chorus_rate", 0.5f }, { "chorus_depth", 5 },
                                          { "chorus_mix", 40 }, { "reverb_on", 1 }, { "reverb_mode", 1 }, { "reverb_decay", 2.4f }, { "reverb_mix", 20 } }),
                   scene("Pushed", { { "cab_on", 0 }, { "cab_high_pass", 65 }, { "sphinx_on", 1 }, { "sphinx_gain", 5 }, { "sphinx_treble", 5 }, { "sphinx_output", 3 },
                                     { "reverb_on", 1 }, { "reverb_mode", 2 }, { "reverb_decay", 2 }, { "reverb_mix", 15 } }),
                   scene("Wide Clean", { { "amp_slot", 1 }, { "amp_level", 1 }, { "cab_on", 0 }, { "cab_high_pass", 60 }, { "comp_on", 1 }, { "comp_sustain", 4 }, { "comp_blend", 60 },
                                         { "shadow_on", 1 }, { "shadow_time", 12 }, { "shadow_wander", 4 }, { "reverb_on", 1 }, { "reverb_mode", 1 },
                                         { "reverb_decay", 2.6f }, { "reverb_mix", 20 } }),
                   scene("Trem Ballad", { { "amp_slot", 2 }, { "cab_on", 0 }, { "cab_high_pass", 60 }, { "trem_on", 1 }, { "trem_rate", 4.2f }, { "trem_depth", 45 },
                                          { "reverb_on", 1 }, { "reverb_mode", 4 }, { "reverb_decay", 2.8f }, { "reverb_mix", 26 } }),
                   scene("Ambient", { { "amp_slot", 3 }, { "cab_on", 0 }, { "cab_high_pass", 70 }, { "comp_on", 1 }, { "comp_sustain", 5 }, { "comp_attack", 20 },
                                      { "comp_blend", 70 }, { "chorus_on", 1 }, { "chorus_rate", 0.3f }, { "chorus_depth", 5 }, { "chorus_mix", 35 },
                                      { "delay_on", 1 }, { "delay_sync", 6 }, { "delay_feedback", 45 }, { "delay_mix", 28 }, { "delay_filter", 5 },
                                      { "delay_pingpong", 1 }, { "reverb_on", 1 }, { "reverb_mode", 1 }, { "reverb_decay", 7 }, { "reverb_predelay", 35 },
                                      { "reverb_damping", 6 }, { "reverb_mix", 38 } }),
               },
               -6.5f);
}
} // namespace

std::vector<Preset> factoryPresets()
{
    return { Preset::starterRig(), modernMetal(true), modernMetal(false), classicRock(), hardRock(), blues(), funkMachine(), dreamMachine(),
             a2HighGain(), a2Rock(), a2Cleans() };
}

} // namespace dsg
