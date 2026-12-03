#pragma once

// Small DSP blocks live in dark-common (external/dark-common/src/dark), shared with the other Dark apps: fix them there
// (with a test in its tests/), and check the sound before and after with dsg_render. This keeps the dsg:: names for
// the code here.
#include "dark/dsp/SmallBlocks.h"

namespace dsg
{
using dark::sameFloat;
using DcBlocker = dark::DcBlocker;
using SmoothedGain = dark::SmoothedGain;
using EqualPowerCrossfade = dark::EqualPowerCrossfade;
} // namespace dsg
