#pragma once

#include <juce_core/juce_core.h>

#include <atomic>
#include <cmath>
#include <optional>

namespace dsg
{

/**
    A click track, added to the output.

    - Follows the host's beats while its transport plays (REAPER's grid); otherwise it runs on its
      own from the moment it is switched on, at the given tempo.
    - Every `accentEvery` beats (0 = never) the click is higher and louder.
    - The click: a short sine burst, 1 kHz (accent 1.6 kHz), 1 ms attack, about 30 ms long.

    Threads: prepare() on the message thread with audio stopped; process() on the audio thread;
    getBeatCount() from anywhere (for a blinking light).
*/
class Metronome
{
public:
    struct Transport
    {
        std::optional<double> ppq;         // the host's position in quarter notes, while it plays
        std::optional<double> lastBarPpq;  // where the current bar started, if the host says
        double bpm = 120.0;
    };

    void prepare(double newSampleRate) noexcept
    {
        sampleRate = newSampleRate;
        clickLength = (int) (0.03 * sampleRate);
        attack = std::max(1, (int) (0.001 * sampleRate));
        decay = (float) std::exp(-1.0 / (0.007 * sampleRate));
        restart();
    }

    /** From the first beat again (when it is switched on). */
    void restart() noexcept
    {
        freeBeats = 0.0;
        freeBeatIndex = -1;
        age = clickLength; // no click sounding
        lastHostBeat = std::nullopt;
    }

    /** Audio thread. Adds the clicks to both channels (`right` may be null). */
    void process(float* left, float* right, int numSamples, const Transport& transport, int accentEvery, float gain) noexcept
    {
        const double beatsPerSample = juce::jmax(1.0, transport.bpm) / 60.0 / sampleRate;
        clickOffset = -1;

        for (int i = 0; i < numSamples; ++i)
        {
            // Did a beat start on this sample?
            if (transport.ppq)
            {
                const double ppq = *transport.ppq + beatsPerSample * i;
                const auto beat = (std::int64_t) std::floor(ppq + 1.0e-9);

                if (! lastHostBeat || beat != *lastHostBeat)
                {
                    // A beat starts here only when ppq crossed it (not when playback started mid-beat).
                    if (lastHostBeat || ppq - (double) beat < beatsPerSample)
                    {
                        const double barStart = transport.lastBarPpq.value_or(0.0);
                        const auto inBar = (std::int64_t) std::floor(ppq - barStart + 1.0e-9);
                        startClick(accentEvery > 0 && inBar % accentEvery == 0, accentEvery > 0 ? (int) (inBar % accentEvery) : 0);
                        clickOffset = i;
                    }

                    lastHostBeat = beat;
                }

                freeBeatIndex = -1; // free running starts again when the host stops
            }
            else
            {
                lastHostBeat = std::nullopt;
                const auto beat = (std::int64_t) std::floor(freeBeats);

                if (beat != freeBeatIndex)
                {
                    freeBeatIndex = beat;
                    startClick(accentEvery > 0 && beat % accentEvery == 0, accentEvery > 0 ? (int) (beat % accentEvery) : 0);
                    clickOffset = i;
                }

                freeBeats += beatsPerSample;
            }

            if (age < clickLength)
            {
                const float rise = juce::jmin(1.0f, (float) (age + 1) / (float) attack);
                const float sample = (float) std::sin(phase) * rise * envelope * gain * (accent ? 1.0f : 0.6f);
                phase += phaseStep;
                envelope *= decay;
                ++age;

                left[i] += sample;

                if (right != nullptr)
                    right[i] += sample;
            }
        }
    }

    /** Audio thread: where a click started in the last process() call, or -1 (the FretMap practice walk follows it). */
    int getLastClickOffset() const noexcept { return clickOffset; }

    /** Beats clicked so far (a light can blink when it changes). Any thread. */
    int getBeatCount() const noexcept { return beats.load(std::memory_order_relaxed); }

    /** Where the last click fell in the bar (0 = the accent), or 0 without accents. Any thread. */
    int getBeatInBar() const noexcept { return lastBeatInBar.load(std::memory_order_relaxed); }

    /** True when the last click was an accent. Any thread. */
    bool lastWasAccent() const noexcept { return lastAccent.load(std::memory_order_relaxed); }

private:
    void startClick(bool isAccent, int beatInBar) noexcept
    {
        lastBeatInBar.store(beatInBar, std::memory_order_relaxed);
        accent = isAccent;
        age = 0;
        phase = 0.0;
        envelope = 1.0f;
        phaseStep = juce::MathConstants<double>::twoPi * (isAccent ? 1600.0 : 1000.0) / sampleRate;
        lastAccent.store(isAccent, std::memory_order_relaxed);
        beats.fetch_add(1, std::memory_order_relaxed);
    }

    double sampleRate = 48000.0;
    int clickLength = 1440, attack = 48;
    float decay = 0.997f;

    double freeBeats = 0.0;
    std::int64_t freeBeatIndex = -1;
    std::optional<std::int64_t> lastHostBeat;

    int clickOffset = -1;
    int age = 1440;
    bool accent = false;
    double phase = 0.0, phaseStep = 0.0;
    float envelope = 0.0f;

    std::atomic<int> beats { 0 };
    std::atomic<bool> lastAccent { false };
    std::atomic<int> lastBeatInBar { 0 };
};

} // namespace dsg
