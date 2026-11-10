#include "dsp/Biquad.h"
#include "dsp/NoiseGate.h"
#include "dsp/pedals/PedalDsp.h"
#include "dsp/pedals/Pedals.h"

namespace dsg::pedals
{

using namespace dsg::pedal;

namespace
{
constexpr int subBlock = 32; // coefficients are updated at most this often while a knob moves
constexpr double knobSmoothingSeconds = 0.03;

//==============================================================================
/**
    Compressor: feed-forward, soft knee, linked stereo detection, parallel blend.

    Sustain sets threshold and ratio together (more sustain = lower threshold,
    higher ratio). Make-up gain follows Sustain so the level stays close to
    the bypassed sound; Level trims it.
*/
class Compressor final : public Pedal
{
public:
    void prepare(double newSampleRate, int) override
    {
        sampleRate = newSampleRate;
        releaseCoefficient = coefficientFor(releaseSeconds);
        level.prepare(sampleRate, knobSmoothingSeconds);
        blend.prepare(sampleRate, knobSmoothingSeconds);
        reset();
    }

    void reset() noexcept override
    {
        reductionDb = 0.0f;
        level.snap();
        blend.snap();
    }

    void setParameters(const float* v) noexcept override
    {
        const float sustain = std::clamp(v[0], 0.0f, 10.0f);
        thresholdDb = -10.0f - 3.0f * sustain;
        ratio = 2.0f + 0.8f * sustain;
        attackCoefficient = coefficientFor(std::max(0.5, (double) v[1]) * 0.001);
        makeupDb = std::min(18.0f, -thresholdDb * (1.0f - 1.0f / ratio) * makeupShare);
        level.setTarget(dbToGain(v[2]));
        blend.setTarget(std::clamp(v[3] * 0.01f, 0.0f, 1.0f));
    }

    void process(float* const* ch, int numChannels, int numSamples, const PedalContext&) noexcept override
    {
        for (int i = 0; i < numSamples; ++i)
        {
            float peak = 0.0f;

            for (int c = 0; c < numChannels; ++c)
                peak = std::max(peak, std::abs(ch[c][i]));

            const float target = gainComputer(gainToDb(peak));
            const float coefficient = target < reductionDb ? attackCoefficient : releaseCoefficient;
            reductionDb = target + coefficient * (reductionDb - target);

            const float wetGain = dbToGain(reductionDb + makeupDb);
            const float b = blend.next();
            const float gain = level.next() * ((1.0f - b) + b * wetGain);

            for (int c = 0; c < numChannels; ++c)
                ch[c][i] *= gain;
        }
    }

private:
    static constexpr double releaseSeconds = 0.15;
    static constexpr float kneeDb = 12.0f;
    static constexpr float makeupShare = 0.6f;

    float coefficientFor(double seconds) const noexcept { return (float) std::exp(-1.0 / (seconds * sampleRate)); }

    /** Gain change in dB (zero or negative) for an input level in dB. */
    float gainComputer(float inputDb) const noexcept
    {
        const float over = inputDb - thresholdDb;

        if (2.0f * over < -kneeDb)
            return 0.0f;

        if (2.0f * std::abs(over) <= kneeDb)
        {
            const float x = over + kneeDb * 0.5f;
            return (1.0f / ratio - 1.0f) * x * x / (2.0f * kneeDb);
        }

        return over / ratio - over;
    }

    double sampleRate = 48000.0;
    float thresholdDb = -25.0f, ratio = 6.0f, makeupDb = 0.0f;
    float attackCoefficient = 0.99f, releaseCoefficient = 0.999f;
    float reductionDb = 0.0f;
    LinearSmoother level, blend;
};

//==============================================================================
/**
    Clean boost up to +20 dB. Tone 5 is flat; below 5 it rounds off the
    highs, above 5 it adds treble and trims the lows (a treble-booster lean).
*/
class Boost final : public Pedal
{
public:
    void prepare(double newSampleRate, int) override
    {
        sampleRate = newSampleRate;
        gain.prepare(sampleRate, knobSmoothingSeconds);
        tone.prepare(sampleRate, knobSmoothingSeconds);
        appliedTone = -1.0f;
        reset();
    }

    void reset() noexcept override
    {
        gain.snap();
        tone.snap();

        for (auto& f : low)
            f.reset();

        for (auto& f : high)
            f.reset();
    }

    void setParameters(const float* v) noexcept override
    {
        gain.setTarget(dbToGain(std::clamp(v[0], 0.0f, 20.0f)));
        tone.setTarget(std::clamp(v[1], 0.0f, 10.0f));
    }

    void process(float* const* ch, int numChannels, int numSamples, const PedalContext&) noexcept override
    {
        for (int start = 0; start < numSamples; start += subBlock)
        {
            const int n = std::min(subBlock, numSamples - start);

            tone.skip(n);

            if (! sameFloat(tone.get(), appliedTone))
                updateFilters();

            for (int i = start; i < start + n; ++i)
            {
                const float g = gain.next();

                for (int c = 0; c < numChannels; ++c)
                    ch[c][i] = high[(size_t) c].processSample(low[(size_t) c].processSample(ch[c][i])) * g;
            }
        }
    }

private:
    void updateFilters() noexcept
    {
        appliedTone = tone.get();
        const float t = (appliedTone - 5.0f) / 5.0f; // -1..1
        const auto lowCoefficients = Biquad::lowShelf(sampleRate, 150.0, 0.7, t > 0.0f ? -6.0 * t : 0.0);
        const auto highCoefficients = Biquad::highShelf(sampleRate, 2000.0, 0.7, t > 0.0f ? 6.0 * t : 9.0 * t);

        for (auto& f : low)
            f.setCoefficients(lowCoefficients);

        for (auto& f : high)
            f.setCoefficients(highCoefficients);
    }

    double sampleRate = 48000.0;
    LinearSmoother gain, tone;
    float appliedTone = -1.0f;
    std::array<Biquad, Pedal::maxChannels> low, high;
};

//==============================================================================
/**
    Extra noise gate. Detects on the clean guitar (after the input gain) and
    acts wherever it sits, so it can close a high-gain or delayed signal
    without being fooled by the distortion's noise.
*/
class Gate final : public Pedal
{
public:
    void prepare(double sampleRate, int maxBlockSize) override
    {
        gate.prepare(sampleRate);
        gains.assign((size_t) maxBlockSize, 1.0f);
    }

    void reset() noexcept override { gate.reset(); }

    void setParameters(const float* v) noexcept override
    {
        NoiseGate::Settings settings;
        settings.enabled = true;
        settings.thresholdDb = v[0];
        settings.releaseMs = v[1];
        settings.hysteresisDb = 6.0f;
        gate.setSettings(settings);
    }

    void process(float* const* ch, int numChannels, int numSamples, const PedalContext& context) noexcept override
    {
        numSamples = std::min(numSamples, (int) gains.size());
        std::fill(gains.begin(), gains.begin() + numSamples, 1.0f);
        gate.process(context.cleanInput != nullptr ? context.cleanInput : ch[0], gains.data(), numSamples);

        for (int c = 0; c < numChannels; ++c)
            juce::FloatVectorOperations::multiply(ch[c], gains.data(), numSamples);
    }

private:
    NoiseGate gate;
    std::vector<float> gains;
};

//==============================================================================
/** Volume pedal: 0-100% with an audio taper (50% is -12 dB), for the expression pedal. */
class Volume final : public Pedal
{
public:
    void prepare(double sampleRate, int) override { gain.prepare(sampleRate, 0.015); }
    void reset() noexcept override { gain.snap(); }

    void setParameters(const float* v) noexcept override
    {
        const float position = std::clamp(v[0] * 0.01f, 0.0f, 1.0f);
        gain.setTarget(position * position);
    }

    void process(float* const* ch, int numChannels, int numSamples, const PedalContext&) noexcept override
    {
        for (int i = 0; i < numSamples; ++i)
        {
            const float g = gain.next();

            for (int c = 0; c < numChannels; ++c)
                ch[c][i] *= g;
        }
    }

private:
    LinearSmoother gain;
};

//==============================================================================
/** Seven-band graphic EQ, one octave apart from 100 Hz to 6.4 kHz, +/-12 dB, and a level. */
class GraphicEq final : public Pedal
{
public:
    static constexpr int numBands = 7;
    static constexpr std::array<double, numBands> frequencies { 100.0, 200.0, 400.0, 800.0, 1600.0, 3200.0, 6400.0 };
    static constexpr double bandQ = 1.41; // one octave

    void prepare(double newSampleRate, int) override
    {
        sampleRate = newSampleRate;

        for (auto& band : bands)
        {
            band.gainDb.prepare(sampleRate, knobSmoothingSeconds);
            band.applied = -100.0f;
        }

        level.prepare(sampleRate, knobSmoothingSeconds);
        reset();
    }

    void reset() noexcept override
    {
        level.snap();

        for (auto& band : bands)
        {
            band.gainDb.snap();

            for (auto& f : band.filters)
                f.reset();
        }
    }

    void setParameters(const float* v) noexcept override
    {
        for (int b = 0; b < numBands; ++b)
            bands[(size_t) b].gainDb.setTarget(std::clamp(v[b], -12.0f, 12.0f));

        level.setTarget(dbToGain(std::clamp(v[numBands], -12.0f, 12.0f)));
    }

    void process(float* const* ch, int numChannels, int numSamples, const PedalContext&) noexcept override
    {
        for (int start = 0; start < numSamples; start += subBlock)
        {
            const int n = std::min(subBlock, numSamples - start);

            for (auto& band : bands)
            {
                band.gainDb.skip(n);

                if (! sameFloat(band.gainDb.get(), band.applied))
                    band.update(sampleRate);

                // A flat band does nothing: skip it (its state is reset so it starts clean later).
                if (! band.gainDb.isMoving() && std::abs(band.gainDb.get()) < 0.01f)
                {
                    if (! band.idle)
                        for (auto& f : band.filters)
                            f.reset();

                    band.idle = true;
                    continue;
                }

                band.idle = false;

                for (int c = 0; c < numChannels; ++c)
                    band.filters[(size_t) c].process(ch[c] + start, n);
            }

            for (int i = start; i < start + n; ++i)
            {
                const float g = level.next();

                for (int c = 0; c < numChannels; ++c)
                    ch[c][i] *= g;
            }
        }
    }

private:
    struct Band
    {
        double frequency = 1000.0;
        LinearSmoother gainDb;
        float applied = -100.0f;
        std::array<Biquad, Pedal::maxChannels> filters;
        bool idle = true;

        void update(double rate) noexcept
        {
            applied = gainDb.get();
            const auto k = Biquad::peak(rate, frequency, bandQ, applied);

            for (auto& f : filters)
                f.setCoefficients(k);
        }
    };

    std::array<Band, numBands> bands = []
    {
        std::array<Band, numBands> result;

        for (int b = 0; b < numBands; ++b)
            result[(size_t) b].frequency = frequencies[(size_t) b];

        return result;
    }();

    double sampleRate = 48000.0;
    LinearSmoother level;
};
} // namespace

std::unique_ptr<Pedal> makeCompressor() { return std::make_unique<Compressor>(); }
std::unique_ptr<Pedal> makeBoost() { return std::make_unique<Boost>(); }
std::unique_ptr<Pedal> makeGate() { return std::make_unique<Gate>(); }
std::unique_ptr<Pedal> makeVolume() { return std::make_unique<Volume>(); }
std::unique_ptr<Pedal> makeGraphicEq() { return std::make_unique<GraphicEq>(); }

} // namespace dsg::pedals
