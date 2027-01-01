#include "engine/Engine.h"

namespace dsg
{

const juce::Identifier Engine::slotsTreeType { "Slots" };

namespace
{
const juce::Identifier slotType { "Slot" };
const juce::Identifier kindProperty { "kind" };
const juce::Identifier indexProperty { "index" };
const juce::Identifier pathProperty { "path" };

constexpr double gainRampSeconds = 0.02;

bool sameRate(double a, double b) noexcept
{
    return std::abs(a - b) < 0.5;
}
} // namespace

Engine::Engine() = default;

// Members are destroyed in reverse order: the stages (and their models) go first,
// then the loader stops its thread and frees anything still queued.
Engine::~Engine() = default;

void Engine::prepare(double newSampleRate, int maxBlockSize)
{
    const bool rateChanged = ! sameRate(newSampleRate, sampleRate);
    sampleRate = newSampleRate;
    maxBlock = maxBlockSize;

    // Audio is stopped: take any finished loads directly.
    juce::BigInteger cabsToReload, spacesToReload;

    loader.drainInstalls([&](SlotLoader::Install& install)
    {
        if (install.kind == SlotKind::amp || install.kind == SlotKind::pedal)
        {
            if (install.amp != nullptr && ! sameRate(install.sampleRate, sampleRate))
                install.amp->prepare(sampleRate, maxBlock);

            auto* model = install.clear ? nullptr : install.amp;
            delete (install.kind == SlotKind::amp ? amp.installModel(install.slot, model) : pedalboard.installCapture(install.slot, model));
        }
        else if (install.kind == SlotKind::space)
        {
            if (install.clear)
                pedalboard.clearSpace(install.slot);
            else if (install.cab != nullptr)
            {
                if (! sameRate(install.sampleRate, sampleRate))
                    spacesToReload.setBit(install.slot);

                pedalboard.installSpace(install.slot, *install.cab);
                delete install.cab;
            }
        }
        else if (install.clear)
        {
            cab.clearSlot(install.slot);
        }
        else if (install.cab != nullptr)
        {
            if (! sameRate(install.sampleRate, sampleRate))
                cabsToReload.setBit(install.slot);

            cab.installImpulse(install.slot, *install.cab);
            delete install.cab;
        }
    });

    // Captures already in the slots: prepare them for the new rate and block size.
    for (int slot = 0; slot < numSlots; ++slot)
        if (auto* model = amp.getModel(slot))
            model->prepare(sampleRate, maxBlock);

    for (int copy = 0; copy < maxPedalCopies; ++copy)
        if (auto* model = pedalboard.getCapture(copy))
            model->prepare(sampleRate, maxBlock);

    amp.prepare(sampleRate, maxBlock);

    while (auto* finished = amp.popDisposal())
        delete finished;

    cab.prepare(sampleRate, maxBlock);
    pedalboard.prepare(sampleRate, maxBlock);

    for (int copy = 0; copy < maxPedalCopies; ++copy)
        while (auto* finished = pedalboard.popCaptureDisposal(copy))
            delete finished;

    cleanInput.assign((size_t) maxBlock, 0.0f);
    rightScratch.assign((size_t) maxBlock, 0.0f);
    ampDry.assign((size_t) maxBlock, 0.0f);
    ampDryDelay.prepare(maxAmpLatency);
    ampMix.prepare(sampleRate, 0.01);
    gate.prepare(sampleRate);
    tunerInput.prepare(sampleRate);
    inputGain.prepare(sampleRate, gainRampSeconds, inputGain.getTarget());
    outputVolume.prepare(sampleRate, gainRampSeconds, outputVolume.getTarget());
    muteGain.prepare(sampleRate, gainRampSeconds, muteGain.getTarget());

    loader.collectGarbageNow();
    loader.setSessionFormat(sampleRate, maxBlock);

    // JUCE re-resamples installed IRs in prepare(), with a simpler method than ours:
    // reload them so they get our band-limited resampling at the new rate.
    if (rateChanged)
    {
        for (int slot = 0; slot < numSlots; ++slot)
        {
            const auto status = getSlotStatus(SlotKind::cab, slot);

            if (status.state == SlotStatus::State::loaded)
                cabsToReload.setBit(slot);
        }
    }

    for (int copy = 0; copy < maxPedalCopies; ++copy)
    {
        const auto status = getSlotStatus(SlotKind::space, copy);

        if (rateChanged && status.state == SlotStatus::State::loaded)
            spacesToReload.setBit(copy);

        if (spacesToReload[copy])
        {
            const auto file = status.state == SlotStatus::State::loading ? status.pendingFile : status.file;

            if (file.existsAsFile())
                requestLoad(SlotKind::space, copy, file);
        }
    }

    for (int slot = 0; slot < numSlots; ++slot)
    {
        if (cabsToReload[slot])
        {
            const auto status = getSlotStatus(SlotKind::cab, slot);
            const auto file = status.state == SlotStatus::State::loading ? status.pendingFile : status.file;

            if (file.existsAsFile())
                requestLoad(SlotKind::cab, slot, file);
        }
    }
}

//==============================================================================
void Engine::applyInstall(SlotLoader::Install& install) noexcept
{
    const unsigned bit = 1u << (unsigned) install.slot;

    if (install.kind == SlotKind::amp)
    {
        if (install.clear)
        {
            loader.dispose(amp.installModel(install.slot, nullptr));
            return;
        }

        if (! sameRate(install.sampleRate, sampleRate))
        {
            staleAmpSlots.fetch_or(bit, std::memory_order_relaxed); // prepared for an old rate: reload
            loader.dispose(install.amp);
            return;
        }

        loader.dispose(amp.installModel(install.slot, install.amp));
        return;
    }

    if (install.kind == SlotKind::pedal)
    {
        if (install.clear)
        {
            loader.dispose(pedalboard.installCapture(install.slot, nullptr));
            return;
        }

        if (! sameRate(install.sampleRate, sampleRate))
        {
            staleCaptures.fetch_or(bit, std::memory_order_relaxed);
            loader.dispose(install.amp);
            return;
        }

        loader.dispose(pedalboard.installCapture(install.slot, install.amp));
        return;
    }

    if (install.kind == SlotKind::space)
    {
        if (install.clear)
        {
            pedalboard.clearSpace(install.slot);
            return;
        }

        if (! sameRate(install.sampleRate, sampleRate))
        {
            staleSpaces.fetch_or(bit, std::memory_order_relaxed);
            loader.dispose(install.cab);
            return;
        }

        pedalboard.installSpace(install.slot, *install.cab); // moves the samples out
        loader.dispose(install.cab);
        return;
    }

    if (install.clear)
    {
        cab.clearSlot(install.slot);
        return;
    }

    if (! sameRate(install.sampleRate, sampleRate))
    {
        staleCabSlots.fetch_or(bit, std::memory_order_relaxed);
        loader.dispose(install.cab);
        return;
    }

    cab.installImpulse(install.slot, *install.cab); // moves the samples out
    loader.dispose(install.cab);                    // the empty shell is freed off the audio thread
}

void Engine::process(float* samples, int numSamples, const Settings& settings) noexcept
{
    process(samples, nullptr, numSamples, settings); // null: the sides are added up below (PedalContext::monoOutput)

    // Mono out: the average of both sides of the stereo pedals.
    const float* right = rightScratch.data();

    for (int i = 0; i < numSamples; ++i)
        samples[i] = 0.5f * (samples[i] + right[i]);
}

void Engine::process(float* left, float* right, int numSamples, const Settings& settings) noexcept
{
    jassert(numSamples <= maxBlock);

    const bool monoOutput = right == nullptr;

    if (monoOutput)
        right = rightScratch.data();

    while (auto install = loader.popInstall())
        applyInstall(*install);

    pedalboard.beginBlock();

    inputGain.setTarget(juce::Decibels::decibelsToGain(settings.inputGainDb));
    inputGain.apply(left, numSamples);

    // The tuner and the extra gate listen to the clean input, before the input gate.
    tunerInput.push(left, numSamples);
    std::copy(left, left + numSamples, cleanInput.data());

    PedalContext context;
    context.cleanInput = cleanInput.data();
    context.tempoBpm = settings.tempoBpm;
    context.monoOutput = monoOutput;

    gate.setSettings(settings.gate);
    gate.process(left, left, numSamples);

    pedalboard.processPre(left, numSamples, settings.pedals, context);

    amp.setSettings(settings.amp);
    processAmp(left, numSamples, settings.ampOn);

    cab.setSettings(settings.cab);
    cab.process(left, numSamples);

    // From here on, stereo.
    std::copy(left, left + numSamples, right);
    float* channels[] = { left, right };
    pedalboard.processPost(channels, 2, numSamples, settings.pedals, context);

    outputVolume.setTarget(juce::Decibels::decibelsToGain(settings.outputVolumeDb, -60.0f));
    muteGain.setTarget(settings.muted ? 0.0f : 1.0f);

    for (int i = 0; i < numSamples; ++i)
    {
        const float g = outputVolume.next() * muteGain.next();
        left[i] *= g;
        right[i] *= g;
    }

    while (auto* finished = amp.popDisposal())
        loader.dispose(finished);

    for (int copy = 0; copy < maxPedalCopies; ++copy)
        while (auto* finished = pedalboard.popCaptureDisposal(copy))
            loader.dispose(finished);
}

void Engine::processAmp(float* samples, int numSamples, bool on) noexcept
{
    // Off: the amp's input goes on, delayed by the amp's latency so the latency never changes; the
    // amp is not processed once faded out. On and off crossfade in 10 ms.
    ampMix.setTarget(on ? 1.0f : 0.0f);
    const int latency = std::min(amp.getLatencySamples(), maxAmpLatency);

    for (int i = 0; i < numSamples; ++i)
    {
        ampDry[(size_t) i] = latency > 0 ? ampDryDelay.readInteger(latency) : samples[i];
        ampDryDelay.push(samples[i]);
    }

    if (! ampMix.isMoving() && ampMix.get() <= 0.0f)
    {
        std::copy(ampDry.begin(), ampDry.begin() + numSamples, samples);
        return;
    }

    amp.process(samples, numSamples);

    if (ampMix.isMoving() || ampMix.get() < 1.0f)
    {
        for (int i = 0; i < numSamples; ++i)
        {
            const float m = ampMix.next();
            samples[i] = ampDry[(size_t) i] * (1.0f - m) + samples[i] * m;
        }
    }
}

void Engine::resetAfterFault() noexcept
{
    gate.reset();
    amp.resetFilters();
    cab.reset();
    pedalboard.reset();
}

//==============================================================================
Engine::SlotStatus& Engine::statusFor(SlotKind kind, int slot) noexcept
{
    return (kind == SlotKind::amp ? ampStatus : kind == SlotKind::cab ? cabStatus : kind == SlotKind::pedal ? pedalStatus : spaceStatus)[(size_t) slot];
}

Engine::SlotStatus Engine::getSlotStatus(SlotKind kind, int slot) const
{
    const std::lock_guard<std::mutex> lock(statusMutex);
    return (kind == SlotKind::amp ? ampStatus : kind == SlotKind::cab ? cabStatus : kind == SlotKind::pedal ? pedalStatus : spaceStatus)[(size_t) slot];
}

void Engine::requestLoad(SlotKind kind, int slot, const juce::File& file)
{
    jassert(slot >= 0 && slot < numSlots);
    const std::lock_guard<std::mutex> lock(statusMutex);
    auto& status = statusFor(kind, slot);
    status.pendingId = loader.request(kind, slot, file);
    status.pendingFile = file;
    status.error = {};
    status.state = SlotStatus::State::loading;
}

void Engine::setAmpOversampling(int factor)
{
    if (factor == ampOversampling)
        return;

    ampOversampling = factor;
    loader.setAmpOversampling(factor);

    for (int slot = 0; slot < numSlots; ++slot)
    {
        const auto status = getSlotStatus(SlotKind::amp, slot);
        const auto file = status.state == SlotStatus::State::loading ? status.pendingFile : status.file;

        if (status.state != SlotStatus::State::missing && file.existsAsFile())
            requestLoad(SlotKind::amp, slot, file);
    }
}

bool Engine::update()
{
    bool changed = false;

    {
        const auto outcomes = loader.takeOutcomes();
        const std::lock_guard<std::mutex> lock(statusMutex);

        for (const auto& outcome : outcomes)
        {
            auto& status = statusFor(outcome.kind, outcome.slot);

            if (outcome.id != status.pendingId)
                continue; // superseded by a newer request

            status.pendingId = 0;
            status.pendingFile = juce::File();
            changed = true;

            if (outcome.success)
            {
                status.file = outcome.file;
                status.detail = outcome.description;
                status.error = {};
                status.state = outcome.file == juce::File() ? SlotStatus::State::empty : SlotStatus::State::loaded;
            }
            else
            {
                // The previous capture (if any) keeps playing.
                status.error = outcome.error;
                status.state = status.file.existsAsFile() && status.detail.isNotEmpty() ? SlotStatus::State::loaded
                                                                                        : SlotStatus::State::failed;
            }
        }
    }

    // Loads that finished for an old sample rate, and captures that produced invalid audio.
    const unsigned staleAmps = staleAmpSlots.exchange(0u, std::memory_order_relaxed);
    const unsigned staleCabs = staleCabSlots.exchange(0u, std::memory_order_relaxed);
    const unsigned failedAmps = amp.takeFailedSlots();
    const unsigned staleSpaceCopies = staleSpaces.exchange(0u, std::memory_order_relaxed);
    const unsigned staleCaptureCopies = staleCaptures.exchange(0u, std::memory_order_relaxed);

    for (int copy = 0; copy < maxPedalCopies; ++copy)
    {
        const unsigned bit = 1u << (unsigned) copy;

        if (staleSpaceCopies & bit)
        {
            const auto file = getSlotStatus(SlotKind::space, copy).file;

            if (file.existsAsFile())
                requestLoad(SlotKind::space, copy, file);

            changed = true;
        }

        const bool captureFailed = pedalboard.takeCaptureFailed(copy);

        if ((staleCaptureCopies & bit) || captureFailed)
        {
            const auto file = getSlotStatus(SlotKind::pedal, copy).file;

            if (file.existsAsFile())
                requestLoad(SlotKind::pedal, copy, file);

            if (captureFailed)
            {
                const std::lock_guard<std::mutex> lock(statusMutex);
                pedalStatus[(size_t) copy].error = "The capture produced invalid audio and was reloaded.";
            }

            changed = true;
        }
    }

    for (int slot = 0; slot < numSlots; ++slot)
    {
        const unsigned bit = 1u << (unsigned) slot;

        if ((staleAmps | failedAmps) & bit)
        {
            const auto file = getSlotStatus(SlotKind::amp, slot).file;

            if (file.existsAsFile())
                requestLoad(SlotKind::amp, slot, file);

            if (failedAmps & bit)
            {
                const std::lock_guard<std::mutex> lock(statusMutex);
                ampStatus[(size_t) slot].error = "The capture produced invalid audio and was reloaded.";
            }

            changed = true;
        }

        if (staleCabs & bit)
        {
            const auto file = getSlotStatus(SlotKind::cab, slot).file;

            if (file.existsAsFile())
                requestLoad(SlotKind::cab, slot, file);

            changed = true;
        }
    }

    return changed;
}

//==============================================================================
juce::ValueTree Engine::saveSlots() const
{
    juce::ValueTree tree(slotsTreeType);
    const std::lock_guard<std::mutex> lock(statusMutex);

    const auto add = [&tree](const char* kind, int index, const SlotStatus& status)
    {
        const auto file = status.state == SlotStatus::State::loading ? status.pendingFile : status.file;

        if (file == juce::File())
            return;

        juce::ValueTree slot(slotType);
        slot.setProperty(kindProperty, kind, nullptr);
        slot.setProperty(indexProperty, index, nullptr);
        slot.setProperty(pathProperty, file.getFullPathName(), nullptr);
        tree.appendChild(slot, nullptr);
    };

    for (int i = 0; i < numSlots; ++i)
    {
        add("amp", i, ampStatus[(size_t) i]);
        add("cab", i, cabStatus[(size_t) i]);
    }

    for (int copy = 0; copy < maxPedalCopies; ++copy)
    {
        add("pedal", copy, pedalStatus[(size_t) copy]);
        add("space", copy, spaceStatus[(size_t) copy]);
    }

    return tree;
}

void Engine::restoreSlots(const juce::ValueTree& slotsTree)
{
    std::array<juce::File, numSlots> amps, cabs, pedals, spaces;

    for (const auto& child : slotsTree)
    {
        if (! child.hasType(slotType))
            continue;

        const int index = child.getProperty(indexProperty, -1);
        const auto kind = child.getProperty(kindProperty).toString();
        const auto path = child.getProperty(pathProperty).toString();

        if (index < 0 || index >= numSlots || ! juce::File::isAbsolutePath(path))
            continue;

        (kind == "amp" ? amps : kind == "pedal" ? pedals : kind == "space" ? spaces : cabs)[(size_t) index] = juce::File(path);
    }

    const auto restore = [this](SlotKind kind, int slot, const juce::File& file)
    {
        const auto current = getSlotStatus(kind, slot);

        if (file == juce::File())
        {
            if (current.state != SlotStatus::State::empty)
                requestLoad(kind, slot, {}); // the restored state has nothing here

            return;
        }

        if (! file.existsAsFile())
        {
            requestLoad(kind, slot, {}); // do not keep playing something else
            const std::lock_guard<std::mutex> lock(statusMutex);
            auto& status = statusFor(kind, slot);
            status.pendingId = 0;
            status.state = SlotStatus::State::missing;
            status.file = file;
            status.detail = {};
            status.error = "File not found: " + file.getFullPathName();
            return;
        }

        if (current.state == SlotStatus::State::loaded && current.file == file)
            return; // already playing this file

        requestLoad(kind, slot, file);
    };

    for (int i = 0; i < numSlots; ++i)
    {
        restore(SlotKind::amp, i, amps[(size_t) i]);
        restore(SlotKind::cab, i, cabs[(size_t) i]);
    }

    for (int copy = 0; copy < maxPedalCopies; ++copy)
    {
        restore(SlotKind::pedal, copy, pedals[(size_t) copy]);
        restore(SlotKind::space, copy, spaces[(size_t) copy]);
    }
}

} // namespace dsg
