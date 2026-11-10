#pragma once

#include "dsp/Biquad.h"
#include "dsp/CabImpulse.h"
#include "dsp/SmallBlocks.h"

#include <juce_dsp/juce_dsp.h>

#include <array>
#include <memory>

namespace dsg
{

/**
    Cabinet stage: four IR slots (A-D), all loaded and running, so a scene can
    switch cabs with a short equal-power crossfade and no file access.

    - Every loaded slot is convolved continuously. Its state stays warm, and
      JUCE only installs a newly loaded IR inside process() (see
      notes/research/juce.md, section 3). Cab IRs are short, so this is cheap.
    - Zero latency (uniform partitioned convolution).
    - When the cab is off, or the active slot is empty, the signal passes dry.
    - High-pass, low-pass and level after the convolution.

    Threading: installImpulse() and process() run on the audio thread.
    prepare() allocates.
*/
class CabStage
{
public:
    static constexpr int numSlots = 4;
    static constexpr double crossfadeSeconds = 0.025;
    static constexpr float highPassOffHz = 20.0f;
    static constexpr float lowPassOffHz = 20000.0f;

    struct Settings
    {
        int activeSlot = 0;
        bool enabled = true;
        float highPassHz = highPassOffHz;  // at or below highPassOffHz the filter is off
        float lowPassHz = lowPassOffHz;    // at or above lowPassOffHz the filter is off
        float levelDb = 0.0f;
    };

    CabStage();
    ~CabStage();

    void prepare(double sampleRate, int maxBlockSize);
    void reset() noexcept;

    /**
        Audio thread. Moves the IR samples into the slot's convolution; JUCE builds
        the new engine on its own thread and crossfades it in within ~50 ms.
        The emptied `impulse` should then be destroyed off the audio thread.
    */
    void installImpulse(int slot, CabImpulse& impulse) noexcept;

    /** Audio thread. The slot is ignored until a new IR is installed. */
    void clearSlot(int slot) noexcept;

    bool isSlotLoaded(int slot) const noexcept { return loaded[(size_t) slot]; }

    /** Audio thread, once per block before process(). */
    void setSettings(const Settings& newSettings) noexcept;

    /** Audio thread. Mono, in place. numSamples must not exceed the prepared maximum. */
    void process(float* samples, int numSamples) noexcept;

    /** Which source is audible: -1 = dry, 0..3 = slot. */
    int getAudibleSource() const noexcept { return currentSource; }

private:
    int wantedSource() const noexcept;
    const float* sourceData(int source) const noexcept;
    void updateFilters(bool jump) noexcept;

    juce::dsp::ConvolutionMessageQueue loaderQueue;
    std::array<std::unique_ptr<juce::dsp::Convolution>, numSlots> convolutions;
    std::array<bool, numSlots> loaded {};

    juce::AudioBuffer<float> slotOutputs; // one channel per slot
    juce::AudioBuffer<float> dry;
    int maxBlock = 0;
    double sampleRate = 48000.0;

    Settings settings;
    int currentSource = -1;
    int previousSource = -1;
    EqualPowerCrossfade fade;

    Biquad highPass, lowPass;
    float currentHighPassHz = 20.0f, currentLowPassHz = 20000.0f;
    SmoothedGain level;
};

} // namespace dsg
