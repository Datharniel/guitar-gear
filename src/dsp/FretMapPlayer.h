#pragma once

#include "dsp/Biquad.h"
#include "dsp/GuitarSamples.h"
#include "dsp/pedals/PedalDsp.h"
#include "dsp/pedals/ReverbBlocks.h"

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

    - The voice: a recorded acoustic guitar (setSamples), the nearest recording read at the speed that
      gives the exact note. Until the recordings are there, a synthesized string plays instead.
    - The synthesized string: Karplus-Strong (a pluck circulating in a delay line one period long, softened a little
      on every pass), tuned exactly with a fractional all-pass. The pluck is the string's shape when
      picked near the bridge plus a little noise for the pick, brighter for harder notes; high notes
      lose their highs more slowly on each pass (as real strings do), lower strings ring longer.
    - Plucking a string again stops the note it was playing.
    - The guitar round it: each note placed in the stereo image by its pitch (low strings to the left),
      a body for the synthesized strings (its air and top resonances, a softer top end) and a small room.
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

        for (auto& side : sides)
        {
            side.dcIn = side.dcOut = side.smooth = 0.0f;
            side.body[0].setCoefficients(Biquad::peak(sampleRate, 105.0, 1.8, 4.5));  // the air in the body
            side.body[1].setCoefficients(Biquad::peak(sampleRate, 215.0, 2.2, 3.0));  // the top
            side.body[2].setCoefficients(Biquad::peak(sampleRate, 650.0, 1.0, -2.5)); // less box
            side.body[3].setCoefficients(Biquad::highShelf(sampleRate, 6000.0, 0.7, -3.0));

            for (auto& b : side.body)
                b.reset();
        }

        room.prepare(sampleRate, { { 641, 727, 811, 887, 967, 1049, 1151, 1229 }, { 109, 163, 229, 311 }, 0.62f,
                                   { 5.1f, 8.3f, 12.7f, 16.1f, 20.9f, 26.3f } });
        room.setDecay(roomSeconds, 0.4);
        roomHighPass.setCutoff(sampleRate, 220.0);
        roomHighPass.reset();
        roomTailSamples = (int) (3.0 * roomSeconds * sampleRate);
        roomIdleSamples = roomTailSamples;
        walkPosition.store(-1, std::memory_order_relaxed);
        subStepsLeft = 0;
    }

    /** Audio thread: the recordings for the notes from now on (nullptr: synthesized). They must outlive the player. */
    void setSamples(const GuitarSamples* newSamples) noexcept { samples = newSamples; }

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
        const GuitarSamples::Note* sample = nullptr; // a recording (nullptr: the synthesized string below)
        double position = 0.0, increment = 1.0;      // where it is read, in the recording's samples
        std::vector<float> line;
        int length = 0, index = 0;
        float apCoefficient = 0.0f, apState = 0.0f, previous = 0.0f;
        float loopGain = 0.99f, amplitude = 0.0f;
        float stretch = 0.5f;                 // the loop filter: how much of the previous sample (0.5: the plain average)
        float panLeft = 1.0f, panRight = 1.0f;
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

        // Where it sits: low notes a little to the left, high ones to the right (equal power, 0 dB in the middle).
        const float pan = juce::jlimit(-1.0f, 1.0f, (float) (midi - 57) / 24.0f) * 0.4f;
        const float angle = juce::MathConstants<float>::pi * 0.25f * (1.0f + pan);
        v.panLeft = std::cos(angle) * juce::MathConstants<float>::sqrt2;
        v.panRight = std::sin(angle) * juce::MathConstants<float>::sqrt2;
        v.release = 1.0f;
        v.releaseStep = (float) (1.0 / (0.02 * sampleRate));
        v.releasing = false;
        v.string = string;
        v.age = 0;
        v.active = true;

        if (samples != nullptr)
        {
            const auto& note = samples->nearest(midi);
            v.sample = &note;
            v.position = 0.0;
            v.increment = std::pow(2.0, (juce::jlimit(12, 108, midi) - note.midi - note.cents * 0.01) / 12.0) * note.sampleRate / sampleRate;
            v.amplitude = recordedLevel * (0.35f + 0.65f * juce::jlimit(0.0f, 1.0f, velocity));
            return;
        }

        v.sample = nullptr;
        const double frequency = 440.0 * std::pow(2.0, (juce::jlimit(12, 108, midi) - 69) / 12.0);
        const double period = sampleRate / frequency;
        const double w = juce::MathConstants<double>::twoPi / period;

        // The loop filter: y = (1 - S) x + S x[-1]. S = 0.5 (the plain average) up to A2, less above, so
        // high notes keep their highs longer (Jaffe and Smith's decay stretching).
        const double stretch = juce::jlimit(0.22, 0.5, 0.5 - 0.09 * std::log2(std::max(1.0, frequency / 110.0)));
        v.stretch = (float) stretch;
        const double filterDelay = std::atan2(stretch * std::sin(w), 1.0 - stretch + stretch * std::cos(w)) / w;
        const double filterGain = std::sqrt((1.0 - stretch) * (1.0 - stretch) + stretch * stretch + 2.0 * stretch * (1.0 - stretch) * std::cos(w));

        // Loop delay = whole samples + the filter's delay + the all-pass's fraction (kept in 0.1..1.1).
        const int whole = juce::jlimit(2, (int) v.line.size() - 1, (int) std::floor(period - filterDelay - 0.1));
        const double fraction = period - filterDelay - (double) whole;
        v.apCoefficient = (float) ((1.0 - fraction) / (1.0 + fraction));
        v.length = whole;
        v.index = 0;
        v.apState = v.previous = 0.0f;

        // Low strings ring longer: about 3.5 s at E2, 1.6 s two octaves up (the filter's own loss counted).
        const double ringSeconds = juce::jlimit(0.7, 5.0, 3.5 * std::pow(82.4 / frequency, 0.45));
        v.loopGain = (float) (std::pow(10.0, -3.0 / (ringSeconds * frequency)) / std::max(0.5, filterGain));

        // The pluck. The string's shape where the pick pulls it (a triangle peaking a seventh of the way
        // from the bridge) and the pick's scrape (noise, with the same seventh missing), brighter for harder notes.
        const float softness = juce::jlimit(0.1f, 0.8f, 0.8f - 0.6f * velocity);
        const int pick = std::max(1, whole / 7);
        float state = 0.0f, mean = 0.0f;

        for (int i = 0; i < whole; ++i)
        {
            state += (1.0f - softness) * (noise() - state);
            v.line[(size_t) i] = state;
            mean += state;
        }

        mean /= (float) whole;

        for (int i = whole - 1; i >= 0; --i)
        {
            const float behind = i >= pick ? v.line[(size_t) (i - pick)] - mean : 0.0f;
            v.line[(size_t) i] = (v.line[(size_t) i] - mean) - behind;
        }

        float peak = 1.0e-6f;

        for (int i = 0; i < whole; ++i)
            peak = std::max(peak, std::abs(v.line[(size_t) i]));

        float shapeMean = 0.0f;

        for (int i = 0; i < whole; ++i)
        {
            const float shape = i < pick ? (float) i / (float) pick : (float) (whole - i) / (float) (whole - pick);
            v.line[(size_t) i] = 0.55f * v.line[(size_t) i] / peak + 0.45f * shape;
            shapeMean += v.line[(size_t) i];
        }

        shapeMean /= (float) whole;
        peak = 1.0e-6f;

        for (int i = 0; i < whole; ++i)
        {
            v.line[(size_t) i] -= shapeMean;
            peak = std::max(peak, std::abs(v.line[(size_t) i]));
        }

        for (int i = 0; i < whole; ++i)
            v.line[(size_t) i] /= peak;

        // Soft notes lose a little more of the pick's edge: a gentle smoothing pass or two.
        for (int pass = 0; pass < (int) (softness * 4.0f); ++pass)
        {
            float last = v.line[(size_t) (whole - 1)];

            for (int i = 0; i < whole; ++i)
            {
                const float x = v.line[(size_t) i];
                v.line[(size_t) i] = 0.5f * (x + last);
                last = x;
            }
        }

        v.amplitude = 0.17f * juce::jlimit(0.05f, 1.0f, velocity) * (midi < 40 ? 1.4f : 1.0f);
    }

    /** The next sample of a recording (cubic interpolation); false once it has ended. */
    static bool readRecording(Voice& v, float& out) noexcept
    {
        const auto& data = v.sample->data;
        const auto i = (size_t) v.position;

        if (i + 3 >= data.size())
            return false;

        const auto t = (float) (v.position - (double) i);
        const float a = data[i], b = data[i + 1], c = data[i + 2], d = data[i + 3]; // between b and c
        out = b + 0.5f * t * (c - a + t * (2.0f * a - 5.0f * b + 4.0f * c - d + t * (3.0f * (b - c) + d - a)));
        v.position += v.increment;
        return true;
    }

    void render(float* left, float* right, int numSamples, float gain) noexcept
    {
        if (numSamples <= 0)
            return;

        bool anyActive = false;

        for (const auto& v : voices)
            anyActive = anyActive || v.active;

        if (! anyActive && roomIdleSamples >= roomTailSamples)
            return; // silent: nothing to add

        const float dcCoefficient = (float) std::exp(-juce::MathConstants<double>::twoPi * 20.0 / sampleRate);
        const float smoothCoefficient = (float) std::exp(-juce::MathConstants<double>::twoPi * 9000.0 / sampleRate);

        for (int i = 0; i < numSamples; ++i)
        {
            float mixLeft = 0.0f, mixRight = 0.0f;           // synthesized strings: through the body
            float recordedLeft = 0.0f, recordedRight = 0.0f; // recordings already have one
            int active = 0;

            for (auto& v : voices)
            {
                if (! v.active)
                    continue;

                float out = 0.0f;

                if (v.sample != nullptr)
                {
                    if (! readRecording(v, out))
                    {
                        v.active = false;
                        continue;
                    }
                }
                else
                {
                    out = v.line[(size_t) v.index];

                    // The loop filter (the string's loss of highs), a little loss, then the all-pass fraction.
                    const float filtered = ((1.0f - v.stretch) * out + v.stretch * v.previous) * v.loopGain;
                    v.previous = out;
                    const float allpassed = v.apCoefficient * filtered + v.apState;
                    v.apState = filtered - v.apCoefficient * allpassed;
                    v.line[(size_t) v.index] = allpassed;
                    v.index = v.index + 1 >= v.length ? 0 : v.index + 1;
                }

                if (v.releasing)
                {
                    v.release -= v.releaseStep;

                    if (v.release <= 0.0f)
                    {
                        v.active = false;
                        continue;
                    }
                }

                const float x = out * v.amplitude * v.release;
                (v.sample != nullptr ? recordedLeft : mixLeft) += x * v.panLeft;
                (v.sample != nullptr ? recordedRight : mixRight) += x * v.panRight;
                ++active;
                ++v.age;

                // Rung out: free the voice.
                if (v.sample == nullptr && (v.age & 1023) == 0 && v.age > (std::int64_t) (sampleRate * 0.25))
                {
                    float energy = 0.0f;

                    for (int k = 0; k < v.length; k += 4)
                        energy = std::max(energy, std::abs(v.line[(size_t) k]));

                    if (energy * v.amplitude < 1.0e-4f)
                        v.active = false;
                }
            }

            // The body on each side: a DC blocker, its resonances and a gentle top cut.
            const auto body = [&](Side& side, float x)
            {
                const float blocked = x - side.dcIn + dcCoefficient * side.dcOut;
                side.dcIn = x;
                side.dcOut = blocked;
                float y = blocked;

                for (auto& b : side.body)
                    y = b.processSample(y);

                side.smooth = y + smoothCoefficient * (side.smooth - y);
                return side.smooth;
            };

            float outLeft = body(sides[0], mixLeft) + recordedLeft, outRight = body(sides[1], mixRight) + recordedRight;

            // A small room round it, until its tail has died away once the last note stopped.
            roomIdleSamples = active > 0 ? 0 : std::min(roomIdleSamples + 1, roomTailSamples);

            if (roomIdleSamples < roomTailSamples)
            {
                float roomLeft = 0.0f, roomRight = 0.0f;
                room.process(roomHighPass.highPass(0.5f * (outLeft + outRight)), roomLeft, roomRight);
                outLeft += roomLevel * roomLeft;
                outRight += roomLevel * roomRight;
            }

            if (right != nullptr)
            {
                left[i] += outLeft * gain;
                right[i] += outRight * gain;
            }
            else
            {
                left[i] += 0.5f * (outLeft + outRight) * gain;
            }
        }
    }

    struct Side
    {
        std::array<Biquad, 4> body;
        float dcIn = 0.0f, dcOut = 0.0f, smooth = 0.0f;
    };

    static constexpr double roomSeconds = 0.9;
    static constexpr float roomLevel = 0.22f;
    static constexpr float recordedLevel = 0.2f; // about as loud as the synthesized strings

    double sampleRate = 48000.0;
    const GuitarSamples* samples = nullptr;
    std::array<Voice, numVoices> voices;
    std::array<Scheduled, maxScheduled> scheduled {};
    int scheduledCount = 0;
    std::array<Side, 2> sides;
    pedal::FeedbackDelayNetwork room;
    pedal::OnePole roomHighPass;
    int roomTailSamples = 0, roomIdleSamples = 0;
    std::uint32_t random = 0x9e3779b9u;

    Walk walk;
    Practice practice;
    int subStepsLeft = 0;
    double subInterval = 0.0, nextSubStep = 0.0;
    std::atomic<int> walkPosition { -1 }, walkId { 0 }, walkSteps { 0 };
};

} // namespace dsg
