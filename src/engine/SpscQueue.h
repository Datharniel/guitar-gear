#pragma once

// The queue lives in dark-common (external/dark-common), the code Dark Prowler shares with Dark Pride and Dark Growl:
// fix it there (with a test in its tests/). This keeps the dsg:: names for the code here.
#include "dark/util/SpscQueue.h"

namespace dsg
{
template <typename T, int Capacity>
using SpscQueue = dark::SpscQueue<T, Capacity>;
} // namespace dsg
