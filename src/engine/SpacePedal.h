#pragma once

#include "dsp/pedals/Pedal.h"

#include <memory>

namespace dsg
{

/** Alley (Space): a room IR (a "space" from TONE3000, or any room or reverb IR from disk), in stereo, with Mix and Level. */
std::unique_ptr<Pedal> makeSpacePedal();

} // namespace dsg
