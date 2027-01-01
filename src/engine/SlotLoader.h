#pragma once

#include "dsp/CabImpulse.h"
#include "dsp/NamModel.h"
#include "engine/SpscQueue.h"

#include <juce_core/juce_core.h>

#include <atomic>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <optional>
#include <vector>

namespace dsg
{

enum class SlotKind
{
    amp,
    cab,
    pedal, // the Copycat pedal's NAM capture (slot 0 only)
    space  // the Space pedal's room IR (slot 0 only)
};

/**
    Loads amp captures and cab IRs on its own background thread and hands
    them to the audio thread without locks.

    Message thread -> request() -> [loader thread: read, validate, prepare]
        -> installs queue (lock-free) -> audio thread popInstall()
    Audio thread -> dispose() -> garbage queue (lock-free) -> loader thread deletes.

    Every request also produces an Outcome for the UI (success or a clear error).
*/
class SlotLoader : private juce::Thread
{
public:
    struct Request
    {
        SlotKind kind = SlotKind::amp;
        int slot = 0;
        juce::File file;     // empty file = clear the slot
        std::uint64_t id = 0;
    };

    struct Install
    {
        SlotKind kind = SlotKind::amp;
        int slot = 0;
        NamModel* amp = nullptr;   // owned by whoever pops it (amp and pedal captures)
        CabImpulse* cab = nullptr; // owned by whoever pops it (cab and space IRs)
        bool clear = false;
        double sampleRate = 0.0;   // rate the item was prepared for
        std::uint64_t id = 0;
    };

    struct Outcome
    {
        SlotKind kind = SlotKind::amp;
        int slot = 0;
        juce::File file;
        std::uint64_t id = 0;
        bool success = false;
        juce::String error;
        juce::String description; // e.g. "WaveNet, 48 kHz, loudness -26.4 dB"
    };

    SlotLoader();
    ~SlotLoader() override;

    /** Message thread. Requests wait until a session rate is known. */
    void setSessionFormat(double sampleRate, int maxBlockSize);

    /** Any thread. Amp captures loaded from now on are oversampled this many times (1, 2 or 4). */
    void setAmpOversampling(int factor) noexcept { ampOversampling.store(factor, std::memory_order_relaxed); }

    /** Message thread. A newer request for the same slot replaces a pending one. */
    std::uint64_t request(SlotKind kind, int slot, const juce::File& file);

    /** Audio thread. */
    std::optional<Install> popInstall() noexcept { return installs.pop(); }

    /** Audio thread. Never deletes; the loader thread does. */
    void dispose(NamModel* model) noexcept;
    void dispose(CabImpulse* impulse) noexcept;

    /** Message thread: results since the last call. */
    std::vector<Outcome> takeOutcomes();

    /** True while requests are pending or being loaded. Any thread. */
    bool isBusy() const noexcept { return busy.load(std::memory_order_acquire) > 0; }

    /**
        Message thread, audio stopped (prepareToPlay): hands every waiting install
        to `handler`, which takes ownership.
    */
    void drainInstalls(const std::function<void(Install&)>& handler);

    /** Message thread, audio stopped: deletes everything the audio thread disposed. */
    void collectGarbageNow() noexcept;

private:
    struct Garbage
    {
        NamModel* amp = nullptr;
        CabImpulse* cab = nullptr;
    };

    void run() override;
    void load(const Request& request, double sampleRate, int maxBlockSize);
    void publish(Install install, Outcome outcome);
    void deleteGarbage() noexcept;

    std::mutex requestMutex;
    std::deque<Request> requests;
    std::uint64_t nextId = 1;

    std::mutex outcomeMutex;
    std::vector<Outcome> outcomes;

    SpscQueue<Install, 64> installs;
    SpscQueue<Garbage, 256> garbage;
    std::atomic<int> garbageDropped { 0 };

    std::atomic<double> sessionRate { 0.0 };
    std::atomic<int> sessionBlock { 0 };
    std::atomic<int> ampOversampling { 1 };
    std::atomic<int> busy { 0 };
    juce::WaitableEvent wakeUp;
};

} // namespace dsg
