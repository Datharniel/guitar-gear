#pragma once

#include "dsp/pedals/PedalDsp.h"
#include "engine/CapturePedal.h"
#include "engine/PedalCatalog.h"
#include "engine/SpacePedal.h"
#include "engine/SpscQueue.h"

#include <juce_core/juce_core.h>

#include <array>
#include <atomic>
#include <bitset>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>

namespace dsg
{

/**
    Which pedals are on the board, in which zone and in which order. Part of a
    preset, not automatable. Plain data, so it can cross to the audio thread
    through a lock-free queue.
*/
/** One bit per pedal unit (PedalUnit::index()). */
using PedalMask = std::bitset<numPedalUnits>;

struct BoardLayout
{
    static_assert(numPedalUnits <= 127, "units are stored as int8");

    std::array<std::int8_t, numPedalUnits> pre {}, post {}; // unit indices
    int numPre = 0, numPost = 0;

    /** What a new preset starts with: no pedals (the player picks the ones he wants). */
    static BoardLayout defaultLayout();

    /** Every pedal in its default zone and order (the engine's own default, tools and tests). */
    static BoardLayout allPedals();

    bool contains(PedalUnit unit) const noexcept;
    std::optional<PedalZone> zoneOf(PedalUnit unit) const noexcept;

    /** Removes the pedal if present, then inserts it into `zone` at `position` (clamped). */
    void place(PedalUnit unit, PedalZone zone, int position) noexcept;
    void remove(PedalUnit unit) noexcept;

    /** The first copy of `type` not on the board, if any is left. */
    std::optional<PedalUnit> freeCopy(PedalType type) const noexcept;

    /** How many copies of `type` are on the board. */
    int countOf(PedalType type) const noexcept;

    std::span<const std::int8_t> zone(PedalZone z) const noexcept
    {
        return z == PedalZone::pre ? std::span<const std::int8_t>(pre.data(), (size_t) numPre)
                                   : std::span<const std::int8_t>(post.data(), (size_t) numPost);
    }

    /** {"pre": ["wah", "overdrive", "overdrive_2", ...], "post": [...]} for presets. */
    juce::var toVar() const;

    /** Unknown names are skipped; a void or malformed value gives the default (empty) layout. */
    static BoardLayout fromVar(const juce::var& value);

    bool operator==(const BoardLayout& other) const noexcept;
};

/**
    The pedals, run in the order of the current layout.

    - Every pedal is created and prepared up front; pedals off the board are
      never processed. A bypassed pedal is not processed either, except
      delays and reverb while their trails ring.
    - Bypass: a 10 ms crossfade between the dry and the processed signal. The
      dry path is delayed by the pedal's own latency, so the crossfade never
      combs and the latency stays the same whether the pedal is on or off.
    - Layout changes (moving, adding, removing pedals) fade the output out in
      5 ms, switch, and fade back in.

    Threads: prepare() and setLayout() on the message thread; processPre(),
    processPost() and fade handling on the audio thread.
*/
class Pedalboard
{
public:
    struct Settings
    {
        std::array<std::array<float, Pedal::maxParameters>, numPedalUnits> values {}; // by unit index
        std::array<bool, numPedalUnits> on {};

        /** Every control at its catalog default, every pedal off. */
        static Settings defaults();

        /** Sets one control by parameter ID ("od_drive", "od_drive_2") or a switch ("od_on"). False if unknown. */
        bool set(const juce::String& parameterId, float plainValue);
    };

    Pedalboard();
    ~Pedalboard();

    void prepare(double sampleRate, int maxBlockSize);

    /** Message thread. The audio thread switches to it with a short fade. */
    void setLayout(const BoardLayout& layout);
    const BoardLayout& getLayout() const noexcept { return requestedLayout; }

    /**
        Message thread. Bit u set = pedal unit u is in use (on in some scene, or on now), so its
        latency is compensated and reported. A pedal with latency that is never used costs no
        latency at all; changing the set fades like a layout change.
    */
    void setLatencyCompensated(const PedalMask& pedalMask);
    const PedalMask& getLatencyCompensated() const noexcept { return requestedMask; }

    /** Latency the requested layout adds: the latencies of its compensated pedals. Message thread. */
    int getLatencySamples() const noexcept;

    /** Latency of one pedal (after prepare()). */
    int getPedalLatency(PedalUnit unit) const noexcept { return pedals[(size_t) unit.index()]->getLatencySamples(); }

    /** Longest tail of the pedals on the requested layout, in seconds. */
    double getTailSeconds() const noexcept;

    /** Audio thread: picks up layout changes. Call once per block, before processing. */
    void beginBlock() noexcept;

    /** Audio thread. Mono, in place. */
    void processPre(float* samples, int numSamples, const Settings& settings, const PedalContext& context) noexcept;

    /** Audio thread. Stereo (or mono), in place. Also applies the layout fade. */
    void processPost(float* const* channels, int numChannels, int numSamples, const Settings& settings,
                     const PedalContext& context) noexcept;

    void reset() noexcept;

    /** For tests: one pedal instance. */
    Pedal& pedal(PedalUnit unit) noexcept { return *pedals[(size_t) unit.index()]; }

    /** A Copycat's model (see CapturePedalBase). `copy` is 0 to maxPedalCopies - 1. */
    NamModel* installCapture(int copy, NamModel* model) noexcept { return capturePedal(copy).installCapture(model); }
    NamModel* popCaptureDisposal(int copy) noexcept { return capturePedal(copy).popCaptureDisposal(); }
    NamModel* getCapture(int copy) const noexcept
    {
        return static_cast<const CapturePedalBase&>(*pedals[(size_t) PedalUnit(PedalType::capture, copy).index()]).getCapture();
    }
    bool takeCaptureFailed(int copy) noexcept { return capturePedal(copy).takeCaptureFailed(); }

    /** Audio thread: the looper's transport. */
    void looperCommand(LooperCommand command) noexcept { pedal(PedalType::looper).looperCommand(command); }

    /** Any thread: what the looper is doing. */
    LooperStatus getLooperStatus() const noexcept { return pedals[(size_t) PedalType::looper]->getLooperStatus(); }

    /** A Space pedal's room IR (see SpacePedalBase). */
    void installSpace(int copy, CabImpulse& impulse) noexcept { spacePedal(copy).installSpace(impulse); }
    void clearSpace(int copy) noexcept { spacePedal(copy).clearSpace(); }

private:
    struct State
    {
        BoardLayout layout;
        PedalMask compensated;
    };

    struct Slot
    {
        pedal::LinearSmoother mix; // 0 = bypassed, 1 = on
        pedal::DelayLine dryDelay[Pedal::maxChannels];
        bool running = false;      // processed last block (needs a reset when it starts again)
    };

    void runZone(PedalZone zone, float* const* channels, int numChannels, int numSamples, const Settings& settings,
                 const PedalContext& context) noexcept;
    void runPedal(int unit, float* const* channels, int numChannels, int numSamples, const Settings& settings,
                  const PedalContext& context) noexcept;
    void applyState(const State& state) noexcept;
    bool isCompensated(int unit) const noexcept { return active.compensated[(size_t) unit]; }
    // The capture and space units always hold a Copycat and an Alley (createPedal).
    CapturePedalBase& capturePedal(int copy) noexcept { return static_cast<CapturePedalBase&>(pedal({ PedalType::capture, copy })); }
    SpacePedalBase& spacePedal(int copy) noexcept { return static_cast<SpacePedalBase&>(pedal({ PedalType::space, copy })); }

    std::array<std::unique_ptr<Pedal>, numPedalUnits> pedals; // by unit index; null for copies a type does not have
    std::array<Slot, numPedalUnits> slots;
    std::array<std::vector<float>, Pedal::maxChannels> dry;

    BoardLayout requestedLayout; // message thread
    PedalMask requestedMask;
    State active;                // audio thread
    SpscQueue<State, 8> states;
    std::optional<State> pending; // audio thread: waiting for the fade-out

    pedal::LinearSmoother preGain, postGain; // layout-change fades at the end of each zone
    int maxBlock = 0;
    double sampleRate = 48000.0;
};

} // namespace dsg
