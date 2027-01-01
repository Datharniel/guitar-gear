#pragma once

#include "dsp/CabStage.h"
#include "dsp/NoiseGate.h"
#include "dsp/SmallBlocks.h"
#include "dsp/Tuner.h"
#include "engine/AmpStage.h"
#include "engine/Pedalboard.h"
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

    input gain -> tuner feed -> noise gate -> pre pedals (mono)
        -> amp (slots A-D) -> cab (slots A-D) -> post pedals (stereo)
        -> output volume -> tuner mute

    The limiter and the output guard live in the processor.

    Threads:
    - process(): audio thread only.
    - prepare(): message thread, with audio stopped.
    - requestLoad(), update(), slot status, save/restore: message thread.
*/
class Engine
{
public:
    static constexpr int numSlots = 4;
    static_assert(maxPedalCopies <= numSlots, "one Copycat and one Alley slot per copy");

    struct Settings
    {
        float inputGainDb = 0.0f;
        NoiseGate::Settings gate;
        AmpStage::Settings amp;
        CabStage::Settings cab;
        bool ampOn = true; // off: the amp is bypassed (10 ms crossfade), the latency stays the same
        Pedalboard::Settings pedals = Pedalboard::Settings::defaults();
        double tempoBpm = 120.0;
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

    /**
        Audio thread. In place: `left` holds the mono guitar on entry; both
        channels hold the stereo result on exit. `right` may be null (mono
        output); then an internal buffer is used. At most the prepared block size.
    */
    void process(float* left, float* right, int numSamples, const Settings& settings) noexcept;

    /** Audio thread. Mono in, mono out (the average of the two sides). */
    void process(float* samples, int numSamples, const Settings& settings) noexcept;

    /** Audio thread. Clears every filter's state after invalid audio was detected. */
    void resetAfterFault() noexcept;

    TunerInput& getTunerInput() noexcept { return tunerInput; }

    /** Latency of the chain in samples (resampling around captures, oversampled pedals). */
    int getLatencySamples() const noexcept { return amp.getLatencySamples() + pedalboard.getLatencySamples(); }

    /** Longest tail of the pedals on the board, in seconds. */
    double getTailSeconds() const noexcept { return pedalboard.getTailSeconds(); }

    /** Message thread: the pedal structure (from the preset). */
    void setBoardLayout(const BoardLayout& layout) { pedalboard.setLayout(layout); }
    const BoardLayout& getBoardLayout() const noexcept { return pedalboard.getLayout(); }

    /** Message thread: which pedals' latency to compensate (see Pedalboard::setLatencyCompensated). */
    void setLatencyCompensated(const PedalMask& pedalMask) { pedalboard.setLatencyCompensated(pedalMask); }

    Pedalboard& getPedalboard() noexcept { return pedalboard; }
    const Pedalboard& getPedalboard() const noexcept { return pedalboard; }

    //==========================================================================
    /** Loads a file into a slot in the background. An empty file clears the slot. */
    void requestLoad(SlotKind kind, int slot, const juce::File& file);

    /**
        Oversamples the amp captures 2 or 4 times (1: off), against the false notes high gain adds (see NamModel).
        Message thread. A change loads the amp slots again in the background; each keeps playing until then.
    */
    void setAmpOversampling(int factor);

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
    void processAmp(float* samples, int numSamples, bool on) noexcept;
    static constexpr int maxAmpLatency = 8192;
    void applyInstall(SlotLoader::Install& install) noexcept;

    SlotLoader loader;
    AmpStage amp;
    CabStage cab;
    NoiseGate gate;
    Pedalboard pedalboard;
    std::vector<float> cleanInput, rightScratch, ampDry;
    pedal::DelayLine ampDryDelay; // the bypassed amp's dry path, delayed by the amp's latency
    pedal::LinearSmoother ampMix; // 0 = amp bypassed, 1 = amp on
    TunerInput tunerInput;
    SmoothedGain inputGain, outputVolume, muteGain;

    double sampleRate = 0.0;
    int maxBlock = 0;
    int ampOversampling = 1;

    mutable std::mutex statusMutex;
    std::array<SlotStatus, numSlots> ampStatus, cabStatus, pedalStatus, spaceStatus; // pedal, space: one slot per copy

    std::atomic<unsigned> staleAmpSlots { 0 }, staleCabSlots { 0 }, staleCaptures { 0 }, staleSpaces { 0 };
};

} // namespace dsg
