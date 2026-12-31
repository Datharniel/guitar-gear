#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>

namespace dsg::platform
{

/**
    What differs between a computer and an iPad, for the interface.

    On the iPad there is no right button (touch and hold instead, see ui::LongPress), the Files app stands in
    for the Finder, and a picked file outside the app can only be read through its URL.
*/

/** How to open a control's menu, to start a sentence: "Right-click", or "Touch and hold". */
juce::String menuGesture();

/** The pattern for a FileChooser. The iPad's picker greys out types it does not know (.nam), so there it is every file. */
juce::String pickerPattern(const juce::String& pattern);

/** The file picked, readable as a plain file (on the iPad a copy in the temporary folder). An invalid File if none. */
juce::File pickedFile(const juce::FileChooser& chooser);

/** Shows a folder in the Finder, Explorer or Files. */
void showFolder(const juce::File& folder);

/** Set by the standalone app on the iPad, where its window has no Options menu: makes the audio settings. */
std::function<std::unique_ptr<juce::Component>()>& audioSettingsFactory();

} // namespace dsg::platform
