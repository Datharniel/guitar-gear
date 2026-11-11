#include "dsp/pedals/PedalDsp.h"
#include "dsp/pedals/Pedals.h"

namespace dsg::pedals
{

using namespace dsg::pedal;

namespace
{
constexpr double knobSmoothingSeconds = 0.03;

/**
    Finds the fundamental of a single note, cheaply, on the audio thread: the
    signal is low-passed and decimated to about 3 kHz, and every ~10 ms a small
    YIN (de Cheveigne and Kawahara, 2002) looks at the last 76 ms. Good from
    30 Hz (below a low F#1 or E1) to about 1.2 kHz, and robust against the
    strong second harmonic of low strings, which fools plain zero-crossing
    counters into the wrong octave. Allocates in prepare() only.
*/
class FundamentalTracker
{
public:
    void prepare(double sampleRate)
    {
        factor = std::max(1, (int) std::lround(sampleRate / 3000.0));
        rate = sampleRate / factor;
        maxLag = (int) std::ceil(rate / 30.0);
        minLag = std::max(2, (int) std::floor(rate / 1200.0));
        window = maxLag + 28;
        history.assign((size_t) (window + maxLag + 2) * 2, 0.0f);
        difference.assign((size_t) maxLag + 2, 0.0f);

        for (auto& f : antiAlias)
            f.setup(sampleRate, std::min(1000.0, rate * 0.33), 0.707);

        reset();
    }

    void reset() noexcept
    {
        for (auto& f : antiAlias)
            f.reset();

        std::fill(history.begin(), history.end(), 0.0f);
        write = 0;
        phase = 0;
        sinceAnalysis = 0;
        periodSamples = 0.0;
        voiced = false;
    }

    /** One input sample at the session rate. */
    void push(float x) noexcept
    {
        float y = x;

        for (auto& f : antiAlias)
            y = f.process(y).low;

        if (++phase < factor)
            return;

        phase = 0;

        // A double-length ring: every window is contiguous in memory.
        const int size = (int) history.size() / 2;
        history[(size_t) write] = y;
        history[(size_t) (write + size)] = y;
        write = (write + 1) % size;

        if (++sinceAnalysis >= hop)
        {
            sinceAnalysis = 0;
            analyse();
        }
    }

    /** The period of the note at the session rate, in samples; 0 until one is found. */
    double getPeriod() const noexcept { return periodSamples; }

    /** Whether the last analysis found a clear single note. */
    bool isVoiced() const noexcept { return voiced; }

private:
    void analyse() noexcept
    {
        const int size = (int) history.size() / 2;
        const float* x = history.data() + write + size - (window + maxLag + 1); // oldest first

        double energy = 0.0;

        for (int j = 0; j < window; ++j)
            energy += (double) x[j] * x[j];

        if (energy / window < 1.0e-9)
        {
            voiced = false;
            return;
        }

        // Cumulative mean normalised difference.
        double running = 0.0;
        difference[0] = 1.0f;

        for (int lag = 1; lag <= maxLag; ++lag)
        {
            double sum = 0.0;

            for (int j = 0; j < window; ++j)
            {
                const double d = (double) x[j] - x[j + lag];
                sum += d * d;
            }

            running += sum;
            difference[(size_t) lag] = running > 0.0 ? (float) (sum * lag / running) : 1.0f;
        }

        int best = -1;

        for (int lag = minLag; lag <= maxLag; ++lag)
        {
            if (difference[(size_t) lag] < threshold)
            {
                while (lag + 1 <= maxLag && difference[(size_t) lag + 1] < difference[(size_t) lag])
                    ++lag;

                best = lag;
                break;
            }
        }

        if (best < 0)
        {
            voiced = false;
            return;
        }

        // Parabolic refinement.
        double lag = best;

        if (best > 1 && best < maxLag)
        {
            const double a = difference[(size_t) best - 1], b = difference[(size_t) best], c = difference[(size_t) best + 1];
            const double denominator = a - 2.0 * b + c;

            if (std::abs(denominator) > 1.0e-12)
                lag += 0.5 * (a - c) / denominator;
        }

        periodSamples = lag * factor;
        voiced = true;
    }

    static constexpr int hop = 32;           // about every 10 ms
    static constexpr float threshold = 0.2f; // YIN's absolute threshold

    std::array<Svf, 2> antiAlias;
    std::vector<float> history, difference;
    int factor = 16, maxLag = 100, minLag = 2, window = 128;
    int write = 0, phase = 0, sinceAnalysis = 0;
    double rate = 3000.0, periodSamples = 0.0;
    bool voiced = false;
};

/**
    Litter (octaver). One octave down the way the classic analogue octavers do
    it, with better tracking: the note is low-passed just above its
    fundamental, and every other period is turned upside down, always at a
    rising zero crossing, so the result is the guitar's own wave at half the
    frequency, with no latency and no clicks. The tracker sets that low-pass
    and ignores crossings that come too soon after the last one (harmonics),
    which keeps the octave right down to E1. One octave up: the same signal
    rectified. Both fade out on chords, noise and silence.
*/
class Octaver final : public Pedal
{
public:
    void prepare(double newSampleRate, int) override
    {
        sampleRate = newSampleRate;

        for (auto* s : { &down, &up, &dry })
            s->prepare(sampleRate, knobSmoothingSeconds);

        envelopeRelease = (float) std::exp(-1.0 / (0.05 * sampleRate));
        wetStep = (float) (1.0 / (0.02 * sampleRate));

        for (auto& v : voices)
        {
            v.tracker.prepare(sampleRate);
            v.subSmooth.setup(sampleRate, 1200.0, 0.707);
        }

        reset();
    }

    void reset() noexcept override
    {
        for (auto* s : { &down, &up, &dry })
            s->snap();

        for (auto& v : voices)
        {
            v.tracker.reset();

            for (auto& f : v.lowPass)
                f.reset();

            v.upHighPass.reset();
            v.subSmooth.reset();
            v.envelope = 0.0f;
            v.wet = 0.0f;
            v.sign = 1.0f;
            v.armed = false;
            v.sinceFlip = 1 << 20;
            v.cutoff = 0.0;
        }
    }

    void setParameters(const float* v) noexcept override
    {
        down.setTarget(std::clamp(v[0], 0.0f, 100.0f) * 0.01f);
        up.setTarget(std::clamp(v[1], 0.0f, 100.0f) * 0.01f);
        dry.setTarget(std::clamp(v[2], 0.0f, 100.0f) * 0.01f);
    }

    void process(float* const* ch, int numChannels, int numSamples, const PedalContext&) noexcept override
    {
        constexpr int step = 16; // the filters follow the note every 16 samples

        for (int start = 0; start < numSamples; start += step)
        {
            const int n = std::min(step, numSamples - start);
            const float downGain = down.skip(n) * subMakeup;
            const float upGain = up.skip(n) * upMakeup;
            const float dryGain = dry.skip(n);

            for (int c = 0; c < std::min(numChannels, maxChannels); ++c)
            {
                auto& v = voices[(size_t) c];
                const double period = v.tracker.getPeriod();
                const bool tracking = v.tracker.isVoiced() && period > 0.0;

                // Just above the fundamental: the harmonics drop away, so each period crosses zero once going up.
                const double cutoff = tracking ? std::clamp(1.5 * sampleRate / period, 45.0, 1800.0) : 400.0;

                if (std::abs(cutoff - v.cutoff) > 0.5)
                {
                    v.cutoff = cutoff;

                    for (auto& f : v.lowPass)
                        f.setup(sampleRate, cutoff, 0.6);

                    v.upHighPass.setup(sampleRate, std::max(30.0, cutoff * 0.5), 0.707);
                }

                const int lockout = tracking ? (int) (0.6 * period) : (int) (sampleRate / 1500.0);
                const float target = tracking ? 1.0f : 0.0f;

                for (int i = start; i < start + n; ++i)
                {
                    const float x = ch[c][i];
                    v.tracker.push(x);

                    float d = x;

                    for (auto& f : v.lowPass)
                        d = f.process(d).low;

                    const float magnitude = std::abs(d);
                    v.envelope = magnitude > v.envelope ? magnitude : magnitude + envelopeRelease * (v.envelope - magnitude);

                    // Arm below -15% of the envelope, flip at the next rising zero crossing (not too soon after the last).
                    ++v.sinceFlip;

                    if (d < -0.15f * v.envelope)
                        v.armed = true;
                    else if (v.armed && d >= 0.0f)
                    {
                        v.armed = false;

                        if (v.sinceFlip >= lockout)
                        {
                            v.sign = -v.sign;
                            v.sinceFlip = 0;
                        }
                    }

                    // The wet fades in over 20 ms on a clear note, and out on noise, chords and silence.
                    const float level = std::clamp((juce::Decibels::gainToDecibels(v.envelope, -120.0f) + 66.0f) / 12.0f, 0.0f, 1.0f);
                    const float wetTarget = target * level;
                    v.wet += std::clamp(wetTarget - v.wet, -wetStep, wetStep);

                    const float sub = v.subSmooth.process(d * v.sign).low;
                    const float octaveUp = v.upHighPass.process(magnitude).high;

                    ch[c][i] = dryGain * x + v.wet * (downGain * sub + upGain * octaveUp);
                }
            }
        }
    }

private:
    struct Voice
    {
        FundamentalTracker tracker;
        std::array<Svf, 2> lowPass;
        Svf upHighPass, subSmooth;
        float envelope = 0.0f, wet = 0.0f, sign = 1.0f;
        bool armed = false;
        int sinceFlip = 1 << 20;
        double cutoff = 0.0;
    };

    static constexpr float subMakeup = 1.6f; // the low-passed note is quieter than the full guitar
    static constexpr float upMakeup = 2.2f;

    double sampleRate = 48000.0;
    LinearSmoother down, up, dry;
    std::array<Voice, maxChannels> voices;
    float envelopeRelease = 0.999f, wetStep = 0.001f;
};


/**
    Yowl (whammy). A monophonic pitch shifter with low latency, built the way
    hardware whammies are: the guitar goes into a short delay line and two
    read heads sweep through it faster (up) or slower (down) than it is
    written, each fading out as it wraps around. The tracker sizes that
    window to an even number of periods of the note being played, so every
    splice joins two copies of the wave in phase: clean on single notes,
    the usual warble on chords. The shifted sound trails the guitar by half
    a window: about 6 ms on high notes, up to 25 ms on a low E1 (2 periods). Heel down
    (position 0) is the dry guitar with no delay at all.
*/
class PitchShifter final : public Pedal
{
public:
    static constexpr float intervals[] { 24.0f, 12.0f, 7.0f, 5.0f, -2.0f, -5.0f, -7.0f, -12.0f, -24.0f };

    void prepare(double newSampleRate, int) override
    {
        sampleRate = newSampleRate;
        position.prepare(sampleRate, 0.03); // the treadle glides a little, as a real one
        mix.prepare(sampleRate, knobSmoothingSeconds);
        semitones.prepare(sampleRate, 0.03);
        minimumWindow = 0.012 * sampleRate;
        maximumWindow = 0.07 * sampleRate;
        windowFollow = 1.0 / (0.02 * sampleRate);

        for (auto& v : voices)
        {
            v.tracker.prepare(sampleRate);
            v.delay.prepare((int) (maximumWindow + 16.0));
        }

        reset();
    }

    void reset() noexcept override
    {
        position.snap();
        mix.snap();
        semitones.snap();

        for (auto& v : voices)
        {
            v.tracker.reset();
            v.delay.clear();
            v.phase = 0.0;
            v.window = 0.03 * sampleRate;
        }
    }

    void setParameters(const float* v) noexcept override
    {
        position.setTarget(std::clamp(v[0], 0.0f, 100.0f) * 0.01f);
        const int index = std::clamp((int) std::lround(v[1]), 0, (int) std::size(intervals) - 1);
        interval = intervals[(size_t) index];
        mix.setTarget(std::clamp(v[2], 0.0f, 100.0f) * 0.01f);
    }

    void process(float* const* ch, int numChannels, int numSamples, const PedalContext&) noexcept override
    {
        constexpr int step = 16;

        for (int start = 0; start < numSamples; start += step)
        {
            const int n = std::min(step, numSamples - start);
            semitones.setTarget(interval * position.skip(n));
            const float semis = semitones.skip(n);
            const double ratio = std::pow(2.0, semis / 12.0);
            const float wetMix = mix.skip(n);

            // Within a quarter of a semitone of the played note: fade to the plain guitar (no delay, no colour).
            const float shifted = std::clamp(std::abs(semis) / 0.25f, 0.0f, 1.0f) * wetMix;

            for (int c = 0; c < std::min(numChannels, maxChannels); ++c)
            {
                auto& v = voices[(size_t) c];
                const double period = v.tracker.getPeriod();

                // An even number of periods (the two heads sit half a window apart, so they stay in phase),
                // at least 12 ms, at most 70 ms.
                double target = 0.03 * sampleRate;

                if (v.tracker.isVoiced() && period > 0.0)
                {
                    double periods = std::max(2.0, std::ceil(minimumWindow / period));
                    periods += std::fmod(periods, 2.0);

                    while (periods > 2.0 && period * periods > maximumWindow)
                        periods -= 2.0;

                    target = period * periods;
                }

                for (int i = start; i < start + n; ++i)
                {
                    const float x = ch[c][i];
                    v.tracker.push(x);
                    v.window += (target - v.window) * windowFollow;

                    v.phase -= (ratio - 1.0) / v.window;
                    v.phase -= std::floor(v.phase);
                    const double other = v.phase + 0.5 - std::floor(v.phase + 0.5);

                    // Raised-cosine gains, sin^2 + cos^2 = 1: each head is silent where it wraps.
                    const float g1 = (float) std::pow(std::sin(std::numbers::pi * v.phase), 2.0);
                    const float wet = g1 * v.delay.read((float) (v.phase * v.window)) + (1.0f - g1) * v.delay.read((float) (other * v.window));
                    v.delay.push(x);

                    ch[c][i] = x + shifted * (wet - x);
                }
            }
        }
    }

private:
    struct Voice
    {
        FundamentalTracker tracker;
        DelayLine delay;
        double phase = 0.0, window = 1440.0;
    };

    double sampleRate = 48000.0, minimumWindow = 576.0, maximumWindow = 3360.0, windowFollow = 0.001;
    LinearSmoother position, mix, semitones;
    float interval = 12.0f;
    std::array<Voice, maxChannels> voices;
};

} // namespace

std::unique_ptr<Pedal> makeOctaver()
{
    return std::make_unique<Octaver>();
}

std::unique_ptr<Pedal> makePitchShifter()
{
    return std::make_unique<PitchShifter>();
}

} // namespace dsg::pedals
