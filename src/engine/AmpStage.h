#pragma once

#include "dsp/NamModel.h"
#include "dsp/SmallBlocks.h"
#include "dsp/ToneStack.h"

#include <array>
#include <atomic>
#include <utility>
#include <vector>

namespace dsg
{

/**
    Amp stage: four capture slots (A-D) preloaded in memory, so a scene can
    switch amps without reading files.

    Switching slots (or replacing the model in an audible slot):
    - the incoming model starts processing the live signal at once, with its
      input faded in over 5 ms so it never sees a step;
    - the output crossfades over 25 ms (equal power);
    - the outgoing model then gets silence until it has "forgotten" the old
      signal, so it starts clean next time. Only audible and cooling models run.

    Gain (before the model), normalisation and calibration are per slot; Bass,
    Middle, Treble and Level are shared and come after the model.

    The stage never deletes a model. Models that leave it come back through
    installModel()'s return value or popDisposal(), and must be destroyed off
    the audio thread.
*/
class AmpStage
{
public:
    static constexpr int numSlots = 4;
    static constexpr double crossfadeSeconds = 0.025;
    static constexpr double inputFadeSeconds = 0.005;
    static constexpr float normalisedLoudnessDb = -18.0f; // NAM's convention
    static constexpr int maxAlignmentDelay = 1024;        // samples, for mixed-rate slots

    struct Settings
    {
        int activeSlot = 0;
        float gainDb = 0.0f;  // before the model
        float bass = 5.0f, middle = 5.0f, treble = 5.0f;
        float levelDb = 0.0f; // after the tone stack
        bool normalise = true;
        bool calibrate = false;
        float interfaceInputDbu = 12.0f; // the interface's input level at 0 dBFS, for calibration
    };

    AmpStage();

    /** Deletes the models still in the stage. Never runs on the audio thread. */
    ~AmpStage();

    AmpStage(const AmpStage&) = delete;
    AmpStage& operator=(const AmpStage&) = delete;

    /** Allocates. Models already installed must have been prepared for this rate. */
    void prepare(double sampleRate, int maxBlockSize);

    /**
        Audio thread. Puts a prepared model (or null, to clear) in a slot.
        Returns a model to destroy off the audio thread, or null. When the slot
        is audible, the old model fades out first and arrives later through popDisposal().
    */
    NamModel* installModel(int slot, NamModel* model) noexcept;

    /** Audio thread, after process(): models finished with, to destroy off the audio thread. */
    NamModel* popDisposal() noexcept;

    /** Message thread, only while audio is stopped (prepareToPlay). */
    NamModel* getModel(int slot) const noexcept { return slots[(size_t) slot].model; }

    void setSettings(const Settings& newSettings) noexcept;

    /** Audio thread. Clears filter state after invalid audio (models are reloaded separately). */
    void resetFilters() noexcept;

    /** Audio thread. Mono, in place. Returns false if a model failed (NaN) this block. */
    bool process(float* samples, int numSamples) noexcept;

    /** Latency of the stage: the largest resampling latency among loaded slots. */
    int getLatencySamples() const noexcept { return latency.load(std::memory_order_relaxed); }

    /** Bit mask of slots whose model produced NaN or infinity (cleared on read). Any thread. */
    unsigned takeFailedSlots() noexcept { return failedSlots.exchange(0u, std::memory_order_relaxed); }

    /** -1 when dry (no model in the active slot). */
    int getAudibleSlot() const noexcept { return currentSource; }

private:
    enum class Activity
    {
        idle,
        playing,
        cooling
    };

    struct Slot
    {
        NamModel* model = nullptr;
        NamModel* retiring = nullptr; // previous model of this slot, fading out
        float retiringGain = 1.0f;    // its normalisation gain, frozen at replacement
        Activity activity = Activity::idle;
        int coolingRemaining = 0;
        int inputFadeRemaining = 0;
        int alignmentDelay = 0;
        int delayWrite = 0;
        SmoothedGain inputGain;  // amp gain x calibration
        SmoothedGain outputGain; // normalisation
        EqualPowerCrossfade replaceFade;
        std::vector<float> input, output, retiringOutput, delayLine;
    };

    void startPlaying(Slot& slot) noexcept;
    void pushDisposal(NamModel* model) noexcept;
    bool renderSlot(int index, const float* input, int numSamples) noexcept;
    void coolDown(Slot& slot, int numSamples) noexcept;
    void updateSlotGains(int index) noexcept;
    void updateLatency() noexcept;
    const float* sourceOutput(int source) const noexcept;
    int wantedSource() const noexcept;

    std::array<Slot, numSlots> slots;
    std::vector<float> dryInput, dryDelayed, dryDelayLine, scratch;
    int dryDelayWrite = 0;
    int maxBlock = 0;
    double sampleRate = 48000.0;

    Settings settings;
    int currentSource = -1;
    int previousSource = -1;
    EqualPowerCrossfade fade;

    DcBlocker dcBlocker;
    ToneStack toneStack;
    SmoothedGain level;

    std::array<NamModel*, 8> disposals {};

    std::atomic<int> latency { 0 };
    std::atomic<unsigned> failedSlots { 0 };
};

} // namespace dsg
