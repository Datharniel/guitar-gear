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
    juce::BigInteger cabsToReload;
    bool spaceToReload = false;

    loader.drainInstalls([&](SlotLoader::Install& install)
    {
        if (install.kind == SlotKind::amp || install.kind == SlotKind::pedal)
        {
            if (install.amp != nullptr && ! sameRate(install.sampleRate, sampleRate))
                install.amp->prepare(sampleRate, maxBlock);

            auto* model = install.clear ? nullptr : install.amp;
            delete (install.kind == SlotKind::amp ? amp.installModel(install.slot, model) : pedalboard.installCapture(model));
        }
        else if (install.kind == SlotKind::space)
        {
            if (install.clear)
                pedalboard.clearSpace();
            else if (install.cab != nullptr)
            {
                if (! sameRate(install.sampleRate, sampleRate))
                    spaceToReload = true;

                pedalboard.installSpace(*install.cab);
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

    if (auto* model = pedalboard.getCapture())
        model->prepare(sampleRate, maxBlock);

    amp.prepare(sampleRate, maxBlock);

    while (auto* finished = amp.popDisposal())
        delete finished;

    cab.prepare(sampleRate, maxBlock);
    pedalboard.prepare(sampleRate, maxBlock);

    while (auto* finished = pedalboard.popCaptureDisposal())
        delete finished;
    cleanInput.assign((size_t) maxBlock, 0.0f);
    rightScratch.assign((size_t) maxBlock, 0.0f);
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

    if (rateChanged && getSlotStatus(SlotKind::space, 0).state == SlotStatus::State::loaded)
        spaceToReload = true;

    if (spaceToReload)
    {
        const auto status = getSlotStatus(SlotKind::space, 0);
        const auto file = status.state == SlotStatus::State::loading ? status.pendingFile : status.file;

        if (file.existsAsFile())
            requestLoad(SlotKind::space, 0, file);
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
            loader.dispose(pedalboard.installCapture(nullptr));
            return;
        }

        if (! sameRate(install.sampleRate, sampleRate))
        {
            staleCapture.store(true, std::memory_order_relaxed);
            loader.dispose(install.amp);
            return;
        }

        loader.dispose(pedalboard.installCapture(install.amp));
        return;
    }

    if (install.kind == SlotKind::space)
    {
        if (install.clear)
        {
            pedalboard.clearSpace();
            return;
        }

        if (! sameRate(install.sampleRate, sampleRate))
        {
            staleSpace.store(true, std::memory_order_relaxed);
            loader.dispose(install.cab);
            return;
        }

        pedalboard.installSpace(*install.cab); // moves the samples out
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
    process(samples, nullptr, numSamples, settings);

    // Mono out: the average of both sides of the stereo pedals.
    const float* right = rightScratch.data();

    for (int i = 0; i < numSamples; ++i)
        samples[i] = 0.5f * (samples[i] + right[i]);
}

void Engine::process(float* left, float* right, int numSamples, const Settings& settings) noexcept
{
    jassert(numSamples <= maxBlock);

    if (right == nullptr)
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

    gate.setSettings(settings.gate);
    gate.process(left, left, numSamples);

    pedalboard.processPre(left, numSamples, settings.pedals, context);

    amp.setSettings(settings.amp);
    amp.process(left, numSamples);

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

    while (auto* finished = pedalboard.popCaptureDisposal())
        loader.dispose(finished);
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
    const bool captureFailed = pedalboard.takeCaptureFailed();

    if (staleSpace.exchange(false, std::memory_order_relaxed))
    {
        const auto file = getSlotStatus(SlotKind::space, 0).file;

        if (file.existsAsFile())
            requestLoad(SlotKind::space, 0, file);

        changed = true;
    }

    if (staleCapture.exchange(false, std::memory_order_relaxed) || captureFailed)
    {
        const auto file = getSlotStatus(SlotKind::pedal, 0).file;

        if (file.existsAsFile())
            requestLoad(SlotKind::pedal, 0, file);

        if (captureFailed)
        {
            const std::lock_guard<std::mutex> lock(statusMutex);
            pedalStatus[0].error = "The capture produced invalid audio and was reloaded.";
        }

        changed = true;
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

    add("pedal", 0, pedalStatus[0]);
    add("space", 0, spaceStatus[0]);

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

    restore(SlotKind::pedal, 0, pedals[0]);
    restore(SlotKind::space, 0, spaces[0]);
}

} // namespace dsg
