#include "engine/SlotLoader.h"

namespace dsg
{

namespace
{
juce::String describe(const NamModel& model)
{
    const auto& info = model.getInfo();
    juce::String text = info.architecture + ", "
                      + juce::String(info.modelSampleRate / 1000.0, 1) + " kHz"
                      + (info.sampleRateKnown ? "" : " (assumed)");

    if (info.loudnessDb.has_value())
        text << ", loudness " << juce::String(*info.loudnessDb, 1) << " dB";

    if (info.oversampling > 1)
        text << ", oversampled " << juce::String(info.oversampling) << "x";

    if (model.isResampling())
        text << ", resampled (+" << model.getLatencySamples() << " samples)";

    return text;
}

juce::String describe(const CabImpulse& impulse)
{
    juce::String text = juce::String(impulse.buffer.getNumSamples() * 1000.0 / impulse.sampleRate, 0) + " ms, "
                      + juce::String(impulse.fileSampleRate / 1000.0, 1) + " kHz";

    if (impulse.fileChannels > 1)
        text << ", stereo file (left channel used)";

    if (impulse.truncated)
        text << ", cut to " << juce::String((int) (CabImpulse::maxSeconds * 1000.0)) << " ms";

    return text;
}
} // namespace

SlotLoader::SlotLoader()
    : juce::Thread("Slot loader")
{
    startThread(juce::Thread::Priority::low);
}

SlotLoader::~SlotLoader()
{
    signalThreadShouldExit();
    wakeUp.signal();
    stopThread(5000);

    // Nothing else runs now: free whatever is still in flight.
    while (auto install = installs.pop())
    {
        delete install->amp;
        delete install->cab;
    }

    deleteGarbage();
}

void SlotLoader::setSessionFormat(double sampleRate, int maxBlockSize)
{
    sessionBlock.store(maxBlockSize, std::memory_order_relaxed);
    sessionRate.store(sampleRate, std::memory_order_release);
    wakeUp.signal();
}

std::uint64_t SlotLoader::request(SlotKind kind, int slot, const juce::File& file)
{
    std::uint64_t id = 0;

    {
        const std::lock_guard<std::mutex> lock(requestMutex);

        // A newer request for the same slot makes a pending one pointless.
        for (auto it = requests.begin(); it != requests.end();)
        {
            if (it->kind == kind && it->slot == slot)
            {
                it = requests.erase(it);
                busy.fetch_sub(1, std::memory_order_acq_rel);
            }
            else
            {
                ++it;
            }
        }

        id = nextId++;
        requests.push_back({ kind, slot, file, id });
        busy.fetch_add(1, std::memory_order_acq_rel);
    }

    wakeUp.signal();
    return id;
}

void SlotLoader::dispose(NamModel* model) noexcept
{
    if (model != nullptr && ! garbage.push({ model, nullptr }))
        garbageDropped.fetch_add(1, std::memory_order_relaxed); // leaks rather than deleting on the audio thread
}

void SlotLoader::dispose(CabImpulse* impulse) noexcept
{
    if (impulse != nullptr && ! garbage.push({ nullptr, impulse }))
        garbageDropped.fetch_add(1, std::memory_order_relaxed);
}

std::vector<SlotLoader::Outcome> SlotLoader::takeOutcomes()
{
    const std::lock_guard<std::mutex> lock(outcomeMutex);
    return std::exchange(outcomes, {});
}

void SlotLoader::drainInstalls(const std::function<void(Install&)>& handler)
{
    while (auto install = installs.pop())
        handler(*install);
}

void SlotLoader::collectGarbageNow() noexcept
{
    deleteGarbage();
}

void SlotLoader::deleteGarbage() noexcept
{
    while (auto item = garbage.pop())
    {
        delete item->amp;
        delete item->cab;
    }
}

void SlotLoader::run()
{
    while (! threadShouldExit())
    {
        wakeUp.wait(50);
        deleteGarbage();

        const double rate = sessionRate.load(std::memory_order_acquire);
        const int block = sessionBlock.load(std::memory_order_relaxed);

        if (rate <= 0.0)
            continue; // no session yet: requests wait

        while (! threadShouldExit())
        {
            Request next;

            {
                const std::lock_guard<std::mutex> lock(requestMutex);

                if (requests.empty())
                    break;

                next = requests.front();
                requests.pop_front();
            }

            load(next, rate, block);
            busy.fetch_sub(1, std::memory_order_acq_rel);
            deleteGarbage();
        }
    }
}

void SlotLoader::load(const Request& request, double sampleRate, int maxBlockSize)
{
    Install install { request.kind, request.slot, nullptr, nullptr, false, sampleRate, request.id };
    Outcome outcome { request.kind, request.slot, request.file, request.id, false, {}, {} };

    if (request.file == juce::File())
    {
        install.clear = true;
        outcome.success = true;
        publish(install, outcome);
        return;
    }

    if (request.kind == SlotKind::amp || request.kind == SlotKind::pedal)
    {
        auto result = NamModel::load(request.file, sampleRate, maxBlockSize,
                                     request.kind == SlotKind::amp ? ampOversampling.load(std::memory_order_relaxed) : 1);

        if (result.model == nullptr)
        {
            outcome.error = result.error;
            publish(install, outcome); // install stays empty: the audio thread ignores it
            return;
        }

        outcome.description = describe(*result.model);
        install.amp = result.model.release();
    }
    else
    {
        auto result = request.kind == SlotKind::space ? CabImpulse::loadSpace(request.file, sampleRate) : CabImpulse::load(request.file, sampleRate);

        if (result.impulse == nullptr)
        {
            outcome.error = result.error;
            publish(install, outcome);
            return;
        }

        outcome.description = describe(*result.impulse);
        install.cab = result.impulse.release();
    }

    outcome.success = true;
    publish(install, outcome);
}

void SlotLoader::publish(Install install, Outcome outcome)
{
    const bool hasPayload = install.amp != nullptr || install.cab != nullptr || install.clear;

    if (hasPayload)
    {
        // The audio thread drains this queue every block; it only fills up if audio has stopped.
        while (! installs.push(install))
        {
            if (threadShouldExit())
            {
                delete install.amp;
                delete install.cab;
                return;
            }

            juce::Thread::sleep(5);
        }
    }

    const std::lock_guard<std::mutex> lock(outcomeMutex);
    outcomes.push_back(std::move(outcome));
}

} // namespace dsg
