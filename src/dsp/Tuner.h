#pragma once

// The tuner lives in dark-common (external/dark-common), the code Dark Prowler shares with Dark Pride and Dark Growl:
// fix it there (with a test in its tests/). This keeps the dsg:: names for the code here.
#include "dark/dsp/Tuner.h"

namespace dsg
{
using TunerInput = dark::TunerInput;
using PitchDetector = dark::PitchDetector;
using TunerReading = dark::TunerReading;
} // namespace dsg
