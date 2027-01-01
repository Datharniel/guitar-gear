#pragma once

#include <juce_audio_devices/juce_audio_devices.h>

namespace dsg
{

/**
    Android only: which audio devices the app plays through. JUCE lists them once, when the app starts; this keeps
    the list up to date and moves to an audio interface as soon as one is plugged in. Message thread only.
*/
class AndroidAudio final
{
public:
    explicit AndroidAudio(juce::AudioDeviceManager& managerToUse) : manager(managerToUse) {}

    /** Call it now and then. True when something was plugged in or out (or at first): the devices were opened again. */
    bool update();

    /** The sound comes out of the built-in speaker and the input is the built-in microphone: an amp would howl. */
    bool wouldFeedBack() const;

    /** After the app was in the background. */
    void reopen() { inputs.clear(); outputs.clear(); }

private:
    void open();
    void growBufferAfterGlitches();

    juce::AudioDeviceManager& manager;
    juce::StringArray inputs, outputs;
    int lastGlitches = 0;
    int calmUpdates = 0;
};

} // namespace dsg
