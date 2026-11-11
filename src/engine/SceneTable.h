#pragma once

#include <array>

namespace dsg
{

/**
    The scenes of the current preset in a form the audio thread can use
    without allocating: for each scene, the value of every scene-scope
    parameter (by processor parameter index). Built on the message thread and
    handed over lock-free whenever the preset or a scene changes.
*/
struct SceneTable
{
    static constexpr int maxParameters = 640; // 3 copies of every pedal (milestone 9) plus the amp, cab and gate
    static constexpr int numScenes = 8;

    int numParameters = 0;
    std::array<int, maxParameters> parameterIndex {};
    std::array<std::array<float, maxParameters>, numScenes> plain {};
    std::array<std::array<float, maxParameters>, numScenes> normalised {};
    std::array<int, numScenes> expressionIndex {}; // parameter driven by the expression pedal, or -1
};

} // namespace dsg
