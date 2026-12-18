#pragma once

#include "json.hpp"

namespace dsg
{

/**
    Checks, before NAM sees the file, that every model in a parsed .nam capture
    carries exactly as many weights as its config needs.

    NeuralAmpModelerCore v0.6.0 reads weights through an iterator and only
    compares the count afterwards (LSTM: a Release-stripped assert; WaveNet:
    after the reads; ConvNet: not at all), so a short "weights" array makes it
    read past the end of the vector. Captures come from strangers, so the count
    is checked here first, for the top-level model and every nested one
    (Sequential children, SlimmableContainer submodels, WaveNet condition_dsp).

    Throws std::runtime_error with a readable reason when the file is refused.
    ConvNet is refused wherever it appears (it is never checked by NAM).
    The counts mirror NAM v0.6.0's loaders: review them when the submodule moves.
*/
void checkNamWeightCounts(const nlohmann::json& model);

} // namespace dsg
