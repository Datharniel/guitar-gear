#pragma once

#include "dsp/pedals/PedalDsp.h"
#include "engine/PedalCatalog.h"
#include "engine/SpscQueue.h"

#include <juce_core/juce_core.h>

#include <array>
#include <atomic>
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
struct BoardLayout
{
    std::array<std::int8_t, numPedalTypes> pre {}, post {};
    int numPre = 0, numPost = 0;

    /** What a new preset starts with: no pedals (the player picks the ones he wants). */
    static BoardLayout defaultLayout();

    /** Every pedal in its default zone and order (the engine's own default, tools and tests). */
    static BoardLayout allPedals();

    bool contains(PedalType type) const noexcept;
    std::optional<PedalZone> zoneOf(PedalType type) const noexcept;

    /** Removes the pedal if present, then inserts it into `zone` at `position` (clamped). */
    void place(PedalType type, PedalZone zone, int position) noexcept;
    void remove(PedalType type) noexcept;

    std::span<const std::int8_t> zone(PedalZone z) const noexcept
    {
        return z == PedalZone::pre ? std::span<const std::int8_t>(pre.data(), (size_t) numPre)
                                   : std::span<const std::int8_t>(post.data(), (size_t) numPost);
    }

    /** {"pre": ["wah", ...], "post": [...]} for presets. */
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
        std::array<std::array<float, Pedal::maxParameters>, numPedalTypes> values {};
        std::array<bool, numPedalTypes> on {};

        /** Every control at its catalog default, every pedal off. */
        static Settings defaults();

        /** Sets one control by parameter ID ("od_drive") or a switch by its ID ("od_on"). False if unknown. */
        bool set(const juce::String& parameterId, float plainValue);
    };

    Pedalboard();
    ~Pedalboard();

    void prepare(double sampleRate, int maxBlockSize);

    /** Message thread. The audio thread switches to it with a short fade. */
    void setLayout(const BoardLayout& layout);
    const BoardLayout& getLayout() const noexcept { return requestedLayout; }

    /**
        Message thread. Bit t set = pedal type t is in use (on in some scene, or on now), so its
        latency is compensated and reported. A pedal with latency that is never used costs no
        latency at all; changing the set fades like a layout change.
    */
    void setLatencyCompensated(std::uint32_t pedalMask);
    std::uint32_t getLatencyCompensated() const noexcept { return requestedMask; }

    /** Latency the requested layout adds: the latencies of its compensated pedals. Message thread. */
    int getLatencySamples() const noexcept;

    /** Latency of one pedal type (after prepare()). */
    int getPedalLatency(PedalType type) const noexcept { return pedals[(size_t) type]->getLatencySamples(); }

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

    /** For tests: the pedal instance of a type. */
    Pedal& pedal(PedalType type) noexcept { return *pedals[(size_t) type]; }

    /** The Copycat's model (see Pedal::installCapture and the related calls). */
    NamModel* installCapture(NamModel* model) noexcept { return pedals[(size_t) PedalType::capture]->installCapture(model); }
    NamModel* popCaptureDisposal() noexcept { return pedals[(size_t) PedalType::capture]->popCaptureDisposal(); }
    NamModel* getCapture() const noexcept { return pedals[(size_t) PedalType::capture]->getCapture(); }
    bool takeCaptureFailed() noexcept { return pedals[(size_t) PedalType::capture]->takeCaptureFailed(); }

    /** The Space pedal's room IR (see Pedal::installSpace). */
    void installSpace(CabImpulse& impulse) noexcept { pedals[(size_t) PedalType::space]->installSpace(impulse); }
    void clearSpace() noexcept { pedals[(size_t) PedalType::space]->clearSpace(); }

private:
    struct State
    {
        BoardLayout layout;
        std::uint32_t compensated = 0;
    };

    struct Slot
    {
        pedal::LinearSmoother mix; // 0 = bypassed, 1 = on
        pedal::DelayLine dryDelay[Pedal::maxChannels];
        bool running = false;      // processed last block (needs a reset when it starts again)
    };

    void runZone(PedalZone zone, float* const* channels, int numChannels, int numSamples, const Settings& settings,
                 const PedalContext& context) noexcept;
    void runPedal(PedalType type, float* const* channels, int numChannels, int numSamples, const Settings& settings,
                  const PedalContext& context) noexcept;
    void applyState(const State& state) noexcept;
    bool isCompensated(PedalType type) const noexcept { return (active.compensated >> (unsigned) type & 1u) != 0; }

    std::array<std::unique_ptr<Pedal>, numPedalTypes> pedals;
    std::array<Slot, numPedalTypes> slots;
    std::array<std::vector<float>, Pedal::maxChannels> dry;

    BoardLayout requestedLayout; // message thread
    std::uint32_t requestedMask = 0;
    State active;                // audio thread
    SpscQueue<State, 8> states;
    std::optional<State> pending; // audio thread: waiting for the fade-out

    pedal::LinearSmoother preGain, postGain; // layout-change fades at the end of each zone
    int maxBlock = 0;
    double sampleRate = 48000.0;
};

} // namespace dsg
