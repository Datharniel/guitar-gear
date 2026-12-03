#include "engine/CapturePedal.h"

#include "engine/AmpStage.h"

#include <juce_core/juce_core.h>

namespace dsg
{

namespace
{
/**
    Copycat (NAM capture pedal). Runs a capture of a pedal the same way the
    amp runs its captures: a one-slot AmpStage gives the same replacement
    crossfade, normalisation and resampling around the model. Gain goes
    before the capture and Level after it; the tone stack stays flat.

    The model arrives through installCapture() (audio thread) from the
    engine's loader, and leaves through its return value or
    popCaptureDisposal(), to be deleted off the audio thread. Before the amp
    it is mono; after the cab both sides are summed into it (pedal captures
    are mono) and the result goes to both.

    Latency: none at the session rate the capture was made for (48 kHz for
    almost every capture). At another rate, the resampling around it adds a
    few samples that are not reported (they vary with the capture loaded,
    and a pedal's latency is fixed after prepare()).
*/
class CapturePedal final : public CapturePedalBase
{
public:
    void prepare(double sampleRate, int maxBlockSize) override
    {
        stage.prepare(sampleRate, maxBlockSize);
        settings.normalise = true;
        settings.calibrate = false;
        stage.setSettings(settings);
    }

    void reset() noexcept override { stage.resetFilters(); }

    void setParameters(const float* v) noexcept override
    {
        settings.gainDb = std::clamp(v[0], -24.0f, 24.0f);
        settings.levelDb = std::clamp(v[1], -24.0f, 24.0f);
        stage.setSettings(settings);
    }

    void process(float* const* ch, int numChannels, int numSamples, const PedalContext&) noexcept override
    {
        if (numChannels > 1)
            for (int i = 0; i < numSamples; ++i)
                ch[0][i] = 0.5f * (ch[0][i] + ch[1][i]);

        if (! stage.process(ch[0], numSamples))
            failed.store(true, std::memory_order_relaxed);

        for (int c = 1; c < std::min(numChannels, maxChannels); ++c)
            std::copy(ch[0], ch[0] + numSamples, ch[c]);
    }

    NamModel* installCapture(NamModel* model) noexcept override { return stage.installModel(0, model); }
    NamModel* popCaptureDisposal() noexcept override { return stage.popDisposal(); }
    NamModel* getCapture() const noexcept override { return stage.getModel(0); }
    bool takeCaptureFailed() noexcept override { return failed.exchange(false, std::memory_order_relaxed); }

private:
    AmpStage stage;
    AmpStage::Settings settings;
    std::atomic<bool> failed { false };
};
} // namespace

std::unique_ptr<Pedal> makeCapturePedal()
{
    return std::make_unique<CapturePedal>();
}

} // namespace dsg
