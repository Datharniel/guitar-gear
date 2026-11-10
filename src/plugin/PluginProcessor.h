#pragma once

#include "dsp/OutputGuard.h"
#include "engine/MidiMonitor.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <cstdint>

namespace dsg
{

/**
    The plugin's AudioProcessor.

    Milestone 1: a clean pass-through. The selected input channel becomes the
    mono guitar signal, which goes to every output channel through the output
    guard. Incoming MIDI is copied to the MIDI monitor and then discarded.
*/
class PluginProcessor final : public juce::AudioProcessor
{
public:
    /** Bumped when the saved-state format changes. Old states must still load. */
    static constexpr int stateVersion = 1;

    PluginProcessor();
    ~PluginProcessor() override = default;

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
    MidiMonitorQueue& getMidiMonitorQueue() noexcept { return midiMonitor; }

    /** Peak levels since the last call (linear gain). Message thread. */
    float takeInputPeak() noexcept { return inputPeak.exchange(0.0f, std::memory_order_relaxed); }
    float takeOutputPeak() noexcept { return outputPeak.exchange(0.0f, std::memory_order_relaxed); }

    /** True once if the output guard silenced a block since the last call. Message thread. */
    bool takeOutputFault() noexcept { return outputFault.exchange(false, std::memory_order_relaxed); }

private:
    static void storePeak(std::atomic<float>& target, float blockPeak) noexcept;

    juce::AudioProcessorValueTreeState parameters;
    juce::AudioParameterChoice* inputChannel = nullptr;

    OutputGuard outputGuard;
    MidiMonitorQueue midiMonitor;

    std::int64_t samplePosition = 0;
    std::atomic<float> inputPeak { 0.0f };
    std::atomic<float> outputPeak { 0.0f };
    std::atomic<bool> outputFault { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginProcessor)
};

} // namespace dsg
