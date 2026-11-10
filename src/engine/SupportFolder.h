#pragma once

#include <juce_core/juce_core.h>

#include <cstdlib>

namespace dsg
{

/** ~/Library/Application Support/DsGuitarGear, or $DSG_SUPPORT_FOLDER (the tests use a temporary one). */
inline juce::File supportFolder()
{
    if (const char* overridden = std::getenv("DSG_SUPPORT_FOLDER"); overridden != nullptr && *overridden != 0)
        return juce::File(overridden);

    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("Application Support")
        .getChildFile("DsGuitarGear");
}

} // namespace dsg
