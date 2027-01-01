// Our own standalone application, used instead of JUCE's default one
// (JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP=1). Based on StandaloneFilterApp in
// JUCE 9.0.5, modules/juce_audio_plugin_client/juce_audio_plugin_client_Standalone.cpp.
//
// Differences from JUCE's app:
// - The audio input is never muted at launch: the guitar IS the input.
//   JUCE mutes it by default to avoid feedback with built-in mics.
//   It can still be muted from the Options menu, and JUCE then shows a warning bar.
// - Every MIDI input is opened automatically, including devices that connect later
//   (for example a Bluetooth foot controller).
// - The first launch proposes 48 kHz and 128 samples. Saved settings win afterwards.
// - The title bar has a maximise button, which switches full screen.
// - iPad: the input is muted only while the built-in microphone and speaker would howl together, the
//   system's voice processing is off, the screen stays on, and everything is saved when the app goes to the background.
// - Android: it moves to an audio interface when one is plugged in (AndroidAudio), is muted for the same reason as
//   the iPad, and lets the audio go while it is in the background.
// - Settings live in ~/Library/Application Support/DarkProwler/, a path without
//   an apostrophe, next to the user library.

#include <juce_core/system/juce_TargetPlatform.h>

#if JucePlugin_Build_Standalone && JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP

// Same headers JUCE's own standalone app includes before its window class.
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_gui_extra/juce_gui_extra.h>

#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>

#include "DsgIdentity.h"
#include "engine/SupportFolder.h"

#include "plugin/Platform.h"

#if JUCE_IOS
 #include "plugin/IpadAudioRoute.h"
#elif JUCE_ANDROID
 #include "plugin/AndroidAudio.h"
#endif

namespace dsg
{

class StandaloneApp final : public juce::JUCEApplication
#if DSG_TOUCH_DEVICE
    , private juce::Timer
#endif
{
public:
    StandaloneApp()
    {
        migrateLegacySupportFolder(); // before the audio settings file is read from it

        juce::PropertiesFile::Options options;
        options.applicationName = identity::productName;
        options.filenameSuffix = ".settings";
        options.osxLibrarySubFolder = "Application Support";
        options.folderName = identity::productName;

        appProperties.setStorageParameters(options);
    }

    const juce::String getApplicationName() override { return juce::CharPointer_UTF8(identity::pluginName); }
    const juce::String getApplicationVersion() override { return identity::version; }

    // One audio interface, one app: a second copy would fight over the device.
    bool moreThanOneInstanceAllowed() override { return false; }
    void anotherInstanceStarted(const juce::String&) override {}

    void initialise(const juce::String&) override
    {
        auto* settings = appProperties.getUserSettings();

        // Read by StandalonePluginHolder when it opens the audio device.
        settings->setValue("shouldMuteInput", false);

        juce::AudioDeviceManager::AudioDeviceSetup preferredSetup;
        preferredSetup.sampleRate = 48000.0;
        preferredSetup.bufferSize = 128;

        auto holder = std::make_unique<juce::StandalonePluginHolder>(
            settings,
            false,                                              // the app owns the settings
            juce::String(),                                     // default audio device
            &preferredSetup,                                    // used only when nothing is saved
            juce::Array<juce::StandalonePluginHolder::PluginInOuts>(),
            true);                                              // open every MIDI input automatically

#if DSG_TOUCH_DEVICE
        juce::Desktop::setScreenSaverEnabled(false); // hands are on the guitar, not on the screen
        platform::audioSettingsFactory() = [this]() -> std::unique_ptr<juce::Component>
        {
            if (mainWindow == nullptr)
                return {};

            // Everything else (which interface, how many channels) follows what is plugged in.
            auto selector = std::make_unique<juce::AudioDeviceSelectorComponent>(mainWindow->getDeviceManager(), 0, 2, 0, 2, true, false, true, false);
            selector->setSize(480, 420);
            return selector;
        };
        startTimer(500); // the audio device opens once the microphone is allowed; interfaces come and go
#endif

        if (juce::Desktop::getInstance().getDisplays().displays.isEmpty())
        {
            pluginHolder = std::move(holder); // no screen: keep the audio running without a window
            return;
        }

        mainWindow = std::make_unique<juce::StandaloneFilterWindow>(getApplicationName(),
                                                                    juce::Colour(0xff0b0b0d),
                                                                    std::move(holder));
        mainWindow->setTitleBarButtonsRequired(juce::DocumentWindow::allButtons, false); // maximise = full screen
        mainWindow->setVisible(true);

#if JUCE_ANDROID
        juce::Desktop::getInstance().setKioskModeComponent(mainWindow.get(), false); // the whole screen, without the system's bars
#endif
    }

#if DSG_TOUCH_DEVICE
    /** To the background: the system may end the app there without another word. */
    void suspended() override
    {
        if (mainWindow != nullptr)
        {
            mainWindow->pluginHolder->saveAudioDeviceState();
            mainWindow->pluginHolder->savePluginState();
        }

        appProperties.saveIfNeeded();

#if JUCE_ANDROID
        // Android gives no microphone to an app in the background, so there is nothing to play.
        if (audio != nullptr)
            mainWindow->getDeviceManager().closeAudioDevice();

        inBackground = true;
#endif
    }

#if JUCE_ANDROID
    void resumed() override
    {
        inBackground = false;

        if (audio != nullptr)
            audio->reopen();
    }

    /** Back closes nothing: the app waits where it was, with the Home button. */
    bool backButtonPressed() override { return true; }
#endif
#endif

    void shutdown() override
    {
#if DSG_TOUCH_DEVICE
        stopTimer();
        platform::audioSettingsFactory() = nullptr;
#endif
        pluginHolder = nullptr;
        mainWindow = nullptr;
        appProperties.saveIfNeeded();
    }

    void systemRequestedQuit() override
    {
        if (pluginHolder != nullptr)
            pluginHolder->savePluginState();

        if (mainWindow != nullptr)
            mainWindow->pluginHolder->savePluginState();

        if (juce::ModalComponentManager::getInstance()->cancelAllModalComponents())
        {
            juce::Timer::callAfterDelay(100, []
            {
                if (auto* app = juce::JUCEApplicationBase::getInstance())
                    app->systemRequestedQuit();
            });
        }
        else
        {
            quit();
        }
    }

private:
#if JUCE_IOS
    void timerCallback() override
    {
        if (mainWindow == nullptr)
            return;

        auto* device = mainWindow->getDeviceManager().getCurrentAudioDevice();
        const auto route = ipadAudioRouteId();

        if (device == nullptr || route == lastRoute)
            return;

        // Something was plugged in or out (or the app just started). "Unmute Input" on JUCE's bar still works until the next change.
        lastRoute = route;
        device->setAudioPreprocessingEnabled(false); // no automatic gain or voice processing on a guitar
        mainWindow->pluginHolder->getMuteInputValue().setValue(ipadWouldFeedBack());
    }

    unsigned long lastRoute = 0;
#elif JUCE_ANDROID
    void timerCallback() override
    {
        // JUCE opens the audio once the microphone is allowed, or refused.
        if (mainWindow == nullptr || inBackground || ! juce::RuntimePermissions::isGranted(juce::RuntimePermissions::recordAudio))
            return;

        if (audio == nullptr)
            audio = std::make_unique<AndroidAudio>(mainWindow->getDeviceManager());

        // "Unmute Input" on JUCE's bar still works until something is plugged in or out.
        if (audio->update())
            mainWindow->pluginHolder->getMuteInputValue().setValue(audio->wouldFeedBack());
    }

    std::unique_ptr<AndroidAudio> audio; // uses the window's device manager
    bool inBackground = false;
#endif

    juce::ApplicationProperties appProperties;
    std::unique_ptr<juce::StandaloneFilterWindow> mainWindow;
    std::unique_ptr<juce::StandalonePluginHolder> pluginHolder;
};

} // namespace dsg

// Declared by JUCE's standalone wrapper; declared again here for -Wmissing-prototypes.
// On Android JUCE's Java code finds it by name in the library.
#if JUCE_ANDROID
extern "C" __attribute__((visibility("default"))) juce::JUCEApplicationBase* juce_CreateApplication();
#else
juce::JUCEApplicationBase* juce_CreateApplication();
#endif

juce::JUCEApplicationBase* juce_CreateApplication()
{
    return new dsg::StandaloneApp();
}

#if JUCE_IOS
// JUCE's iOS main() also asks for an app delegate of our own: none, its default one is right.
void* juce_GetIOSCustomDelegateClass();
void* juce_GetIOSCustomDelegateClass() { return nullptr; }
#endif

#endif
