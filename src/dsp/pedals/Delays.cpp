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
    }

protected:
    void prepareDelay(double newSampleRate, double glideSeconds)
    {
        sampleRate = newSampleRate;
        glide = (float) (1.0 - std::exp(-1.0 / (glideSeconds * sampleRate)));
        trails.prepare(sampleRate);
    }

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
        delaySamples += (target - delaySamples) * glide;
        return delaySamples;
    }

    int holdSamples() const noexcept { return (int) (delaySamples + 0.1 * sampleRate); }

    virtual void clearBuffers() noexcept = 0;

    double sampleRate = 48000.0;
    Trails trails;

private:
    float timeMs = 400.0f;
    int syncIndex = 0;
    double tempoBpm = 120.0;
    float delaySamples = 19200.0f;
    float glide = 0.001f;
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

        for (auto& line : lines)
            line.prepare((int) std::ceil(maxDelaySeconds * sampleRate) + 16);

        reset();
    }

    void setParameters(const float* v) noexcept override
    {
        setTiming(v[0], v[1]);
        feedback = std::clamp(v[2] * 0.01f, 0.0f, 1.0f);
        trails.setMix(v[3]);
        filter = std::clamp(v[4], 0.0f, 10.0f) / 10.0f;
        pingPong = v[5] > 0.5f;
    }

    void process(float* const* ch, int numChannels, int numSamples, const PedalContext& context) noexcept override
    {
        const float target = beginBlock(context);

        for (int c = 0; c < maxChannels; ++c)
        {
            toneFilters[(size_t) c].setCutoff(sampleRate, expMap(filter, 1200.0f, 16000.0f));
            lowCut[(size_t) c].setCutoff(sampleRate, 80.0);
        }

        const bool crossFeed = pingPong && numChannels > 1;
        float wetPeak = 0.0f;

        for (int i = 0; i < numSamples; ++i)
        {
            const float send = trails.nextInput();
            const float dryGain = trails.nextDry();
            const float wetGain = trails.nextWet();
            const float d = nextDelay(target);

            float echo[maxChannels] {};
            float repeat[maxChannels] {};

            for (int c = 0; c < numChannels; ++c)
            {
                echo[c] = lines[(size_t) c].read(d);
                repeat[c] = feedback * feedbackSaturate(lowCut[(size_t) c].highPass(toneFilters[(size_t) c].lowPass(echo[c])));
                wetPeak = std::max(wetPeak, std::abs(echo[c]));
            }

            if (crossFeed)
            {
                // Mono in on the left; each side's repeats feed the other side.
                lines[0].push(0.5f * (ch[0][i] + ch[1][i]) * send + repeat[1]);
                lines[1].push(repeat[0]);
            }
            else
            {
                for (int c = 0; c < numChannels; ++c)
                    lines[(size_t) c].push(ch[c][i] * send + repeat[c]);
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
    float feedback = 0.35f, filter = 0.6f;
    bool pingPong = false;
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
        reset();
    }

    void setParameters(const float* v) noexcept override
    {
        setTiming(v[0], v[1]);
        feedback = std::clamp(v[2] * 0.01f, 0.0f, 1.0f);
        trails.setMix(v[3]);
        wow = std::clamp(v[4], 0.0f, 10.0f) / 10.0f;
        saturation = std::clamp(v[5], 0.0f, 10.0f) / 10.0f;
    }

    void process(float* const* ch, int numChannels, int numSamples, const PedalContext& context) noexcept override
    {
        const float target = beginBlock(context);
        const float drive = 1.0f + 3.0f * saturation;
        const float wowDepth = wow * 0.0025f * (float) sampleRate;
        const float flutterDepth = wow * 0.0003f * (float) sampleRate;
        const auto repeatsCoefficients = Biquad::lowPass(sampleRate, 4500.0 - 1000.0 * saturation, 0.6);
        repeatsFilter.setCoefficients(repeatsCoefficients);
        float wetPeak = 0.0f;

        for (int i = 0; i < numSamples; ++i)
        {
            const float send = trails.nextInput();
            const float dryGain = trails.nextDry();
            const float wetGain = trails.nextWet();
            const float modulation = wowDepth * (1.0f + Lfo::sine(wowLfo.advance()))
                                   + flutterDepth * (1.0f + Lfo::sine(flutterLfo.advance()));
            const float echo = playbackHead.lowPass(line.read(nextDelay(target) + modulation));
            wetPeak = std::max(wetPeak, std::abs(echo));

            float input = 0.0f;

            for (int c = 0; c < numChannels; ++c)
                input += ch[c][i];

            input *= send / (float) numChannels;
            const float repeat = feedback * lowCut.highPass(repeatsFilter.processSample(echo));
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
    }

    DelayLine line;
    Lfo wowLfo, flutterLfo;
    OnePole playbackHead, lowCut;
    Biquad repeatsFilter;
    float feedback = 0.4f, wow = 0.4f, saturation = 0.4f;
};
} // namespace

std::unique_ptr<Pedal> makeDigitalDelay() { return std::make_unique<DigitalDelay>(); }
std::unique_ptr<Pedal> makeTapeDelay() { return std::make_unique<TapeDelay>(); }

} // namespace dsg::pedals
