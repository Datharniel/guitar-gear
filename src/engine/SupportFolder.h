#pragma once

#include <juce_core/juce_core.h>

#include <mutex>

namespace dsg
{

namespace detail
{
inline juce::File supportFolderNamed(const char* name)
{
    const auto base = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
#if JUCE_MAC
    return base.getChildFile("Application Support").getChildFile(name);
#else
    return base.getChildFile(name);
#endif
}
} // namespace detail

/** ~/Library/Application Support/DarkProwler on macOS, %APPDATA%\\DarkProwler on Windows (a path without an apostrophe or a space). */
inline juce::File platformSupportFolder()
{
    return detail::supportFolderNamed("DarkProwler");
}

/** Where the support folder was before the plugin was renamed (D's Guitar Gear, until 13 Nov 2026). */
inline juce::File legacySupportFolder()
{
    return detail::supportFolderNamed("DsGuitarGear");
}

/**
    Once per process: moves the folder of the old name to the new one (presets, settings, tones, kits,
    the TONE3000 login, the standalone's audio settings), unless the new one already exists.
*/
inline void migrateLegacySupportFolder()
{
    static std::once_flag once;

    std::call_once(once, []
    {
        const auto current = platformSupportFolder();
        const auto legacy = legacySupportFolder();

        if (current.exists() || ! legacy.isDirectory())
            return;

        if (! legacy.moveFileTo(current))
            return; // the old folder stays in use through resolvePortablePath's fallback

        // The standalone's audio settings file is named after the app.
        const auto oldSettings = current.getChildFile("DsGuitarGear.settings");

        if (oldSettings.existsAsFile() && ! current.getChildFile("DarkProwler.settings").exists())
            oldSettings.moveFileTo(current.getChildFile("DarkProwler.settings"));
    });
}

/** The support folder (presets, settings, the TONE3000 library), or $DSG_SUPPORT_FOLDER (the tests use a temporary one). */
inline juce::File supportFolder()
{
    const auto overridden = juce::SystemStats::getEnvironmentVariable("DSG_SUPPORT_FOLDER", {});

    if (overridden.isNotEmpty())
        return juce::File(overridden);

    migrateLegacySupportFolder();
    return platformSupportFolder();
}

} // namespace dsg
