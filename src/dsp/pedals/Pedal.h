#pragma once

namespace dsg
{

/** What every pedal may need from the rest of the chain, per block. Audio thread. */
struct PedalContext
{
    const float* cleanInput = nullptr; // the guitar after the input gain (the extra gate detects on it)
    double tempoBpm = 120.0;           // host tempo when following it, otherwise the preset tempo
};

/**
    One effect on the pedalboard. Every pedal has the same interface so the
    board can order, bypass and move them freely.

    - prepare(): message thread, audio stopped. Allocates everything.
    - setParameters(): audio thread, every block, before process(). The values
      are plain (denormalised), in the order of the pedal's descriptor in
      PedalCatalog, without the on/off switch. Pedals smooth them internally.
    - process(): audio thread, in place. One channel before the amp, two
      after it. Never allocates, locks or throws.

    Bypass: the board crossfades between the dry and the processed signal and
    stops calling process() when the pedal is fully off. Pedals with trails
    (delays, reverb) manage their own bypass instead (setActive()), so their
    tails keep ringing after they are switched off.
*/
class Pedal
{
public:
    static constexpr int maxParameters = 10;
    static constexpr int maxChannels = 2;

    virtual ~Pedal() = default;

    virtual void prepare(double sampleRate, int maxBlockSize) = 0;
    virtual void reset() noexcept = 0;
    virtual void setParameters(const float* values) noexcept = 0;
    virtual void process(float* const* channels, int numChannels, int numSamples, const PedalContext& context) noexcept = 0;

    /** Constant delay the pedal adds (oversampling filters). Never changes after prepare(). */
    virtual int getLatencySamples() const noexcept { return 0; }

    /** How long the pedal can keep sounding after its input stops, in seconds. */
    virtual double getTailSeconds() const noexcept { return 0.0; }

    //==========================================================================
    // Trails (delays and reverb)

    virtual bool hasTrails() const noexcept { return false; }

    /** Switched on or off. Off: the input fades out and the tail keeps ringing. */
    virtual void setActive(bool) noexcept {}

    /** Off and the tail has died away: the board stops calling process(). */
    virtual bool isFinished() const noexcept { return false; }
};

} // namespace dsg
