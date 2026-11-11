#pragma once

#include "dsp/pedals/Pedal.h"

#include <memory>

namespace dsg
{

/** Copycat: a NAM capture of a pedal from TONE3000 or disk, with Gain before it and Level after it. */
std::unique_ptr<Pedal> makeCapturePedal();

} // namespace dsg
