#include "plugin/Platform.h"

namespace dsg::platform
{

juce::String menuGesture()
{
#if JUCE_IOS
    return "Touch and hold";
#else
    return "Right-click";
#endif
}

juce::String pickerPattern(const juce::String& pattern)
{
#if JUCE_IOS
    juce::ignoreUnused(pattern);
    return "*";
#else
    return pattern;
#endif
}

juce::File pickedFile(const juce::FileChooser& chooser)
{
#if JUCE_IOS
    const auto url = chooser.getURLResult();

    if (url.isEmpty())
        return {};

    // Outside the app only the URL has permission to read it: copy it in. (The slot loader keeps its own copy.)
    const auto name = juce::File::createLegalFileName(url.isLocalFile() ? url.getLocalFile().getFileName() : url.getFileName());
    const auto folder = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("Picked");
    const auto copy = folder.getChildFile(name);

    if (name.isEmpty() || ! folder.createDirectory().wasOk() || ! copy.deleteFile())
        return {};

    const auto in = url.createInputStream(juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress));
    juce::FileOutputStream out(copy);

    if (in == nullptr || ! out.openedOk() || out.writeFromInputStream(*in, -1) <= 0)
        return {};

    out.flush();
    return copy;
#else
    return chooser.getResult();
#endif
}

void showFolder(const juce::File& folder)
{
#if JUCE_IOS
    folder.createDirectory();
    juce::Process::openDocument("shareddocuments://" + folder.getFullPathName().replace(" ", "%20"), {}); // the Files app, at that folder
#else
    folder.revealToUser();
#endif
}

std::function<std::unique_ptr<juce::Component>()>& audioSettingsFactory()
{
    static std::function<std::unique_ptr<juce::Component>()> factory;
    return factory;
}

} // namespace dsg::platform
