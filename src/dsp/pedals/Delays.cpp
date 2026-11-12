#include "dsp/Biquad.h"
#include "dsp/pedals/PedalDsp.h"
#include "dsp/pedals/Pedals.h"

namespace dsg::pedals
{

using namespace dsg::pedal;

namespace
{
constexpr double maxDelaySeconds = 2.0;

/** Time, sync, trails and the delay-time glide shared by both delays. */
class DelayPedal : public Pedal
{
public:
    bool hasTrails() const noexcept override { return true; }
    void setActive(bool on) noexcept override { trails.setActive(on); }
    bool isFinished() const noexcept override { return trails.isFinished(); }
    double getTailSeconds() const noexcept override { return 10.0; }

    void reset() noexcept override
    {
        clearBuffers();
        trails.reset();
        delaySamples = targetDelaySamples();
        feedback.snap();
    }

protected:
    void prepareDelay(double newSampleRate, double glideSeconds)
    {
        sampleRate = newSampleRate;
        glide = 1.0 - std::exp(-1.0 / (glideSeconds * sampleRate));
        trails.prepare(sampleRate);
        feedback.prepare(sampleRate, 0.03);
    }

    /** Feedback 0..1 from the knob (smoothed: moving it never steps). */
    void setFeedback(float amount) noexcept { feedback.setTarget(amount); }

    void setTiming(float milliseconds, float sync) noexcept
    {
        timeMs = milliseconds;
        syncIndex = (int) std::lround(sync);
    }

    float targetDelaySamples() const noexcept
    {
        const double beats = syncBeats(syncIndex);
        const double seconds = beats > 0.0 ? beats * 60.0 / std::max(20.0, tempoBpm) : timeMs * 0.001;
        return (float) (std::clamp(seconds, 0.02, maxDelaySeconds) * sampleRate);
    }

    /** Call at the start of each block. */
    float beginBlock(const PedalContext& context) noexcept
    {
        tempoBpm = context.tempoBpm;

        if (trails.takeClearRequest())
        {
            clearBuffers();
            delaySamples = targetDelaySamples(); // a fresh start does not glide
        }

        trails.beginBlock();
        return targetDelaySamples();
    }

    float nextDelay(float target) noexcept
    {
        // In double, and snapped when within a hundredth of a sample: a float glide stalls a few samples short.
        delaySamples += ((double) target - delaySamples) * glide;

        if (std::abs((double) target - delaySamples) < 0.01)
            delaySamples = target;

        return (float) delaySamples;
    }

    int holdSamples() const noexcept { return (int) (delaySamples + 0.1 * sampleRate); }

    LinearSmoother feedback;

    virtual void clearBuffers() noexcept = 0;

    double sampleRate = 48000.0;
    Trails trails;

private:
    float timeMs = 400.0f;
    int syncIndex = 0;
    double tempoBpm = 120.0;
    double delaySamples = 19200.0;
    double glide = 0.001;
};

//==============================================================================
/**
    Digital delay: clean repeats up to 2 s, Free time or synced to the tempo
    (host or tap), feedback through a tone filter (Filter: darker to brighter
    repeats) and a low cut, ping-pong between left and right. Trails.
*/
class DigitalDelay final : public DelayPedal
{
public:
    void prepare(double newSampleRate, int) override
    {
        prepareDelay(newSampleRate, 0.08);
        pingPong.prepare(sampleRate, 0.02);

        for (auto& line : lines)
            line.prepare((int) std::ceil(maxDelaySeconds * sampleRate) + 16);

        reset();
    }

    void setParameters(const float* v) noexcept override
    {
        setTiming(v[0], v[1]);
        setFeedback(std::clamp(v[2] * 0.01f, 0.0f, 1.0f));
        trails.setMix(v[3]);
        filter = std::clamp(v[4], 0.0f, 10.0f) / 10.0f;
        pingPong.setTarget(v[5] > 0.5f ? 1.0f : 0.0f);
    }

    void process(float* const* ch, int numChannels, int numSamples, const PedalContext& context) noexcept override
    {
        const float target = beginBlock(context);

        for (int c = 0; c < maxChannels; ++c)
        {
            toneFilters[(size_t) c].setCutoff(sampleRate, expMap(filter, 1200.0f, 16000.0f));
            lowCut[(size_t) c].setCutoff(sampleRate, 80.0);
        }

        float wetPeak = 0.0f;

        for (int i = 0; i < numSamples; ++i)
        {
            const float send = trails.nextInput();
            const float dryGain = trails.nextDry();
            const float wetGain = trails.nextWet();
            const float d = nextDelay(target);
            const float amount = feedback.next();
            const float cross = numChannels > 1 ? pingPong.next() : 0.0f;

            float echo[maxChannels] {};
            float repeat[maxChannels] {};

            for (int c = 0; c < numChannels; ++c)
            {
                echo[c] = lines[(size_t) c].read(d);
                repeat[c] = amount * feedbackSaturate(lowCut[(size_t) c].highPass(toneFilters[(size_t) c].lowPass(echo[c])));
                wetPeak = std::max(wetPeak, std::abs(echo[c]));
            }

            if (numChannels > 1)
            {
                // Ping-pong (blended in 20 ms when switched): mono in on the left, each side's repeats feed the other.
                const float straightLeft = ch[0][i] * send + repeat[0], straightRight = ch[1][i] * send + repeat[1];
                const float pingLeft = 0.5f * (ch[0][i] + ch[1][i]) * send + repeat[1], pingRight = repeat[0];
                lines[0].push(straightLeft + cross * (pingLeft - straightLeft));
                lines[1].push(straightRight + cross * (pingRight - straightRight));
            }
            else
            {
                lines[0].push(ch[0][i] * send + repeat[0]);
            }

            for (int c = 0; c < numChannels; ++c)
                ch[c][i] = ch[c][i] * dryGain + echo[c] * wetGain;
        }

        trails.endBlock(wetPeak, numSamples, holdSamples());
    }

private:
    void clearBuffers() noexcept override
    {
        for (auto& line : lines)
            line.clear();

        for (auto& f : toneFilters)
            f.reset();

        for (auto& f : lowCut)
            f.reset();
    }

    std::array<DelayLine, maxChannels> lines;
    std::array<OnePole, maxChannels> toneFilters, lowCut;
    float filter = 0.6f;
    LinearSmoother pingPong;
};

//==============================================================================
/**
    Tape delay: one tape loop (mono repeats on both sides), wow and flutter
    from two slow modulations, tape saturation on the record head, and
    repeats that lose highs and lows each time round. Time changes glide like
    a tape motor changing speed. Trails.
*/
class TapeDelay final : public DelayPedal
{
public:
    void prepare(double newSampleRate, int) override
    {
        prepareDelay(newSampleRate, 0.25);
        line.prepare((int) std::ceil((maxDelaySeconds + 0.01) * sampleRate) + 16);
        wowLfo.prepare(sampleRate);
        flutterLfo.prepare(sampleRate);
        wowLfo.setRate(0.55f);
        flutterLfo.setRate(6.3f);
        playbackHead.setCutoff(sampleRate, 6000.0);
        lowCut.setCutoff(sampleRate, 120.0);
        wowAmount.prepare(sampleRate, 0.05);

        // Half of each wobble is slow random drift (low-passed noise), as on a real transport.
        wowNoiseFilter.setCutoff(sampleRate, 0.8);
        flutterNoiseFilter.setCutoff(sampleRate, 8.0);
        wowNoiseGain = noiseGainFor(0.8);
        flutterNoiseGain = noiseGainFor(8.0);
        reset();
    }

    void setParameters(const float* v) noexcept override
    {
        setTiming(v[0], v[1]);

        // The last tenth of Feedback goes past unity (to 1.1): the tape runs away into self-oscillation,
        // held in check by the record head's saturation.
        const float knob = std::clamp(v[2] * 0.01f, 0.0f, 1.0f);
        setFeedback(knob <= 0.9f ? knob : 0.9f + 2.0f * (knob - 0.9f));
        trails.setMix(v[3]);
        wowAmount.setTarget(std::clamp(v[4], 0.0f, 10.0f) / 10.0f);
        saturation = std::clamp(v[5], 0.0f, 10.0f) / 10.0f;
    }

    void process(float* const* ch, int numChannels, int numSamples, const PedalContext& context) noexcept override
    {
        const float target = beginBlock(context);
        const float drive = 1.0f + 3.0f * saturation;
        // Depths: Wow 4 (the default) is about +/-6 cents, in the range quoted for real tape echoes.
        const float wowDepth = 0.001f * (float) sampleRate;
        const float flutterDepth = 0.00012f * (float) sampleRate;
        const auto repeatsCoefficients = Biquad::lowPass(sampleRate, 4500.0 - 1000.0 * saturation, 0.6);
        repeatsFilter.setCoefficients(repeatsCoefficients);
        float wetPeak = 0.0f;

        for (int i = 0; i < numSamples; ++i)
        {
            const float send = trails.nextInput();
            const float dryGain = trails.nextDry();
            const float wetGain = trails.nextWet();
            const float wow = wowAmount.next();
            const float slowDrift = std::clamp(wowNoiseGain * wowNoiseFilter.lowPass(white()), -1.0f, 1.0f);
            const float fastDrift = std::clamp(flutterNoiseGain * flutterNoiseFilter.lowPass(white()), -1.0f, 1.0f);
            const float modulation = wow * (wowDepth * (1.0f + 0.5f * Lfo::sine(wowLfo.advance()) + 0.5f * slowDrift)
                                            + flutterDepth * (1.0f + 0.5f * Lfo::sine(flutterLfo.advance()) + 0.5f * fastDrift));
            const float echo = playbackHead.lowPass(line.read(nextDelay(target) + modulation));
            wetPeak = std::max(wetPeak, std::abs(echo));

            float input = 0.0f;

            for (int c = 0; c < numChannels; ++c)
                input += ch[c][i];

            input *= send / (float) numChannels;
            const float repeat = feedback.next() * lowCut.highPass(repeatsFilter.processSample(echo));
            // Record head: soft saturation with unity gain for small signals (so feedback never runs away).
            line.push(std::tanh(drive * (input + repeat)) / drive);

            for (int c = 0; c < numChannels; ++c)
                ch[c][i] = ch[c][i] * dryGain + echo * wetGain;
        }

        trails.endBlock(wetPeak, numSamples, holdSamples());
    }

private:
    void clearBuffers() noexcept override
    {
        line.clear();
        playbackHead.reset();
        lowCut.reset();
        repeatsFilter.reset();
        wowNoiseFilter.reset();
        flutterNoiseFilter.reset();
        wowAmount.snap();
    }

    /** Scales low-passed uniform noise (one pole at `hz`) to about +/-1. */
    float noiseGainFor(double hz) const noexcept
    {
        const double a = 2.0 * std::numbers::pi * hz / sampleRate;
        return (float) (1.0 / (2.0 * 0.577 * std::sqrt(a / 2.0)));
    }

    float white() noexcept
    {
        random = random * 1664525u + 1013904223u;
        return (float) (std::int32_t) random * (1.0f / 2147483648.0f);
    }

    DelayLine line;
    Lfo wowLfo, flutterLfo;
    OnePole playbackHead, lowCut, wowNoiseFilter, flutterNoiseFilter;
    Biquad repeatsFilter;
    LinearSmoother wowAmount;
    float saturation = 0.4f, wowNoiseGain = 1.0f, flutterNoiseGain = 1.0f;
    std::uint32_t random = 0x1234567u;
};
} // namespace

std::unique_ptr<Pedal> makeDigitalDelay() { return std::make_unique<DigitalDelay>(); }
std::unique_ptr<Pedal> makeTapeDelay() { return std::make_unique<TapeDelay>(); }

} // namespace dsg::pedals
