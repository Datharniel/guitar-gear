#include "engine/SpacePedal.h"

#include "dsp/CabImpulse.h"
#include "dsp/pedals/PedalDsp.h"

#include <juce_dsp/juce_dsp.h>

namespace dsg
{

namespace
{
/**
    Alley (Space pedal). The guitar played into a real room: convolution
    with a room impulse response, in stereo, with zero latency (JUCE's
    non-uniform partitioned convolution: the first 4096 samples of the room
    in the host's block size, the rest in 4096-sample partitions, which have
    that much time to spare. A 6 s stereo room costs about 0.6% CPU; with a
    256-sample head it was 10%, for the same sound). Mix works like the reverb's (the dry stays at
    full level up to 50%), Level sets the room's own level, and the room
    keeps ringing after the pedal is switched off (trails).

    The IR arrives through installSpace() on the audio thread (JUCE's
    loadImpulseResponse is wait-free there; it builds the new engine on its
    own background thread and crossfades to it).
*/
class SpacePedal final : public SpacePedalBase
{
public:
    SpacePedal()
        : queue(64),
          convolution(juce::dsp::Convolution::NonUniform { 4096 }, queue)
    {
    }

    bool hasTrails() const noexcept override { return true; }
    void setActive(bool on) noexcept override { trails.setActive(on); }
    bool isFinished() const noexcept override { return trails.isFinished(); }
    double getTailSeconds() const noexcept override { return CabImpulse::maxSpaceSeconds; }

    void prepare(double newSampleRate, int maxBlockSize) override
    {
        sampleRate = newSampleRate;
        convolution.prepare({ sampleRate, (juce::uint32) maxBlockSize, 2 });
        trails.prepare(sampleRate);
        level.prepare(sampleRate, 0.03);
        send.setSize(2, maxBlockSize, false, true, true);
        dryGains.assign((size_t) maxBlockSize, 0.0f);
        wetGains.assign((size_t) maxBlockSize, 0.0f);
        reset();
    }

    void reset() noexcept override
    {
        convolution.reset();
        trails.reset();
        level.snap();
    }

    void setParameters(const float* v) noexcept override
    {
        trails.setMix(v[0]);
        level.setTarget(pedal::dbToGain(std::clamp(v[1], -24.0f, 12.0f)));
    }

    void process(float* const* ch, int numChannels, int numSamples, const PedalContext&) noexcept override
    {
        if (! loaded)
            return; // no room yet: the guitar passes untouched

        if (trails.takeClearRequest())
            convolution.reset();

        numSamples = std::min(numSamples, send.getNumSamples());
        trails.beginBlock();

        for (int i = 0; i < numSamples; ++i)
        {
            const float in = trails.nextInput();
            dryGains[(size_t) i] = trails.nextDry();
            wetGains[(size_t) i] = trails.nextWet() * level.next();
            send.setSample(0, i, ch[0][i] * in);
            send.setSample(1, i, ch[numChannels > 1 ? 1 : 0][i] * in);
        }

        auto block = juce::dsp::AudioBlock<float>(send).getSubBlock(0, (size_t) numSamples);
        convolution.process(juce::dsp::ProcessContextReplacing<float>(block));

        const float* left = send.getReadPointer(0);
        const float* right = send.getReadPointer(1);
        float wetPeak = 0.0f;

        for (int i = 0; i < numSamples; ++i)
        {
            const float l = left[i] * wetGains[(size_t) i];
            const float r = right[i] * wetGains[(size_t) i];
            wetPeak = std::max(wetPeak, std::max(std::abs(l), std::abs(r)));

            if (numChannels > 1)
            {
                ch[0][i] = ch[0][i] * dryGains[(size_t) i] + l;
                ch[1][i] = ch[1][i] * dryGains[(size_t) i] + r;
            }
            else
            {
                ch[0][i] = ch[0][i] * dryGains[(size_t) i] + 0.5f * (l + r);
            }
        }

        trails.endBlock(wetPeak, numSamples, (int) (0.3 * sampleRate));
    }

    void installSpace(CabImpulse& impulse) noexcept override
    {
        convolution.loadImpulseResponse(std::move(impulse.buffer), impulse.sampleRate, juce::dsp::Convolution::Stereo::yes,
                                        juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no);
        loaded = true;
    }

    void clearSpace() noexcept override { loaded = false; }

private:
    juce::dsp::ConvolutionMessageQueue queue;
    juce::dsp::Convolution convolution;
    pedal::Trails trails;
    pedal::LinearSmoother level;
    juce::AudioBuffer<float> send;
    std::vector<float> dryGains, wetGains;
    double sampleRate = 48000.0;
    bool loaded = false;
};
} // namespace

std::unique_ptr<Pedal> makeSpacePedal()
{
    return std::make_unique<SpacePedal>();
}

} // namespace dsg
