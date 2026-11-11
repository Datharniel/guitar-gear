#include "t3k/TokenStore.h"

#include <juce_audio_processors/juce_audio_processors.h>

#if ! JUCE_WINDOWS
 #include <sys/stat.h>
#endif

namespace dsg::t3k
{

namespace
{
/** Only the user can read or write it (macOS: 0600). */
bool makePrivate(const juce::File& f)
{
#if JUCE_WINDOWS
    juce::ignoreUnused(f);
    return true;
#else
    return ::chmod(f.getFullPathName().toRawUTF8(), S_IRUSR | S_IWUSR) == 0;
#endif
}
} // namespace

FileTokenStore::FileTokenStore(juce::File fileToUse)
    : file(std::move(fileToUse))
{
}

juce::String FileTokenStore::fileNameForThisProcess()
{
    if (juce::JUCEApplicationBase::isStandaloneApp())
        return "login-standalone.json";

    const auto host = juce::String(juce::PluginHostType().getHostDescription())
                          .retainCharacters("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_");
    return "login-" + (host.isNotEmpty() ? host : juce::String("plugin")) + ".json";
}

juce::String FileTokenStore::load()
{
    const std::lock_guard<std::mutex> lock(mutex);
    return file.existsAsFile() ? file.loadFileAsString() : juce::String();
}

bool FileTokenStore::save(const juce::String& secret)
{
    const std::lock_guard<std::mutex> lock(mutex);

    if (! file.getParentDirectory().createDirectory())
        return false;

    // Write a private temporary file, then move it into place: never readable by others, never half written.
    const auto temporary = file.getSiblingFile(file.getFileName() + ".tmp");
    temporary.deleteFile();

    // Windows: files in the user's AppData are private to that user already (no POSIX permissions there).
    if (! temporary.create() || ! makePrivate(temporary) || ! temporary.replaceWithText(secret, false, false, "\n"))
    {
        temporary.deleteFile();
        return false;
    }

    makePrivate(temporary); // replaceWithText may recreate it
    return temporary.moveFileTo(file);
}

void FileTokenStore::remove()
{
    const std::lock_guard<std::mutex> lock(mutex);
    file.deleteFile();
}

} // namespace dsg::t3k
