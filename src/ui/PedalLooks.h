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
PedalLook lookFor(PedalUnit unit, const float* values = nullptr, bool on = false); // copies 2 and 3 carry their number

/** Which parameter each drawn control of a pedal drives, in the order lookFor() draws them. */
struct PedalControls
{
    std::vector<juce::String> knobs, toggles, sliders, displays;
    juce::String treadle; // expression pedals
    juce::String on;
};

PedalControls controlsFor(PedalUnit unit); // the parameter IDs of that copy

/** Size of a pedal on screen relative to a stompbox (treadles are wider). */
float widthFactor(PedalType type);

} // namespace dsg::ui
