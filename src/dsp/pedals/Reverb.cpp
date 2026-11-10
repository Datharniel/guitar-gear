#include "dsp/pedals/PedalDsp.h"
#include "dsp/pedals/Pedals.h"

namespace dsg::pedals
{

using namespace dsg::pedal;

namespace
{
constexpr double maxPreDelayMs = 200.0;

/** Schroeder all-pass on a delay line, optionally modulated. The line holds the internal state (for output taps). */
class Allpass
{
public:
    void prepare(float lengthSamples, float coefficient, float maxModulation = 0.0f)
    {
        length = lengthSamples;
        g = coefficient;
        line.prepare((int) std::ceil(lengthSamples + maxModulation) + 4);
    }

    void clear() noexcept { line.clear(); }
    void setCoefficient(float coefficient) noexcept { g = coefficient; }

    float process(float x) noexcept { return step(x, line.readInteger((int) std::lround(length))); }

    /** With the length moved by `modulation` samples (fractional). */
    float processModulated(float x, float modulation) noexcept { return step(x, line.read(length + modulation)); }

    float tap(int samplesAgo) const noexcept { return line.readInteger(samplesAgo); }

private:
    float step(float x, float delayed) noexcept
    {
        const float w = x + g * delayed;
        line.push(w);
        return delayed - g * w;
    }

    DelayLine line;
    float length = 100.0f, g = 0.5f;
};

/** A plain delay with integer taps. */
class Delay
{
public:
    void prepare(int lengthSamples)
    {
        length = std::max(1, lengthSamples);
        line.prepare(length + 4);
    }

    void clear() noexcept { line.clear(); }

    /** Pushes `x` and returns the sample from `length` samples ago. */
    float process(float x) noexcept
    {
        const float out = line.readInteger(length);
        line.push(x);
        return out;
    }

    float tap(int samplesAgo) const noexcept { return line.readInteger(samplesAgo); }
    float output() const noexcept { return line.readInteger(length); }

private:
    DelayLine line;
    int length = 1;
};

//==============================================================================
/**
    Room and Hall: an 8-line feedback delay network with a Householder matrix,
    slowly modulated line lengths (no metallic ringing), per-line absorption
    filters that set the decay time and how much faster the highs die away
    (Damping), input diffusion and a few early reflections.
*/
class FeedbackDelayNetwork
{
public:
    static constexpr int numLines = 8;

    struct Shape
    {
        std::array<int, numLines> lengths;  // at 48 kHz
        std::array<int, 4> diffusers;       // at 48 kHz
        float diffusion;
        std::array<float, 6> reflectionsMs;
    };

    void prepare(double newSampleRate, const Shape& shape)
    {
        sampleRate = newSampleRate;
        const double scale = sampleRate / 48000.0;
        const float modulationDepth = (float) (0.0004 * sampleRate);

        for (int i = 0; i < numLines; ++i)
        {
            lengths[(size_t) i] = (float) (shape.lengths[(size_t) i] * scale);
            lines[(size_t) i].prepare((int) std::ceil(lengths[(size_t) i] + modulationDepth) + 8);
            modulators[(size_t) i].prepare(sampleRate);
            modulators[(size_t) i].setRate(0.13f + 0.09f * (float) i);
            modulators[(size_t) i].setPhase(0.37f * (float) i);
        }

        depth = modulationDepth;

        for (int i = 0; i < 4; ++i)
            diffusers[(size_t) i].prepare((float) (shape.diffusers[(size_t) i] * scale), shape.diffusion);

        for (int i = 0; i < 6; ++i)
            reflectionTaps[(size_t) i] = std::max(1, (int) std::lround(shape.reflectionsMs[(size_t) i] * 0.001 * sampleRate));

        reflections.prepare(reflectionTaps.back() + 4);
        clear();
    }

    void clear() noexcept
    {
        for (auto& line : lines)
            line.clear();

        for (auto& d : diffusers)
            d.clear();

        reflections.clear();
        damped = {};
    }

    /** Decay time in seconds; `highRatio` (0..1] = how much shorter the high-frequency decay is. */
    void setDecay(double seconds, double highRatio) noexcept
    {
        for (int i = 0; i < numLines; ++i)
        {
            const double lineSeconds = lengths[(size_t) i] / sampleRate;
            const double g = std::pow(10.0, -3.0 * lineSeconds / seconds);
            const double gHigh = std::pow(10.0, -3.0 * lineSeconds / (seconds * highRatio));
            gain[(size_t) i] = (float) g;
            pole[(size_t) i] = (float) ((g - gHigh) / (g + gHigh));
        }
    }

    void process(float input, float& left, float& right) noexcept
    {
        // Early reflections, alternating sides.
        reflections.process(input);
        float earlyLeft = 0.0f, earlyRight = 0.0f;

        for (int i = 0; i < 6; ++i)
        {
            const float tap = reflections.tap(reflectionTaps[(size_t) i]) * (0.8f - 0.1f * (float) i);
            (i % 2 == 0 ? earlyLeft : earlyRight) += tap;
        }

        float x = input;

        for (auto& d : diffusers)
            x = d.process(x);

        std::array<float, numLines> out {};
        float sum = 0.0f;

        for (int i = 0; i < numLines; ++i)
        {
            const float modulation = depth * Lfo::sine(modulators[(size_t) i].advance());
            out[(size_t) i] = lines[(size_t) i].read(lengths[(size_t) i] + modulation);

            // Absorption: DC gain `gain`, lower gain for the highs.
            const float b = pole[(size_t) i];
            damped[(size_t) i] = gain[(size_t) i] * (1.0f - b) * out[(size_t) i] + b * damped[(size_t) i];
            sum += damped[(size_t) i];
        }

        const float householder = sum * (2.0f / numLines);

        for (int i = 0; i < numLines; ++i)
        {
            const float sign = (i & 1) != 0 ? -1.0f : 1.0f;
            lines[(size_t) i].push(damped[(size_t) i] - householder + sign * x);
        }

        constexpr float outputScale = 0.35f;
        left = outputScale * (out[0] - out[1] + out[2] - out[3] + out[4] - out[5] + out[6] - out[7]) + 0.3f * earlyLeft;
        right = outputScale * (out[0] + out[1] - out[2] - out[3] + out[4] + out[5] - out[6] - out[7]) + 0.3f * earlyRight;
    }

private:
    double sampleRate = 48000.0;
    std::array<DelayLine, numLines> lines;
    std::array<float, numLines> lengths {}, gain {}, pole {}, damped {};
    std::array<Lfo, numLines> modulators;
    float depth = 16.0f;
    std::array<Allpass, 4> diffusers;
    Delay reflections;
    std::array<int, 6> reflectionTaps {};
};

//==============================================================================
/**
    Plate: Jon Dattorro's figure-of-eight tank ("Effect Design, Part 1",
    J. Audio Eng. Soc. 45(9), 1997), with its delay lengths scaled from
    29761 Hz to the session rate, modulated tank all-passes and the paper's
    output taps.
*/
class Plate
{
public:
    void prepare(double newSampleRate)
    {
        sampleRate = newSampleRate;
        r = sampleRate / 29761.0;
        const float excursion = (float) (16.0 * r);

        inputDiffusers[0].prepare(s(142), 0.75f);
        inputDiffusers[1].prepare(s(107), 0.75f);
        inputDiffusers[2].prepare(s(379), 0.625f);
        inputDiffusers[3].prepare(s(277), 0.625f);

        leftModulated.prepare(s(672), -0.7f, excursion);
        leftDelay1.prepare(n(4453));
        leftDiffuser.prepare(s(1800), 0.5f);
        leftDelay2.prepare(n(3720));

        rightModulated.prepare(s(908), -0.7f, excursion);
        rightDelay1.prepare(n(4217));
        rightDiffuser.prepare(s(2656), 0.5f);
        rightDelay2.prepare(n(3163));

        modulation.prepare(sampleRate);
        modulation.setRate(1.0f);
        modulationDepth = excursion;
        bandwidth.setCutoff(sampleRate, 12000.0);
        clear();
    }

    void clear() noexcept
    {
        for (auto& d : inputDiffusers)
            d.clear();

        leftModulated.clear();
        leftDelay1.clear();
        leftDiffuser.clear();
        leftDelay2.clear();
        rightModulated.clear();
        rightDelay1.clear();
        rightDiffuser.clear();
        rightDelay2.clear();
        leftDamping.reset();
        rightDamping.reset();
        bandwidth.reset();
    }

    void setDecay(double seconds, double dampingHz) noexcept
    {
        constexpr double loopSeconds = (672 + 4453 + 1800 + 3720 + 908 + 4217 + 2656 + 3163) / 29761.0;
        decay = (float) std::clamp(std::pow(10.0, -3.0 * loopSeconds / (4.0 * seconds)), 0.0, 0.97);
        const float decayDiffusion2 = std::clamp(decay + 0.15f, 0.25f, 0.5f);
        leftDiffuser.setCoefficient(decayDiffusion2);
        rightDiffuser.setCoefficient(decayDiffusion2);
        leftDamping.setCutoff(sampleRate, dampingHz);
        rightDamping.setCutoff(sampleRate, dampingHz);
    }

    void process(float input, float& left, float& right) noexcept
    {
        float x = bandwidth.lowPass(input);

        for (auto& d : inputDiffusers)
            x = d.process(x);

        const float lfo = modulationDepth * Lfo::sine(modulation.advance());
        const float leftIn = x + decay * rightDelay2.output();
        const float rightIn = x + decay * leftDelay2.output();

        const float l1 = leftDelay1.process(leftModulated.processModulated(leftIn, lfo));
        leftDelay2.process(leftDiffuser.process(decay * leftDamping.lowPass(l1)));

        const float r1 = rightDelay1.process(rightModulated.processModulated(rightIn, -lfo));
        rightDelay2.process(rightDiffuser.process(decay * rightDamping.lowPass(r1)));

        left = 0.6f * (rightDelay1.tap(t(266)) + rightDelay1.tap(t(2974)) - rightDiffuser.tap(t(1913))
                       + rightDelay2.tap(t(1996)) - leftDelay1.tap(t(1990)) - leftDiffuser.tap(t(187))
                       - leftDelay2.tap(t(1066)));
        right = 0.6f * (leftDelay1.tap(t(353)) + leftDelay1.tap(t(3627)) - leftDiffuser.tap(t(1228))
                        + leftDelay2.tap(t(2673)) - rightDelay1.tap(t(2111)) - rightDiffuser.tap(t(335))
                        - rightDelay2.tap(t(121)));
    }

private:
    float s(int samplesAt29k) const noexcept { return (float) (samplesAt29k * r); }
    int n(int samplesAt29k) const noexcept { return (int) std::lround(samplesAt29k * r); }
    int t(int samplesAt29k) const noexcept { return std::max(1, (int) std::lround(samplesAt29k * r)); }

    double sampleRate = 48000.0, r = 1.0;
    std::array<Allpass, 4> inputDiffusers;
    Allpass leftModulated, rightModulated;
    Allpass leftDiffuser, rightDiffuser;
    Delay leftDelay1, leftDelay2, rightDelay1, rightDelay2;
    OnePole leftDamping, rightDamping, bandwidth;
    Lfo modulation;
    float modulationDepth = 16.0f;
    float decay = 0.5f;
};

//==============================================================================
/**
    Reverb pedal: Room, Hall or Plate, with Decay (0.2 to 10 s), Pre-Delay,
    Damping (how much faster the highs die away) and Mix. The low end is
    trimmed before the tank so long reverbs stay clear. Changing the mode
    crossfades between the two tanks. Trails.
*/
class Reverb final : public Pedal
{
public:
    bool hasTrails() const noexcept override { return true; }
    void setActive(bool on) noexcept override { trails.setActive(on); }
    bool isFinished() const noexcept override { return trails.isFinished(); }
    double getTailSeconds() const noexcept override { return 10.0 + maxPreDelayMs * 0.001; }

    void prepare(double newSampleRate, int) override
    {
        sampleRate = newSampleRate;
        trails.prepare(sampleRate);
        preDelay.prepare((int) std::ceil(maxPreDelayMs * 0.001 * sampleRate) + 8);
        preDelayMs.prepare(sampleRate, 0.05);

        room.prepare(sampleRate, { { 601, 691, 773, 853, 947, 1031, 1123, 1201 },
                                   { 113, 157, 233, 307 }, 0.6f,
                                   { 4.3f, 7.9f, 11.2f, 15.7f, 19.4f, 23.1f } });
        hall.prepare(sampleRate, { { 1949, 2269, 2551, 2789, 3121, 3389, 3631, 3967 },
                                   { 173, 241, 359, 499 }, 0.7f,
                                   { 9.1f, 14.7f, 21.3f, 28.9f, 35.2f, 43.6f } });
        plate.prepare(sampleRate);

        lowCut.setCutoff(sampleRate, 90.0);
        fadeLength = (int) (0.1 * sampleRate);
        appliedDecay = appliedDamping = -1.0f;
        reset();
    }

    void reset() noexcept override
    {
        clearBuffers();
        trails.reset();
        preDelayMs.snap();
        previousMode = -1;
        fade = 0;
    }

    void setParameters(const float* v) noexcept override
    {
        const int newMode = std::clamp((int) std::lround(v[0]), 0, 2);

        if (newMode != mode)
        {
            previousMode = mode;
            mode = newMode;
            fade = fadeLength;
            engineFor(mode).clearAll();
        }

        decaySeconds = std::clamp(v[1], 0.1f, 20.0f);
        preDelayMs.setTarget(std::clamp(v[2], 0.0f, (float) maxPreDelayMs));
        damping = std::clamp(v[3], 0.0f, 10.0f) / 10.0f;
        trails.setMix(v[4]);
    }

    void process(float* const* ch, int numChannels, int numSamples, const PedalContext&) noexcept override
    {
        if (trails.takeClearRequest())
            clearBuffers();

        trails.beginBlock();

        if (! sameFloat(decaySeconds, appliedDecay) || ! sameFloat(damping, appliedDamping))
        {
            appliedDecay = decaySeconds;
            appliedDamping = damping;
            const double highRatio = expMap(1.0f - damping, 0.08f, 1.0f);
            const double plateDamping = expMap(1.0f - damping, 1500.0f, 18000.0f);
            room.setDecay(decaySeconds, highRatio);
            hall.setDecay(decaySeconds, highRatio);
            plate.setDecay(decaySeconds, plateDamping);

            // A longer decay piles up more energy: trim it partly, so long reverbs do not get much louder.
            decayCompensation = std::clamp(std::pow(2.0f / decaySeconds, 0.3f), 0.6f, 1.6f);
        }

        const float samplesPerMs = (float) (sampleRate * 0.001);
        float wetPeak = 0.0f;

        for (int i = 0; i < numSamples; ++i)
        {
            const float send = trails.nextInput();
            const float dryGain = trails.nextDry();
            const float wetGain = trails.nextWet();

            float input = 0.0f;

            for (int c = 0; c < numChannels; ++c)
                input += ch[c][i];

            input = lowCut.highPass(input * send / (float) numChannels);
            const float delayed = preDelay.read(std::max(3.0f, preDelayMs.next() * samplesPerMs));
            preDelay.push(input);

            float left = 0.0f, right = 0.0f;
            engineFor(mode).process(delayed, left, right);
            left *= wetScale(mode) * decayCompensation;
            right *= wetScale(mode) * decayCompensation;

            if (fade > 0 && previousMode >= 0)
            {
                // The old tank rings on, fading out, with no new input.
                float oldLeft = 0.0f, oldRight = 0.0f;
                engineFor(previousMode).process(0.0f, oldLeft, oldRight);
                const float t = (float) fade / (float) fadeLength;
                left = left * (1.0f - t) + oldLeft * wetScale(previousMode) * decayCompensation * t;
                right = right * (1.0f - t) + oldRight * wetScale(previousMode) * decayCompensation * t;
                --fade;
            }

            wetPeak = std::max(wetPeak, std::max(std::abs(left), std::abs(right)));

            if (numChannels > 1)
            {
                ch[0][i] = ch[0][i] * dryGain + left * wetGain;
                ch[1][i] = ch[1][i] * dryGain + right * wetGain;
            }
            else
            {
                ch[0][i] = ch[0][i] * dryGain + 0.5f * (left + right) * wetGain;
            }
        }

        trails.endBlock(wetPeak, numSamples, (int) (0.2 * sampleRate) + (int) (preDelayMs.get() * samplesPerMs));
    }

private:
    /** Calls into one of the three tanks without virtual dispatch per sample. */
    struct EngineRef
    {
        Reverb& owner;
        int which;

        void process(float in, float& l, float& r) noexcept
        {
            if (which == 0) owner.room.process(in, l, r);
            else if (which == 1) owner.hall.process(in, l, r);
            else owner.plate.process(in, l, r);
        }

        void clearAll() noexcept
        {
            if (which == 0) owner.room.clear();
            else if (which == 1) owner.hall.clear();
            else owner.plate.clear();
        }
    };

    EngineRef engineFor(int which) noexcept { return { *this, which }; }

    /** Roughly equal wet loudness across the three modes. */
    static float wetScale(int which) noexcept
    {
        constexpr float scales[] { 0.66f, 1.0f, 1.55f }; // measured with noise at Mix 100%
        return scales[std::clamp(which, 0, 2)];
    }

    void clearBuffers() noexcept
    {
        preDelay.clear();
        room.clear();
        hall.clear();
        plate.clear();
        lowCut.reset();
        fade = 0;
    }

    double sampleRate = 48000.0;
    Trails trails;
    DelayLine preDelay;
    LinearSmoother preDelayMs;
    OnePole lowCut;
    FeedbackDelayNetwork room, hall;
    Plate plate;

    int mode = 1, previousMode = -1;
    int fade = 0, fadeLength = 4800;
    float decaySeconds = 2.0f, damping = 0.5f;
    float appliedDecay = -1.0f, appliedDamping = -1.0f;
    float decayCompensation = 1.0f;
};
} // namespace

std::unique_ptr<Pedal> makeReverb() { return std::make_unique<Reverb>(); }

} // namespace dsg::pedals
