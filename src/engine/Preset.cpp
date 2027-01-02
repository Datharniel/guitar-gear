#include "engine/Preset.h"

#include "engine/FactoryPresets.h"

#include "engine/ImportedFiles.h"
#include "engine/SupportFolder.h"

#include "engine/Pedalboard.h"
#include "engine/StarterPack.h"

#include "plugin/Parameters.h"

#include <algorithm>
#include <cmath>

namespace dsg
{

namespace
{
juce::var valuesToVar(const std::map<juce::String, float>& values)
{
    auto object = std::make_unique<juce::DynamicObject>();

    for (const auto& [id, value] : values)
        object->setProperty(id, (double) value);

    return juce::var(object.release());
}

std::map<juce::String, float> valuesFromVar(const juce::var& v, juce::StringArray& warnings, const juce::String& where)
{
    std::map<juce::String, float> values;

    if (auto* object = v.getDynamicObject())
    {
        for (const auto& property : object->getProperties())
        {
            if (property.value.isDouble() || property.value.isInt() || property.value.isInt64() || property.value.isBool())
                values[property.name.toString()] = (float) (double) property.value;
            else
                warnings.add(where + ": ignored a non-numeric value for " + property.name.toString());
        }
    }

    return values;
}

juce::var slotToVar(const SlotFile& slot)
{
    auto object = std::make_unique<juce::DynamicObject>();
    object->setProperty("path", portablePath(slot.path)); // inside the support folder: relative to it

    if (slot.toneId.isNotEmpty())
        object->setProperty("toneId", slot.toneId);

    if (slot.modelId.isNotEmpty())
        object->setProperty("modelId", slot.modelId);

    if (slot.look.isNotEmpty())
        object->setProperty("look", slot.look);

    if (slot.modelName.isNotEmpty())
        object->setProperty("modelName", slot.modelName);

    return juce::var(object.release());
}

SlotFile slotFromVar(const juce::var& v)
{
    return { resolvePortablePath(v.getProperty("path", {}).toString()), v.getProperty("toneId", {}).toString(),
             v.getProperty("modelId", {}).toString(), v.getProperty("look", {}).toString(),
             v.getProperty("modelName", {}).toString() };
}

std::map<juce::String, float> sceneValues(float gate, float threshold, float amp, float bass, float middle,
                                          float treble, float highPass, float lowPass)
{
    namespace id = params::id;
    return {
        { id::gateOn, gate }, { id::gateThreshold, threshold }, { id::gateRelease, 60.0f }, { id::gateHysteresis, 6.0f },
        { id::ampOn, 1.0f }, { id::ampSlot, amp }, { id::ampGain, 0.0f }, { id::ampBass, bass }, { id::ampMiddle, middle }, { id::ampTreble, treble },
        { id::ampLevel, 0.0f }, { id::cabSlot, 0.0f }, { id::cabOn, 1.0f }, { id::cabHighPass, highPass }, { id::cabLowPass, lowPass },
        { id::cabLevel, 0.0f },
    };
}

/**
    The Starter Rig as versions before 0.2 wrote it: no files in any slot, and its three scenes. It gets
    the starter tones; a starter rig the player changed (a file loaded, a scene renamed) is kept.
*/
bool isFirstStarterRig(const PresetParseResult& loaded)
{
    if (! loaded.preset || loaded.preset->name != "Starter Rig")
        return false;

    const auto& p = *loaded.preset;

    for (int i = 0; i < Preset::numSlots; ++i)
        if (! p.amps[(size_t) i].isEmpty() || ! p.cabs[(size_t) i].isEmpty() || p.amps[(size_t) i].toneId.isNotEmpty())
            return false;

    if (p.scenes[0].name != "Distortion" || p.scenes[1].name != "Clean" || p.scenes[2].name != "Ambient Clean")
        return false;

    for (int i = 3; i < Preset::numScenes; ++i)
        if (p.scenes[(size_t) i].name != "Scene " + juce::String(i + 1))
            return false;

    return true;
}

/**
    True for a factory preset still exactly as an earlier version wrote it (`reference`): same tones, board and
    values, no footswitch mappings of its own. Values the file does not have (pedals added since) do not count,
    and neither does where a TONE3000 tone's file is on this computer.
*/
bool isUntouched(const PresetParseResult& loaded, const Preset& reference)
{
    if (! loaded.preset || loaded.preset->name != reference.name)
        return false;

    const auto& p = *loaded.preset;
    const auto sameValues = [](const std::map<juce::String, float>& saved, const std::map<juce::String, float>& expected)
    {
        for (const auto& [id, value] : saved)
            if (const auto it = expected.find(id); it == expected.end() || std::abs(it->second - value) > 1.0e-3f)
                return false;

        return true;
    };

    const auto sameSlots = [](const std::array<SlotFile, Preset::numSlots>& saved, const std::array<SlotFile, Preset::numSlots>& expected)
    {
        for (size_t i = 0; i < saved.size(); ++i)
        {
            auto slot = saved[i];

            if (expected[i].toneId.isNotEmpty())
                slot.path = expected[i].path;

            if (! (slot == expected[i]))
                return false;
        }

        return true;
    };

    if (! p.midiMappings.empty() || ! sameSlots(p.amps, reference.amps) || ! sameSlots(p.cabs, reference.cabs) || p.capture != reference.capture
        || p.space != reference.space || ! (BoardLayout::fromVar(p.pedalboard) == BoardLayout::fromVar(reference.pedalboard))
        || ! sameValues(p.values, reference.values))
        return false;

    for (size_t i = 0; i < p.scenes.size(); ++i)
        if (p.scenes[i].name != reference.scenes[i].name || p.scenes[i].expressionTarget != reference.scenes[i].expressionTarget
            || ! sameValues(p.scenes[i].values, reference.scenes[i].values))
            return false;

    return true;
}
} // namespace

//==============================================================================
juce::String Preset::toJson() const
{
    auto root = std::make_unique<juce::DynamicObject>();
    root->setProperty("format", "DarkProwler preset");
    root->setProperty("formatVersion", formatVersion);
    root->setProperty("name", name);
    root->setProperty("number", number);
    root->setProperty("tempoBpm", tempoBpm);
    root->setProperty("values", valuesToVar(values));

    juce::Array<juce::var> sceneArray;

    for (const auto& scene : scenes)
    {
        auto object = std::make_unique<juce::DynamicObject>();
        object->setProperty("name", scene.name);
        object->setProperty("values", valuesToVar(scene.values));

        if (scene.expressionTarget.isNotEmpty())
            object->setProperty("expression", scene.expressionTarget);

        sceneArray.add(juce::var(object.release()));
    }

    root->setProperty("scenes", sceneArray);

    juce::Array<juce::var> ampArray, cabArray;

    for (const auto& slot : amps)
        ampArray.add(slotToVar(slot));

    for (const auto& slot : cabs)
        cabArray.add(slotToVar(slot));

    root->setProperty("amps", ampArray);
    root->setProperty("cabs", cabArray);

    // "capture" and "space" for the first copy (as before milestone 9), then "capture_2", "space_3"...
    for (int copy = 0; copy < numPedalCopies; ++copy)
    {
        const auto suffix = copy == 0 ? juce::String() : "_" + juce::String(copy + 1);

        if (! capture[(size_t) copy].isEmpty())
            root->setProperty("capture" + suffix, slotToVar(capture[(size_t) copy]));

        if (! space[(size_t) copy].isEmpty())
            root->setProperty("space" + suffix, slotToVar(space[(size_t) copy]));
    }

    root->setProperty("pedalboard", pedalboard.isVoid() ? juce::var(juce::Array<juce::var>()) : pedalboard);

    if (! midiMappings.empty())
        root->setProperty("midi", mappingsToVar(midiMappings));

    return juce::JSON::toString(juce::var(root.release()), false);
}

PresetParseResult Preset::fromJson(const juce::String& json)
{
    PresetParseResult result;
    juce::var root;
    const auto parsed = juce::JSON::parse(json, root);

    if (parsed.failed() || ! root.isObject())
    {
        result.error = "Not a preset file (" + (parsed.failed() ? parsed.getErrorMessage() : juce::String("not a JSON object")) + ").";
        return result;
    }

    if (const auto format = root.getProperty("format", {}).toString(); format != "DarkProwler preset" && format != "DsGuitarGear preset") // the old name too
    {
        result.error = "Not a Dark Prowler preset.";
        return result;
    }

    Preset preset;
    const int version = root.getProperty("formatVersion", 1);

    if (version > formatVersion)
        result.warnings.add("This preset was saved by a newer version of the plugin; some settings may be missing.");

    preset.name = root.getProperty("name", preset.name).toString();
    preset.number = root.getProperty("number", -1);
    preset.tempoBpm = juce::jlimit(20.0, 300.0, (double) root.getProperty("tempoBpm", 120.0));
    preset.values = valuesFromVar(root.getProperty("values", {}), result.warnings, "Preset");
    preset.pedalboard = root.getProperty("pedalboard", juce::var(juce::Array<juce::var>()));

    if (const auto* sceneArray = root.getProperty("scenes", {}).getArray())
    {
        for (int i = 0; i < std::min(sceneArray->size(), numScenes); ++i)
        {
            const auto& v = sceneArray->getReference(i);
            preset.scenes[(size_t) i].name = v.getProperty("name", "Scene " + juce::String(i + 1)).toString();
            preset.scenes[(size_t) i].values = valuesFromVar(v.getProperty("values", {}), result.warnings,
                                                             "Scene " + juce::String(i + 1));
            preset.scenes[(size_t) i].expressionTarget = v.getProperty("expression", {}).toString();
        }

        for (int i = sceneArray->size(); i < numScenes; ++i)
            preset.scenes[(size_t) i] = { "Scene " + juce::String(i + 1), preset.scenes[0].values, {} };
    }

    const auto readSlots = [](const juce::var& v, std::array<SlotFile, numSlots>& slots)
    {
        if (const auto* array = v.getArray())
            for (int i = 0; i < std::min(array->size(), numSlots); ++i)
                slots[(size_t) i] = slotFromVar(array->getReference(i));
    };

    readSlots(root.getProperty("amps", {}), preset.amps);
    readSlots(root.getProperty("cabs", {}), preset.cabs);

    for (int copy = 0; copy < numPedalCopies; ++copy)
    {
        const auto suffix = copy == 0 ? juce::String() : "_" + juce::String(copy + 1);
        const juce::Identifier captureKey { "capture" + suffix }, spaceKey { "space" + suffix };

        if (root.hasProperty(captureKey))
            preset.capture[(size_t) copy] = slotFromVar(root.getProperty(captureKey, {}));

        if (root.hasProperty(spaceKey))
            preset.space[(size_t) copy] = slotFromVar(root.getProperty(spaceKey, {}));
    }

    preset.midiMappings = mappingsFromVar(root.getProperty("midi", {}));

    result.preset = std::move(preset);
    return result;
}

static_assert(Preset::numPedalCopies == maxPedalCopies);

Preset Preset::starterRig(int version)
{
    Preset preset;
    preset.name = "Starter Rig";
    preset.number = 0;
    preset.values = { { params::id::inputGain, 0.0f }, { params::id::outputVolume, -6.5f }, { params::id::ampNormalise, 1.0f } };

    // Every pedal at its defaults (off), then the scene's own pedal settings.
    const auto with = [](std::map<juce::String, float> sceneMap, std::initializer_list<std::pair<const char*, float>> pedals)
    {
        addPedalDefaults(sceneMap);

        for (const auto& [id, value] : pedals)
            sceneMap[id] = value;

        return sceneMap;
    };

    // The starter tones (StarterPack): A Peavey 5150, B Fender Twin Reverb, C Vox AC15, D Marshall JVM, each with its cab.
    for (size_t i = 0; i < (size_t) numSlots; ++i)
    {
        preset.amps[i] = { starter::ampPath(starter::amps[i]), {}, {}, {} };
        preset.cabs[i] = { starter::cabPath(starter::cabs[i]), {}, {}, {} };
    }

    const auto on = [](std::map<juce::String, float> sceneMap, float slot)
    {
        sceneMap[params::id::cabSlot] = slot;
        return sceneMap;
    };

    // Distortion: the 5150, gate on and fairly tight, slight low cut; the overdrive as a clean boost in front.
    preset.scenes[0] = { "Distortion",
                         with(on(sceneValues(1.0f, -55.0f, 0.0f, 5.0f, 5.5f, 5.5f, 35.0f, 12000.0f), 0.0f),
                              { { "od_on", 1.0f }, { "od_drive", 1.0f }, { "od_tone", 6.0f }, { "od_level", 6.0f } }),
                         {} };
    // Clean: the Twin, gate off, cab filters off; compressor and a short room.
    preset.scenes[1] = { "Clean",
                         with(on(sceneValues(0.0f, -60.0f, 1.0f, 5.0f, 5.0f, 5.5f, 20.0f, 20000.0f), 1.0f),
                              { { "comp_on", 1.0f }, { "comp_sustain", 4.0f }, { "comp_attack", 15.0f }, { "comp_blend", 70.0f },
                                { "reverb_on", 1.0f }, { "reverb_mode", 0.0f }, { "reverb_decay", 1.2f }, { "reverb_mix", 20.0f } }),
                         {} };
    // Ambient Clean: the Twin again; chorus, delay and a long hall with a high mix.
    preset.scenes[2] = { "Ambient Clean",
                         with(on(sceneValues(0.0f, -60.0f, 1.0f, 4.5f, 5.0f, 6.0f, 20.0f, 20000.0f), 1.0f),
                              { { "chorus_on", 1.0f }, { "chorus_rate", 0.5f }, { "chorus_mix", 40.0f },
                                { "delay_on", 1.0f }, { "delay_time", 450.0f }, { "delay_feedback", 35.0f }, { "delay_mix", 25.0f },
                                { "reverb_on", 1.0f }, { "reverb_mode", 1.0f }, { "reverb_decay", 6.0f },
                                { "reverb_predelay", 30.0f }, { "reverb_mix", 35.0f } }),
                         {} };
    // Crunch: the JVM's OD1 channel, a light gate and a small room.
    preset.scenes[3] = { "Crunch",
                         with(on(sceneValues(1.0f, -62.0f, 3.0f, 5.0f, 6.0f, 5.5f, 60.0f, 11000.0f), 3.0f),
                              { { "reverb_on", 1.0f }, { "reverb_mode", 0.0f }, { "reverb_decay", 1.0f }, { "reverb_mix", 14.0f } }),
                         {} };
    // Chime: the AC15's Top Boost with a spring reverb.
    preset.scenes[4] = { "Chime",
                         with(on(sceneValues(0.0f, -60.0f, 2.0f, 5.0f, 5.0f, 5.0f, 60.0f, 12000.0f), 2.0f),
                              { { "reverb_on", 1.0f }, { "reverb_mode", 4.0f }, { "reverb_decay", 2.0f }, { "reverb_mix", 20.0f } }),
                         {} };
    // Lead: the 5150 boosted, with a delay and a hall.
    preset.scenes[5] = { "Lead",
                         with(on(sceneValues(1.0f, -62.0f, 0.0f, 5.0f, 6.5f, 5.5f, 35.0f, 11000.0f), 0.0f),
                              { { "od_on", 1.0f }, { "od_drive", 2.0f }, { "od_tone", 6.0f }, { "od_level", 8.0f },
                                { "delay_on", 1.0f }, { "delay_time", 400.0f }, { "delay_feedback", 30.0f }, { "delay_mix", 20.0f },
                                { "reverb_on", 1.0f }, { "reverb_mode", 1.0f }, { "reverb_decay", 2.5f }, { "reverb_mix", 18.0f } }),
                         {} };

    for (int i = 6; i < numScenes; ++i)
        preset.scenes[(size_t) i] = { "Scene " + juce::String(i + 1), preset.scenes[1].values, {} };

    // Only the pedals the scenes use; the others are one "Add pedal" away.
    BoardLayout layout;

    if (version >= 3)
    {
        // Two more styles, with the milestone 14 pedals.
        // Funk: the Twin, squeezed, through the Meow envelope filter, in a small room.
        preset.scenes[6] = { "Funk",
                             with(on(sceneValues(0.0f, -60.0f, 1.0f, 5.0f, 5.0f, 5.5f, 20.0f, 20000.0f), 1.0f),
                                  { { "comp_on", 1.0f }, { "comp_sustain", 5.0f }, { "comp_attack", 15.0f }, { "comp_blend", 80.0f },
                                    { "meow_on", 1.0f }, { "meow_gain", 6.0f }, { "meow_peak", 6.5f }, { "meow_filter", 1.0f }, { "meow_range", 1.0f },
                                    { "meow_level", 4.0f },
                                    { "reverb_on", 1.0f }, { "reverb_mode", 0.0f }, { "reverb_decay", 0.9f }, { "reverb_mix", 14.0f } }),
                             {} };
        // Swells: the Twin, every note fading in (Stalk), into Old Tom's dark repeats and a long hall.
        preset.scenes[7] = { "Swells",
                             with(on(sceneValues(0.0f, -60.0f, 1.0f, 4.5f, 5.0f, 6.0f, 20.0f, 20000.0f), 1.0f),
                                  { { "stalk_on", 1.0f }, { "stalk_attack", 350.0f }, { "stalk_decay", 4000.0f }, { "stalk_sensitivity", 6.0f },
                                    { "oldtom_on", 1.0f }, { "oldtom_delay", 380.0f }, { "oldtom_feedback", 40.0f }, { "oldtom_blend", 35.0f },
                                    { "oldtom_depth", 3.0f },
                                    { "reverb_on", 1.0f }, { "reverb_mode", 1.0f }, { "reverb_decay", 5.0f }, { "reverb_predelay", 20.0f },
                                    { "reverb_mix", 35.0f } }),
                             {} };
        layout.place(PedalType::attackDecay, PedalZone::pre, numPedalUnits);
    }

    layout.place(PedalType::compressor, PedalZone::pre, numPedalUnits);

    if (version >= 3)
        layout.place(PedalType::optoFilter, PedalZone::pre, numPedalUnits);

    layout.place(PedalType::overdrive, PedalZone::pre, numPedalUnits);
    layout.place(PedalType::chorus, PedalZone::post, numPedalUnits);
    layout.place(PedalType::digitalDelay, PedalZone::post, numPedalUnits);

    if (version >= 3)
        layout.place(PedalType::analogDelay, PedalZone::post, numPedalUnits);

    layout.place(PedalType::reverb, PedalZone::post, numPedalUnits);
    preset.pedalboard = layout.toVar();
    return preset;
}

//==============================================================================
PresetLibrary::PresetLibrary(juce::File folderToUse)
    : folder(std::move(folderToUse))
{
}

juce::File PresetLibrary::defaultFolder()
{
    return platformSupportFolder().getChildFile("Presets");
}

void PresetLibrary::rescan()
{
    entries.clear();

    for (const auto& entry : juce::RangedDirectoryIterator(folder, false, juce::String("*") + Preset::fileExtension))
    {
        const auto file = entry.getFile();
        const auto parsed = Preset::fromJson(file.loadFileAsString());

        if (parsed.preset)
            entries.push_back({ file, parsed.preset->name, parsed.preset->number });
    }

    std::sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b)
    {
        // Numbered presets first, by number; then the rest by name.
        if ((a.number < 0) != (b.number < 0))
            return a.number >= 0;

        if (a.number != b.number)
            return a.number < b.number;

        return a.name.compareNatural(b.name) < 0;
    });
}

int PresetLibrary::indexOfNumber(int number) const
{
    for (size_t i = 0; i < entries.size(); ++i)
        if (entries[i].number == number)
            return (int) i;

    return -1;
}

int PresetLibrary::indexOfFile(const juce::File& file) const
{
    for (size_t i = 0; i < entries.size(); ++i)
        if (entries[i].file == file)
            return (int) i;

    return -1;
}

PresetParseResult PresetLibrary::load(const juce::File& file) const
{
    if (! file.existsAsFile())
    {
        PresetParseResult result;
        result.error = "Preset not found: " + file.getFullPathName();
        return result;
    }

    return Preset::fromJson(file.loadFileAsString());
}

bool PresetLibrary::save(const Preset& preset, const juce::File& file, juce::String& error) const
{
    if (! file.getParentDirectory().createDirectory())
    {
        error = "Could not create the folder " + file.getParentDirectory().getFullPathName();
        return false;
    }

    // Write to a temporary file first, so a crash never leaves a half-written preset.
    juce::TemporaryFile temporary(file);

    if (! temporary.getFile().replaceWithText(preset.toJson()) || ! temporary.overwriteTargetFileWithTemporary())
    {
        error = "Could not write " + file.getFullPathName();
        return false;
    }

    return true;
}

juce::File PresetLibrary::fileForNewPreset(const juce::String& presetName) const
{
    auto base = juce::File::createLegalFileName(presetName).trim();

    if (base.isEmpty())
        base = "Preset";

    return folder.getNonexistentChildFile(base, Preset::fileExtension, false);
}

int PresetLibrary::nextNumber() const
{
    int highest = -1;

    for (const auto& entry : entries)
        highest = std::max(highest, entry.number);

    return highest + 1;
}

bool PresetLibrary::writeMidiMappings(const juce::File& file, const std::vector<MidiMapping>& mappings)
{
    auto root = juce::JSON::parse(file.loadFileAsString());
    auto* object = root.getDynamicObject();

    if (object == nullptr || ! Preset::fromJson(file.loadFileAsString()).preset)
        return false;

    if (mappings.empty())
        object->removeProperty("midi");
    else
        object->setProperty("midi", mappingsToVar(mappings));

    juce::TemporaryFile temporary(file);
    return temporary.getFile().replaceWithText(juce::JSON::toString(root, false)) && temporary.overwriteTargetFileWithTemporary();
}

void PresetLibrary::installFactoryPresets()
{
    folder.createDirectory();
    const auto marker = folder.getChildFile(".factory-presets");

    const int installedVersion = marker.loadFileAsString().trim().getIntValue();

    if (installedVersion >= factoryPresetsVersion)
        return;

    rescan();

    // What an earlier version installed under this name, if it has changed since: one the player never touched moves
    // on with the versions. One they changed (a knob, a tone, a footswitch learned in it) is theirs and stays.
    const auto retired = retiredFactoryPresets();
    const auto isUntouchedOldOne = [&retired](const PresetParseResult& loaded, const juce::String& name)
    {
        // 0.1's empty Starter Rig gets the starter tones, and 0.2's six scenes get Funk and Swells.
        if (name == "Starter Rig")
            return isFirstStarterRig(loaded) || isUntouched(loaded, Preset::starterRig(2));

        return std::any_of(retired.begin(), retired.end(), [&](const Preset& old) { return old.name == name && isUntouched(loaded, old); });
    };
    const auto wasRetired = [&retired, installedVersion](const juce::String& name) // since this library last got its presets
    {
        return installedVersion > 0 && installedVersion < 4
               && std::any_of(retired.begin(), retired.end(), [&](const Preset& old) { return old.name == name; });
    };

    for (const auto& preset : factoryPresets())
    {
        auto file = folder.getChildFile(juce::File::createLegalFileName(preset.name) + Preset::fileExtension);
        auto installed = preset;

        if (file.exists())
        {
            const auto loaded = load(file);

            if (isUntouchedOldOne(loaded, preset.name))
            {
                installed.number = loaded.preset->number; // where the player's Program Changes expect it
            }
            else if (wasRetired(preset.name))
            {
                // Theirs stays as it is; the new one goes beside it, under its own name and number.
                installed.name = preset.name + " A2";
                installed.number = nextNumber();
                file = folder.getChildFile(juce::File::createLegalFileName(installed.name) + Preset::fileExtension);

                if (file.exists())
                    continue;
            }
            else
            {
                continue;
            }
        }
        else if (installedVersion >= factoryPresetSince(preset.number))
        {
            continue; // one the player deleted stays deleted
        }
        else if (indexOfNumber(preset.number) >= 0)
        {
            installed.number = nextNumber(); // Program Change picks presets by number: one the player already uses stays theirs
        }

        juce::String error;
        save(installed, file, error);
        rescan();
    }

    marker.replaceWithText(juce::String(factoryPresetsVersion));
    rescan();
}

void PresetLibrary::ensureStarterRig()
{
    starter::install();
    folder.createDirectory();
    rescan();

    if (! entries.empty())
        return;

    juce::String error;
    save(Preset::starterRig(), fileForNewPreset("Starter Rig"), error);
    rescan();
}

} // namespace dsg
