#include "plugin/Rig.h"

#include "engine/ImportedFiles.h"
#include "engine/StarterPack.h"
#include "engine/SupportFolder.h"

#include "plugin/Parameters.h"
#include "plugin/PluginProcessor.h"

#include <cstdlib>

namespace dsg
{

namespace
{
/** Every slot a preset has files for: four amps, four cabs, and each copy's Copycat capture and Alley room. */
constexpr SlotKind slotKinds[] { SlotKind::amp, SlotKind::cab, SlotKind::pedal, SlotKind::space };
static_assert((int) SlotKind::amp == 0 && (int) SlotKind::cab == 1 && (int) SlotKind::pedal == 2 && (int) SlotKind::space == 3,
              "Preset::slotFile() relies on this order");

int slotCount(SlotKind kind)
{
    return kind == SlotKind::pedal || kind == SlotKind::space ? maxPedalCopies : Preset::numSlots;
}
} // namespace

const juce::Identifier Rig::stateType { "Rig" };

namespace
{
const juce::Identifier presetJsonProperty { "preset" };
const juce::Identifier presetFileProperty { "presetFile" };
const juce::Identifier liveLayoutProperty { "pedalboard" };
constexpr float valueTolerance = 1.0e-4f; // in normalised units

juce::File settingsFile()
{
    return Rig::supportFolder().getChildFile("Settings.json");
}

SwitchMode defaultModeFor(const MidiTarget& target, const MidiEvent& event, bool parameterIsSwitch)
{
    const bool isProgram = event.type == MidiEvent::Type::programChange;
    const bool zeroValue = event.type == MidiEvent::Type::controlChange && event.value == 0;

    switch (target.kind)
    {
        case MidiTarget::Kind::scene:
        case MidiTarget::Kind::nextScene:
        case MidiTarget::Kind::previousScene:
        case MidiTarget::Kind::nextPreset:
        case MidiTarget::Kind::previousPreset:
        case MidiTarget::Kind::tapTempo:
        case MidiTarget::Kind::looperRecord:
        case MidiTarget::Kind::looperStop:
        case MidiTarget::Kind::looperUndo:
        case MidiTarget::Kind::looperClear:
        case MidiTarget::Kind::drumsStartStop:
        case MidiTarget::Kind::drumsFill:
            // Fire once per press: on press only, unless the controller only ever sends value 0.
            return dark::learnedSwitchMode(false, event);

        case MidiTarget::Kind::tuner:
            return dark::learnedSwitchMode(true, event);

        case MidiTarget::Kind::parameter:
        case MidiTarget::Kind::expression:
            // A control that is played, not stored (Savanna's Infinite): on while the footswitch is held down,
            // when the controller says when it comes up; otherwise it toggles like any switch.
            if (isLiveControl(target.parameterId) && ! isProgram && ! zeroValue)
                return SwitchMode::onOff;

            if (parameterIsSwitch || event.type != MidiEvent::Type::controlChange)
                return dark::learnedSwitchMode(true, event);

            return SwitchMode::anyMessage; // continuous
    }

    return SwitchMode::anyMessage;
}
} // namespace

Rig::Rig(PluginProcessor& processorToUse)
    : processor(processorToUse),
      library(supportFolder().getChildFile("Presets")),
      tone3000Library(supportFolder().getChildFile("TONE3000"))
{
}

Rig::~Rig() = default;

juce::File Rig::supportFolder()
{
    return dsg::supportFolder();
}

void Rig::initialiseForNewInstance()
{
    loadGlobalSettings();
    publishMidi();

    // The starter tones and the presets that come with the plugin, once; then preset 0 from the library, or the
    // built-in starter rig.
    starter::install();
    library.installFactoryPresets();
    gatherPresetFiles();
    library.rescan();
    const int first = library.indexOfNumber(0) >= 0 ? library.indexOfNumber(0) : (library.size() > 0 ? 0 : -1);
    juce::String error;

    if (first < 0 || ! loadPresetFile(library.fileAt(first), error))
        loadPreset(Preset::starterRig(), {});
}

void Rig::loadSlotFile(SlotKind kind, int slot, const juce::File& file)
{
    processor.getEngine().requestLoad(kind, slot, importIntoSupportFolder(file, kind));
}

void Rig::gatherPresetFiles()
{
    library.rescan();

    for (int i = 0; i < library.size(); ++i)
    {
        const auto file = library.fileAt(i);
        auto parsed = library.load(file);

        if (! parsed.preset || ! importPresetFiles(*parsed.preset))
            continue;

        juce::String error;
        library.save(*parsed.preset, file, error); // the same preset, pointing at the copies
    }
}

PresetLibrary& Rig::getLibrary()
{
    library.rescan();
    return library;
}

//==============================================================================
float Rig::livePlain(const juce::String& id) const
{
    const int index = processor.parameterIndex(id);

    if (index < 0)
        return 0.0f;

    auto* parameter = processor.parameterAt(index);
    return parameter->convertFrom0to1(parameter->getValue());
}

void Rig::setPlain(const juce::String& id, float plain)
{
    const int index = processor.parameterIndex(id);

    if (index < 0)
        return;

    auto* parameter = processor.parameterAt(index);
    const float normalised = parameter->convertTo0to1(plain);

    if (std::abs(parameter->getValue() - normalised) > valueTolerance)
        parameter->setValueNotifyingHost(normalised);
}

void Rig::applyScene(int scene)
{
    scene = juce::jlimit(0, Preset::numScenes - 1, scene);
    processor.setSceneChangeFromMessageThread(scene);

    // Every scene parameter: the stored value, or the default when the scene does not have it
    // (an older preset), so nothing leaks over from the previous scene.
    const auto& stored = preset.scenes[(size_t) scene].values;

    for (const auto& id : params::sceneParameterIds())
    {
        if (const auto it = stored.find(id); it != stored.end())
        {
            setPlain(id, it->second);
        }
        else if (const int index = processor.parameterIndex(id); index >= 0)
        {
            auto* parameter = processor.parameterAt(index);
            setPlain(id, parameter->convertFrom0to1(parameter->getDefaultValue()));
        }
    }

    // The expression pedal stays where it is: its target in the new scene (after the scene's switches) follows it.
    if (const float position = processor.getExpressionPosition(); position >= 0.0f)
        if (const auto target = expressionTargetNow(scene, true); target.isNotEmpty()) // the scene's values are live now
            setPlain(target, processor.parameterAt(processor.parameterIndex(target))->convertFrom0to1(position));

    setPlain(params::id::scene, (float) (scene + 1));
}

void Rig::applyPresetValues()
{
    // Every preset parameter: the stored value, or the default when the preset does not have it.
    for (const auto& id : params::presetParameterIds())
    {
        if (const auto it = preset.values.find(id); it != preset.values.end())
        {
            setPlain(id, it->second);
        }
        else if (const int index = processor.parameterIndex(id); index >= 0)
        {
            auto* parameter = processor.parameterAt(index);
            setPlain(id, parameter->convertFrom0to1(parameter->getDefaultValue()));
        }
    }
}

void Rig::requestSlots()
{
    juce::ValueTree slots(Engine::slotsTreeType);

    const auto add = [&slots](const char* kind, int index, const SlotFile& file)
    {
        if (file.isEmpty())
            return;

        juce::ValueTree slot("Slot");
        slot.setProperty("kind", kind, nullptr);
        slot.setProperty("index", index, nullptr);
        slot.setProperty("path", file.path, nullptr);
        slots.appendChild(slot, nullptr);
    };

    for (int i = 0; i < Preset::numSlots; ++i)
    {
        add("amp", i, preset.amps[(size_t) i]);
        add("cab", i, preset.cabs[(size_t) i]);
    }

    for (int copy = 0; copy < maxPedalCopies; ++copy)
    {
        add("pedal", copy, preset.capture[(size_t) copy]);
        add("space", copy, preset.space[(size_t) copy]);
    }

    processor.getEngine().restoreSlots(slots);
}

void Rig::publishSceneTable()
{
    auto table = std::make_unique<SceneTable>();
    const auto& ids = params::sceneParameterIds();

    for (const auto& id : ids)
    {
        const int index = processor.parameterIndex(id);

        if (index < 0 || table->numParameters >= SceneTable::maxParameters)
            continue;

        const int k = table->numParameters++;
        table->parameterIndex[(size_t) k] = index;
        auto* parameter = processor.parameterAt(index);

        for (int scene = 0; scene < Preset::numScenes; ++scene)
        {
            const auto& values = preset.scenes[(size_t) scene].values;
            const auto it = values.find(id);
            // A scene without this parameter (an older preset) uses the parameter's default.
            const float plain = it != values.end() ? it->second : parameter->convertFrom0to1(parameter->getDefaultValue());
            table->plain[(size_t) scene][(size_t) k] = plain;
            table->normalised[(size_t) scene][(size_t) k] = parameter->convertTo0to1(plain);
        }
    }

    for (int scene = 0; scene < Preset::numScenes; ++scene)
    {
        const auto& target = preset.scenes[(size_t) scene].expressionTarget;
        table->expressionIndex[(size_t) scene] = target.isEmpty() ? SceneTable::autoExpression
                                               : target == expressionNone ? -1
                                                                          : processor.parameterIndex(target);
    }

    // Auto: the treadle pedals on the board, in chain order.
    const auto& layout = processor.getEngine().getBoardLayout();

    for (auto zone : { PedalZone::pre, PedalZone::post })
    {
        for (auto u : layout.zone(zone))
        {
            const auto unit = PedalUnit::fromIndex(u);

            if (const auto* treadle = treadleParameter(unit.type); treadle != nullptr && table->numTreadles < SceneTable::maxTreadles)
            {
                const int k = table->numTreadles++;
                table->treadleOnIndex[(size_t) k] = processor.parameterIndex(unitInfo(unit).onId);
                table->treadleTargetIndex[(size_t) k] = processor.parameterIndex(copyParameterId(treadle, unit.copy));
            }
        }
    }

    processor.publishSceneTable(std::move(table));
}

//==============================================================================
bool Rig::loadPresetFile(const juce::File& file, juce::String& error)
{
    const auto parsed = library.load(file);

    if (! parsed.preset)
    {
        error = parsed.error;
        return false;
    }

    loadPreset(*parsed.preset, file);
    error = parsed.warnings.joinIntoString("\n");
    return true;
}

void Rig::loadPreset(const Preset& newPreset, const juce::File& file)
{
    preset = newPreset;
    presetFile = file;
    scenesEdited = false;
    resolveSlotFiles();

    // A preset that still uses files from elsewhere (copied in, or from a project): gather them now.
    // Its file on disk follows at the next start (gatherPresetFiles) or the next Save.
    importPresetFiles(preset);

    // The layout, then the scene table (it lists the treadle pedals on the board), so the audio thread switches with the new values.
    processor.getEngine().setBoardLayout(BoardLayout::fromVar(preset.pedalboard));
    publishSceneTable();
    publishMidi(); // this preset's footswitch mappings
    applyPresetValues();
    requestSlots();
    applyScene(0);
    updateLatencyCompensation();
    recoverMissingModels();
    processor.bumpStatusVersion();
}

void Rig::stepPreset(int delta)
{
    library.rescan();

    if (library.size() == 0)
        return;

    const int current = library.indexOfFile(presetFile);
    const int next = current < 0 ? 0 : (current + delta + library.size()) % library.size();
    juce::String error;
    loadPresetFile(library.fileAt(next), error);
}

void Rig::selectPresetNumber(int number)
{
    library.rescan();
    const int index = library.indexOfNumber(number);
    juce::String error;

    if (index >= 0)
        loadPresetFile(library.fileAt(index), error);
}

void Rig::captureLive(int scene)
{
    auto& stored = preset.scenes[(size_t) scene];

    for (const auto& id : params::sceneParameterIds())
        stored.values[id] = livePlain(id);

    for (const auto& id : params::presetParameterIds())
        preset.values[id] = livePlain(id);

    auto& engine = processor.getEngine();
    preset.pedalboard = engine.getBoardLayout().toVar();

    for (auto kind : slotKinds)
        for (int i = 0; i < slotCount(kind); ++i)
            syncSlotFile(kind, i);
}

juce::File Rig::slotFileInEngine(SlotKind kind, int slot) const
{
    const auto status = processor.getEngine().getSlotStatus(kind, slot);
    return status.state == Engine::SlotStatus::State::loading ? status.pendingFile : status.file;
}

void Rig::syncSlotFile(SlotKind kind, int i)
{
    const auto file = slotFileInEngine(kind, i);
    auto& slot = preset.slotFile((int) kind, i);

    if (file.getFullPathName() != slot.path)
    {
        // Another file: its own ids, and its look guessed again.
        slot = { file == juce::File() ? juce::String() : file.getFullPathName(), {}, {}, {} };

        // A model from TONE3000: keep its ids, so the preset can download it again.
        if (const auto entry = tone3000Library.find(file))
            slot = { file.getFullPathName(), juce::String(entry->toneId), juce::String(entry->modelId), {} };
    }
}

GearLook Rig::getSlotLook(SlotKind kind, int slot) const
{
    const auto file = slotFileInEngine(kind, slot);
    const auto& stored = preset.slotFile((int) kind, slot);

    if (file != juce::File() && stored.path == file.getFullPathName())
        if (const auto chosen = gearLookFromText(stored.look, kind))
            return *chosen;

    return guessSlotLook(kind, slot);
}

bool Rig::hasSlotFile(SlotKind kind, int slot) const
{
    return slot >= 0 && slot < slotCount(kind) && slotFileInEngine(kind, slot) != juce::File();
}

GearLook Rig::guessSlotLook(SlotKind kind, int slot) const
{
    const auto file = slotFileInEngine(kind, slot);
    auto names = file.getFileNameWithoutExtension();
    bool withCab = false;

    if (const auto entry = tone3000Library.find(file))
    {
        names << " " << entry->toneTitle << " " << entry->modelName;
        withCab = entry->gear == t3k::Gear::ampCab;
    }

    return guessGearLook(kind, names, withCab);
}

bool Rig::isSlotLookChosen(SlotKind kind, int slot) const
{
    const auto file = slotFileInEngine(kind, slot);
    const auto& stored = preset.slotFile((int) kind, slot);
    return file != juce::File() && stored.path == file.getFullPathName() && gearLookFromText(stored.look, kind).has_value();
}

void Rig::setSlotLook(SlotKind kind, int slot, std::optional<GearLook> look)
{
    if (slot < 0 || slot >= slotCount(kind))
        return;

    syncSlotFile(kind, slot);
    preset.slotFile((int) kind, slot).look = look.has_value() ? gearLookToText(*look, kind) : juce::String();
    scenesEdited = true;
    processor.bumpStatusVersion();
}

bool Rig::save(juce::String& error)
{
    captureLive(getActiveScene());
    publishSceneTable();

    if (presetFile == juce::File())
        return saveAsNew(preset.name, error);

    library.rescan();

    if (preset.number < 0)
        preset.number = library.nextNumber();

    const bool ok = library.save(preset, presetFile, error);
    scenesEdited = scenesEdited && ! ok;
    processor.bumpStatusVersion();
    return ok;
}

bool Rig::saveAsNew(const juce::String& name, juce::String& error)
{
    captureLive(getActiveScene());
    publishSceneTable();
    library.rescan();

    preset.name = name.trim().isNotEmpty() ? name.trim() : juce::String("New Preset");
    preset.number = library.nextNumber();
    const auto file = library.fileForNewPreset(preset.name);

    if (! library.save(preset, file, error))
        return false;

    presetFile = file;
    scenesEdited = false;
    library.rescan();
    processor.bumpStatusVersion();
    return true;
}

bool Rig::isSceneModified() const
{
    const auto& scene = preset.scenes[(size_t) getActiveScene()];
    const auto& stored = scene.values;
    // Moving the expression pedal is playing, not editing the scene.
    const auto expressionTarget = processor.getExpressionPosition() >= 0.0f ? expressionTargetNow(getActiveScene()) : juce::String();

    for (const auto& id : params::sceneParameterIds())
    {
        if (expressionTarget.isNotEmpty() && id == expressionTarget)
            continue;

        const auto it = stored.find(id);
        const int index = processor.parameterIndex(id);

        if (it == stored.end() || index < 0)
            continue;

        auto* parameter = processor.parameterAt(index);

        if (std::abs(parameter->getValue() - parameter->convertTo0to1(it->second)) > valueTolerance)
            return true;
    }

    return false;
}

bool Rig::isLayoutModified() const
{
    return ! (processor.getEngine().getBoardLayout() == BoardLayout::fromVar(preset.pedalboard));
}

void Rig::setBoardLayout(const BoardLayout& layout)
{
    processor.getEngine().setBoardLayout(layout);
    publishSceneTable(); // the expression pedal's Auto target depends on the treadle pedals on the board
    updateLatencyCompensation();
    processor.bumpStatusVersion();
}

void Rig::updateLatencyCompensation()
{
    // A pedal with latency counts once some scene of the preset uses it, or it is on now.
    auto& engine = processor.getEngine();
    const auto& layout = engine.getBoardLayout();
    PedalMask mask;

    for (int u = 0; u < numPedalUnits; ++u)
    {
        const auto unit = PedalUnit::fromIndex(u);

        if (! layout.contains(unit) || engine.getPedalboard().getPedalLatency(unit) == 0)
            continue;

        const auto& onId = unitInfo(unit).onId;
        bool used = livePlain(onId) > 0.5f;

        for (const auto& scene : preset.scenes)
            if (const auto it = scene.values.find(onId); it != scene.values.end() && it->second > 0.5f)
                used = true;

        mask.set((size_t) u, used);
    }

    engine.setLatencyCompensated(mask);
    processor.updateLatency();
}

const BoardLayout& Rig::getBoardLayout() const
{
    return processor.getEngine().getBoardLayout();
}

bool Rig::slotsDiffer() const
{
    auto& engine = processor.getEngine();

    for (auto kind : slotKinds)
    {
        for (int i = 0; i < slotCount(kind); ++i)
        {
            const auto status = engine.getSlotStatus(kind, i);
            const auto file = status.state == Engine::SlotStatus::State::loading ? status.pendingFile : status.file;
            const auto& slot = preset.slotFile((int) kind, i);

            if ((file == juce::File() ? juce::String() : file.getFullPathName()) != slot.path)
                return true;
        }
    }

    return false;
}

bool Rig::isModified() const
{
    if (scenesEdited || isSceneModified() || slotsDiffer() || isLayoutModified())
        return true;

    for (const auto& [id, value] : preset.values)
    {
        const int index = processor.parameterIndex(id);

        if (index >= 0)
        {
            auto* parameter = processor.parameterAt(index);

            if (std::abs(parameter->getValue() - parameter->convertTo0to1(value)) > valueTolerance)
                return true;
        }
    }

    return false;
}

//==============================================================================
int Rig::getActiveScene() const
{
    return processor.getActiveScene();
}

void Rig::selectScene(int scene)
{
    applyScene(scene);
    processor.bumpStatusVersion();
}

void Rig::copyScene(int from, int to)
{
    if (from == to)
        return;

    // Copying the active scene copies what you hear, saved or not.
    if (from == getActiveScene())
        captureLive(from);

    const auto name = preset.scenes[(size_t) to].name;
    preset.scenes[(size_t) to] = preset.scenes[(size_t) from];
    preset.scenes[(size_t) to].name = name;
    scenesEdited = true;
    publishSceneTable();
    processor.bumpStatusVersion();
}

void Rig::moveScene(int from, int to)
{
    from = juce::jlimit(0, Preset::numScenes - 1, from);
    to = juce::jlimit(0, Preset::numScenes - 1, to);

    if (from == to)
        return;

    // Where the active scene ends up.
    const int active = getActiveScene();
    int newActive = active;

    if (active == from)
        newActive = to;
    else if (from < active && active <= to)
        --newActive;
    else if (to <= active && active < from)
        ++newActive;

    auto& scenes = preset.scenes;
    const auto moved = scenes[(size_t) from];

    if (from < to)
        std::move(scenes.begin() + from + 1, scenes.begin() + to + 1, scenes.begin() + from);
    else
        std::move_backward(scenes.begin() + to, scenes.begin() + from, scenes.begin() + from + 1);

    scenes[(size_t) to] = moved;
    scenesEdited = true;

    // The same sound stays on: only its number changes (no scene values are applied).
    publishSceneTable();
    processor.setSceneChangeFromMessageThread(newActive);
    setPlain(params::id::scene, (float) (newActive + 1));
    processor.bumpStatusVersion();
}

void Rig::renameScene(int scene, const juce::String& name)
{
    preset.scenes[(size_t) scene].name = name.trim().isNotEmpty() ? name.trim() : "Scene " + juce::String(scene + 1);
    scenesEdited = true;
    processor.bumpStatusVersion();
}

juce::String Rig::expressionTargetNow(int scene, bool liveSwitches) const
{
    const auto& stored = preset.scenes[(size_t) juce::jlimit(0, Preset::numScenes - 1, scene)];
    const auto& target = stored.expressionTarget;
    const auto isOn = [&](const juce::String& onId)
    {
        if (liveSwitches)
            return livePlain(onId) > 0.5f;

        const auto it = stored.values.find(onId);
        return it != stored.values.end() && it->second > 0.5f;
    };

    if (target == expressionNone)
        return {};

    if (target.isNotEmpty())
        return processor.parameterIndex(target) >= 0 ? target : juce::String();

    // Auto: the first treadle pedal on the board that is on.
    const auto& layout = processor.getEngine().getBoardLayout();

    for (auto zone : { PedalZone::pre, PedalZone::post })
    {
        for (auto u : layout.zone(zone))
        {
            const auto unit = PedalUnit::fromIndex(u);

            if (const auto* treadle = treadleParameter(unit.type); treadle != nullptr && isOn(unitInfo(unit).onId))
                return copyParameterId(treadle, unit.copy);
        }
    }

    return {};
}

void Rig::setExpressionTarget(int scene, const juce::String& parameterId)
{
    preset.scenes[(size_t) scene].expressionTarget = parameterId;
    scenesEdited = true;
    publishSceneTable();
    processor.bumpStatusVersion();
}

//==============================================================================
void Rig::setMidiSettings(const MidiSettings& settings)
{
    midiSettings = settings;
    publishMidi();
    saveGlobalSettings();
    processor.bumpStatusVersion();
}

void Rig::publishMidi()
{
    // This preset's mappings first; a global mapping on the same message is replaced in this preset.
    auto effective = midiSettings;
    effective.mappings = preset.midiMappings;

    for (const auto& global : midiSettings.mappings)
        if (std::none_of(preset.midiMappings.begin(), preset.midiMappings.end(), [&](const MidiMapping& m) { return m.source == global.source; }))
            effective.mappings.push_back(global);

    processor.publishMidiSettings(effective);
}

void Rig::storePresetMappings()
{
    if (presetFile.existsAsFile())
        PresetLibrary::writeMidiMappings(presetFile, preset.midiMappings);

    publishMidi();
    processor.bumpStatusVersion();
}

std::vector<Rig::ListedMapping> Rig::allMappings() const
{
    std::vector<ListedMapping> result;

    for (const auto& m : preset.midiMappings)
        result.push_back({ m, true });

    for (const auto& m : midiSettings.mappings)
        result.push_back({ m, false });

    return result;
}

bool Rig::isInPreset(const MidiMapping& mapping) const
{
    return std::find(preset.midiMappings.begin(), preset.midiMappings.end(), mapping) != preset.midiMappings.end();
}

void Rig::updateMapping(const MidiMapping& old, const std::optional<MidiMapping>& updated)
{
    if (const auto it = std::find(preset.midiMappings.begin(), preset.midiMappings.end(), old); it != preset.midiMappings.end())
    {
        if (updated)
            *it = *updated;
        else
            preset.midiMappings.erase(it);

        storePresetMappings();
        return;
    }

    auto settings = midiSettings;

    if (const auto it = std::find(settings.mappings.begin(), settings.mappings.end(), old); it != settings.mappings.end())
    {
        if (updated)
            *it = *updated;
        else
            settings.mappings.erase(it);

        setMidiSettings(settings);
    }
}

void Rig::setMappingInPreset(const MidiMapping& mapping, bool inPreset)
{
    if (isInPreset(mapping) == inPreset)
        return;

    updateMapping(mapping, std::nullopt);

    if (inPreset)
    {
        preset.midiMappings.push_back(mapping);
        storePresetMappings();
    }
    else
    {
        auto settings = midiSettings;
        std::erase_if(settings.mappings, [&](const MidiMapping& m) { return m.source == mapping.source || m.target == mapping.target; });
        settings.mappings.push_back(mapping);
        setMidiSettings(settings);
    }
}

int Rig::copyMappingsTo(const juce::Array<juce::File>& presetFiles)
{
    int written = 0;

    for (const auto& file : presetFiles)
        if (file != presetFile && PresetLibrary::writeMidiMappings(file, preset.midiMappings))
            ++written;

    return written;
}

void Rig::addLearnedMapping(const MidiTarget& target, const MidiEvent& event)
{
    const auto source = MidiSource::fromEvent(event, true);

    if (! source)
        return;

    bool parameterIsSwitch = false;

    if (target.kind == MidiTarget::Kind::parameter)
    {
        const int index = processor.parameterIndex(target.parameterId);
        auto* parameter = index >= 0 ? processor.parameterAt(index) : nullptr;
        parameterIsSwitch = dynamic_cast<juce::AudioParameterBool*>(parameter) != nullptr
                         || dynamic_cast<juce::AudioParameterChoice*>(parameter) != nullptr;
    }

    MidiMapping mapping;
    mapping.source = *source;
    mapping.target = target;
    mapping.mode = defaultModeFor(target, event, parameterIsSwitch);

    // One control per message and one message per control: remove what the new mapping replaces.
    // A preset mapping replaces, in this preset only, a global one on the same message.
    auto settings = midiSettings;
    // Knobs and switches of the sound go into the preset; setup controls (rig scope) stay global.
    const bool intoPreset = learnsIntoPreset(target) && params::scopeOf(target.parameterId) != params::Scope::rig;
    std::erase_if(settings.mappings, [&](const MidiMapping& m) { return m.target == target || (! intoPreset && m.source == *source); });
    std::erase_if(preset.midiMappings, [&](const MidiMapping& m) { return m.target == target || m.source == *source; });

    if (intoPreset)
        preset.midiMappings.push_back(mapping);
    else
        settings.mappings.push_back(mapping);

    storePresetMappings();
    setMidiSettings(settings);
}

void Rig::removeMappings(const MidiTarget& target)
{
    std::erase_if(preset.midiMappings, [&](const MidiMapping& m) { return m.target == target; });
    storePresetMappings();

    auto settings = midiSettings;
    std::erase_if(settings.mappings, [&](const MidiMapping& m) { return m.target == target; });
    setMidiSettings(settings);
}

std::vector<MidiMapping> Rig::mappingsFor(const MidiTarget& target) const
{
    std::vector<MidiMapping> result;

    for (const auto& listed : allMappings())
        if (listed.mapping.target == target)
            result.push_back(listed.mapping);

    return result;
}

void Rig::loadGlobalSettings()
{
    const auto file = settingsFile();

    if (! file.existsAsFile())
        return;

    const auto root = juce::JSON::parse(file.loadFileAsString());
    midiSettings = MidiSettings::fromVar(root.getProperty("midi", {}));
}

void Rig::saveGlobalSettings() const
{
    auto root = std::make_unique<juce::DynamicObject>();
    root->setProperty("midi", midiSettings.toVar());

    const auto file = settingsFile();
    file.getParentDirectory().createDirectory();
    file.replaceWithText(juce::JSON::toString(juce::var(root.release())));
}

t3k::Service& Rig::getTone3000()
{
    if (tone3000 == nullptr)
        tone3000 = std::make_unique<juce::SharedResourcePointer<t3k::Service>>();

    return **tone3000;
}

Rig::Recovery Rig::getRecovery(SlotKind kind, int slot) const
{
    return kind == SlotKind::amp ? ampRecovery[(size_t) slot] : kind == SlotKind::cab ? cabRecovery[(size_t) slot] : kind == SlotKind::pedal ? captureRecovery[(size_t) slot] : spaceRecovery[(size_t) slot];
}

std::optional<juce::File> Rig::findInLibrary(const SlotFile& slot) const
{
    const int toneId = slot.toneId.getIntValue(), modelId = slot.modelId.getIntValue();
    return modelId > 0 ? tone3000Library.findModel(toneId, modelId) : tone3000Library.findModel(toneId, slot.modelName);
}

void Rig::resolveSlotFiles()
{
    // Slots that name a TONE3000 model: its file in the library, wherever this computer keeps it.
    // Factory presets (and presets from another computer) carry only the ids, or a path from elsewhere.
    for (auto kind : slotKinds)
    {
        for (int i = 0; i < slotCount(kind); ++i)
        {
            auto& slot = preset.slotFile((int) kind, i);
            const int toneId = slot.toneId.getIntValue();
            const int modelId = slot.modelId.getIntValue();

            if (toneId <= 0 || (modelId <= 0 && slot.modelName.isEmpty()))
                continue;

            if (juce::File::isAbsolutePath(slot.path) && juce::File(slot.path).existsAsFile())
                continue;

            if (const auto local = findInLibrary(slot))
            {
                slot.path = local->getFullPathName();
                continue;
            }

            // Not here yet: a path in the library that does not exist, so the slot shows as missing and downloads.
            if (! juce::File::isAbsolutePath(slot.path))
                slot.path = tone3000Library.getRoot().getChildFile(juce::String(toneId) + " (not downloaded yet)")
                                .getChildFile(modelId > 0 ? juce::String(modelId) : t3k::Library::sanitise(slot.modelName)).getFullPathName();
        }
    }
}

void Rig::recoverMissingModels()
{
    // Anything still running belongs to the previous preset.
    ++*recoveryGeneration;
    ampRecovery = {};
    cabRecovery = {};
    captureRecovery = {};
    spaceRecovery = {};
    recoveryChanged = true;

    auto& engine = processor.getEngine();

    for (auto kind : slotKinds)
    {
        for (int i = 0; i < slotCount(kind); ++i)
        {
            const auto status = engine.getSlotStatus(kind, i);
            const auto& stored = preset.slotFile((int) kind, i);
            const int toneId = stored.toneId.getIntValue();
            const int modelId = stored.modelId.getIntValue();

            if (status.state != Engine::SlotStatus::State::missing || toneId <= 0 || (modelId <= 0 && stored.modelName.isEmpty()))
                continue;

            auto& recovery = recoveryFor(kind, i);

            // Moved inside the library (its folder was renamed): no download needed.
            if (const auto local = findInLibrary(stored))
            {
                engine.requestLoad(kind, i, *local);
                preset.slotFile((int) kind, i).path = local->getFullPathName(); // the same model: not a change to save
                continue;
            }

            recovery = { Recovery::State::downloading, toneId, "Downloading from TONE3000..." };
            std::weak_ptr<int> token(recoveryGeneration);
            const int expected = *recoveryGeneration;

            getTone3000().recover(toneId, modelId, stored.modelName, [this, token, expected, kind, i, toneId](t3k::Result<t3k::Service::Fetched> result)
            {
                if (const auto alive = token.lock(); alive == nullptr || *alive != expected)
                    return;

                auto& r = recoveryFor(kind, i);
                recoveryChanged = true;

                if (result.ok())
                {
                    r = {};
                    processor.getEngine().requestLoad(kind, i, result.value->file);
                    preset.slotFile((int) kind, i).path = result.value->file.getFullPathName(); // the same model: not a change to save
                    return;
                }

                const bool gone = result.error.status == 403 || result.error.status == 404;
                r = { gone ? Recovery::State::needsReplacement : Recovery::State::failed, toneId, result.error.message };
            });
        }
    }
}

bool Rig::needsSetup() const
{
    for (const auto& amp : preset.amps)
        if (! amp.isEmpty())
            return false;

    for (int i = 0; i < Preset::numSlots; ++i)
        if (processor.getEngine().getSlotStatus(SlotKind::amp, i).state != Engine::SlotStatus::State::empty)
            return false;

    return true;
}

//==============================================================================
bool Rig::update()
{
    updateLatencyCompensation();
    const bool modified = isModified();
    const int scene = getActiveScene();
    const bool changed = modified != lastModified || scene != lastScene || recoveryChanged;
    recoveryChanged = false;
    lastModified = modified;
    lastScene = scene;
    return changed;
}

juce::ValueTree Rig::toState() const
{
    juce::ValueTree state(stateType);
    state.setProperty(presetJsonProperty, preset.toJson(), nullptr);
    state.setProperty(presetFileProperty, presetFile.getFullPathName(), nullptr);
    state.setProperty(liveLayoutProperty, juce::JSON::toString(getBoardLayout().toVar(), true), nullptr);
    return state;
}

void Rig::fromState(const juce::ValueTree& state)
{
    if (! state.isValid())
        return; // an older project: keep the current preset

    const auto parsed = Preset::fromJson(state.getProperty(presetJsonProperty).toString());

    if (! parsed.preset)
        return;

    preset = *parsed.preset;
    importPresetFiles(preset); // as the slots of the project are (PluginProcessor::setStateInformation)
    const auto path = state.getProperty(presetFileProperty).toString();
    presetFile = juce::File::isAbsolutePath(path) ? juce::File(path) : juce::File();

    // The live parameter values, the slot files and the pedal layout (saved or not) come from the project itself.
    publishSceneTable();
    const auto layout = state.getProperty(liveLayoutProperty).toString();
    processor.getEngine().setBoardLayout(BoardLayout::fromVar(layout.isNotEmpty() ? juce::JSON::parse(layout) : preset.pedalboard));
    processor.bumpStatusVersion();
}

} // namespace dsg
