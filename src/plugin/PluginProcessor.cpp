#include "plugin/PluginProcessor.h"

#include "DsgIdentity.h"
#include "plugin/Parameters.h"
#include "plugin/PluginEditor.h"
#include "plugin/Rig.h"
#include "engine/ImportedFiles.h"
#include "engine/PedalCatalog.h"

#include <algorithm>
#include <bit>
#include <cmath>

namespace dsg
{

namespace
{
const juce::Identifier stateVersionProperty { "stateVersion" };
const juce::Identifier drumsStateType { "Drums" };
const juce::Identifier drumsJsonProperty { "json" };
const juce::Identifier fretMapStateType { "FretMap" };
constexpr int updateHz = 50;
} // namespace

PluginProcessor::PluginProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      parameters(*this, nullptr, "DsGuitarGear", params::createLayout()) // the state's tag in saved projects: never rename
{
    for (auto& value : lastControllerValue)
        value.store(-1, std::memory_order_relaxed);

    for (auto* parameter : juce::AudioProcessor::getParameters())
    {
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*>(parameter))
        {
            indexById[ranged->getParameterID()] = (int) allParameters.size();
            allParameters.push_back(ranged);
            rawValues.push_back(parameters.getRawParameterValue(ranged->getParameterID()));
        }
    }

    const auto find = [this](const juce::String& id)
    {
        const int index = parameterIndex(id);
        jassert(index >= 0);
        return index;
    };

    namespace id = params::id;
    idx = { find(id::inputChannel), find(id::inputGain), find(id::calibrationOn), find(id::calibrationInputDbu),
            find(id::gateOn), find(id::gateThreshold), find(id::gateRelease), find(id::gateHysteresis),
            find(id::ampSlot), find(id::ampGain), find(id::ampBass), find(id::ampMiddle), find(id::ampTreble),
            find(id::ampLevel), find(id::ampNormalise),
            find(id::cabSlot), find(id::cabOn), find(id::cabHighPass), find(id::cabLowPass), find(id::cabLevel),
            find(id::outputVolume), find(id::scene), find(id::tunerOn), find(id::tunerMute), find(id::ampOn) };

    for (int u = 0; u < numPedalUnits; ++u)
    {
        const auto t = (size_t) u;
        pedalOnIndex[t] = -1;
        pedalParameterCount[t] = 0;

        if (! unitExists(PedalUnit::fromIndex(u)))
            continue;

        const auto& info = unitInfo(PedalUnit::fromIndex(u));
        pedalOnIndex[t] = find(info.onId);
        pedalParameterCount[t] = info.parameterIds.size();
        jassert(info.parameterIds.size() <= Pedal::maxParameters);

        for (int k = 0; k < info.parameterIds.size(); ++k)
            pedalParameterIndex[t][(size_t) k] = find(info.parameterIds[k]);
    }

    tempoIndex = find(id::tempo);
    metronomeOnIndex = find(id::metronomeOn);
    metronomeLevelIndex = find(id::metronomeLevel);
    metronomeAccentIndex = find(id::metronomeAccent);
    tempoFollowsHostIndex = find(id::tempoFollowsHost);
    drumsOnIndex = find(id::drumsOn);
    drumsLevelIndex = find(id::drumsLevel);
    for (int copy = 0; copy < maxPedalCopies; ++copy)
    {
        tappedDelays[(size_t) (2 * copy)] = { find(copyParameterId("delay_time", copy)), find(copyParameterId("delay_sync", copy)) };
        tappedDelays[(size_t) (2 * copy + 1)] = { find(copyParameterId("tape_time", copy)), find(copyParameterId("tape_sync", copy)) };
    }

    overrides.resize(numParameters());

    // NAM registers its architectures at static-initialisation time; if linking dropped
    // them, every capture would fail to load. Catch that build problem early.
    jassert(namArchitecturesRegistered());

    drums = std::make_unique<DrumSession>(Rig::supportFolder().getChildFile("DrumPatterns.json"), [this](const DrumPattern& pattern)
    {
        // Only the newest matters: it waits here while the queue is full (the host stopped the audio).
        waitingDrumPattern = pattern;
        pushWaitingTables();
    });

    fretMap = std::make_unique<FretMapSession>(Rig::supportFolder().getChildFile("FretMap.json"));
    fretMapAudio.setLevelDb(fretMap->getState().levelDb);

    rig = std::make_unique<Rig>(*this);
    rig->initialiseForNewInstance();
    setDrumKit(drums->getKitFolder(), false); // the kit chosen last

    startTimerHz(updateHz);
}

PluginProcessor::~PluginProcessor()
{
    stopTimer();

    if (drumKitTicket != nullptr)
        drumKitTicket->cancelled.store(true);
    rig.reset();

    // Audio has stopped: free anything still in the hand-over queues.
    while (auto table = sceneTablesIn.pop())
        delete *table;

    while (auto table = sceneTablesOut.pop())
        delete *table;

    while (auto table = midiTablesIn.pop())
        delete *table;

    while (auto table = midiTablesOut.pop())
        delete *table;
}

const juce::String PluginProcessor::getName() const
{
    return juce::CharPointer_UTF8(identity::pluginName);
}

int PluginProcessor::parameterIndex(const juce::String& id) const
{
    const auto it = indexById.find(id);
    return it != indexById.end() ? it->second : -1;
}

int PluginProcessor::getActiveScene() const noexcept
{
    return juce::jlimit(0, params::numScenes - 1, juce::roundToInt(rawValues[(size_t) idx.scene]->load()) - 1);
}

//==============================================================================
void PluginProcessor::publishSceneTable(std::unique_ptr<SceneTable> table)
{
    // Only the newest table matters: if the queue is full (the host stopped the audio), it waits
    // here and goes in as soon as the audio thread has taken the older ones.
    waitingSceneTable = std::move(table);
    pushWaitingTables();
}

void PluginProcessor::pushWaitingTables()
{
    while (auto old = sceneTablesOut.pop())
        delete *old;

    while (auto old = midiTablesOut.pop())
        delete *old;

    if (waitingSceneTable != nullptr && sceneTablesIn.push(waitingSceneTable.get()))
        waitingSceneTable.release();

    if (waitingMidiTable != nullptr && midiTablesIn.push(waitingMidiTable.get()))
        waitingMidiTable.release();

    if (waitingDrumPattern && drumPatternsIn.push(*waitingDrumPattern))
        waitingDrumPattern.reset();

    if (waitingDrumKit && drumKitsIn.push(*waitingDrumKit))
        waitingDrumKit.reset();
}

void PluginProcessor::publishMidiSettings(const MidiSettings& settings)
{
    auto table = std::make_unique<MidiRouter::Table>(MidiRouter::compile(
        settings,
        [this](const juce::String& id) { return parameterIndex(id); },
        [this](const juce::String& id)
        {
            const int index = parameterIndex(id);
            return index >= 0
                && (dynamic_cast<juce::AudioParameterBool*>(parameterAt(index)) != nullptr
                    || dynamic_cast<juce::AudioParameterChoice*>(parameterAt(index)) != nullptr
                    || dynamic_cast<juce::AudioParameterInt*>(parameterAt(index)) != nullptr);
        }));

    // As with scene tables: only the newest matters, and it waits here while the queue is full.
    waitingMidiTable = std::move(table);
    pushWaitingTables();
}

void PluginProcessor::startMidiLearn(const MidiTarget& target)
{
    learnTarget = target;
    bool continuous = target.kind == MidiTarget::Kind::expression;

    if (target.kind == MidiTarget::Kind::parameter)
        if (const int index = parameterIndex(target.parameterId); index >= 0)
            continuous = dynamic_cast<juce::AudioParameterFloat*>(parameterAt(index)) != nullptr;

    while (learnedEvents.pop())
    {
    }

    learnContinuous.store(continuous, std::memory_order_relaxed);
    learnRestart.store(true, std::memory_order_relaxed);
    learning.store(true, std::memory_order_release);
}

//==============================================================================
void PluginProcessor::prepareToPlay(double sampleRate, int maximumExpectedSamplesPerBlock)
{
    // Everything the audio thread needs is allocated here.
    currentSampleRate = sampleRate;
    preparedBlockSize = juce::jmax(16, maximumExpectedSamplesPerBlock);
    updateAmpOversampling();
    engine.prepare(sampleRate, preparedBlockSize);
    limiter.prepare(sampleRate);
    metronome.prepare(sampleRate);
    drumMachine.prepare(sampleRate);
    fretMapAudio.prepare(sampleRate);
    loadMeasurer.reset(sampleRate, preparedBlockSize);
    samplePosition = 0;
    setLatencySamples(engine.getLatencySamples());
}

void PluginProcessor::releaseResources()
{
}

bool PluginProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto mono = juce::AudioChannelSet::mono();
    const auto stereo = juce::AudioChannelSet::stereo();
    const auto in = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();

    if (in != mono && in != stereo)
        return false;

    if (out != mono && out != stereo)
        return false;

    // Supported: mono -> mono, mono -> stereo, stereo -> stereo.
    return ! (in == stereo && out == mono);
}

//==============================================================================
float PluginProcessor::value(int index) const noexcept
{
    float overridden = 0.0f;
    return overrides.get(index, overridden) ? overridden : rawValues[(size_t) index]->load(std::memory_order_relaxed);
}

Engine::Settings PluginProcessor::readSettings() const noexcept
{
    const auto on = [this](int index) { return value(index) > 0.5f; };

    Engine::Settings s;
    s.inputGainDb = value(idx.inputGain);

    s.gate.enabled = on(idx.gateOn);
    s.gate.thresholdDb = value(idx.gateThreshold);
    s.gate.releaseMs = value(idx.gateRelease);
    s.gate.hysteresisDb = value(idx.gateHysteresis);

    s.amp.activeSlot = juce::roundToInt(value(idx.ampSlot));
    s.amp.gainDb = value(idx.ampGain);
    s.amp.bass = value(idx.ampBass);
    s.amp.middle = value(idx.ampMiddle);
    s.amp.treble = value(idx.ampTreble);
    s.amp.levelDb = value(idx.ampLevel);
    s.ampOn = on(idx.ampOn);
    s.amp.normalise = on(idx.ampNormalise);
    s.amp.calibrate = on(idx.calibrationOn);
    s.amp.interfaceInputDbu = value(idx.calibrationInputDbu);

    s.cab.activeSlot = juce::roundToInt(value(idx.cabSlot));
    s.cab.enabled = on(idx.cabOn);
    s.cab.highPassHz = value(idx.cabHighPass);
    s.cab.lowPassHz = value(idx.cabLowPass);
    s.cab.levelDb = value(idx.cabLevel);

    for (size_t t = 0; t < (size_t) numPedalUnits; ++t)
    {
        if (pedalOnIndex[t] < 0)
            continue; // a copy this pedal type does not have

        s.pedals.on[t] = on(pedalOnIndex[t]);

        for (int k = 0; k < pedalParameterCount[t]; ++k)
            s.pedals.values[t][(size_t) k] = value(pedalParameterIndex[t][(size_t) k]);
    }

    const double host = hostBpm.load(std::memory_order_relaxed);
    s.tempoBpm = host > 0.0 && on(tempoFollowsHostIndex) ? host : (double) value(tempoIndex);
    s.outputVolumeDb = value(idx.outputVolume);
    s.muted = on(idx.tunerOn) && on(idx.tunerMute);
    return s;
}

bool PluginProcessor::isTempoFromHost() const noexcept
{
    return hostBpm.load(std::memory_order_relaxed) > 0.0 && rawValues[(size_t) tempoFollowsHostIndex]->load() > 0.5f;
}

double PluginProcessor::getEffectiveTempo() const noexcept
{
    // Message thread: reads the parameters directly (the overrides belong to the audio thread).
    const double host = hostBpm.load(std::memory_order_relaxed);

    if (host > 0.0 && rawValues[(size_t) tempoFollowsHostIndex]->load() > 0.5f)
        return host;

    return rawValues[(size_t) tempoIndex]->load();
}

void PluginProcessor::applyTappedTempoFromAudioThread(double bpm) noexcept
{
    const auto normalisedFor = [this](int index, float plain) { return parameterAt(index)->convertTo0to1(plain); };
    setFromAudioThread(tempoIndex, normalisedFor(tempoIndex, (float) bpm));

    // Delays on Free time take the tapped quarter note too.
    const float quarterMs = (float) (60000.0 / bpm);

    for (const auto& delay : tappedDelays)
        if (juce::roundToInt(value(delay.syncIndex)) == 0)
            setFromAudioThread(delay.timeIndex, normalisedFor(delay.timeIndex, quarterMs));
}

void PluginProcessor::tapTempo()
{
    const auto bpm = messageTap.tap(juce::Time::getMillisecondCounterHiRes() * 0.001);

    if (! bpm)
        return;

    const auto set = [this](int index, float plain)
    {
        auto* parameter = parameterAt(index);
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost(parameter->convertTo0to1(plain));
        parameter->endChangeGesture();
    };

    set(tempoIndex, (float) *bpm);
    const float quarterMs = (float) (60000.0 / *bpm);

    for (const auto& delay : tappedDelays)
        if (juce::roundToInt(rawValues[(size_t) delay.syncIndex]->load()) == 0)
            set(delay.timeIndex, quarterMs);
}

void PluginProcessor::setFromAudioThread(int index, float normalised) noexcept
{
    normalised = juce::jlimit(0.0f, 1.0f, normalised);
    overrides.set(index, allParameters[(size_t) index]->convertFrom0to1(normalised), normalised);
}

void PluginProcessor::switchSceneFromAudioThread(int scene) noexcept
{
    scene = juce::jlimit(0, params::numScenes - 1, scene);
    audioScene = scene;

    // Every scene value takes effect on this block; the message thread then updates the parameters.
    if (const auto* table = audioSceneTable.get())
        for (int k = 0; k < table->numParameters; ++k)
            overrides.set(table->parameterIndex[(size_t) k], table->plain[(size_t) scene][(size_t) k],
                          table->normalised[(size_t) scene][(size_t) k]);

    const float sceneValue = (float) (scene + 1);
    overrides.set(idx.scene, sceneValue, allParameters[(size_t) idx.scene]->convertTo0to1(sceneValue));

    // The treadle has not moved: the new scene's expression target follows it (not its stored value).
    if (const auto* table = audioSceneTable.get())
        if (const float position = expressionPosition.load(std::memory_order_relaxed); position >= 0.0f)
            if (const int target = expressionTargetFor(*table, scene); target >= 0)
                setFromAudioThread(target, position);
}

int PluginProcessor::expressionTargetFor(const SceneTable& table, int scene) const noexcept
{
    const int target = table.expressionIndex[(size_t) scene];

    if (target != SceneTable::autoExpression)
        return target;

    // Auto: the first treadle pedal on the board that is on now (scene values and footswitches included).
    for (int k = 0; k < table.numTreadles; ++k)
        if (table.treadleOnIndex[(size_t) k] >= 0 && value(table.treadleOnIndex[(size_t) k]) > 0.5f)
            return table.treadleTargetIndex[(size_t) k];

    return -1;
}

void PluginProcessor::handleAction(const MidiRouter::Action& action) noexcept
{
    using Type = MidiRouter::Action::Type;

    switch (action.type)
    {
        case Type::selectScene: switchSceneFromAudioThread(action.index); break;
        case Type::nextScene: switchSceneFromAudioThread((audioScene + 1) % params::numScenes); break;
        case Type::previousScene: switchSceneFromAudioThread((audioScene + params::numScenes - 1) % params::numScenes); break;

        case Type::nextPreset:
        case Type::previousPreset:
        case Type::selectPreset:
            messageActions.push(action); // loads files: the message thread does it
            break;

        case Type::setParameter: setFromAudioThread(action.index, action.value); break;

        case Type::toggleParameter:
        {
            const auto* parameter = allParameters[(size_t) action.index];
            const float normalised = parameter->convertTo0to1(value(action.index));
            setFromAudioThread(action.index, normalised > 0.5f ? 0.0f : 1.0f);
            break;
        }

        case Type::setExpression:
            expressionPosition.store(action.value, std::memory_order_relaxed);

            if (audioSceneTable != nullptr)
                if (const int target = expressionTargetFor(*audioSceneTable, audioScene); target >= 0)
                    setFromAudioThread(target, action.value);
            break;

        case Type::toggleTuner: setFromAudioThread(idx.tunerOn, value(idx.tunerOn) > 0.5f ? 0.0f : 1.0f); break;
        case Type::setTuner: setFromAudioThread(idx.tunerOn, action.value); break;

        case Type::tapTempo:
            if (const auto bpm = audioTap.tap((double) samplePosition / currentSampleRate))
                applyTappedTempoFromAudioThread(*bpm);
            break;

        case Type::looper:
            engine.getPedalboard().looperCommand((LooperCommand) action.index);
            break;

        case Type::drums:
            if ((DrumCommand) action.index == DrumCommand::fill)
                drumMachine.requestFill();
            else
                setFromAudioThread(drumsOnIndex, value(drumsOnIndex) > 0.5f ? 0.0f : 1.0f);
            break;
    }
}

void PluginProcessor::handleMidi(const juce::MidiBuffer& midi) noexcept
{
    const double blockStartMs = 1000.0 * (double) samplePosition / currentSampleRate;

    for (const auto metadata : midi)
    {
        const auto event = MidiEvent::fromMessage(metadata.getMessage(), samplePosition + metadata.samplePosition);
        midiMonitor.push(event);

        if (event.type == MidiEvent::Type::controlChange)
            lastControllerValue[event.number].store((std::int16_t) event.value, std::memory_order_relaxed);

        // While learning, the first usable message becomes the mapping and does nothing else.
        if (learning.load(std::memory_order_acquire) && MidiSource::fromEvent(event).has_value()
            && event.type != MidiEvent::Type::noteOff)
        {
            if (learnContinuous.load(std::memory_order_relaxed))
            {
                // A pedal or knob: wait for a CC that has sent three different values. A footswitch only ever
                // sends two (down and up), however often it is pressed, so it is never taken for the pedal.
                if (learnRestart.exchange(false, std::memory_order_relaxed))
                    learnSeen = {};

                if (event.type != MidiEvent::Type::controlChange)
                    continue;

                auto& seen = learnSeen[event.number];
                seen[(size_t) (event.value >> 6) & 1u] |= std::uint64_t { 1 } << (event.value & 63u);

                if (std::popcount(seen[0]) + std::popcount(seen[1]) < 3)
                    continue;
            }

            learnedEvents.push(event);
            learning.store(false, std::memory_order_release);
            continue;
        }

        router.process(event, blockStartMs + 1000.0 * metadata.samplePosition / currentSampleRate,
                       [this](const MidiRouter::Action& action) { handleAction(action); });
    }
}

void PluginProcessor::storePeak(std::atomic<float>& target, float blockPeak) noexcept
{
    // Keep the highest value until the UI takes it. A lost update only affects a meter.
    if (blockPeak > target.load(std::memory_order_relaxed))
        target.store(blockPeak, std::memory_order_relaxed);
}

void PluginProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const juce::AudioProcessLoadMeasurer::ScopedTimer cpuTimer(loadMeasurer, buffer.getNumSamples());

    const int numSamples = buffer.getNumSamples();
    const int numInputs = getTotalNumInputChannels();
    const int numOutputs = getTotalNumOutputChannels();

    // New scene tables and MIDI mappings from the message thread; old ones go back to be freed there.
    while (auto table = sceneTablesIn.pop())
    {
        if (audioSceneTable != nullptr && ! sceneTablesOut.push(audioSceneTable.get()))
        {
            sceneTablesOut.push(*table); // nowhere to return the old one: keep it, drop the new one
            break;
        }

        audioSceneTable.release();
        audioSceneTable.reset(*table);
    }

    while (auto table = midiTablesIn.pop())
    {
        router.setTable(**table);
        midiTablesOut.push(*table); // never fails in practice: the message thread empties it before publishing
    }

    while (auto command = looperCommands.pop())
        engine.getPedalboard().looperCommand(*command);

    while (auto pattern = drumPatternsIn.pop())
        drumMachine.setPattern(*pattern);

    // A recorded kit (or none): it may have to wait a block while older kits fade out.
    while (auto kit = drumKitsIn.pop())
        pendingDrumKit = *kit;

    if (pendingDrumKit && drumMachine.setSampledKit(*pendingDrumKit))
        pendingDrumKit.reset();

    // The scene parameter changed without us (host automation, REAPER's Learn): switch now.
    if (! overrides.isActive(idx.scene))
    {
        const int requested = juce::jlimit(0, params::numScenes - 1, juce::roundToInt(rawValues[(size_t) idx.scene]->load()) - 1);

        if (requested != audioScene)
        {
            if (requested == expectedScene.load(std::memory_order_acquire))
                audioScene = requested; // the message thread already applied this scene's values
            else
                switchSceneFromAudioThread(requested);
        }
    }

    // The host's tempo, when it gives one (REAPER always does; the standalone does not), and its beat while it plays.
    double bpm = 0.0;
    Metronome::Transport transport;

    if (auto* head = getPlayHead())
    {
        if (const auto position = head->getPosition())
        {
            if (const auto hostTempo = position->getBpm())
                bpm = *hostTempo;

            if (position->getIsPlaying())
            {
                if (const auto ppq = position->getPpqPosition())
                    transport.ppq = *ppq;

                if (const auto barStart = position->getPpqPositionOfLastBarStart())
                    transport.lastBarPpq = *barStart;
            }
        }
    }

    hostBpm.store(bpm, std::memory_order_relaxed);

    handleMidi(midi);
    midi.clear();

    // After MIDI: a footswitch's fill counts from this block.
    while (auto command = drumCommands.pop())
    {
        if (command->type == DrumUiCommand::Type::fill)
            drumMachine.requestFill();
        else
            drumMachine.audition(command->voice, command->hit);
    }
    samplePosition += numSamples;

    if (numSamples == 0 || numOutputs == 0 || preparedBlockSize == 0)
    {
        buffer.clear();
        return;
    }

    // Input: the chosen channel becomes the mono guitar signal in channel 0.
    if (numInputs == 0)
    {
        buffer.clear();
    }
    else if (numInputs >= 2)
    {
        switch ((params::InputChannel) juce::roundToInt(value(idx.inputChannel)))
        {
            case params::InputChannel::first:
                break;

            case params::InputChannel::second:
                buffer.copyFrom(0, 0, buffer, 1, 0, numSamples);
                break;

            case params::InputChannel::both:
                buffer.addFrom(0, 0, buffer, 1, 0, numSamples);
                buffer.applyGain(0, 0, numSamples, 0.5f);
                break;
        }
    }

    float* guitar = buffer.getWritePointer(0);
    float* right = numOutputs >= 2 && buffer.getNumChannels() >= 2 ? buffer.getWritePointer(1) : nullptr;

    // Invalid input (NaN or infinity from the host) would poison every filter: silence it.
    if (! std::all_of(guitar, guitar + numSamples, [](float s) { return std::isfinite(s); }))
    {
        std::fill(guitar, guitar + numSamples, 0.0f);
        outputFault.store(true, std::memory_order_relaxed);
    }

    storePeak(inputPeak, buffer.getMagnitude(0, 0, numSamples));

    // The mono chain, in chunks no larger than prepared (hosts may send bigger blocks).
    const auto settings = readSettings();

    for (int offset = 0; offset < numSamples; offset += preparedBlockSize)
    {
        const int n = juce::jmin(preparedBlockSize, numSamples - offset);

        if (right != nullptr)
            engine.process(guitar + offset, right + offset, n, settings);
        else
            engine.process(guitar + offset, n, settings); // mono output: both sides mixed
    }

    // The metronome: on top of everything, before the limiter. Host beats while it plays, its own otherwise.
    const bool metronomeOn = value(metronomeOnIndex) > 0.5f;

    if (metronomeOn && ! metronomeWasOn)
        metronome.restart();

    metronomeWasOn = metronomeOn;

    if (metronomeOn)
    {
        transport.bpm = settings.tempoBpm;

        if (! (transport.ppq && value(tempoFollowsHostIndex) > 0.5f))
            transport.ppq.reset(); // not following the host: our own beat

        const int accentChoice = juce::roundToInt(value(metronomeAccentIndex)); // 0 = none, then every 2 to 7 beats
        metronome.process(guitar, right, numSamples, transport, accentChoice == 0 ? 0 : accentChoice + 1,
                          juce::Decibels::decibelsToGain(value(metronomeLevelIndex), -60.0f));
    }

    // The drums: like the metronome, on top of everything before the limiter, on the same beat.
    {
        Metronome::Transport drumTransport = transport;
        drumTransport.bpm = settings.tempoBpm;

        if (! (drumTransport.ppq && value(tempoFollowsHostIndex) > 0.5f))
            drumTransport.ppq.reset(); // not following the host: our own bars

        drumMachine.process(guitar, right, numSamples, value(drumsOnIndex) > 0.5f, drumTransport,
                            juce::Decibels::decibelsToGain(value(drumsLevelIndex), -60.0f));
    }

    // The FretMap page's notes, on the same beat: the metronome's clicks, or the drums' beats.
    {
        const int beatOffset = metronomeOn ? metronome.getLastClickOffset() : value(drumsOnIndex) > 0.5f ? drumMachine.getLastBeatOffset() : -1;
        fretMapAudio.process(guitar, right, numSamples, beatOffset, settings.tempoBpm);
    }

    // Kits no hit uses any more go back to the message thread, which frees them.
    if (unreturnedDrumKit && drumKitsOut.push(*unreturnedDrumKit))
        unreturnedDrumKit.reset();

    while (! unreturnedDrumKit)
    {
        const auto* retired = drumMachine.takeRetiredKit();

        if (retired == nullptr)
            break;

        if (! drumKitsOut.push(retired))
            unreturnedDrumKit = retired;
    }

    // Stereo in the first two outputs; anything beyond is silent.
    for (int channel = 2; channel < buffer.getNumChannels(); ++channel)
        buffer.clear(channel, 0, numSamples);

    limiter.process(buffer.getArrayOfWritePointers(), numOutputs, numSamples);
    limiterReduction.store(limiter.getGainReductionDb(), std::memory_order_relaxed);

    bool fault = false;

    for (int channel = 0; channel < numOutputs; ++channel)
        fault = outputGuard.process(buffer.getWritePointer(channel), numSamples) || fault;

    if (fault)
    {
        // A stage produced invalid audio: silence the block and restart the filters.
        buffer.clear();
        engine.resetAfterFault();
        outputFault.store(true, std::memory_order_relaxed);
    }

    storePeak(outputPeak, buffer.getMagnitude(0, 0, numSamples));
}

//==============================================================================
void PluginProcessor::updateFromEngine()
{
    pushWaitingTables();
    fretMapAudio.pushWaiting();

    checkDrumKitLoad();

    // Recorded kits the audio thread no longer uses: free them (the last holder frees the memory).
    while (auto retired = drumKitsOut.pop())
    {
        const auto held = std::find_if(heldDrumKits.begin(), heldDrumKits.end(), [&](const auto& k) { return k.get() == *retired; });

        if (held != heldDrumKits.end())
            heldDrumKits.erase(held);
    }
    updateAmpOversampling();
    bool changed = engine.update();

    // MIDI-driven parameter changes: make them real so the host and the UI see them.
    changed = overrides.drain([this](int index, float normalised)
    {
        auto* parameter = allParameters[(size_t) index];
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost(normalised);
        parameter->endChangeGesture();
    }) || changed;

    // Requests only the message thread can do (presets load files).
    while (auto action = messageActions.pop())
    {
        using Type = MidiRouter::Action::Type;

        if (action->type == Type::nextPreset)
            rig->stepPreset(1);
        else if (action->type == Type::previousPreset)
            rig->stepPreset(-1);
        else if (action->type == Type::selectPreset)
            rig->selectPresetNumber(action->index);

        changed = true;
    }

    while (auto event = learnedEvents.pop())
    {
        rig->addLearnedMapping(learnTarget, *event);
        changed = true;
    }

    if (rig->update())
        changed = true;

    if (changed)
        bumpStatusVersion();

    updateLatency();
}

void PluginProcessor::setDrumKit(const juce::String& folderName, bool rememberForNewInstances)
{
    if (rememberForNewInstances)
        drums->setKitFolder(folderName);

    drumKitStatus = {};
    drumKitStatus.folder = folderName;
    bumpStatusVersion();

    if (folderName.isEmpty())
    {
        sendDrumKit(nullptr);
        return;
    }

    if (drumKitTicket != nullptr)
        drumKitTicket->cancelled.store(true); // another kit was chosen meanwhile

    drumKitStatus.loading = true;
    drumKitTicket = drumKitLibrary->request(folderName);
    checkDrumKitLoad();
}

void PluginProcessor::checkDrumKitLoad()
{
    if (drumKitTicket == nullptr || ! drumKitTicket->done.load(std::memory_order_acquire))
        return;

    drumKitStatus.loading = false;
    drumKitStatus.error = drumKitTicket->error;
    drumKitStatus.kit = drumKitTicket->kit;
    drumKitTicket.reset();
    sendDrumKit(drumKitStatus.kit);
    bumpStatusVersion();
}

void PluginProcessor::sendDrumKit(std::shared_ptr<const SampledDrumKit> kit)
{
    if (drumKitSent && kit.get() == lastSentDrumKit)
        return;

    drumKitSent = true;
    lastSentDrumKit = kit.get();

    if (kit != nullptr)
        heldDrumKits.push_back(kit); // alive until the audio thread hands it back

    // Only the newest matters: it waits here while the queue is full.
    waitingDrumKit = kit.get();
    pushWaitingTables();
}

void PluginProcessor::toggleDrums()
{
    auto* parameter = parameters.getParameter(params::id::drumsOn);
    parameter->beginChangeGesture();
    parameter->setValueNotifyingHost(parameter->getValue() > 0.5f ? 0.0f : 1.0f);
    parameter->endChangeGesture();
}

void PluginProcessor::updateAmpOversampling()
{
    engine.setAmpOversampling(1 << juce::jlimit(0, 2, juce::roundToInt(parameters.getRawParameterValue(params::id::ampOversampling)->load())));
}

void PluginProcessor::updateLatency()
{
    const int latency = engine.getLatencySamples();

    if (latency != getLatencySamples())
        setLatencySamples(latency);
}

juce::AudioProcessorEditor* PluginProcessor::createEditor()
{
    return new PluginEditor(*this);
}

void PluginProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = parameters.copyState();
    state.setProperty(stateVersionProperty, stateVersion, nullptr);

    state.removeChild(state.getChildWithName(Engine::slotsTreeType), nullptr);
    auto slots = engine.saveSlots();

    for (auto slot : slots) // files inside the support folder: relative to it, so a project survives a move to a new computer
        slot.setProperty("path", portablePath(slot.getProperty("path").toString()), nullptr);

    state.appendChild(slots, nullptr);

    state.removeChild(state.getChildWithName(Rig::stateType), nullptr);
    state.appendChild(rig->toState(), nullptr);

    state.removeChild(state.getChildWithName(drumsStateType), nullptr);
    juce::ValueTree drumState(drumsStateType);
    drumState.setProperty(drumsJsonProperty, juce::JSON::toString(drums->toVar(), true), nullptr);
    state.appendChild(drumState, nullptr);

    state.removeChild(state.getChildWithName(fretMapStateType), nullptr);
    juce::ValueTree fretMapState(fretMapStateType);
    fretMapState.setProperty(drumsJsonProperty, juce::JSON::toString(fretMap->toVar(), true), nullptr);
    state.appendChild(fretMapState, nullptr);

    if (const auto xml = state.createXml())
        copyXmlToBinary(*xml, destData);
}

void PluginProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    // A state we cannot read is never fatal: keep the current settings.
    const auto xml = getXmlFromBinary(data, sizeInBytes);

    if (xml == nullptr || ! xml->hasTagName(parameters.state.getType()))
        return;

    auto state = juce::ValueTree::fromXml(*xml);

    // Version 1 states have no slots; restoring an empty list clears them, as it should.
    auto slots = state.getChildWithName(Engine::slotsTreeType).createCopy();
    state.removeChild(state.getChildWithName(Engine::slotsTreeType), nullptr);

    // Paths stored relative to the support folder, and files a project still uses from elsewhere (gathered into Imported).
    for (auto slot : slots)
    {
        const auto kindName = slot.getProperty("kind").toString();
        const auto kind = kindName == "amp" ? SlotKind::amp : kindName == "pedal" ? SlotKind::pedal : kindName == "space" ? SlotKind::space : SlotKind::cab;
        const auto path = resolvePortablePath(slot.getProperty("path").toString());
        slot.setProperty("path", juce::File::isAbsolutePath(path) ? importIntoSupportFolder(juce::File(path), kind).getFullPathName() : path, nullptr);
    }
    const auto rigState = state.getChildWithName(Rig::stateType);
    state.removeChild(rigState, nullptr);
    const auto drumState = state.getChildWithName(drumsStateType);
    state.removeChild(drumState, nullptr);

    if (drumState.isValid())
    {
        drums->fromVar(juce::JSON::parse(drumState.getProperty(drumsJsonProperty).toString()));
        const auto kit = drums->getKitFolder();

        if (kit != drumKitStatus.folder)
            setDrumKit(kit, false);
    }

    const auto fretMapState = state.getChildWithName(fretMapStateType);
    state.removeChild(fretMapState, nullptr);

    if (fretMapState.isValid())
    {
        fretMap->fromVar(juce::JSON::parse(fretMapState.getProperty(drumsJsonProperty).toString()));
        fretMapAudio.setLevelDb(fretMap->getState().levelDb);
    }

    // The preset (with its scenes) first, so the audio thread has the right scene table
    // before it sees the restored scene parameter.
    rig->fromState(rigState);

    const auto sceneEntry = state.getChildWithProperty("id", params::id::scene);
    const int restoredScene = juce::jlimit(1, params::numScenes, (int) sceneEntry.getProperty("value", 1)) - 1;
    setSceneChangeFromMessageThread(restoredScene);

    // Parameters missing from an older state keep their current values,
    // because replaceState only touches the parameters it finds.
    parameters.replaceState(state);

    // The metronome is always off when a project or the app opens.
    if (auto* metronomeSwitch = parameters.getParameter(params::id::metronomeOn))
        metronomeSwitch->setValueNotifyingHost(0.0f);

    // So are the drums (they would start playing over the first thing the player does).
    if (auto* drumSwitch = parameters.getParameter(params::id::drumsOn))
        drumSwitch->setValueNotifyingHost(0.0f);
    updateAmpOversampling(); // before the slots load
    engine.restoreSlots(slots.isValid() ? slots : juce::ValueTree(Engine::slotsTreeType));
    rig->recoverMissingModels(); // TONE3000 models of the project that are no longer on disk
    bumpStatusVersion();
}

} // namespace dsg

//==============================================================================
// Called by every plugin wrapper (VST3, AU, Standalone) to create the processor.
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new dsg::PluginProcessor();
}
