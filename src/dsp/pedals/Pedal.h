#pragma once

// The Pedal interface live in dark-common (external/dark-common/src/dark), shared with the other Dark apps: fix them there
// (with a test in its tests/), and check the sound before and after with dsg_render. This keeps the dsg:: names for
// the code here.
#include "dark/pedals/Pedal.h"

namespace dsg
{
using Pedal = dark::Pedal;
using PedalContext = dark::PedalContext;
using LooperCommand = dark::LooperCommand;
using LooperStatus = dark::LooperStatus;
} // namespace dsg
