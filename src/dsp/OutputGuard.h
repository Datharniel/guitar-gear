#pragma once

// The output guard lives in dark-common (external/dark-common), the code Dark Prowler shares with Dark Pride and Dark Growl:
// fix it there (with a test in its tests/). This keeps the dsg:: names for the code here.
#include "dark/dsp/SafeAudio.h"

namespace dsg
{
using OutputGuard = dark::OutputGuard;
} // namespace dsg
