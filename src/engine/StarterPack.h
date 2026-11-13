#pragma once

#include <juce_core/juce_core.h>

namespace dsg::starter
{

/**
    The starter tones (assets/starter, compiled into the plugin): four amp captures and four cab IRs with
    open licences (CREDITS.md), so the Starter Rig sounds like a rig with no account and no download.
    install() copies them into Starter/Amps and Starter/Cabs in the support folder, with their credits and
    licence; presets save them as "support:Starter/..." (portablePath).
*/
inline constexpr int version = 1;

/** The four amps and four cabs, slot A to D of the Starter Rig: high gain, clean, chime, crunch. */
inline constexpr const char* amps[] { "Peavey 5150 - Block Letter.nam", "Fender Twin Reverb - Normal Bright.nam", "Vox AC15 - Top Boost.nam",
                                      "Marshall JVM - OD1 Green.nam" };
inline constexpr const char* cabs[] { "Adventure Kid Cab 14.wav", "Adventure Kid Cab 01.wav", "Adventure Kid Cab 11.wav", "Adventure Kid Cab 06.wav" };

/** Where they go: <support folder>/Starter. */
juce::File folder();

/** Their absolute paths (Starter/Amps/<name>, Starter/Cabs/<name>), as a preset holds them in memory. */
juce::String ampPath(const char* fileName);
juce::String cabPath(const char* fileName);

/**
    Writes the starter files into the support folder, once per version: a file the player deleted after
    that does not come back. The credits and licence are always rewritten. Message thread (file I/O, about
    1.3 MB the first time). False if a file could not be written.
*/
bool install();

} // namespace dsg::starter
