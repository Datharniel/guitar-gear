#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>

/** A phone or a tablet: one window the size of the screen, fingers instead of a mouse. */
#if JUCE_IOS || JUCE_ANDROID
 #define DSG_TOUCH_DEVICE 1
#else
 #define DSG_TOUCH_DEVICE 0
#endif

namespace dsg::platform
{

/**
    What differs between a computer and a phone or tablet, for the interface.

    By touch there is no right button (touch and hold instead, see ui::LongPress), a picked file outside the app can
    only be read through its URL, and the Files app stands in for the Finder on the iPad (Android shows no app's folder).
*/

/** How to open a control's menu, to start a sentence: "Right-click", or "Touch and hold". */
juce::String menuGesture();

/** The pattern for a FileChooser. Phones and tablets grey out types they do not know (.nam), so there it is every file. */
juce::String pickerPattern(const juce::String& pattern);

/** The file picked, readable as a plain file (on a phone or tablet a copy in the temporary folder). An invalid File if none. */
juce::File pickedFile(const juce::FileChooser& chooser);

/** Shows a folder in the Finder, Explorer or Files. Nothing on Android. */
void showFolder(const juce::File& folder);

/** Opens the pairing of Bluetooth MIDI controllers, asking for permission first where that is needed. */
void pairBluetoothMidi();

/** Set by the standalone app on phones and tablets, where its window has no Options menu: makes the audio settings. */
std::function<std::unique_ptr<juce::Component>()>& audioSettingsFactory();

} // namespace dsg::platform
