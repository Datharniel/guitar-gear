#pragma once

#include "dsp/Metronome.h"
#include "dsp/drums/DrumKit.h"
#include "dsp/drums/DrumSampler.h"
#include "dsp/drums/DrumPattern.h"

#include <atomic>
#include <cstdint>
#include <optional>

namespace dsg
{

/**
    The drum machine: plays a DrumPattern on the synthesized kit, added to the output.

    - Timing: the host's beats while its transport plays and the tempo follows the host (as the
      metronome does); otherwise its own, from the first beat of the bar when it starts.
    - Fill: asked for while it plays, the fill bar takes over from the next step to the end of the
      bar; asked for in the last beat, it plays the whole next bar instead. A crash marks the first
      beat after a fill.
    - Stop: no new hits; what sounds rings out.
    - Swing (2 or 4 steps per beat): every second step comes later, up to a 16th (8th) triplet and
      beyond (75 %).

    Threads: prepare() with audio stopped; process(), setPattern(), requestFill() and audition() on
    the audio thread; the status getters from anywhere (for the playhead and lights).
*/
class DrumMachine
{
public:
    void prepare(double sampleRate);

    /** Audio thread: the pattern to play from now on (the position in the bar is kept). */
    void setPattern(const DrumPattern& newPattern) noexcept { pattern = newPattern; }

    /** Audio thread: a fill, at the next step (or the next bar, if asked in the last beat). Ignored while stopped. */
    void requestFill() noexcept
    {
        fillRequested = true;
        fillComing.store(true, std::memory_order_relaxed);
    }

    /** Audio thread: one hit now, playing or not (a click on a lane's name). */
    void audition(DrumVoice voice, DrumHit hit) noexcept { play(voice, velocityOf(hit)); }

    /**
        Audio thread: a recorded kit to play (nullptr: the synthesized one). Drums the kit has no
        recordings of stay synthesized. False when the change has to wait for the next block.
    */
    bool setSampledKit(const SampledDrumKit* sampledKit) noexcept { return sampler.setKit(sampledKit); }

    /** Audio thread: a recorded kit that is no longer used (after setSampledKit() replaced it), to free elsewhere. */
    const SampledDrumKit* takeRetiredKit() noexcept { return sampler.takeRetiredKit(); }

    /** Audio thread. Adds the drums to both channels (`right` may be null: mono). */
    void process(float* left, float* right, int numSamples, bool playing, const Metronome::Transport& transport, float gain) noexcept;

    /** The step playing now, or -1 when stopped. Any thread. */
    int getStep() const noexcept { return currentStep.load(std::memory_order_relaxed); }

    /** The part playing now (DrumPattern::groove or fill). Any thread. */
    int getPart() const noexcept { return currentPart.load(std::memory_order_relaxed); }

    /** A fill is waiting for the next bar or playing. Any thread. */
    bool isFillComing() const noexcept { return fillComing.load(std::memory_order_relaxed); }

    /** Hits of a voice so far (a light can flash when it changes). Any thread. */
    int getHitCount(DrumVoice voice) const noexcept { return hitCounts[(size_t) voice].load(std::memory_order_relaxed); }

    /** The sample (counted from prepare()) of the last hit of a voice, or -1. For tests. */
    std::int64_t getLastHitSample(DrumVoice voice) const noexcept { return lastHitSample[(size_t) voice].load(std::memory_order_relaxed); }

    /** Audio thread: where a beat started in the last process() call, or -1 (the FretMap practice walk follows it). */
    int getLastBeatOffset() const noexcept { return beatOffset; }

    static float velocityOf(DrumHit hit) noexcept;

private:
    enum class Fill
    {
        none,
        nextBar, // asked for in the last beat: the whole next bar
        playing
    };

    void playStep(int step) noexcept;
    void play(DrumVoice voice, float velocity) noexcept;
    void startBar() noexcept;
    int stepAt(double beatInBar) const noexcept;
    float humanise() noexcept;

    DrumKit kit;
    DrumSampler sampler;
    DrumPattern pattern;
    double sampleRate = 48000.0;
    std::int64_t sampleCount = 0;

    bool wasPlaying = false, followedHost = false;
    double freeBeats = 0.0;
    int lastStep = -1;
    int beatOffset = -1;
    double lastBeatInBar = -1.0;
    Fill fill = Fill::none;
    bool fillRequested = false, crashNext = false;
    std::uint32_t random = 0x2545f491u;

    std::atomic<int> currentStep { -1 }, currentPart { 0 };
    std::atomic<bool> fillComing { false };
    std::array<std::atomic<int>, numDrumVoices> hitCounts {};
    std::array<std::atomic<std::int64_t>, numDrumVoices> lastHitSample {};
};

} // namespace dsg
