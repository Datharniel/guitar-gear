#pragma once

// Tap tempo lives in dark-common (external/dark-common), the code Dark Prowler shares with Dark Pride and Dark Growl:
// fix it there (with a test in its tests/). This keeps the dsg:: names for the code here.
#include "dark/util/TapTempo.h"

namespace dsg
{
using TapTempo = dark::TapTempo; // 40 to 240 BPM, a 2 s pause starts again (the defaults)
} // namespace dsg
