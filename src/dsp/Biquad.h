#pragma once

// Biquad lives in dark-common (external/dark-common), the code Dark Prowler shares with Dark Pride and Dark Growl:
// fix it there. This keeps the name dsg::Biquad for the code here.
#include "dark/dsp/Biquad.h"

namespace dsg
{
using Biquad = dark::Biquad;
} // namespace dsg
