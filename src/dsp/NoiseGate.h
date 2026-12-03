#pragma once

// The noise gate and the safety limiter live in dark-common (external/dark-common/src/dark), shared with the other Dark apps: fix them there
// (with a test in its tests/), and check the sound before and after with dsg_render. This keeps the dsg:: names for
// the code here.
#include "dark/dsp/NoiseGate.h"

namespace dsg
{
using NoiseGate = dark::NoiseGate;
using SafetyLimiter = dark::SafetyLimiter;
} // namespace dsg
