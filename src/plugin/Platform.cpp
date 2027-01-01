#include "plugin/Platform.h"

#include <juce_audio_utils/juce_audio_utils.h>

namespace dsg::platform
{

juce::String menuGesture()
{
#if DSG_TOUCH_DEVICE
    return "Touch and hold";
#else
    return "Right-click";
#endif
}

juce::String pickerPattern(const juce::String& pattern)
{
#if DSG_TOUCH_DEVICE
    juce::ignoreUnused(pattern);
    return "*";
#else
    return pattern;
#endif
}

juce::File pickedFile(const juce::FileChooser& chooser)
{
#if DSG_TOUCH_DEVICE
    const auto url = chooser.getURLResult();

    if (url.isEmpty())
        return {};

    // Outside the app only the URL has permission to read it: copy it in. (The slot loader keeps its own copy.)
   #if JUCE_ANDROID
    const auto shownName = url.isLocalFile() ? url.getLocalFile().getFileName() : juce::AndroidDocument::fromDocument(url).getInfo().getName();
   #else
    const auto shownName = url.isLocalFile() ? url.getLocalFile().getFileName() : url.getFileName();
   #endif
    const auto name = juce::File::createLegalFileName(shownName);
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
#elif JUCE_ANDROID
    juce::ignoreUnused(folder);
#else
    folder.revealToUser();
#endif
}

void pairBluetoothMidi()
{
    if (juce::RuntimePermissions::isRequired(juce::RuntimePermissions::bluetoothMidi)
        && ! juce::RuntimePermissions::isGranted(juce::RuntimePermissions::bluetoothMidi))
    {
        juce::RuntimePermissions::request(juce::RuntimePermissions::bluetoothMidi, [](bool granted)
        {
            if (granted)
                juce::BluetoothMidiDevicePairingDialogue::open();
        });
        return;
    }

    juce::BluetoothMidiDevicePairingDialogue::open();
}

std::function<std::unique_ptr<juce::Component>()>& audioSettingsFactory()
{
    static std::function<std::unique_ptr<juce::Component>()> factory;
    return factory;
}

} // namespace dsg::platform
