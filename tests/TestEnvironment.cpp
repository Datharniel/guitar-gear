// Runs before any test: points the plugin's support folder (presets, Settings.json)
// at a fresh temporary folder, so tests never read or change the player's real library.

#include <juce_core/juce_core.h>

#include <cstdlib>

namespace
{
struct TestSupportFolder
{
    juce::File folder = juce::File::getSpecialLocation(juce::File::tempDirectory)
                            .getChildFile("dsg-tests-" + juce::String(juce::Time::currentTimeMillis()));

    TestSupportFolder()
    {
        folder.createDirectory();
#if JUCE_WINDOWS
        _putenv_s("DSG_SUPPORT_FOLDER", folder.getFullPathName().toRawUTF8());
#else
        setenv("DSG_SUPPORT_FOLDER", folder.getFullPathName().toRawUTF8(), 1);
#endif
    }

    ~TestSupportFolder() { folder.deleteRecursively(); }
};

const TestSupportFolder testSupportFolder;
} // namespace
