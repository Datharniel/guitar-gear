#pragma once

#include <array>
#include <cstdlib>
#include <vector>

namespace dsg
{

/**
    A recorded guitar for FretMap: a few notes, ready to play (each starts at its pluck, at a common
    loudness). Built off the audio thread by GuitarSampleLibrary and never changed after that.
*/
struct GuitarSamples
{
    struct Note
    {
        int midi = 0;
        float cents = 0.0f;       // how far the recording is from that note
        double sampleRate = 44100.0;
        std::vector<float> data;  // starts and ends in silence
    };

    static constexpr int numNotes = 13;
    std::array<Note, numNotes> notes; // low to high

    /** The closest recording; on a tie the higher one (pitching down sounds more natural). */
    const Note& nearest(int midi) const noexcept
    {
        const Note* best = &notes[0];

        for (const auto& n : notes)
            if (std::abs(n.midi - midi) <= std::abs(best->midi - midi))
                best = &n;

        return *best;
    }
};

} // namespace dsg
