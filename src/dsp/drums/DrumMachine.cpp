#include "dsp/drums/DrumMachine.h"

#include <algorithm>
#include <cmath>

namespace dsg
{

namespace
{
constexpr float outputScale = 0.35f;  // the synthesized kit: the busiest patterns at Level 0 dB peak around -1 dBFS
constexpr float sampledScale = 0.82f; // a recorded kit (DrumKitLibrary levels them): the busiest patterns at Level 0 dB peak around -1 dBFS
} // namespace

float DrumMachine::velocityOf(DrumHit hit) noexcept
{
    switch (hit)
    {
        case DrumHit::off: return 0.0f;
        case DrumHit::ghost: return 0.32f;
        case DrumHit::normal: return 0.8f;
        case DrumHit::accent: return 1.0f;
    }

    return 0.0f;
}

void DrumMachine::prepare(double newSampleRate)
{
    sampleRate = newSampleRate;
    kit.prepare(sampleRate);
    sampler.prepare(sampleRate);
    sampleCount = 0;
    wasPlaying = false;
    lastStep = -1;
    lastBeatInBar = -1.0;
    fill = Fill::none;
    fillRequested = crashNext = false;
    currentStep.store(-1, std::memory_order_relaxed);
    fillComing.store(false, std::memory_order_relaxed);

    for (auto& sample : lastHitSample)
        sample.store(-1, std::memory_order_relaxed);
}

int DrumMachine::stepAt(double beatInBar) const noexcept
{
    const int perBeat = std::max(1, pattern.stepsPerBeat);
    const double steps = beatInBar * perBeat + 1.0e-9;
    const int plain = std::clamp((int) std::floor(steps), 0, pattern.numSteps() - 1);

    // Swing: the second step of every pair starts later (50 % straight, up to 75 %).
    if (pattern.swing > 0.0f && (perBeat == 2 || perBeat == 4))
    {
        const int pair = plain / 2;
        const double inPair = steps - 2.0 * pair;
        const double offStart = 2.0 * (0.5 + 0.25 * std::clamp((double) pattern.swing, 0.0, 1.0));
        return std::min(pattern.numSteps() - 1, 2 * pair + (inPair >= offStart ? 1 : 0));
    }

    return plain;
}

float DrumMachine::humanise() noexcept
{
    // A drummer never hits twice the same: +/- 4 % in level.
    random = random * 1664525u + 1013904223u;
    return 0.96f + 0.08f * (float) (random >> 8) / 16777216.0f;
}

void DrumMachine::play(DrumVoice voice, float velocity) noexcept
{
    if (sampler.hasPiece(voice))
        sampler.trigger(voice, velocity, sampleCount);
    else
        kit.trigger(voice, velocity);
}

void DrumMachine::startBar() noexcept
{
    if (fill == Fill::playing)
    {
        fill = Fill::none;
        crashNext = true;
    }
    else if (fill == Fill::nextBar)
    {
        fill = Fill::playing;
    }
}

void DrumMachine::playStep(int step) noexcept
{
    if (fillRequested)
    {
        fillRequested = false;

        if (fill == Fill::none && ! pattern.partIsEmpty(DrumPattern::fill))
            fill = pattern.numSteps() - step > pattern.stepsPerBeat ? Fill::playing : Fill::nextBar;
    }

    const int part = fill == Fill::playing ? DrumPattern::fill : DrumPattern::groove;
    bool cymbalOnTheOne = false;

    for (int v = 0; v < numDrumVoices; ++v)
    {
        const auto voice = (DrumVoice) v;
        const auto hit = pattern.at(part, voice, step);

        if (hit == DrumHit::off)
            continue;

        if (step == 0 && (voice == DrumVoice::crash || voice == DrumVoice::china))
            cymbalOnTheOne = true;

        play(voice, velocityOf(hit) * humanise());
        hitCounts[(size_t) v].fetch_add(1, std::memory_order_relaxed);
        lastHitSample[(size_t) v].store(sampleCount, std::memory_order_relaxed);
    }

    // The first beat after a fill gets a crash, as a drummer would play it.
    if (crashNext && step == 0)
    {
        crashNext = false;

        if (! cymbalOnTheOne)
        {
            play(DrumVoice::crash, velocityOf(DrumHit::accent) * humanise());
            hitCounts[(size_t) DrumVoice::crash].fetch_add(1, std::memory_order_relaxed);
            lastHitSample[(size_t) DrumVoice::crash].store(sampleCount, std::memory_order_relaxed);
        }
    }

    currentStep.store(step, std::memory_order_relaxed);
    currentPart.store(part, std::memory_order_relaxed);
    fillComing.store(fill != Fill::none, std::memory_order_relaxed);
}

void DrumMachine::process(float* left, float* right, int numSamples, bool playing, const Metronome::Transport& transport, float gain) noexcept
{
    beatOffset = -1;

    if (playing && ! wasPlaying)
    {
        freeBeats = 0.0;
        lastStep = -1;
        lastBeatInBar = -1.0;
        fill = Fill::none;
        fillRequested = crashNext = false;
    }
    else if (! playing && wasPlaying)
    {
        fillRequested = crashNext = false;
        fill = Fill::none;
        currentStep.store(-1, std::memory_order_relaxed);
        fillComing.store(false, std::memory_order_relaxed);
    }

    wasPlaying = playing;

    // The host started or stopped its transport: count bars again from the new beat source.
    if (transport.ppq.has_value() != followedHost)
    {
        followedHost = transport.ppq.has_value();
        freeBeats = 0.0;
        lastStep = -1;
        lastBeatInBar = -1.0;
    }

    if (! playing && fillRequested)
    {
        fillRequested = false; // a fill means nothing while stopped
        fillComing.store(false, std::memory_order_relaxed);
    }

    if (! playing && kit.isSilent() && sampler.isSilent())
    {
        sampleCount += numSamples;
        return;
    }

    const double beatsPerSample = juce::jmax(1.0, transport.bpm) / 60.0 / sampleRate;
    const double barLength = (double) std::max(1, pattern.beatsPerBar);
    const float scale = gain;

    for (int i = 0; i < numSamples; ++i)
    {
        if (playing)
        {
            double beatInBar = 0.0;
            bool mayStartHere = true;

            if (transport.ppq)
            {
                // The host's grid: bars counted from its last bar start, in our bar length.
                const double ppq = *transport.ppq + beatsPerSample * i;
                const double sinceBar = std::max(0.0, ppq - transport.lastBarPpq.value_or(0.0));
                beatInBar = std::max(0.0, sinceBar - barLength * std::floor(sinceBar / barLength + 1.0e-9));

                // Playback started mid-step: wait for the next one (as the metronome does).
                if (lastStep < 0)
                {
                    const double steps = beatInBar * std::max(1, pattern.stepsPerBeat);
                    mayStartHere = steps - std::floor(steps + 1.0e-9) < beatsPerSample * std::max(1, pattern.stepsPerBeat) + 1.0e-9;
                }
            }
            else
            {
                // From the block's start, not summed sample by sample: no drift over a long take.
                const double beats = freeBeats + beatsPerSample * i;
                beatInBar = std::max(0.0, beats - barLength * std::floor(beats / barLength + 1.0e-9));
            }

            const int step = stepAt(beatInBar);
            const bool wrapped = lastBeatInBar >= 0.0 && beatInBar + 1.0e-9 < lastBeatInBar;

            if (step != lastStep || wrapped)
            {
                if (lastStep < 0 && ! mayStartHere)
                {
                    // Not yet: keep waiting for a step boundary.
                }
                else
                {
                    if (wrapped || lastStep < 0 || step < lastStep)
                        startBar();

                    playStep(step);
                    lastStep = step;

                    if (step % std::max(1, pattern.stepsPerBeat) == 0)
                        beatOffset = i;
                }
            }

            if (lastStep >= 0)
                lastBeatInBar = beatInBar;
        }

        float l = 0.0f, r = 0.0f;

        if (! kit.isSilent())
        {
            kit.renderSample(l, r);
            l *= outputScale;
            r *= outputScale;
        }

        if (! sampler.isSilent())
        {
            float sl = 0.0f, sr = 0.0f;
            sampler.renderSample(sl, sr);
            l += sl * sampledScale;
            r += sr * sampledScale;
        }

        ++sampleCount;

        if (right != nullptr)
        {
            left[i] += l * scale;
            right[i] += r * scale;
        }
        else
        {
            left[i] += 0.5f * (l + r) * scale;
        }
    }

    if (playing && ! transport.ppq)
        freeBeats += beatsPerSample * numSamples;
}

} // namespace dsg
