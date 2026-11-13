#pragma once

#include <juce_core/juce_core.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <vector>

namespace dsg
{

/**
    The FretMap page's sound (milestone 13): plucked strings for the chords, scales and notes it shows,
    and the practice walk, one note of a scale per beat of the plugin's metronome or drums.

    - The voice: Karplus-Strong (a noise burst circulating in a delay line one period long, softened a
      little on every pass), tuned exactly with a fractional all-pass, plucked near the bridge, with
      lower strings ringing longer. Plucking a string again stops the note it was playing.
    - Notes can start later (a strum, a scale run): they wait in a fixed list, sample-exact.
    - The practice walk: a list of notes; on each beat (or 2, 3 or 4 times per beat, spread evenly over
      the beat) it moves to the next note, lights it (getWalkPosition) and plays it if asked.

    Threads: prepare() with audio stopped (allocates); everything else but the getters on the audio
    thread; getters from anywhere.
*/
class FretMapPlayer
{
public:
    static constexpr int numVoices = 24;
    static constexpr int maxScheduled = 192;
    static constexpr int maxWalk = 192;

    /** Up to maxWalk notes, by value (it crosses to the audio thread through a queue). */
    struct Walk
    {
        std::array<std::uint8_t, maxWalk> midi {};
        std::array<std::int8_t, maxWalk> string {};
        int length = 0;
        int id = 0;
    };

    struct Practice
    {
        bool active = false; // the walk moves with the beat
        bool play = false;   // and plays its notes
        int notesPerBeat = 1;
    };

    void prepare(double newSampleRate)
    {
        sampleRate = newSampleRate;
        const auto capacity = (size_t) std::ceil(sampleRate / lowestFrequency) + 8;

        for (auto& v : voices)
        {
            v.line.assign(capacity, 0.0f);
            v.active = false;
        }

        scheduledCount = 0;
        dcIn = dcOut = smooth = 0.0f;
        walkPosition.store(-1, std::memory_order_relaxed);
        subStepsLeft = 0;
    }

    /** Audio thread: a note, now or `delaySamples` later. `string` (-1: none) stops what that string played. */
    void pluck(int midi, float velocity, int string, int delaySamples) noexcept
    {
        if (scheduledCount >= maxScheduled)
            return;

        scheduled[(size_t) scheduledCount++] = { midi, velocity, string, std::max(0, delaySamples) };
    }

    /** Audio thread: silence (a 20 ms fade) and forget the notes still to come. */
    void stopAll() noexcept
    {
        scheduledCount = 0;

        for (auto& v : voices)
            if (v.active)
                v.release = std::min(v.release, 1.0f), v.releasing = true;
    }

    /** Audio thread: a new walk; it starts from its first note at the next beat. */
    void setWalk(const Walk& newWalk) noexcept
    {
        walk = newWalk;
        walkId.store(walk.id, std::memory_order_relaxed);
        restartWalk();
    }

    void setPractice(const Practice& p) noexcept { practice = p; }

    void restartWalk() noexcept
    {
        walkPosition.store(-1, std::memory_order_relaxed);
        subStepsLeft = 0;
    }

    /**
        Audio thread. Adds the notes to both channels (`right` may be null). `beatOffset`: where a beat of
        the metronome or the drums fell in this block (-1: none); `samplesPerBeat` at the current tempo.
    */
    void process(float* left, float* right, int numSamples, int beatOffset, double samplesPerBeat, float gain) noexcept
    {
        stepWalk(numSamples, beatOffset, samplesPerBeat);

        int position = 0;

        while (position < numSamples)
        {
            // Start every note due now, then run up to the next one due in this block.
            int next = numSamples;

            for (int k = 0; k < scheduledCount;)
            {
                auto& s = scheduled[(size_t) k];

                if (s.delay <= position)
                {
                    start(s.midi, s.velocity, s.string);
                    scheduled[(size_t) k] = scheduled[(size_t) --scheduledCount];
                    continue;
                }

                next = std::min(next, s.delay);
                ++k;
            }

            render(left + position, right != nullptr ? right + position : nullptr, next - position, gain);
            position = next;
        }

        for (int k = 0; k < scheduledCount; ++k)
            scheduled[(size_t) k].delay -= numSamples;
    }

    /** The walk's note lit now (-1: none yet), the walk it belongs to, and steps so far. Any thread. */
    int getWalkPosition() const noexcept { return walkPosition.load(std::memory_order_relaxed); }
    int getWalkId() const noexcept { return walkId.load(std::memory_order_relaxed); }
    int getWalkSteps() const noexcept { return walkSteps.load(std::memory_order_relaxed); }

    /** Notes sounding (for tests). Audio thread. */
    int activeVoices() const noexcept
    {
        int count = 0;

        for (const auto& v : voices)
            count += v.active ? 1 : 0;

        return count;
    }

private:
    static constexpr double lowestFrequency = 15.0; // below C0 (16.35 Hz), the lowest note a tuning can have

    struct Voice
    {
        std::vector<float> line;
        int length = 0, index = 0;
        float apCoefficient = 0.0f, apState = 0.0f, previous = 0.0f;
        float loopGain = 0.99f, amplitude = 0.0f;
        float release = 1.0f, releaseStep = 0.0f;
        bool active = false, releasing = false;
        int string = -1;
        std::int64_t age = 0;
    };

    struct Scheduled
    {
        int midi = 60;
        float velocity = 0.5f;
        int string = -1;
        int delay = 0;
    };

    void stepWalk(int numSamples, int beatOffset, double samplesPerBeat) noexcept
    {
        if (! practice.active || walk.length <= 0)
        {
            subStepsLeft = 0;
            return;
        }

        if (beatOffset >= 0)
        {
            subStepsLeft = juce::jlimit(1, 4, practice.notesPerBeat);
            subInterval = std::max(1.0, samplesPerBeat / (double) subStepsLeft);
            nextSubStep = (double) beatOffset;
        }

        while (subStepsLeft > 0 && nextSubStep < (double) numSamples)
        {
            const int at = std::max(0, (int) nextSubStep);
            const int pos = (walkPosition.load(std::memory_order_relaxed) + 1) % walk.length;
            walkPosition.store(pos, std::memory_order_relaxed);
            walkSteps.fetch_add(1, std::memory_order_relaxed);

            if (practice.play)
                pluck(walk.midi[(size_t) pos], 0.75f, walk.string[(size_t) pos], at);

            nextSubStep += subInterval;
            --subStepsLeft;
        }

        nextSubStep -= (double) numSamples;
    }

    float noise() noexcept
    {
        random ^= random << 13;
        random ^= random >> 17;
        random ^= random << 5;
        return (float) (random & 0xffffff) / (float) 0x800000 - 1.0f;
    }

    void start(int midi, float velocity, int string) noexcept
    {
        // Plucking a string again damps the note it was playing (a 20 ms fade).
        if (string >= 0)
            for (auto& v : voices)
                if (v.active && ! v.releasing && v.string == string)
                    v.releasing = true;

        // A free voice, or the oldest one.
        Voice* voice = nullptr;

        for (auto& v : voices)
            if (! v.active && (voice == nullptr))
                voice = &v;

        if (voice == nullptr)
            for (auto& v : voices)
                if (voice == nullptr || v.age > voice->age)
                    voice = &v;

        auto& v = *voice;
        const double frequency = 440.0 * std::pow(2.0, (juce::jlimit(12, 108, midi) - 69) / 12.0);
        const double period = sampleRate / frequency;

        // Loop delay = whole samples + 0.5 (the two-point average) + the all-pass's fraction (kept in 0.1..1.1).
        const int whole = juce::jlimit(2, (int) v.line.size() - 1, (int) std::floor(period - 0.6));
        const double fraction = period - 0.5 - (double) whole;
        v.apCoefficient = (float) ((1.0 - fraction) / (1.0 + fraction));
        v.length = whole;
        v.index = 0;
        v.apState = v.previous = 0.0f;

        // Low strings ring longer: about 3.5 s at E2, 1.6 s two octaves up.
        const double ringSeconds = juce::jlimit(0.7, 5.0, 3.5 * std::pow(82.4 / frequency, 0.45));
        v.loopGain = (float) std::pow(10.0, -3.0 / (ringSeconds * frequency));

        // The pluck: noise, softer for quiet notes, then a comb for picking a seventh of the way from the bridge.
        const float softness = juce::jlimit(0.15f, 0.75f, 0.75f - 0.5f * velocity);
        float state = 0.0f, mean = 0.0f;

        for (int i = 0; i < whole; ++i)
        {
            state += (1.0f - softness) * (noise() - state);
            v.line[(size_t) i] = state;
            mean += state;
        }

        mean /= (float) whole;
        const int pick = std::max(1, whole / 7);
        float peak = 1.0e-6f;

        for (int i = whole - 1; i >= 0; --i)
        {
            const float behind = i >= pick ? v.line[(size_t) (i - pick)] - mean : 0.0f;
            v.line[(size_t) i] = (v.line[(size_t) i] - mean) - behind;
            peak = std::max(peak, std::abs(v.line[(size_t) i]));
        }

        for (int i = 0; i < whole; ++i)
            v.line[(size_t) i] /= peak;

        v.amplitude = 0.28f * juce::jlimit(0.05f, 1.0f, velocity) * (midi < 40 ? 1.4f : 1.0f);
        v.release = 1.0f;
        v.releaseStep = (float) (1.0 / (0.02 * sampleRate));
        v.releasing = false;
        v.string = string;
        v.age = 0;
        v.active = true;
    }

    void render(float* left, float* right, int numSamples, float gain) noexcept
    {
        if (numSamples <= 0)
            return;

        const float dcCoefficient = (float) std::exp(-juce::MathConstants<double>::twoPi * 20.0 / sampleRate);
        const float smoothCoefficient = (float) std::exp(-juce::MathConstants<double>::twoPi * 6000.0 / sampleRate);

        for (int i = 0; i < numSamples; ++i)
        {
            float mix = 0.0f;

            for (auto& v : voices)
            {
                if (! v.active)
                    continue;

                const float out = v.line[(size_t) v.index];

                // Average with the previous sample (the string's loss of highs), lose a little, then the all-pass fraction.
                const float averaged = 0.5f * (out + v.previous) * v.loopGain;
                v.previous = out;
                const float allpassed = v.apCoefficient * averaged + v.apState;
                v.apState = averaged - v.apCoefficient * allpassed;
                v.line[(size_t) v.index] = allpassed;
                v.index = v.index + 1 >= v.length ? 0 : v.index + 1;

                if (v.releasing)
                {
                    v.release -= v.releaseStep;

                    if (v.release <= 0.0f)
                    {
                        v.active = false;
                        continue;
                    }
                }

                mix += out * v.amplitude * v.release;
                ++v.age;

                // Rung out: free the voice.
                if ((v.age & 1023) == 0 && v.age > (std::int64_t) (sampleRate * 0.25))
                {
                    float energy = 0.0f;

                    for (int k = 0; k < v.length; k += 4)
                        energy = std::max(energy, std::abs(v.line[(size_t) k]));

                    if (energy * v.amplitude < 1.0e-4f)
                        v.active = false;
                }
            }

            // A DC blocker and a gentle top cut, then the level.
            const float blocked = mix - dcIn + dcCoefficient * dcOut;
            dcIn = mix;
            dcOut = blocked;
            smooth = blocked + smoothCoefficient * (smooth - blocked);
            const float sample = smooth * gain;

            left[i] += sample;

            if (right != nullptr)
                right[i] += sample;
        }
    }

    double sampleRate = 48000.0;
    std::array<Voice, numVoices> voices;
    std::array<Scheduled, maxScheduled> scheduled {};
    int scheduledCount = 0;
    float dcIn = 0.0f, dcOut = 0.0f, smooth = 0.0f;
    std::uint32_t random = 0x9e3779b9u;

    Walk walk;
    Practice practice;
    int subStepsLeft = 0;
    double subInterval = 0.0, nextSubStep = 0.0;
    std::atomic<int> walkPosition { -1 }, walkId { 0 }, walkSteps { 0 };
};

} // namespace dsg
