#pragma once

#include <juce_core/juce_core.h>

namespace dsg
{

/** ~/Library/Application Support/DsGuitarGear on macOS, %APPDATA%\\DsGuitarGear on Windows (a path without an apostrophe). */
inline juce::File platformSupportFolder()
{
    const auto base = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
#if JUCE_MAC
    return base.getChildFile("Application Support").getChildFile("DsGuitarGear");
#else
    return base.getChildFile("DsGuitarGear");
#endif
}

/** The support folder (presets, settings, the TONE3000 library), or $DSG_SUPPORT_FOLDER (the tests use a temporary one). */
inline juce::File supportFolder()
{
    const auto overridden = juce::SystemStats::getEnvironmentVariable("DSG_SUPPORT_FOLDER", {});

    if (overridden.isNotEmpty())
        return juce::File(overridden);

    return platformSupportFolder();
}

} // namespace dsg
