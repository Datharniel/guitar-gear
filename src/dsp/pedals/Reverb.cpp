#include "dsp/Biquad.h"
#include "dsp/pedals/PedalDsp.h"
#include "dsp/pedals/Pedals.h"
#include "dsp/pedals/ReverbBlocks.h"

#include <signalsmith-stretch/signalsmith-stretch.h>

namespace dsg::pedals
{

using namespace dsg::pedal;

namespace
{
constexpr double maxPreDelayMs = 200.0;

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
    Spring: two springs (left and right, different lengths), each a delay
    loop with a long chain of first-order all-passes in it. The chain delays
    the lows more than the highs, so every echo arrives as a falling "chirp"
    and each trip round the loop smears it further: the drip and boing of a
    spring tank. Band-limited like the real thing (no deep lows, highs rolled
    off by Damping).
*/
class SpringTank
{
public:
    static constexpr int stages = 72;

    void prepare(double newSampleRate)
    {
        sampleRate = newSampleRate;
        const double scale = sampleRate / 48000.0;
        const double lengthsMs[] { 33.7, 41.3 };

        for (size_t k = 0; k < 2; ++k)
        {
            auto& spring = springs[k];
            spring.length = std::max(8, (int) std::lround(lengthsMs[k] * 0.001 * sampleRate));
            spring.line.prepare(spring.length + 8);
            spring.wobble.prepare(sampleRate);
            spring.wobble.setRate(k == 0 ? 0.7f : 0.9f);
            spring.dcBlock.setCutoff(sampleRate, 40.0);
        }

        // The same dispersion at any rate: a stronger coefficient at higher rates keeps the chirp in the same place.
        coefficient = (float) -std::clamp(0.68 + 0.08 * std::log2(scale), 0.55, 0.8);
        wobbleDepth = (float) (0.0002 * sampleRate);
        inputHighPass.setCutoff(sampleRate, 180.0);
        clear();
    }

    void clear() noexcept
    {
        for (auto& spring : springs)
        {
            spring.line.clear();
            spring.chain.fill(0.0f);
            spring.damping.reset();
            spring.dcBlock.reset();
            spring.feedback = 0.0f;
        }

        inputHighPass.reset();
    }

    void setDecay(double seconds, double dampingHz) noexcept
    {
        for (auto& spring : springs)
        {
            // Each trip spreads the echo out in time, so the level heard drops faster than the loop gain alone
            // says: a longer target (x1.4, measured with an impulse) puts the decay heard on the Decay control.
            const double loopSeconds = (spring.length + stages * 2.0) / sampleRate;
            spring.gain = (float) std::pow(10.0, -3.0 * loopSeconds / (1.4 * seconds));
            spring.damping.setCutoff(sampleRate, dampingHz);
        }
    }

    void process(float input, float& left, float& right) noexcept
    {
        const float x = inputHighPass.highPass(input);
        float outs[2] {};

        for (size_t k = 0; k < 2; ++k)
        {
            auto& spring = springs[k];
            float v = x + spring.feedback;

            // The dispersive chain: y = a*v + s; s = v - a*y (first-order all-pass, transposed direct form II).
            for (auto& state : spring.chain)
            {
                const float y = coefficient * v + state;
                state = v - coefficient * y;
                v = y;
            }

            const float modulation = wobbleDepth * Lfo::sine(spring.wobble.advance());
            const float delayed = spring.line.read((float) spring.length + modulation);
            spring.line.push(v);

            spring.feedback = feedbackSaturate(spring.gain * spring.damping.lowPass(spring.dcBlock.highPass(delayed)));
            outs[k] = delayed;
        }

        // A little of each spring in the other side, as one tank with two springs.
        left = outs[0] + 0.25f * outs[1];
        right = outs[1] + 0.25f * outs[0];
    }

private:
    struct Spring
    {
        DelayLine line;
        std::array<float, stages> chain {};
        OnePole damping, dcBlock;
        Lfo wobble;
        int length = 1600;
        float gain = 0.5f, feedback = 0.0f;
    };

    double sampleRate = 48000.0;
    std::array<Spring, 2> springs;
    OnePole inputHighPass;
    float coefficient = -0.68f, wobbleDepth = 10.0f;
};

//==============================================================================
/**
    The shimmer's octave: the reverb's own output, shifted up an octave by
    Signalsmith Stretch and fed back into the tank, so the tail climbs
    through the octaves and fades as Damping and the decay take the highs.
    The stretcher's ~0.14 s delay just becomes part of the loop. It runs a
    block behind: each block's tank output is shifted at the start of the
    next one, through a small FIFO (block sizes may vary).
*/
class OctaveFeed
{
public:
    void prepare(double sampleRate, int maxBlockSize)
    {
        stretch.presetCheaper(1, (float) sampleRate); // allocates: prepare only
        stretch.setTransposeSemitones(12.0f, (float) (8000.0 / sampleRate));
        capacity = std::max(maxBlockSize, 64);
        fresh.assign((size_t) capacity, 0.0f);
        shifted.assign((size_t) capacity, 0.0f);
        fifo.assign((size_t) capacity * 4, 0.0f);
        clear();
    }

    void clear() noexcept
    {
        stretch.reset();
        std::fill(fifo.begin(), fifo.end(), 0.0f);
        freshCount = 0;
        fifoRead = fifoWrite = fifoCount = 0;
    }

    /** Start of a block: shifts what the tank produced in the last block. */
    void beginBlock() noexcept
    {
        if (freshCount == 0)
            return;

        float* in[] { fresh.data() };
        float* out[] { shifted.data() };
        stretch.process(in, freshCount, out, freshCount);

        for (int i = 0; i < freshCount && fifoCount < (int) fifo.size(); ++i)
        {
            fifo[(size_t) fifoWrite] = shifted[(size_t) i];
            fifoWrite = (fifoWrite + 1) % (int) fifo.size();
            ++fifoCount;
        }

        freshCount = 0;
    }

    /** The next shifted sample (silence if there is none yet). */
    float next() noexcept
    {
        if (fifoCount == 0)
            return 0.0f;

        const float v = fifo[(size_t) fifoRead];
        fifoRead = (fifoRead + 1) % (int) fifo.size();
        --fifoCount;
        return v;
    }

    /** The tank's output, to be shifted at the next block. */
    void push(float tankOutput) noexcept
    {
        if (freshCount < capacity)
            fresh[(size_t) freshCount++] = tankOutput;
    }

private:
    signalsmith::stretch::SignalsmithStretch<float> stretch;
    std::vector<float> fresh, shifted, fifo;
    int capacity = 0, freshCount = 0, fifoRead = 0, fifoWrite = 0, fifoCount = 0;
};

//==============================================================================
/**
    Reverb pedal: Room, Hall, Plate, Shimmer (a hall whose tail climbs an
    octave at a time) or Spring, with Decay (0.2 to 10 s), Pre-Delay,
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

    void prepare(double newSampleRate, int maxBlockSize) override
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
        shimmerHall.prepare(sampleRate, { { 2113, 2399, 2689, 2953, 3251, 3517, 3821, 4093 },
                                          { 181, 263, 383, 521 }, 0.7f,
                                          { 11.3f, 17.9f, 24.1f, 31.7f, 38.3f, 47.9f } });
        octaveFeed.prepare(sampleRate, maxBlockSize);
        shimmerTone.setCutoff(sampleRate, 6000.0);
        spring.prepare(sampleRate);

        // Second order at 150 Hz: a low B or F# riff no longer fills the tank with mud.
        lowCut.setCoefficients(Biquad::highPass(sampleRate, 150.0, 0.707));
        compensation.prepare(sampleRate, 0.05);
        fadeLength = (int) (0.1 * sampleRate);
        appliedDecay = appliedDamping = -1.0f;
        reset();
    }

    void reset() noexcept override
    {
        clearBuffers();
        trails.reset();
        preDelayMs.snap();
        compensation.snap();
        previousMode = -1;
        fade = 0;
    }

    void setParameters(const float* v) noexcept override
    {
        const int newMode = std::clamp((int) std::lround(v[0]), 0, numModes - 1);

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
            shimmerHall.setDecay(decaySeconds, highRatio);
            spring.setDecay(decaySeconds, expMap(1.0f - damping, 2000.0f, 7000.0f));

            // A longer decay piles up more energy: trim it partly, so long reverbs do not get much louder.
            compensation.setTarget(std::clamp(std::pow(2.0f / decaySeconds, 0.3f), 0.6f, 1.6f)); // smoothed: turning Decay never steps
        }

        const float samplesPerMs = (float) (sampleRate * 0.001);
        float wetPeak = 0.0f;
        const bool shimmering = mode == shimmer || previousMode == shimmer;

        if (shimmering)
            octaveFeed.beginBlock();

        for (int i = 0; i < numSamples; ++i)
        {
            const float send = trails.nextInput();
            const float dryGain = trails.nextDry();
            const float wetGain = trails.nextWet();

            float input = 0.0f;

            for (int c = 0; c < numChannels; ++c)
                input += ch[c][i];

            input = lowCut.processSample(input * send / (float) numChannels);
            const float decayCompensation = compensation.next();
            const float delayed = preDelay.read(std::max(3.0f, preDelayMs.next() * samplesPerMs));
            preDelay.push(input);

            // Shimmer: the tail, an octave up, goes back into its own tank.
            const float octave = shimmering ? shimmerTone.lowPass(octaveFeed.next()) : 0.0f;

            float left = 0.0f, right = 0.0f;
            engineFor(mode).process(delayed + (mode == shimmer ? shimmerAmount * octave : 0.0f), left, right);

            if (mode == shimmer)
                octaveFeed.push(0.5f * (left + right));
            left *= wetScale(mode) * decayCompensation;
            right *= wetScale(mode) * decayCompensation;

            if (fade > 0 && previousMode >= 0)
            {
                // The old tank rings on, fading out, with no new input.
                float oldLeft = 0.0f, oldRight = 0.0f;
                engineFor(previousMode).process(previousMode == shimmer ? shimmerAmount * octave : 0.0f, oldLeft, oldRight);

                if (previousMode == shimmer)
                    octaveFeed.push(0.5f * (oldLeft + oldRight));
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
            else if (which == 2) owner.plate.process(in, l, r);
            else if (which == shimmer) owner.shimmerHall.process(in, l, r);
            else owner.spring.process(in, l, r);
        }

        void clearAll() noexcept
        {
            if (which == 0) owner.room.clear();
            else if (which == 1) owner.hall.clear();
            else if (which == 2) owner.plate.clear();
            else if (which == shimmer) { owner.shimmerHall.clear(); owner.octaveFeed.clear(); }
            else owner.spring.clear();
        }
    };

    EngineRef engineFor(int which) noexcept { return { *this, which }; }

    static constexpr int numModes = 5, shimmer = 3;
    static constexpr float shimmerAmount = 0.45f;

    /** Roughly equal wet loudness across the modes. */
    static float wetScale(int which) noexcept
    {
        constexpr float scales[] { 0.66f, 1.0f, 1.55f, 0.85f, 1.0f }; // measured with noise at Mix 100%
        return scales[std::clamp(which, 0, numModes - 1)];
    }

    void clearBuffers() noexcept
    {
        preDelay.clear();
        room.clear();
        hall.clear();
        plate.clear();
        shimmerHall.clear();
        octaveFeed.clear();
        shimmerTone.reset();
        spring.clear();
        lowCut.reset();
        fade = 0;
    }

    double sampleRate = 48000.0;
    Trails trails;
    DelayLine preDelay;
    LinearSmoother preDelayMs;
    Biquad lowCut;
    LinearSmoother compensation;
    FeedbackDelayNetwork room, hall, shimmerHall;
    Plate plate;
    OctaveFeed octaveFeed;
    OnePole shimmerTone;
    SpringTank spring;

    int mode = 1, previousMode = -1;
    int fade = 0, fadeLength = 4800;
    float decaySeconds = 2.0f, damping = 0.5f;
    float appliedDecay = -1.0f, appliedDamping = -1.0f;
};
} // namespace

std::unique_ptr<Pedal> makeReverb() { return std::make_unique<Reverb>(); }

} // namespace dsg::pedals
