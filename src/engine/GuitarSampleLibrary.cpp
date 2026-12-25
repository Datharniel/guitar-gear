#include "engine/GuitarSampleLibrary.h"

#include <DsgAssets.h>

#include <juce_audio_formats/juce_audio_formats.h>

#include <algorithm>

namespace dsg
{

namespace
{
/** Each recording, as measured by Earmap's analyze-samples tool. */
struct Source
{
    int midi;
    float cents;   // off the note
    double onset;  // seconds before the pluck
    float gain;    // to an RMS of 0.12 over the first 0.4 s
    const char* data;
    int size;
};

const Source sources[] {
    { 40, -2.3f, 0.049, 0.571f, dsg_assets::guitar40_ogg, dsg_assets::guitar40_oggSize },
    { 43, -3.5f, 0.048, 0.593f, dsg_assets::guitar43_ogg, dsg_assets::guitar43_oggSize },
    { 46, -1.7f, 0.050, 0.555f, dsg_assets::guitar46_ogg, dsg_assets::guitar46_oggSize },
    { 49, -1.7f, 0.047, 0.704f, dsg_assets::guitar49_ogg, dsg_assets::guitar49_oggSize },
    { 52, -1.9f, 0.042, 0.503f, dsg_assets::guitar52_ogg, dsg_assets::guitar52_oggSize },
    { 55, -2.5f, 0.047, 0.571f, dsg_assets::guitar55_ogg, dsg_assets::guitar55_oggSize },
    { 58, -1.0f, 0.046, 0.692f, dsg_assets::guitar58_ogg, dsg_assets::guitar58_oggSize },
    { 61, -0.6f, 0.046, 0.935f, dsg_assets::guitar61_ogg, dsg_assets::guitar61_oggSize },
    { 64, 1.0f, 0.050, 0.888f, dsg_assets::guitar64_ogg, dsg_assets::guitar64_oggSize },
    { 67, 0.0f, 0.053, 1.068f, dsg_assets::guitar67_ogg, dsg_assets::guitar67_oggSize },
    { 70, 1.4f, 0.051, 1.035f, dsg_assets::guitar70_ogg, dsg_assets::guitar70_oggSize },
    { 73, -0.4f, 0.049, 0.812f, dsg_assets::guitar73_ogg, dsg_assets::guitar73_oggSize },
    { 74, -0.2f, 0.051, 0.687f, dsg_assets::guitar74_ogg, dsg_assets::guitar74_oggSize },
};

static_assert(std::size(sources) == GuitarSamples::numNotes);

bool decode(const Source& source, GuitarSamples::Note& note)
{
    juce::OggVorbisAudioFormat format;
    const std::unique_ptr<juce::AudioFormatReader> reader(
        format.createReaderFor(new juce::MemoryInputStream(source.data, (size_t) source.size, false), true));

    if (reader == nullptr || reader->sampleRate <= 0.0)
        return false;

    // From 4 ms before the pluck, so its attack is whole.
    const auto start = (juce::int64) (std::max(0.0, source.onset - 0.004) * reader->sampleRate);
    const int length = (int) (reader->lengthInSamples - start);
    const int fadeIn = (int) (0.002 * reader->sampleRate), fadeOut = (int) (0.05 * reader->sampleRate);

    if (length <= fadeIn + fadeOut)
        return false;

    juce::AudioBuffer<float> buffer(1, length);

    if (! reader->read(&buffer, 0, length, start, true, false))
        return false;

    note.midi = source.midi;
    note.cents = source.cents;
    note.sampleRate = reader->sampleRate;
    note.data.assign(buffer.getReadPointer(0), buffer.getReadPointer(0) + length);

    for (auto& s : note.data)
        s *= source.gain;

    for (int i = 0; i < fadeIn; ++i)
        note.data[(size_t) i] *= (float) i / (float) fadeIn;

    for (int i = 0; i < fadeOut; ++i)
        note.data[(size_t) (length - 1 - i)] *= (float) i / (float) fadeOut;

    return true;
}
} // namespace

GuitarSampleLibrary::GuitarSampleLibrary() : juce::Thread("FretMap guitar")
{
    startThread(juce::Thread::Priority::low);
}

GuitarSampleLibrary::~GuitarSampleLibrary() { stopThread(4000); }

bool GuitarSampleLibrary::waitUntilLoaded(int timeoutMs)
{
    waitForThreadToExit(timeoutMs);
    return get() != nullptr;
}

void GuitarSampleLibrary::run()
{
    auto loaded = std::make_unique<GuitarSamples>();

    for (size_t i = 0; i < std::size(sources); ++i)
        if (threadShouldExit() || ! decode(sources[i], loaded->notes[i]))
            return; // FretMap keeps its synthesized strings

    samples = std::move(loaded);
    ready.store(samples.get(), std::memory_order_release);
}

} // namespace dsg
