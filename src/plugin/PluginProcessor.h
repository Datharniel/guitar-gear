#pragma once

#include "dsp/NoiseGate.h"
#include "dsp/OutputGuard.h"
#include "engine/Engine.h"
#include "engine/MidiMonitor.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <cstdint>

namespace dsg
{

/**
    The plugin's AudioProcessor.

    Signal flow: chosen input channel -> Engine (gain, tuner, gate, amp, cab,
    volume) -> every output channel -> safety limiter -> output guard.
    Incoming MIDI goes to the MIDI monitor and is then discarded.
*/
class PluginProcessor final : public juce::AudioProcessor,
                              private juce::Timer
{
public:
    /** Bumped when the saved-state format changes. Old states must still load. */
    static constexpr int stateVersion = 2;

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
    double getTailLengthSeconds() const override { return 0.0; }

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
    MidiMonitorQueue& getMidiMonitorQueue() noexcept { return midiMonitor; }

    /**
        Message thread: applies finished loads, retries failed ones and reports
        latency changes to the host. Runs on a timer; tests call it directly.
    */
    void updateFromEngine();

    /** Increases whenever a slot's status changes, so the UI knows to refresh. */
    int getSlotStatusVersion() const noexcept { return slotStatusVersion.load(std::memory_order_relaxed); }

    /** Peak levels since the last call (linear gain). Message thread. */
    float takeInputPeak() noexcept { return inputPeak.exchange(0.0f, std::memory_order_relaxed); }
    float takeOutputPeak() noexcept { return outputPeak.exchange(0.0f, std::memory_order_relaxed); }

    /** True once if the output guard silenced a block since the last call. Message thread. */
    bool takeOutputFault() noexcept { return outputFault.exchange(false, std::memory_order_relaxed); }

    /** Share of the available time spent in processBlock (0..1, smoothed). */
    double getCpuLoad() const noexcept { return loadMeasurer.getLoadAsProportion(); }

    /** Safety limiter gain reduction in dB (0 when idle). */
    float getLimiterReductionDb() const noexcept { return limiterReduction.load(std::memory_order_relaxed); }

private:
    struct ParameterPointers
    {
        std::atomic<float>* inputChannel = nullptr;
        std::atomic<float>* inputGain = nullptr;
        std::atomic<float>* calibrationOn = nullptr;
        std::atomic<float>* calibrationInputDbu = nullptr;
        std::atomic<float>* gateOn = nullptr;
        std::atomic<float>* gateThreshold = nullptr;
        std::atomic<float>* gateRelease = nullptr;
        std::atomic<float>* gateHysteresis = nullptr;
        std::atomic<float>* ampSlot = nullptr;
        std::atomic<float>* ampGain = nullptr;
        std::atomic<float>* ampBass = nullptr;
        std::atomic<float>* ampMiddle = nullptr;
        std::atomic<float>* ampTreble = nullptr;
        std::atomic<float>* ampLevel = nullptr;
        std::atomic<float>* ampNormalise = nullptr;
        std::atomic<float>* cabSlot = nullptr;
        std::atomic<float>* cabOn = nullptr;
        std::atomic<float>* cabHighPass = nullptr;
        std::atomic<float>* cabLowPass = nullptr;
        std::atomic<float>* cabLevel = nullptr;
        std::atomic<float>* outputVolume = nullptr;
        std::atomic<float>* tunerOn = nullptr;
        std::atomic<float>* tunerMute = nullptr;
    };

    void timerCallback() override { updateFromEngine(); }
    Engine::Settings readSettings() const noexcept;
    static void storePeak(std::atomic<float>& target, float blockPeak) noexcept;

    juce::AudioProcessorValueTreeState parameters;
    ParameterPointers p;

    Engine engine;
    SafetyLimiter limiter;
    OutputGuard outputGuard;
    MidiMonitorQueue midiMonitor;
    juce::AudioProcessLoadMeasurer loadMeasurer;

    int preparedBlockSize = 0;
    std::int64_t samplePosition = 0;
    std::atomic<float> inputPeak { 0.0f };
    std::atomic<float> outputPeak { 0.0f };
    std::atomic<bool> outputFault { false };
    std::atomic<float> limiterReduction { 0.0f };
    std::atomic<int> slotStatusVersion { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginProcessor)
};

} // namespace dsg
