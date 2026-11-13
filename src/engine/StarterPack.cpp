#include "engine/StarterPack.h"

#include "engine/SupportFolder.h"

#include <DsgStarter.h>

namespace dsg::starter
{

juce::File folder()
{
    return supportFolder().getChildFile("Starter");
}

juce::String ampPath(const char* fileName)
{
    return folder().getChildFile("Amps").getChildFile(fileName).getFullPathName();
}

juce::String cabPath(const char* fileName)
{
    return folder().getChildFile("Cabs").getChildFile(fileName).getFullPathName();
}

bool install()
{
    const auto root = folder();
    const auto marker = root.getChildFile(".installed");
    const bool firstTime = marker.loadFileAsString().trim().getIntValue() < version;
    bool ok = true;

    for (int i = 0; i < dsg_starter::namedResourceListSize; ++i)
    {
        const juce::String name = dsg_starter::originalFilenames[i];
        int size = 0;
        const auto* data = dsg_starter::getNamedResource(dsg_starter::namedResourceList[i], size);

        if (data == nullptr)
            continue;

        // Tones once (the player may delete them); credits and licence every time.
        const bool tone = name.endsWithIgnoreCase(".nam") || name.endsWithIgnoreCase(".wav");
        const auto target = name.endsWithIgnoreCase(".nam") ? root.getChildFile("Amps").getChildFile(name)
                          : name.endsWithIgnoreCase(".wav") ? root.getChildFile("Cabs").getChildFile(name)
                                                            : root.getChildFile(name);

        if (tone && (! firstTime || target.existsAsFile()))
            continue;

        if (! tone && target.existsAsFile() && target.getSize() == size)
            continue;

        target.getParentDirectory().createDirectory();
        ok = target.replaceWithData(data, (size_t) size) && ok;
    }

    if (ok && firstTime)
        marker.replaceWithText(juce::String(version));

    return ok;
}

} // namespace dsg::starter
