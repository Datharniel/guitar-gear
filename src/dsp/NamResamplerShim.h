#pragma once

// Includes AudioDSPTools' ResamplingContainer (from iPlug2) outside iPlug2.
// The header expects two iPlug2 constants and two standard headers it does
// not include itself. Always include it through this file.

#include <memory>
#include <stdexcept>

namespace iplug
{
inline constexpr double PI = 3.14159265358979323846;
} // namespace iplug

namespace dsp
{
// Only the default argument of ResamplingContainer::Reset uses this; we always pass the block size.
inline constexpr int DEFAULT_BLOCK_SIZE = 1024;
} // namespace dsp

#include "dsp/ResamplingContainer/ResamplingContainer.h"
