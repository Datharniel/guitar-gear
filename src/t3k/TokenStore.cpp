#include "t3k/TokenStore.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <sys/stat.h>

namespace dsg::t3k
{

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

    if (! temporary.create() || ::chmod(temporary.getFullPathName().toRawUTF8(), S_IRUSR | S_IWUSR) != 0
        || ! temporary.replaceWithText(secret, false, false, "\n"))
    {
        temporary.deleteFile();
        return false;
    }

    ::chmod(temporary.getFullPathName().toRawUTF8(), S_IRUSR | S_IWUSR); // replaceWithText may recreate it
    return temporary.moveFileTo(file);
}

void FileTokenStore::remove()
{
    const std::lock_guard<std::mutex> lock(mutex);
    file.deleteFile();
}

} // namespace dsg::t3k
