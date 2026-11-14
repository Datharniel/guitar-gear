#pragma once

#include "engine/Preset.h"

#include <vector>

namespace dsg
{

/**
    The presets that come with the plugin: the starter rig, two modern metal
    rigs (8- and 6-string), classic rock, hard rock and blues, and two that
    show the milestone 14 pedals (Funk Machine, Dream Machine). The starter
    rig and those two use the starter tones (StarterPack, compiled in), so they
    play with nothing downloaded. The others' amps and
    cabs are TONE3000 tones, saved by tone and model id only (no file paths),
    so they work on any computer: a model already in the library is used, and
    a missing one downloads by itself once signed in to TONE3000.
*/
std::vector<Preset> factoryPresets();

/** Bump when presets are added to factoryPresets(): each library installs every version once. */
inline constexpr int factoryPresetsVersion = 3; // 2: the Starter Rig with the starter tones; 3: Funk and Swells in it, Funk Machine, Dream Machine

} // namespace dsg
