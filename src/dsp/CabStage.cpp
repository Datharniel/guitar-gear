#include "dsp/CabStage.h"

#include <cmath>

namespace dsg
{

namespace
{
constexpr float filterGlidePerBlock = 0.25f; // fraction of the remaining distance (in octaves) per block
} // namespace

CabStage::CabStage()
    : loaderQueue(1000)
{
    for (auto& convolution : convolutions)
        convolution = std::make_unique<juce::dsp::Convolution>(loaderQueue);
}

CabStage::~CabStage() = default;

void CabStage::prepare(double newSampleRate, int maxBlockSize)
{
    sampleRate = newSampleRate;
    maxBlock = maxBlockSize;

    const juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) maxBlockSize, 1 };

    for (auto& convolution : convolutions)
        convolution->prepare(spec);

    slotOutputs.setSize(numSlots, maxBlockSize, false, true, true);
    dry.setSize(1, maxBlockSize, false, true, true);

    fade.prepare(sampleRate, crossfadeSeconds);
    level.prepare(sampleRate, 0.02, juce::Decibels::decibelsToGain(settings.levelDb));

    currentSource = previousSource = wantedSource();
    updateFilters(true);
    reset();
}

void CabStage::reset() noexcept
{
    for (auto& convolution : convolutions)
        convolution->reset();

    highPass.reset();
    lowPass.reset();
    fade.finish();
    previousSource = currentSource;
}

void CabStage::installImpulse(int slot, CabImpulse& impulse) noexcept
{
    jassert(slot >= 0 && slot < numSlots);

    convolutions[(size_t) slot]->loadImpulseResponse(std::move(impulse.buffer), impulse.sampleRate,
                                                      juce::dsp::Convolution::Stereo::no,
                                                      juce::dsp::Convolution::Trim::no,
                                                      juce::dsp::Convolution::Normalise::no);
    loaded[(size_t) slot] = true;
}

void CabStage::clearSlot(int slot) noexcept
{
    jassert(slot >= 0 && slot < numSlots);
    loaded[(size_t) slot] = false;
}

void CabStage::setSettings(const Settings& newSettings) noexcept
{
    settings = newSettings;
    settings.activeSlot = juce::jlimit(0, numSlots - 1, settings.activeSlot);
    level.setTarget(juce::Decibels::decibelsToGain(settings.levelDb));
}

int CabStage::wantedSource() const noexcept
{
    const auto slot = (size_t) settings.activeSlot;
    return settings.enabled && loaded[slot] ? settings.activeSlot : -1;
}

const float* CabStage::sourceData(int source) const noexcept
{
    return source < 0 ? dry.getReadPointer(0) : slotOutputs.getReadPointer(source);
}

void CabStage::updateFilters(bool jump) noexcept
{
    const auto glide = [jump](float current, float target)
    {
        if (jump)
            return target;

        // Glide in octaves so sweeps sound even; snap when close.
        const float octaves = std::log2(target / current);
        return std::abs(octaves) < 0.01f ? target : current * std::exp2(octaves * filterGlidePerBlock);
    };

    const float newHighPass = glide(currentHighPassHz, juce::jlimit(highPassOffHz, 1000.0f, settings.highPassHz));
    const float newLowPass = glide(currentLowPassHz, juce::jlimit(1000.0f, lowPassOffHz, settings.lowPassHz));

    // At the ends of their ranges the filters are fully off (identity), so the cab
    // stage is transparent apart from the IR itself.
    if (jump || ! sameFloat(newHighPass, currentHighPassHz))
        highPass.setCoefficients(newHighPass <= highPassOffHz ? Biquad::Coefficients {}
                                                              : Biquad::highPass(sampleRate, newHighPass));

    if (jump || ! sameFloat(newLowPass, currentLowPassHz))
        lowPass.setCoefficients(newLowPass >= lowPassOffHz ? Biquad::Coefficients {}
                                                           : Biquad::lowPass(sampleRate, newLowPass));

    currentHighPassHz = newHighPass;
    currentLowPassHz = newLowPass;
}

void CabStage::process(float* samples, int numSamples) noexcept
{
    jassert(numSamples <= maxBlock);
    numSamples = std::min(numSamples, maxBlock);

    dry.copyFrom(0, 0, samples, numSamples);

    // Every loaded slot runs, audible or not.
    for (int slot = 0; slot < numSlots; ++slot)
    {
        if (! loaded[(size_t) slot])
            continue;

        slotOutputs.copyFrom(slot, 0, samples, numSamples);
        float* channel = slotOutputs.getWritePointer(slot);
        juce::dsp::AudioBlock<float> block(&channel, 1, (size_t) numSamples);
        convolutions[(size_t) slot]->process(juce::dsp::ProcessContextReplacing<float>(block));
    }

    // Start a crossfade when the wanted source changes (after any running one finishes).
    const int wanted = wantedSource();

    if (wanted != currentSource && ! fade.isActive())
    {
        previousSource = currentSource;
        currentSource = wanted;
        fade.start();
    }

    const float* current = sourceData(currentSource);

    if (fade.isActive())
    {
        const float* previous = sourceData(previousSource);

        for (int i = 0; i < numSamples; ++i)
        {
            const auto [oldGain, newGain] = fade.nextGains();
            samples[i] = previous[i] * oldGain + current[i] * newGain;
        }
    }
    else
    {
        std::copy(current, current + numSamples, samples);
    }

    updateFilters(false);
    highPass.process(samples, numSamples);
    lowPass.process(samples, numSamples);
    level.apply(samples, numSamples);
}

} // namespace dsg
