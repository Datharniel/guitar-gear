#pragma once

#include "engine/PedalCatalog.h"
#include "ui/PedalArt.h"

#include <array>

namespace dsg::ui
{

/**
    How each of the 17 pedals looks: colour (in the plugin's tones), ink,
    icon, form (stompbox or treadle) and which controls are knobs, toggles or
    faders. `values` are the controls' plain values in catalog order (nullptr:
    the defaults); `on` lights the LED.
*/
PedalLook lookFor(PedalType type, const float* values = nullptr, bool on = false);

/** Size of a pedal on screen relative to a stompbox (treadles are wider). */
float widthFactor(PedalType type);

} // namespace dsg::ui
