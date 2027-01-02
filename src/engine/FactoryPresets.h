#pragma once

#include "engine/Preset.h"

#include <vector>

namespace dsg
{

/**
    The presets that come with the plugin: the starter rig, two modern metal
    rigs (8- and 6-string), classic rock, hard rock, blues, funk and ambient,
    and three by sound (A2 High Gain, A2 Rock, A2 Cleans). The starter rig uses
    the starter tones (StarterPack, compiled in), so it plays with nothing
    downloaded. The others play A2 captures from TONE3000, saved by tone id and
    model name only (no file paths, no files), so they work on any computer: a
    model already in the library is used, and a missing one downloads by itself
    once signed in to TONE3000.
*/
std::vector<Preset> factoryPresets();

/** Presets 1 to 7 as versions before 1.2.0 installed them (RetiredFactoryPresets.cpp): only to recognise one nobody changed. */
std::vector<Preset> retiredFactoryPresets();

/** The version a factory preset came with (see below). One missing from a library that had that version was deleted. */
inline constexpr int factoryPresetSince(int number) noexcept { return number <= 5 ? 1 : number <= 7 ? 3 : 4; }

/** Bump when presets are added to factoryPresets(): each library installs every version once. */
inline constexpr int factoryPresetsVersion = 4; // 2: the Starter Rig with the starter tones; 3: Funk and Swells in it, Funk Machine, Dream Machine; 4: presets 1 to 7 on A2 captures, and the three A2 presets

} // namespace dsg
