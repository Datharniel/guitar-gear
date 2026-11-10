#include "dsp/Biquad.h"
#include "dsp/pedals/PedalDsp.h"
#include "dsp/pedals/Pedals.h"

namespace dsg::pedals
{

using namespace dsg::pedal;

namespace
{
constexpr int subBlock = 32;
constexpr double knobSmoothingSeconds = 0.03;

/**
    Shared frame of the three clipping pedals: smoothed drive, tone and level,
    a 4x-oversampled clipping stage per channel, and filters at the session
    rate before and after it. Each pedal supplies its circuit.
*/
class DrivePedal : public Pedal
{
public:
    void prepare(double newSampleRate, int maxBlockSize) override
    {
        sampleRate = newSampleRate;
        oversampledRate = sampleRate * Oversampler4x::factor;
        oversampler.prepare(maxBlockSize);
        drive.prepare(sampleRate, knobSmoothingSeconds);
        tone.prepare(sampleRate, knobSmoothingSeconds);
        level.prepare(sampleRate, knobSmoothingSeconds);
        appliedDrive = appliedTone = -1.0f;
        reset();
    }

    void reset() noexcept override
    {
        oversampler.reset();
        drive.snap();
        tone.snap();
        level.snap();
        resetCircuit();
    }

    void setParameters(const float* v) noexcept override
    {
        drive.setTarget(std::clamp(v[0], 0.0f, 10.0f) / 10.0f);
        tone.setTarget(std::clamp(v[1], 0.0f, 10.0f) / 10.0f);
        level.setTarget(dbToGain(v[2]) * outputTrim());
    }

    int getLatencySamples() const noexcept override { return oversampler.getLatencySamples(); }

    void process(float* const* ch, int numChannels, int numSamples, const PedalContext&) noexcept override
    {
        for (int start = 0; start < numSamples; start += subBlock)
        {
            const int n = std::min(subBlock, numSamples - start);
            drive.skip(n);
            tone.skip(n);

            if (! sameFloat(drive.get(), appliedDrive) || ! sameFloat(tone.get(), appliedTone))
            {
                appliedDrive = drive.get();
                appliedTone = tone.get();
                updateCircuit(appliedDrive, appliedTone);
            }

            for (int c = 0; c < numChannels; ++c)
            {
                float* x = ch[c] + start;
                preFilter(c, x, n);
                oversampler.process(c, x, n, [this, c](float* up, int upCount) { clip(c, up, upCount); });
                postFilter(c, x, n);
            }

            for (int i = start; i < start + n; ++i)
            {
                const float g = level.next();

                for (int c = 0; c < numChannels; ++c)
                    ch[c][i] *= g;
            }
        }
    }

protected:
    /** Constant gain so Level 0 dB is close to the bypassed loudness at the default settings. */
    virtual float outputTrim() const noexcept = 0;
    virtual void resetCircuit() noexcept = 0;
    virtual void updateCircuit(float drive01, float tone01) noexcept = 0;
    virtual void preFilter(int channel, float* x, int n) noexcept = 0;
    virtual void clip(int channel, float* x, int n) noexcept = 0;
    virtual void postFilter(int channel, float* x, int n) noexcept = 0;

    double sampleRate = 48000.0, oversampledRate = 192000.0;

private:
    Oversampler4x oversampler;
    LinearSmoother drive, tone, level;
    float appliedDrive = -1.0f, appliedTone = -1.0f;
};

//==============================================================================
/**
    Overdrive in the spirit of the classic green mid-hump pedals (own circuit model):
    - the clipping branch only sees the signal above about 720 Hz, so the lows
      stay clean and tight in front of a high-gain amp;
    - soft symmetrical diode clipping in the op-amp feedback, added back to
      the clean signal;
    - a treble roll-off whose corner falls as the drive rises, then the Tone
      control (a low-pass from 800 Hz to 8 kHz) and a fixed de-fizz filter.
*/
class Overdrive final : public DrivePedal
{
protected:
    float outputTrim() const noexcept override { return 0.6f; }

    void resetCircuit() noexcept override
    {
        for (auto& f : branchHighPass) f.reset();
        for (auto& f : feedbackLowPass) f.reset();
        for (auto& f : toneLowPass) f.reset();
        for (auto& f : fizz) f.reset();
    }

    void updateCircuit(float drive01, float tone01) noexcept override
    {
        const double driveResistance = 500.0e3 * drive01 * drive01; // audio-taper pot
        gain = (float) (1.0 + (51.0e3 + driveResistance) / 4.7e3);
        const double feedbackCorner = 1.0 / (2.0 * std::numbers::pi * (51.0e3 + driveResistance) * 51.0e-12);

        for (auto& f : branchHighPass) f.setCutoff(oversampledRate, 720.0);
        for (auto& f : feedbackLowPass) f.setCutoff(oversampledRate, feedbackCorner);
        for (auto& f : toneLowPass) f.setCutoff(sampleRate, expMap(tone01, 800.0f, 8000.0f));

        const auto k = Biquad::lowPass(sampleRate, 9000.0, 0.6);

        for (auto& f : fizz) f.setCoefficients(k);
    }

    void preFilter(int, float*, int) noexcept override {}

    void clip(int c, float* x, int n) noexcept override
    {
        auto& hp = branchHighPass[(size_t) c];
        auto& lp = feedbackLowPass[(size_t) c];

        for (int i = 0; i < n; ++i)
        {
            const float branch = lp.lowPass(gain * hp.highPass(x[i]));
            x[i] = x[i] + diodeLevel * softClip(branch / diodeLevel, 2.5f);
        }
    }

    void postFilter(int c, float* x, int n) noexcept override
    {
        auto& lp = toneLowPass[(size_t) c];

        for (int i = 0; i < n; ++i)
            x[i] = lp.lowPass(x[i]);

        fizz[(size_t) c].process(x, n);
    }

private:
    static constexpr float diodeLevel = 0.4f;

    float gain = 20.0f;
    std::array<OnePole, maxChannels> branchHighPass, feedbackLowPass, toneLowPass;
    std::array<Biquad, maxChannels> fizz;
};

//==============================================================================
/**
    Distortion in the spirit of the classic op-amp pedals with hard diode
    clipping to ground (own circuit model):
    - a gain stage whose gain rises above 60 Hz and again above 1.5 kHz,
      with the op-amp's bandwidth falling as the gain rises;
    - hard clipping;
    - Tone: a low-pass from 500 Hz to 12 kHz (10 = brightest), then fixed
      filters against rumble and fizz.
*/
class Distortion final : public DrivePedal
{
protected:
    float outputTrim() const noexcept override { return 0.74f; }

    void resetCircuit() noexcept override
    {
        for (auto& f : lowBranch) f.reset();
        for (auto& f : highBranch) f.reset();
        for (auto& f : bandwidth) f.reset();
        for (auto& f : toneLowPass) f.reset();
        for (auto& f : rumble) f.reset();
        for (auto& f : fizz) f.reset();
    }

    void updateCircuit(float drive01, float tone01) noexcept override
    {
        const double gainResistance = 100.0e3 * drive01 * drive01 + 1.0e3;
        lowGain = (float) (gainResistance / 560.0);
        highGain = (float) (gainResistance / 2200.0);
        const double closedLoopGain = 1.0 + lowGain + highGain;

        for (auto& f : lowBranch) f.setCutoff(oversampledRate, 60.0);
        for (auto& f : highBranch) f.setCutoff(oversampledRate, 1500.0);
        for (auto& f : bandwidth) f.setCutoff(oversampledRate, std::min(20000.0, 1.2e6 / closedLoopGain));
        for (auto& f : toneLowPass) f.setCutoff(sampleRate, expMap(tone01, 500.0f, 12000.0f));
        for (auto& f : rumble) f.setCutoff(sampleRate, 40.0);

        const auto k = Biquad::lowPass(sampleRate, 10000.0, 0.6);

        for (auto& f : fizz) f.setCoefficients(k);
    }

    void preFilter(int, float*, int) noexcept override {}

    void clip(int c, float* x, int n) noexcept override
    {
        auto& low = lowBranch[(size_t) c];
        auto& high = highBranch[(size_t) c];
        auto& bw = bandwidth[(size_t) c];

        for (int i = 0; i < n; ++i)
        {
            const float amplified = x[i] + lowGain * low.highPass(x[i]) + highGain * high.highPass(x[i]);
            x[i] = diodeLevel * softClip(bw.lowPass(amplified) / diodeLevel, 6.0f);
        }
    }

    void postFilter(int c, float* x, int n) noexcept override
    {
        auto& tone = toneLowPass[(size_t) c];
        auto& hp = rumble[(size_t) c];

        for (int i = 0; i < n; ++i)
            x[i] = hp.highPass(tone.lowPass(x[i]));

        fizz[(size_t) c].process(x, n);
    }

private:
    static constexpr float diodeLevel = 0.5f;

    float lowGain = 10.0f, highGain = 2.0f;
    std::array<OnePole, maxChannels> lowBranch, highBranch, bandwidth, toneLowPass, rumble;
    std::array<Biquad, maxChannels> fizz;
};

//==============================================================================
/**
    Fuzz (own circuit model): two transistor-like stages with asymmetric
    clipping (the positive side gives way softly, the negative side early and
    hard), then a scooped tone control that blends a low-pass and a high-pass
    (0 = dark, 5 = scooped mids, 10 = bright).
*/
class Fuzz final : public DrivePedal
{
protected:
    float outputTrim() const noexcept override { return 1.03f; }

    void resetCircuit() noexcept override
    {
        for (auto& f : inputHighPass) f.reset();
        for (auto& f : interstage) f.reset();
        for (auto& f : dcBlock) f.reset();
        for (auto& f : toneLow) f.reset();
        for (auto& f : toneHigh) f.reset();
        for (auto& f : fizz) f.reset();
    }

    void updateCircuit(float drive01, float tone01) noexcept override
    {
        gain = expMap(drive01, 4.0f, 300.0f);
        toneMix = tone01;

        for (auto& f : inputHighPass) f.setCutoff(sampleRate, 90.0);
        for (auto& f : interstage) f.setCutoff(oversampledRate, 120.0);
        for (auto& f : dcBlock) f.setCutoff(sampleRate, 20.0);
        for (auto& f : toneLow) f.setCutoff(sampleRate, 600.0);
        for (auto& f : toneHigh) f.setCutoff(sampleRate, 1000.0);

        const auto k = Biquad::lowPass(sampleRate, 7500.0, 0.6);

        for (auto& f : fizz) f.setCoefficients(k);
    }

    void preFilter(int c, float* x, int n) noexcept override
    {
        auto& hp = inputHighPass[(size_t) c];

        for (int i = 0; i < n; ++i)
            x[i] = hp.highPass(x[i]);
    }

    void clip(int c, float* x, int n) noexcept override
    {
        auto& coupling = interstage[(size_t) c];

        for (int i = 0; i < n; ++i)
        {
            const float first = asymmetric(gain * x[i]);
            x[i] = 0.7f * softClip(3.0f * coupling.highPass(first), 2.0f);
        }
    }

    void postFilter(int c, float* x, int n) noexcept override
    {
        auto& dc = dcBlock[(size_t) c];
        auto& low = toneLow[(size_t) c];
        auto& high = toneHigh[(size_t) c];

        for (int i = 0; i < n; ++i)
        {
            const float y = dc.highPass(x[i]);
            // The low-pass side loses level above its corner: give it a little more, as the classic circuits do.
            x[i] = (1.0f - toneMix) * 1.4f * low.lowPass(y) + toneMix * high.highPass(y);
        }

        fizz[(size_t) c].process(x, n);
    }

private:
    static float asymmetric(float v) noexcept
    {
        return v > 0.0f ? 0.9f * std::tanh(v / 0.9f) : 0.35f * std::tanh(v / 0.35f);
    }

    float gain = 50.0f, toneMix = 0.5f;
    std::array<OnePole, maxChannels> inputHighPass, interstage, dcBlock, toneLow, toneHigh;
    std::array<Biquad, maxChannels> fizz;
};

//==============================================================================
/**
    Wah: a resonant filter swept from 350 Hz to 2.2 kHz.
    - Expression mode: Position follows the expression pedal (or the knob).
    - Auto mode: the guitar's envelope opens the filter from Position upwards;
      Sensitivity sets how far a normal pick attack sweeps it.
    Like a real wah, the lows under the peak stay partly audible.
*/
class Wah final : public Pedal
{
public:
    void prepare(double newSampleRate, int) override
    {
        sampleRate = newSampleRate;
        position.prepare(sampleRate, 0.02);
        q.prepare(sampleRate, knobSmoothingSeconds);
        envelopeAttack = (float) std::exp(-1.0 / (0.004 * sampleRate));
        envelopeRelease = (float) std::exp(-1.0 / (0.12 * sampleRate));
        reset();
    }

    void reset() noexcept override
    {
        position.snap();
        q.snap();
        envelope = 0.0f;

        for (auto& f : filters)
            f.reset();
    }

    void setParameters(const float* v) noexcept override
    {
        position.setTarget(std::clamp(v[0] * 0.01f, 0.0f, 1.0f));
        q.setTarget(expMap(std::clamp(v[1], 0.0f, 10.0f) / 10.0f, 2.0f, 12.0f));
        autoMode = v[2] > 0.5f;
        sensitivity = expMap(std::clamp(v[3], 0.0f, 10.0f) / 10.0f, 1.0f, 40.0f);
    }

    void process(float* const* ch, int numChannels, int numSamples, const PedalContext&) noexcept override
    {
        constexpr int step = 8; // filter coefficients follow the sweep every 8 samples

        for (int start = 0; start < numSamples; start += step)
        {
            const int n = std::min(step, numSamples - start);

            if (autoMode)
            {
                for (int i = start; i < start + n; ++i)
                {
                    float peak = 0.0f;

                    for (int c = 0; c < numChannels; ++c)
                        peak = std::max(peak, std::abs(ch[c][i]));

                    const float coefficient = peak > envelope ? envelopeAttack : envelopeRelease;
                    envelope = peak + coefficient * (envelope - peak);
                }
            }

            const float base = position.skip(n);
            const float sweep = autoMode ? std::min(1.0f, envelope * sensitivity) : 0.0f;
            const float p = std::min(1.0f, base + (1.0f - base) * sweep);
            const double frequency = expMap(p, 350.0f, 2200.0f);
            const float resonance = q.skip(n);

            for (int c = 0; c < numChannels; ++c)
            {
                auto& f = filters[(size_t) c];
                f.setup(sampleRate, frequency, resonance);

                for (int i = start; i < start + n; ++i)
                {
                    const auto o = f.process(ch[c][i]);
                    ch[c][i] = makeup * (f.bandUnity(o) + lowMix * o.low);
                }
            }
        }
    }

private:
    static constexpr float lowMix = 0.3f;
    static constexpr float makeup = 2.6f;

    double sampleRate = 48000.0;
    LinearSmoother position, q;
    bool autoMode = false;
    float sensitivity = 8.0f;
    float envelope = 0.0f, envelopeAttack = 0.99f, envelopeRelease = 0.999f;
    std::array<Svf, maxChannels> filters;
};
} // namespace

std::unique_ptr<Pedal> makeOverdrive() { return std::make_unique<Overdrive>(); }
std::unique_ptr<Pedal> makeDistortion() { return std::make_unique<Distortion>(); }
std::unique_ptr<Pedal> makeFuzz() { return std::make_unique<Fuzz>(); }
std::unique_ptr<Pedal> makeWah() { return std::make_unique<Wah>(); }

} // namespace dsg::pedals
