#include "dsp/pedals/PedalDsp.h"
#include "dsp/pedals/Pedals.h"

namespace dsg::pedals
{

using namespace dsg::pedal;

namespace
{
constexpr double knobSmoothingSeconds = 0.05;

int samplesFor(double sampleRate, double ms)
{
    return (int) std::ceil(sampleRate * ms * 0.001);
}

//==============================================================================
/**
    Stereo chorus: two modulated voices per side around 7 ms, the right side's
    LFO a quarter cycle ahead, with a gentle treble roll-off on the wet signal.
    Mix 50% is the classic equal blend (both at full level, 3 dB down overall).
    Before the amp it runs in mono.
*/
class Chorus final : public Pedal
{
public:
    void prepare(double newSampleRate, int) override
    {
        sampleRate = newSampleRate;
        lfo.prepare(sampleRate);

        for (auto& line : lines)
            line.prepare(samplesFor(sampleRate, centreMs + maxDepthMs + 2.0));

        for (auto& f : damping)
            f.setCutoff(sampleRate, 7000.0);

        depthMs.prepare(sampleRate, knobSmoothingSeconds);
        mix.prepare(sampleRate, knobSmoothingSeconds);
        reset();
    }

    void reset() noexcept override
    {
        for (auto& line : lines)
            line.clear();

        for (auto& f : damping)
            f.reset();

        depthMs.snap();
        mix.snap();
    }

    void setParameters(const float* v) noexcept override
    {
        lfo.setRate(std::clamp(v[0], 0.01f, 10.0f));
        depthMs.setTarget(maxDepthMs * std::clamp(v[1], 0.0f, 10.0f) / 10.0f);
        mix.setTarget(std::clamp(v[2] * 0.01f, 0.0f, 1.0f));
    }

    void process(float* const* ch, int numChannels, int numSamples, const PedalContext&) noexcept override
    {
        const float samplesPerMs = (float) (sampleRate * 0.001);

        for (int i = 0; i < numSamples; ++i)
        {
            const float phase = lfo.advance();
            const float depth = depthMs.next() * samplesPerMs;
            const float centre = centreMs * samplesPerMs;
            const float m = mix.next();

            for (int c = 0; c < numChannels; ++c)
            {
                auto& line = lines[(size_t) c];
                const float offset = c == 0 ? 0.0f : 0.25f;
                const float a = line.read(centre + depth * Lfo::sine(phase + offset));
                const float b = line.read(centre + depth * Lfo::sine(phase + offset + 0.5f));
                const float dry = ch[c][i];
                line.push(dry);

                const float wet = damping[(size_t) c].lowPass(0.5f * (a + b));
                // Dry at full level up to 50% mix, wet at full level from 50%; -3 dB overall keeps the loudness.
                const auto gains = MixGains::fromPercent(100.0f * m);
                ch[c][i] = 0.7071f * (gains.dry * dry + gains.wet * wet);
            }
        }
    }

private:
    static constexpr float centreMs = 7.0f;
    static constexpr float maxDepthMs = 3.5f;

    double sampleRate = 48000.0;
    Lfo lfo;
    std::array<DelayLine, maxChannels> lines;
    std::array<OnePole, maxChannels> damping;
    LinearSmoother depthMs, mix;
};

//==============================================================================
/**
    Phaser: 4 to 12 first-order all-pass stages swept by a sine LFO from
    180 Hz upwards (Depth sets how far, up to about 8 kHz), with feedback, mixed
    equally with the dry signal. The right side's LFO is a quarter cycle ahead.
*/
class Phaser final : public Pedal
{
public:
    static constexpr int maxStages = 12;

    void prepare(double newSampleRate, int) override
    {
        sampleRate = newSampleRate;
        lfo.prepare(sampleRate);
        depth.prepare(sampleRate, knobSmoothingSeconds);
        feedback.prepare(sampleRate, knobSmoothingSeconds);
        reset();
    }

    void reset() noexcept override
    {
        for (auto& channel : state)
            channel = {};

        lastOutput = {};
        depth.snap();
        feedback.snap();
    }

    void setParameters(const float* v) noexcept override
    {
        lfo.setRate(std::clamp(v[0], 0.01f, 10.0f));
        depth.setTarget(std::clamp(v[1], 0.0f, 10.0f));
        feedback.setTarget(std::clamp(v[2] * 0.01f, 0.0f, 0.95f));
        stages = 4 + 2 * std::clamp((int) std::lround(v[3]), 0, 4);
    }

    void process(float* const* ch, int numChannels, int numSamples, const PedalContext&) noexcept override
    {
        constexpr int step = 4;

        for (int start = 0; start < numSamples; start += step)
        {
            const int n = std::min(step, numSamples - start);
            const float phase = lfo.getPhase();
            lfo.skip(n);
            const float octaves = 0.55f * depth.skip(n);

            for (int c = 0; c < numChannels; ++c)
            {
                const float u = 0.5f + 0.5f * Lfo::sine(phase + (c == 0 ? 0.0f : 0.25f));
                const double frequency = std::min(minFrequency * std::pow(2.0, (double) (octaves * u)), sampleRate * 0.45);
                const double t = std::tan(std::numbers::pi * frequency / sampleRate);
                const float a = (float) ((t - 1.0) / (t + 1.0));
                auto& s = state[(size_t) c];

                for (int i = start; i < start + n; ++i)
                {
                    const float dry = ch[c][i];
                    float x = dry + feedback.get() * lastOutput[(size_t) c];

                    for (int k = 0; k < stages; ++k)
                    {
                        // First-order all-pass: y = a*x + x[n-1] - a*y[n-1], in one state variable.
                        const float y = a * x + s[(size_t) k];
                        s[(size_t) k] = x - a * y;
                        x = y;
                    }

                    lastOutput[(size_t) c] = feedbackSaturate(x);
                    ch[c][i] = 0.5f * (dry + x);
                }
            }

            feedback.skip(n);
        }
    }

private:
    static constexpr double minFrequency = 180.0;

    double sampleRate = 48000.0;
    Lfo lfo;
    LinearSmoother depth, feedback;
    int stages = 4;
    std::array<std::array<float, maxStages>, maxChannels> state {};
    std::array<float, maxChannels> lastOutput {};
};

//==============================================================================
/**
    Flanger: a short delay (Manual sets where it sits, 0.25 to 4 ms) swept up
    to three octaves longer by the LFO, with feedback for the jet sound, mixed
    equally with the dry signal. The right side's LFO is a quarter cycle ahead.
*/
class Flanger final : public Pedal
{
public:
    void prepare(double newSampleRate, int) override
    {
        sampleRate = newSampleRate;
        lfo.prepare(sampleRate);

        for (auto& line : lines)
            line.prepare(samplesFor(sampleRate, maxDelayMs + 1.0));

        baseMs.prepare(sampleRate, knobSmoothingSeconds);
        depthOctaves.prepare(sampleRate, knobSmoothingSeconds);
        feedback.prepare(sampleRate, knobSmoothingSeconds);
        reset();
    }

    void reset() noexcept override
    {
        for (auto& line : lines)
            line.clear();

        lastWet = {};
        baseMs.snap();
        depthOctaves.snap();
        feedback.snap();
    }

    void setParameters(const float* v) noexcept override
    {
        lfo.setRate(std::clamp(v[0], 0.01f, 10.0f));
        depthOctaves.setTarget(3.0f * std::clamp(v[1], 0.0f, 10.0f) / 10.0f);
        feedback.setTarget(std::clamp(v[2] * 0.01f, 0.0f, 0.95f));
        baseMs.setTarget(expMap(std::clamp(v[3], 0.0f, 10.0f) / 10.0f, 0.25f, 4.0f));
    }

    void process(float* const* ch, int numChannels, int numSamples, const PedalContext&) noexcept override
    {
        const float samplesPerMs = (float) (sampleRate * 0.001);

        for (int i = 0; i < numSamples; ++i)
        {
            const float phase = lfo.advance();
            const float base = baseMs.next();
            const float octaves = depthOctaves.next();
            const float fb = feedback.next();

            for (int c = 0; c < numChannels; ++c)
            {
                const float u = 0.5f + 0.5f * Lfo::sine(phase + (c == 0 ? 0.0f : 0.25f));
                const float delayMs = std::min(maxDelayMs, base * std::exp2(octaves * u));
                auto& line = lines[(size_t) c];
                const float wet = line.read(delayMs * samplesPerMs);
                const float dry = ch[c][i];
                line.push(dry + fb * feedbackSaturate(lastWet[(size_t) c]));
                lastWet[(size_t) c] = wet;
                ch[c][i] = outputGain * (dry + wet);
            }
        }
    }

private:
    static constexpr float maxDelayMs = 20.0f;
    static constexpr float outputGain = 0.63f; // the equal blend plus 2 dB: the sweeping notches eat level on low notes

    double sampleRate = 48000.0;
    Lfo lfo;
    std::array<DelayLine, maxChannels> lines;
    std::array<float, maxChannels> lastWet {};
    LinearSmoother baseMs, depthOctaves, feedback;
};

//==============================================================================
/**
    Tremolo: sine, triangle or (rounded) square volume modulation.
    Pan mode (after the amp) moves the sound between left and right instead.
*/
class Tremolo final : public Pedal
{
public:
    void prepare(double sampleRate, int) override
    {
        lfo.prepare(sampleRate);
        depth.prepare(sampleRate, knobSmoothingSeconds);
        reset();
    }

    void reset() noexcept override
    {
        lfo.setPhase(0.0f);
        depth.snap();
    }

    void setParameters(const float* v) noexcept override
    {
        lfo.setRate(std::clamp(v[0], 0.1f, 20.0f));
        depth.setTarget(std::clamp(v[1] * 0.01f, 0.0f, 1.0f));
        wave = std::clamp((int) std::lround(v[2]), 0, 2);
        pan = v[3] > 0.5f;
    }

    void process(float* const* ch, int numChannels, int numSamples, const PedalContext&) noexcept override
    {
        for (int i = 0; i < numSamples; ++i)
        {
            const float u = 0.5f + 0.5f * shape(lfo.advance());
            const float d = depth.next();

            if (pan && numChannels > 1)
            {
                ch[0][i] *= 1.0f - d * u;
                ch[1][i] *= 1.0f - d * (1.0f - u);
            }
            else
            {
                const float g = 1.0f - d * u;

                for (int c = 0; c < numChannels; ++c)
                    ch[c][i] *= g;
            }
        }
    }

private:
    float shape(float phase) const noexcept
    {
        switch (wave)
        {
            case 1: return Lfo::triangle(phase);
            case 2: return std::tanh(4.0f * Lfo::sine(phase)) / std::tanh(4.0f); // square with soft edges, no clicks
            default: return Lfo::sine(phase);
        }
    }

    Lfo lfo;
    LinearSmoother depth;
    int wave = 0;
    bool pan = false;
};

//==============================================================================
/** Vibrato: pitch modulation from a swept short delay, fully wet. */
class Vibrato final : public Pedal
{
public:
    void prepare(double newSampleRate, int) override
    {
        sampleRate = newSampleRate;
        lfo.prepare(sampleRate);

        for (auto& line : lines)
            line.prepare(samplesFor(sampleRate, minDelayMs + maxSweepMs + 1.0));

        sweepMs.prepare(sampleRate, knobSmoothingSeconds);
        reset();
    }

    void reset() noexcept override
    {
        for (auto& line : lines)
            line.clear();

        sweepMs.snap();
    }

    void setParameters(const float* v) noexcept override
    {
        lfo.setRate(std::clamp(v[0], 0.1f, 15.0f));
        sweepMs.setTarget(maxSweepMs * std::clamp(v[1], 0.0f, 10.0f) / 10.0f);
    }

    void process(float* const* ch, int numChannels, int numSamples, const PedalContext&) noexcept override
    {
        const float samplesPerMs = (float) (sampleRate * 0.001);

        for (int i = 0; i < numSamples; ++i)
        {
            const float u = 0.5f + 0.5f * Lfo::sine(lfo.advance());
            const float delay = (minDelayMs + sweepMs.next() * u) * samplesPerMs;

            for (int c = 0; c < numChannels; ++c)
            {
                auto& line = lines[(size_t) c];
                const float wet = line.read(delay);
                line.push(ch[c][i]);
                ch[c][i] = wet;
            }
        }
    }

private:
    static constexpr float minDelayMs = 0.3f;
    static constexpr float maxSweepMs = 2.5f;

    double sampleRate = 48000.0;
    Lfo lfo;
    std::array<DelayLine, maxChannels> lines;
    LinearSmoother sweepMs;
};
} // namespace

std::unique_ptr<Pedal> makeChorus() { return std::make_unique<Chorus>(); }
std::unique_ptr<Pedal> makePhaser() { return std::make_unique<Phaser>(); }
std::unique_ptr<Pedal> makeFlanger() { return std::make_unique<Flanger>(); }
std::unique_ptr<Pedal> makeTremolo() { return std::make_unique<Tremolo>(); }
std::unique_ptr<Pedal> makeVibrato() { return std::make_unique<Vibrato>(); }

} // namespace dsg::pedals
