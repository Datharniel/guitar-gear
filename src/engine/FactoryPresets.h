#pragma once

#include "engine/Preset.h"

#include <vector>

namespace dsg
{

/**
    The presets that come with the plugin: the starter rig, two modern metal
    rigs (8- and 6-string), classic rock, hard rock and blues. Their amps and
    cabs are TONE3000 tones, saved by tone and model id only (no file paths),
    so they work on any computer: a model already in the library is used, and
    a missing one downloads by itself once signed in to TONE3000.
*/
std::vector<Preset> factoryPresets();

/** Bump when presets are added to factoryPresets(): each library installs every version once. */
inline constexpr int factoryPresetsVersion = 1;

} // namespace dsg
