#pragma once

#include "dsp/NoiseGate.h"
#include "dsp/OutputGuard.h"
#include "dsp/Metronome.h"
#include "dsp/drums/DrumMachine.h"
#include "engine/DrumKitDownloader.h"
#include "engine/DrumKitLibrary.h"
#include "engine/DrumLibrary.h"
#include "engine/Engine.h"
#include "engine/FretMapAudio.h"
#include "engine/FretMapSession.h"
#include "engine/MidiMapping.h"
#include "engine/MidiMonitor.h"
#include "engine/ParameterOverrides.h"
#include "engine/SceneTable.h"
#include "engine/SpscQueue.h"
#include "engine/TapTempo.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>

namespace dsg
{

class Rig;

/**
    The plugin's AudioProcessor.

    Signal flow: chosen input channel -> Engine (gain, tuner, gate, pre pedals,
    amp, cab, post pedals in stereo, volume) -> outputs -> safety limiter ->
    output guard.

    MIDI: every message goes to the monitor, then to the MidiRouter, which can
    switch scenes on the next block (through ParameterOverrides), change
    parameters, or ask the message thread to change presets.
*/
class PluginProcessor final : public juce::AudioProcessor,
                              private juce::Timer
{
public:
    /** Bumped when the saved-state format changes. Old states must still load. */
    static constexpr int stateVersion = 3;

    PluginProcessor();
    ~PluginProcessor() override;

    //==========================================================================
    void prepareToPlay(double sampleRate, int maximumExpectedSamplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;

    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override;
    using juce::AudioProcessor::processBlock;

    //==========================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override;
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return engine.getTailSeconds(); }

    // Host programs are not used: presets and scenes live inside the plugin.
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    //==========================================================================
    juce::AudioProcessorValueTreeState& getParameters() noexcept { return parameters; }
    Engine& getEngine() noexcept { return engine; }
    Rig& getRig() noexcept { return *rig; }
    MidiMonitorQueue& getMidiMonitorQueue() noexcept { return midiMonitor; }

    /** The value a CC number (any channel) sent last, or -1 if none since the plugin started: to calibrate a pedal. */
    int getLastControllerValue(int number) const noexcept
    {
        return number >= 0 && number < 128 ? (int) lastControllerValue[(size_t) number].load(std::memory_order_relaxed) : -1;
    }

    /** Index of a parameter by ID, or -1. */
    int parameterIndex(const juce::String& id) const;
    juce::RangedAudioParameter* parameterAt(int index) const { return allParameters[(size_t) index]; }
    int numParameters() const noexcept { return (int) allParameters.size(); }

    /** Message thread: the scenes of the current preset, for the audio thread. */
    void publishSceneTable(std::unique_ptr<SceneTable> table);

    /** Message thread: the compiled MIDI mappings, for the audio thread. */
    void publishMidiSettings(const MidiSettings& settings);

    /**
        Message thread: announces that the message thread itself is switching to
        `scene`, so the audio thread does not re-apply it when it sees the change.
    */
    void setSceneChangeFromMessageThread(int scene) noexcept { expectedScene.store(scene, std::memory_order_release); }

    /** The scene the scene parameter currently selects (0-based). */
    int getActiveScene() const noexcept;

    /** Message thread: a looper button or the looper's footswitch on screen. Done at the next block. */
    void looperCommand(LooperCommand command) { looperCommands.push(command); }

    /** Any thread: what the looper is doing. */
    LooperStatus getLooperStatus() const noexcept { return engine.getPedalboard().getLooperStatus(); }

    /** Any thread: clicks so far and whether the last was an accent (the metronome's light). */
    int getMetronomeBeats() const noexcept { return metronome.getBeatCount(); }
    bool lastMetronomeBeatWasAccent() const noexcept { return metronome.lastWasAccent(); }
    int getMetronomeBeatInBar() const noexcept { return metronome.getBeatInBar(); }

    /** Message thread: the drum machine's pattern, the player's pattern library and unsaved edits. */
    DrumSession& getDrums() noexcept { return *drums; }

    /** Message thread: a fill (Fill key) or a hit to hear (a lane's name). Done at the next block. */
    void drumsFill() { drumCommands.push({ DrumUiCommand::Type::fill, DrumVoice::kick, DrumHit::off }); }
    void auditionDrum(DrumVoice voice, DrumHit hit) { drumCommands.push({ DrumUiCommand::Type::audition, voice, hit }); }

    /** Message thread: starts or stops the drums (the Drums key). */
    void toggleDrums();

    /**
        Message thread: plays a recorded kit (its folder in DrumKits), or the synthesized one (empty).
        A recorded kit loads in the background (seconds); the synthesized kit plays until it is ready.
        the player's choice becomes the kit new instances start with; a project's own kit does not.
    */
    void setDrumKit(const juce::String& folderName, bool rememberForNewInstances = true);

    /** Message thread: the recorded kit playing (or about to), loading, or why it failed. */
    struct DrumKitStatus
    {
        juce::String folder;  // empty: the synthesized kit
        bool loading = false;
        juce::String error;
        std::shared_ptr<const SampledDrumKit> kit; // once loaded
    };
    const DrumKitStatus& getDrumKitStatus() const noexcept { return drumKitStatus; }

    /** Any thread: how far a kit being read is (0..1), or -1. */
    float getDrumKitProgress() const noexcept { return drumKitLibrary->getProgress(); }

    /** Downloads recorded kits from their official page (process-wide: goes on when the editor closes). */
    DrumKitDownloader& getDrumKitDownloader() noexcept { return *drumKitDownloader; }

    /** Any thread: what the drum machine plays (step -1 when stopped), for the playhead and the lights. */
    const DrumMachine& getDrumMachine() const noexcept { return drumMachine; }

    /** Message thread: the FretMap page's state and saved tunings (milestone 13). */
    FretMapSession& getFretMap() noexcept { return *fretMap; }

    /** The FretMap page's sound: notes to play, the practice walk (message thread); what it lights (any thread). */
    FretMapAudio& getFretMapAudio() noexcept { return fretMapAudio; }

    /** Message thread: true while the tempo comes from the host (Follow host tempo, and the host gives one). */
    bool isTempoFromHost() const noexcept;

    /** Message thread: a tap on the Tap button. Sets the tempo (and Free delay times) from the second tap. */
    void tapTempo();

    /** Message thread: the tempo the delays follow (the host's when following it, otherwise the Tempo parameter). */
    double getEffectiveTempo() const noexcept;

    /**
        Message thread: the next MIDI message will be mapped to `target`. For a continuous target
        (the expression pedal, a knob), only a controller that moves is taken: one CC number with
        several different values. Footswitches and Bank Select (CC 0 sent with Program Change) are skipped.
    */
    void startMidiLearn(const MidiTarget& target);
    void cancelMidiLearn() noexcept { learning.store(false, std::memory_order_release); }
    bool isLearningMidi() const noexcept { return learning.load(std::memory_order_acquire); }

    /**
        Where the expression pedal is (normalised, after its mapping), or -1 before it first moves.
        A scene change puts the new scene's expression target there, as a real treadle stays where it is.
    */
    float getExpressionPosition() const noexcept { return expressionPosition.load(std::memory_order_relaxed); }

    /**
        Message thread: applies MIDI-driven parameter changes, finished loads,
        preset requests and latency changes. Runs on a timer; tests call it directly.
    */
    void updateFromEngine();

    /** Message thread: reports the chain's latency to the host if it changed. */
    void updateLatency();

    /** Increases whenever something the UI shows changes (slots, presets, scenes, mappings). */
    int getStatusVersion() const noexcept { return statusVersion.load(std::memory_order_relaxed); }
    void bumpStatusVersion() noexcept { statusVersion.fetch_add(1, std::memory_order_relaxed); }

    float takeInputPeak() noexcept { return inputPeak.exchange(0.0f, std::memory_order_relaxed); }
    float takeOutputPeak() noexcept { return outputPeak.exchange(0.0f, std::memory_order_relaxed); }
    bool takeOutputFault() noexcept { return outputFault.exchange(false, std::memory_order_relaxed); }
    double getCpuLoad() const noexcept { return loadMeasurer.getLoadAsProportion(); }
    float getLimiterReductionDb() const noexcept { return limiterReduction.load(std::memory_order_relaxed); }

private:
    struct Indices
    {
        int inputChannel, inputGain, calibrationOn, calibrationInputDbu;
        int gateOn, gateThreshold, gateRelease, gateHysteresis;
        int ampSlot, ampGain, ampBass, ampMiddle, ampTreble, ampLevel, ampNormalise;
        int cabSlot, cabOn, cabHighPass, cabLowPass, cabLevel;
        int outputVolume, scene, tunerOn, tunerMute;
        int ampOn;
    };

    void timerCallback() override { updateFromEngine(); }
    Engine::Settings readSettings() const noexcept;
    void updateAmpOversampling(); // message thread: the setting, when it changed
    float value(int index) const noexcept;
    void setFromAudioThread(int index, float normalised) noexcept;
    void switchSceneFromAudioThread(int scene) noexcept;
    void handleMidi(const juce::MidiBuffer& midi) noexcept;
    void handleAction(const MidiRouter::Action& action) noexcept;
    void applyTappedTempoFromAudioThread(double bpm) noexcept;
    static void storePeak(std::atomic<float>& target, float blockPeak) noexcept;

    juce::AudioProcessorValueTreeState parameters;
    std::vector<juce::RangedAudioParameter*> allParameters;
    std::vector<std::atomic<float>*> rawValues;
    std::map<juce::String, int> indexById;
    Indices idx {};
    int tempoIndex = -1, tempoFollowsHostIndex = -1;
    struct TappedDelay
    {
        int timeIndex = -1, syncIndex = -1;
    };
    std::array<TappedDelay, 2 * maxPedalCopies> tappedDelays {}; // every copy of both delays: tap tempo sets those on Free
    std::array<int, numPedalUnits> pedalOnIndex {}; // by PedalUnit::index()
    std::array<std::array<int, Pedal::maxParameters>, numPedalUnits> pedalParameterIndex {};
    std::array<int, numPedalUnits> pedalParameterCount {};

    Engine engine;
    Metronome metronome;
    bool metronomeWasOn = false; // audio thread
    DrumMachine drumMachine;
    int drumsOnIndex = -1, drumsLevelIndex = -1;
    std::unique_ptr<DrumSession> drums;
    SpscQueue<DrumPattern, 4> drumPatternsIn; // message thread -> audio thread (the newest wins)
    std::optional<DrumPattern> waitingDrumPattern; // message thread: while the queue is full
    struct DrumUiCommand
    {
        enum class Type : std::uint8_t
        {
            fill,
            audition
        };

        Type type = Type::fill;
        DrumVoice voice = DrumVoice::kick;
        DrumHit hit = DrumHit::off;
    };
    SpscQueue<DrumUiCommand, 32> drumCommands; // message thread -> audio thread

    // Recorded kits: the message thread keeps every kit it sent alive until the audio thread hands it back.
    juce::SharedResourcePointer<DrumKitLibrary> drumKitLibrary;
    juce::SharedResourcePointer<DrumKitDownloader> drumKitDownloader;
    std::shared_ptr<DrumKitLibrary::Ticket> drumKitTicket; // the load in progress, checked by updateFromEngine()
    DrumKitStatus drumKitStatus;
    std::vector<std::shared_ptr<const SampledDrumKit>> heldDrumKits;
    const SampledDrumKit* lastSentDrumKit = nullptr;
    bool drumKitSent = false;
    std::optional<const SampledDrumKit*> waitingDrumKit;           // message thread: while the queue is full
    SpscQueue<const SampledDrumKit*, 4> drumKitsIn, drumKitsOut; // in: to play; out: no longer used
    std::optional<const SampledDrumKit*> pendingDrumKit, unreturnedDrumKit; // audio thread
    void sendDrumKit(std::shared_ptr<const SampledDrumKit> kit);
    void checkDrumKitLoad();
    int metronomeOnIndex = -1, metronomeLevelIndex = -1, metronomeAccentIndex = -1;
    std::unique_ptr<FretMapSession> fretMap;
    FretMapAudio fretMapAudio;
    SafetyLimiter limiter;
    OutputGuard outputGuard;
    MidiMonitorQueue midiMonitor;
    std::array<std::atomic<std::int16_t>, 128> lastControllerValue; // written by the audio thread, -1 = none yet
    juce::AudioProcessLoadMeasurer loadMeasurer;

    // Scenes and MIDI (audio-thread side)
    ParameterOverrides overrides;
    SpscQueue<SceneTable*, 8> sceneTablesIn, sceneTablesOut;
    SpscQueue<MidiRouter::Table*, 8> midiTablesIn, midiTablesOut;
    std::unique_ptr<SceneTable> audioSceneTable;
    // Message thread: the newest tables, while their queue is full (the host stopped the audio).
    std::unique_ptr<SceneTable> waitingSceneTable;
    std::unique_ptr<MidiRouter::Table> waitingMidiTable;
    void pushWaitingTables();
    int expressionTargetFor(const SceneTable& table, int scene) const noexcept; // audio thread
    MidiRouter router;
    int audioScene = 0;
    std::atomic<int> expectedScene { -1 };
    std::atomic<bool> learning { false };
    std::atomic<bool> learnContinuous { false }, learnRestart { false };
    // Audio thread, while learning a continuous target: per CC number, which values it has sent (128 bits each).
    std::array<std::array<std::uint64_t, 2>, 128> learnSeen {};
    std::atomic<float> expressionPosition { -1.0f };
    SpscQueue<MidiEvent, 16> learnedEvents;
    SpscQueue<MidiRouter::Action, 64> messageActions;
    SpscQueue<LooperCommand, 32> looperCommands; // message thread -> audio thread

    std::unique_ptr<Rig> rig;
    MidiTarget learnTarget;

    double currentSampleRate = 48000.0;
    int preparedBlockSize = 0;
    std::int64_t samplePosition = 0;
    std::atomic<double> hostBpm { 0.0 }; // 0 = the host gives no tempo
    TapTempo audioTap, messageTap;
    std::atomic<float> inputPeak { 0.0f };
    std::atomic<float> outputPeak { 0.0f };
    std::atomic<bool> outputFault { false };
    std::atomic<float> limiterReduction { 0.0f };
    std::atomic<int> statusVersion { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginProcessor)
};

} // namespace dsg
