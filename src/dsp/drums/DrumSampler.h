#pragma once

#include "dsp/drums/SampledDrumKit.h"

#include <array>
#include <cstdint>

namespace dsg
{

/**
    Plays a SampledDrumKit: each hit picks a recording by how hard it is (with a little chance, never
    the same twice in a row, so a blast beat does not sound like a machine gun), at any session rate
    (cubic interpolation from the kit's rate).

    - Up to four hits of each drum ring at once; a fifth fades out the oldest in 5 ms.
    - A closed hi-hat chokes the open one (40 ms).
    - setKit() changes the kit: what the old one plays fades out in 10 ms, after which it is "retired"
      (takeRetiredKit()) and the owner can free it off the audio thread.

    Threads: prepare() with audio stopped; everything else on the audio thread. The kit is never
    changed while the sampler uses it (it is const and owned elsewhere).
*/
class DrumSampler
{
public:
    void prepare(double sampleRate) noexcept;

    /**
        Audio thread: plays this kit from now on (nullptr: none). False (nothing changed) only when
        several replaced kits are still fading out: try again on the next block.
    */
    bool setKit(const SampledDrumKit* kit) noexcept;
    const SampledDrumKit* getKit() const noexcept { return kit; }

    /** Audio thread: a kit no voice uses any more since setKit() replaced it, or nullptr. Each one is returned once. */
    const SampledDrumKit* takeRetiredKit() noexcept;

    /** True when the current kit has recordings of this drum. */
    bool hasPiece(DrumVoice voice) const noexcept { return kit != nullptr && kit->pieces[(size_t) voice].present(); }

    /**
        Audio thread: a hit now (`now` counts samples). Does nothing if the kit has no such drum.
        With two kicks (a double pedal), fast kicks (under 0.25 s apart) alternate feet; a kick on its own is the main one.
    */
    void trigger(DrumVoice voice, float velocity, std::int64_t now) noexcept;

    /** Adds one sample of every hit sounding. */
    void renderSample(float& left, float& right) noexcept;

    bool isSilent() const noexcept { return activeVoices == 0; }

    /** Which recording a velocity picks among `count` (sorted soft to hard); `random` 0..1, never `last` when there is a choice. For tests. */
    static int chooseHit(int count, float velocity, float random, int last) noexcept;

private:
    static constexpr int maxVoices = 40, perPiece = 4;

    struct Voice
    {
        const SampledDrumKit* kit = nullptr;
        const SampledDrumKit::Hit* hit = nullptr;
        DrumVoice piece = DrumVoice::kick;
        double position = 0.0;
        float gain = 1.0f, fade = 1.0f, fadeStep = 1.0f;
        bool active = false, fading = false;
        std::uint32_t started = 0;
    };

    void fadeOut(Voice& voice, float seconds) noexcept;
    float nextRandom() noexcept;

    double sampleRate = 48000.0;
    const SampledDrumKit* kit = nullptr;
    std::array<const SampledDrumKit*, 4> retiring {};
    std::array<Voice, maxVoices> voices;
    std::array<int, numDrumVoices> lastHit {};
    int lastOtherKick = -1, kickSide = 0;
    std::int64_t lastKickTime = -1000000;
    int activeVoices = 0;
    std::uint32_t counter = 0, random = 0x6d2b79f5u;
};

} // namespace dsg
