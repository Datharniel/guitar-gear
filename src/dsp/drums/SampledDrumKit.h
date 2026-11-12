#pragma once

#include "dsp/drums/DrumPattern.h"

#include <juce_core/juce_core.h>

#include <array>
#include <cstdint>
#include <vector>

namespace dsg
{

/**
    A drum kit made of recorded hits, already mixed to stereo (from the kit's microphones) and kept
    in memory as 16-bit samples with a gain each (half the memory of floats, 96 dB of range per hit,
    more than any recording has).

    Built once on a background thread and never changed afterwards, so the audio thread can read it
    without locks. Shared between plugin instances (DrumKitLibrary) and deleted off the audio thread.
*/
struct SampledDrumKit
{
    struct Hit
    {
        std::vector<std::int16_t> frames; // interleaved left/right, with 4 silent frames at the end (interpolation)
        float gain = 1.0f;                // multiplies the 16-bit values back to the original level
        float power = 0.0f;               // how hard it was hit (the kit file's "power"), for choosing by velocity
        int length = 0;                   // frames, without the silent ones

        float left(int frame) const noexcept { return (float) frames[(size_t) (2 * frame)] * gain; }
        float right(int frame) const noexcept { return (float) frames[(size_t) (2 * frame + 1)] * gain; }
    };

    struct Piece
    {
        std::vector<Hit> hits;      // sorted from the softest to the hardest
        std::vector<Hit> otherHits; // a second drum for fast hits (the other kick of a double pedal), or none
        juce::String instrument;    // the kit's own name for it
        bool present() const noexcept { return ! hits.empty(); }
    };

    std::array<Piece, numDrumVoices> pieces;
    double sampleRate = 48000.0;

    // From the kit's own files, for the credits on screen.
    juce::String name, author, licence, website, description;
    juce::String folderName; // the folder in DrumKits, which is what presets and projects remember

    std::size_t memoryBytes() const noexcept
    {
        std::size_t total = 0;

        for (const auto& piece : pieces)
        {
            for (const auto& hit : piece.hits)
                total += hit.frames.size() * sizeof(std::int16_t);

            for (const auto& hit : piece.otherHits)
                total += hit.frames.size() * sizeof(std::int16_t);
        }

        return total;
    }
};

} // namespace dsg
