#pragma once

#include "dsp/CabStage.h"
#include "dsp/NoiseGate.h"
#include "dsp/SmallBlocks.h"
#include "dsp/Tuner.h"
#include "engine/AmpStage.h"
#include "engine/SlotLoader.h"

#include <juce_data_structures/juce_data_structures.h>

#include <array>
#include <atomic>
#include <mutex>

namespace dsg
{

/**
    The mono part of the signal chain, from the input gain to the output
    volume, plus the amp and cab slots and their loading.

    input gain -> tuner feed -> noise gate -> [pre pedals, milestone 4]
        -> amp (slots A-D) -> cab (slots A-D) -> output volume -> tuner mute

    The stereo part (post pedals, limiter, output guard) lives in the
    processor for now.

    Threads:
    - process(): audio thread only.
    - prepare(): message thread, with audio stopped.
    - requestLoad(), update(), slot status, save/restore: message thread.
*/
class Engine
{
public:
    static constexpr int numSlots = 4;

    struct Settings
    {
        float inputGainDb = 0.0f;
        NoiseGate::Settings gate;
        AmpStage::Settings amp;
        CabStage::Settings cab;
        float outputVolumeDb = 0.0f;
        bool muted = false; // e.g. while tuning
    };

    struct SlotStatus
    {
        enum class State
        {
            empty,
            loading,
            loaded,
            failed, // nothing loaded; see `error`
            missing // the saved file is not on disk any more
        };

        State state = State::empty;
        juce::File file;        // the file in the slot (or the missing one)
        juce::File pendingFile; // the file being loaded, while state == loading
        juce::String detail;  // description of what is loaded
        juce::String error;   // last error for this slot, if any
        std::uint64_t pendingId = 0;
    };

    Engine();
    ~Engine();

    void prepare(double sampleRate, int maxBlockSize);

    /** Audio thread. Mono, in place. */
    void process(float* samples, int numSamples, const Settings& settings) noexcept;

    /** Audio thread. Clears every filter's state after invalid audio was detected. */
    void resetAfterFault() noexcept;

    TunerInput& getTunerInput() noexcept { return tunerInput; }

    /** Latency of the chain in samples (resampling around captures at other rates). */
    int getLatencySamples() const noexcept { return amp.getLatencySamples(); }

    //==========================================================================
    /** Loads a file into a slot in the background. An empty file clears the slot. */
    void requestLoad(SlotKind kind, int slot, const juce::File& file);

    /** Applies finished loads and handles failures. Returns true if any slot status changed. */
    bool update();

    SlotStatus getSlotStatus(SlotKind kind, int slot) const;

    /** True while any load is pending or running. */
    bool isLoading() const noexcept { return loader.isBusy(); }

    /** Slot files for the saved state. */
    juce::ValueTree saveSlots() const;

    /** Restores slot files from a saved state and loads them. Missing files are reported, never fatal. */
    void restoreSlots(const juce::ValueTree& slotsTree);

    static const juce::Identifier slotsTreeType;

private:
    SlotStatus& statusFor(SlotKind kind, int slot) noexcept;
    void applyInstall(SlotLoader::Install& install) noexcept;

    SlotLoader loader;
    AmpStage amp;
    CabStage cab;
    NoiseGate gate;
    TunerInput tunerInput;
    SmoothedGain inputGain, outputVolume, muteGain;

    double sampleRate = 0.0;
    int maxBlock = 0;

    mutable std::mutex statusMutex;
    std::array<SlotStatus, numSlots> ampStatus, cabStatus;

    std::atomic<unsigned> staleAmpSlots { 0 }, staleCabSlots { 0 };
};

} // namespace dsg
