#pragma once

#include "dsp/GuitarSamples.h"

#include <juce_core/juce_core.h>

#include <atomic>
#include <memory>

namespace dsg
{

/**
    Decodes FretMap's recorded guitar (assets/guitar) on its own thread, once for every instance of the
    plugin in the process: hold it with a juce::SharedResourcePointer. The recordings stay unchanged
    for as long as anyone holds it, so the audio thread can use them without any hand-over.
*/
class GuitarSampleLibrary : private juce::Thread
{
public:
    GuitarSampleLibrary();
    ~GuitarSampleLibrary() override;

    /** Any thread, wait-free: the recordings, or nullptr while they are being decoded (or if that failed). */
    const GuitarSamples* get() const noexcept { return ready.load(std::memory_order_acquire); }

    /** Waits for the decoding to end (tests and tools). True if the recordings are there. */
    bool waitUntilLoaded(int timeoutMs);

private:
    void run() override;

    std::unique_ptr<GuitarSamples> samples;
    std::atomic<const GuitarSamples*> ready { nullptr };
};

} // namespace dsg
