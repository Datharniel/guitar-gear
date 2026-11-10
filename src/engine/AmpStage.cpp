#include "engine/AmpStage.h"

#include <juce_audio_basics/juce_audio_basics.h>

namespace dsg
{

AmpStage::AmpStage() = default;

AmpStage::~AmpStage()
{
    for (auto& slot : slots)
    {
        delete slot.model;
        delete slot.retiring;
    }

    for (auto* model : disposals)
        delete model;
}

void AmpStage::prepare(double newSampleRate, int maxBlockSize)
{
    sampleRate = newSampleRate;
    maxBlock = maxBlockSize;

    const auto blockSize = (size_t) maxBlockSize;

    for (auto& slot : slots)
    {
        // A replacement that was still fading out is finished: hand the old model back.
        if (slot.retiring != nullptr)
            pushDisposal(std::exchange(slot.retiring, nullptr));

        slot.input.assign(blockSize, 0.0f);
        slot.output.assign(blockSize, 0.0f);
        slot.retiringOutput.assign(blockSize, 0.0f);
        slot.delayLine.assign((size_t) maxAlignmentDelay + 1, 0.0f);
        slot.delayWrite = 0;
        slot.inputGain.prepare(sampleRate, 0.02, 1.0f);
        slot.outputGain.prepare(sampleRate, 0.02, 1.0f);
        slot.replaceFade.prepare(sampleRate, crossfadeSeconds);
        slot.activity = Activity::idle;
        slot.coolingRemaining = 0;
        slot.inputFadeRemaining = 0;
    }

    dryInput.assign(blockSize, 0.0f);
    dryDelayed.assign(blockSize, 0.0f);
    dryDelayLine.assign((size_t) maxAlignmentDelay + 1, 0.0f);
    dryDelayWrite = 0;
    scratch.assign(blockSize, 0.0f);

    fade.prepare(sampleRate, crossfadeSeconds);
    dcBlocker.prepare(sampleRate);
    toneStack.setKnobs(settings.bass, settings.middle, settings.treble);
    toneStack.prepare(sampleRate);
    level.prepare(sampleRate, 0.02, juce::Decibels::decibelsToGain(settings.levelDb));

    currentSource = previousSource = wantedSource();

    if (currentSource >= 0)
        slots[(size_t) currentSource].activity = Activity::playing;

    for (int i = 0; i < numSlots; ++i)
    {
        updateSlotGains(i);
        auto& slot = slots[(size_t) i];
        slot.inputGain.prepare(sampleRate, 0.02, slot.inputGain.getTarget());
        slot.outputGain.prepare(sampleRate, 0.02, slot.outputGain.getTarget());
    }

    updateLatency();
}

NamModel* AmpStage::installModel(int index, NamModel* model) noexcept
{
    jassert(index >= 0 && index < numSlots);
    auto& slot = slots[(size_t) index];
    NamModel* old = slot.model;

    const bool audible = index == currentSource || (fade.isActive() && index == previousSource);

    if (audible && old != nullptr)
    {
        // Crossfade from the old model to the new one (or to silence when clearing).
        NamModel* stillFading = slot.retiring;
        slot.retiring = old;
        slot.retiringGain = slot.outputGain.getCurrent();
        slot.model = model;
        slot.replaceFade.start();
        slot.inputFadeRemaining = (int) (inputFadeSeconds * sampleRate);
        updateSlotGains(index);
        updateLatency();
        return stillFading; // only non-null if two replacements overlap
    }

    slot.model = model;
    slot.activity = Activity::idle;
    slot.coolingRemaining = 0;
    updateSlotGains(index);
    slot.outputGain.prepare(sampleRate, 0.02, slot.outputGain.getTarget());
    slot.inputGain.prepare(sampleRate, 0.02, slot.inputGain.getTarget());
    updateLatency();
    return old;
}

void AmpStage::setSettings(const Settings& newSettings) noexcept
{
    settings = newSettings;
    settings.activeSlot = juce::jlimit(0, numSlots - 1, settings.activeSlot);
    toneStack.setKnobs(settings.bass, settings.middle, settings.treble);
    level.setTarget(juce::Decibels::decibelsToGain(settings.levelDb));

    for (int i = 0; i < numSlots; ++i)
        updateSlotGains(i);
}

void AmpStage::updateSlotGains(int index) noexcept
{
    auto& slot = slots[(size_t) index];
    float inputDb = settings.gainDb;
    float outputDb = 0.0f;

    if (slot.model != nullptr)
    {
        const auto& info = slot.model->getInfo();

        if (settings.calibrate && info.inputLevelDbu.has_value())
            inputDb += settings.interfaceInputDbu - (float) *info.inputLevelDbu;

        if (settings.normalise && info.loudnessDb.has_value())
            outputDb = normalisedLoudnessDb - (float) *info.loudnessDb;
    }

    slot.inputGain.setTarget(juce::Decibels::decibelsToGain(inputDb));
    slot.outputGain.setTarget(juce::Decibels::decibelsToGain(outputDb));
}

void AmpStage::updateLatency() noexcept
{
    int maximum = 0;

    for (const auto& slot : slots)
        if (slot.model != nullptr)
            maximum = std::max(maximum, slot.model->getLatencySamples());

    maximum = std::min(maximum, maxAlignmentDelay);

    for (auto& slot : slots)
    {
        const int own = slot.model != nullptr ? slot.model->getLatencySamples() : 0;
        slot.alignmentDelay = juce::jlimit(0, maxAlignmentDelay, maximum - own);
    }

    latency.store(maximum, std::memory_order_relaxed);
}

int AmpStage::wantedSource() const noexcept
{
    return slots[(size_t) settings.activeSlot].model != nullptr ? settings.activeSlot : -1;
}

const float* AmpStage::sourceOutput(int source) const noexcept
{
    return source < 0 ? dryDelayed.data() : slots[(size_t) source].output.data();
}

void AmpStage::startPlaying(Slot& slot) noexcept
{
    slot.activity = Activity::playing;
    slot.coolingRemaining = 0;
    slot.inputFadeRemaining = (int) (inputFadeSeconds * sampleRate);
}

void AmpStage::coolDown(Slot& slot, int numSamples) noexcept
{
    if (slot.model == nullptr)
    {
        slot.activity = Activity::idle;
        return;
    }

    const int count = std::min(slot.coolingRemaining, numSamples);
    slot.model->processSilence(count);
    slot.coolingRemaining -= count;

    if (slot.coolingRemaining <= 0)
        slot.activity = Activity::idle;
}

bool AmpStage::renderSlot(int index, const float* input, int numSamples) noexcept
{
    auto& slot = slots[(size_t) index];
    bool ok = true;

    std::copy(input, input + numSamples, slot.input.begin());
    slot.inputGain.apply(slot.input.data(), numSamples);

    // The retiring model hears the signal without the fade-in.
    if (slot.retiring != nullptr)
    {
        ok = slot.retiring->process(slot.input.data(), slot.retiringOutput.data(), numSamples) && ok;

        for (int i = 0; i < numSamples; ++i)
            slot.retiringOutput[(size_t) i] *= slot.retiringGain;
    }

    if (slot.inputFadeRemaining > 0)
    {
        const int fadeLength = std::max(1, (int) (inputFadeSeconds * sampleRate));

        for (int i = 0; i < numSamples && slot.inputFadeRemaining > 0; ++i)
            slot.input[(size_t) i] *= 1.0f - (float) slot.inputFadeRemaining-- / (float) fadeLength;
    }

    if (slot.model != nullptr)
    {
        ok = slot.model->process(slot.input.data(), slot.output.data(), numSamples) && ok;
        slot.outputGain.apply(slot.output.data(), numSamples);
    }
    else
    {
        std::fill(slot.output.begin(), slot.output.begin() + numSamples, 0.0f);
    }

    if (slot.retiring != nullptr)
    {
        for (int i = 0; i < numSamples; ++i)
        {
            const auto [oldGain, newGain] = slot.replaceFade.nextGains();
            slot.output[(size_t) i] = slot.retiringOutput[(size_t) i] * oldGain + slot.output[(size_t) i] * newGain;
        }

        if (! slot.replaceFade.isActive())
            pushDisposal(std::exchange(slot.retiring, nullptr));
    }

    // Align slots whose model has less resampling latency than the slowest one.
    if (slot.alignmentDelay > 0)
    {
        const int length = (int) slot.delayLine.size();

        for (int i = 0; i < numSamples; ++i)
        {
            slot.delayLine[(size_t) slot.delayWrite] = slot.output[(size_t) i];
            const int read = (slot.delayWrite - slot.alignmentDelay + length) % length;
            slot.output[(size_t) i] = slot.delayLine[(size_t) read];
            slot.delayWrite = (slot.delayWrite + 1) % length;
        }
    }

    if (! ok)
        failedSlots.fetch_or(1u << (unsigned) index, std::memory_order_relaxed);

    return ok;
}

bool AmpStage::process(float* samples, int numSamples) noexcept
{
    jassert(numSamples <= maxBlock);
    numSamples = std::min(numSamples, maxBlock);
    std::copy(samples, samples + numSamples, dryInput.begin());

    const int wanted = wantedSource();

    if (wanted != currentSource && ! fade.isActive())
    {
        previousSource = currentSource;
        currentSource = wanted;
        fade.start();

        if (currentSource >= 0)
            startPlaying(slots[(size_t) currentSource]);
    }

    bool ok = true;

    for (int i = 0; i < numSlots; ++i)
    {
        auto& slot = slots[(size_t) i];
        const bool audible = i == currentSource || (fade.isActive() && i == previousSource);

        if (audible)
        {
            if (slot.activity != Activity::playing && slot.model != nullptr)
                startPlaying(slot);

            ok = renderSlot(i, dryInput.data(), numSamples) && ok;
            continue;
        }

        if (slot.retiring != nullptr) // left the stage mid-replacement
            pushDisposal(std::exchange(slot.retiring, nullptr));

        if (slot.activity == Activity::playing)
        {
            slot.activity = Activity::cooling;
            slot.coolingRemaining = slot.model != nullptr ? slot.model->getMemorySamples() : 0;
        }

        if (slot.activity == Activity::cooling)
            coolDown(slot, numSamples);
    }

    // The dry path (no model) is delayed like the slowest model, so switching stays aligned.
    {
        const int delay = latency.load(std::memory_order_relaxed);
        const int length = (int) dryDelayLine.size();

        for (int i = 0; i < numSamples; ++i)
        {
            dryDelayLine[(size_t) dryDelayWrite] = dryInput[(size_t) i];
            dryDelayed[(size_t) i] = dryDelayLine[(size_t) ((dryDelayWrite - delay + length) % length)];
            dryDelayWrite = (dryDelayWrite + 1) % length;
        }
    }

    const float* current = sourceOutput(currentSource);

    if (fade.isActive())
    {
        const float* previous = sourceOutput(previousSource);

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

    dcBlocker.process(samples, numSamples);
    toneStack.process(samples, numSamples);
    level.apply(samples, numSamples);
    return ok;
}

void AmpStage::resetFilters() noexcept
{
    dcBlocker.reset();
    toneStack.reset();
    std::fill(dryDelayLine.begin(), dryDelayLine.end(), 0.0f);

    for (auto& slot : slots)
        std::fill(slot.delayLine.begin(), slot.delayLine.end(), 0.0f);
}

void AmpStage::pushDisposal(NamModel* model) noexcept
{
    if (model == nullptr)
        return;

    for (auto& entry : disposals)
    {
        if (entry == nullptr)
        {
            entry = model;
            return;
        }
    }

    jassertfalse; // more than disposals.size() pending: the engine is not draining them
}

NamModel* AmpStage::popDisposal() noexcept
{
    for (auto& entry : disposals)
        if (entry != nullptr)
            return std::exchange(entry, nullptr);

    return nullptr;
}

} // namespace dsg
