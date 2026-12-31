#pragma once

#include "dark/util/SupportFolder.h"

#include <juce_core/juce_core.h>

#include <mutex>

namespace dsg
{

/**
    ~/Library/Application Support/DarkProwler on macOS, %APPDATA%\\DarkProwler on Windows (a path without an apostrophe or a space).
    On the iPad the app's own Documents, which the Files app shows as "Dark Prowler", so presets and tones can be copied in and out.
*/
inline juce::File platformSupportFolder()
{
#if JUCE_IOS
    return juce::File::getSpecialLocation(juce::File::userDocumentsDirectory);
#else
    return dark::supportFolder("DarkProwler");
#endif
}

/** Where a login is kept: the TONE3000 library's folder, except on the iPad, where the Files app shows that one. */
inline juce::File privateFolder(const juce::File& usualFolder)
{
#if JUCE_IOS
    juce::ignoreUnused(usualFolder);
    return dark::supportFolder("DarkProwler");
#else
    return usualFolder;
#endif
}

/** Where the support folder was before the plugin was renamed (D's Guitar Gear, until 13 Nov 2026). */
inline juce::File legacySupportFolder()
{
    return dark::supportFolder("DsGuitarGear");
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
