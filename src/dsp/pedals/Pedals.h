#pragma once

// The pedals (every one but Copycat and Alley, which are in src/engine) live in dark-common (external/dark-common/src/dark), shared with the other Dark apps: fix them there
// (with a test in its tests/), and check the sound before and after with dsg_render. This keeps the dsg:: names for
// the code here.
#include "dark/pedals/Pedals.h"

namespace dsg
{
namespace pedals = dark::pedals;
} // namespace dsg
