#include "plugin/AndroidAudio.h"

namespace dsg
{

namespace
{
// The names come from JUCE's Oboe device type: the product, then what it is ("... USB device", "... built-in speaker").
juce::String firstWith(const juce::StringArray& names, std::initializer_list<const char*> kinds)
{
    for (const auto* kind : kinds)
        for (const auto& name : names)
            if (name.endsWithIgnoreCase(kind))
                return name;

    return {};
}

juce::String usbDevice(const juce::StringArray& names)
{
    return firstWith(names, { " USB device", " USB headset", " USB accessory" });
}

constexpr int preferredBlock = 192; // 4 ms: two of a Pixel's own blocks
constexpr int largestAutomaticBlock = 1024;
} // namespace

bool AndroidAudio::update()
{
    std::unique_ptr<juce::AudioIODeviceType> fresh(juce::AudioIODeviceType::createAudioIODeviceType_Oboe());

    if (fresh == nullptr)
        return false;

    const auto nowInputs = fresh->getDeviceNames(true), nowOutputs = fresh->getDeviceNames(false);

    if (nowInputs == inputs && nowOutputs == outputs && manager.getCurrentAudioDevice() != nullptr)
    {
        growBufferAfterGlitches();
        return false;
    }

    if (nowInputs == inputs && nowOutputs == outputs && ++calmUpdates % 4 != 0)
        return false; // it could not be opened: try again now and then

    inputs = nowInputs;
    outputs = nowOutputs;

    // The manager's list is from before: put this one in its place.
    manager.closeAudioDevice();

    for (auto* type : manager.getAvailableDeviceTypes())
    {
        if (type->getTypeName() == fresh->getTypeName())
        {
            manager.removeAudioDeviceType(type);
            break;
        }
    }

    manager.addAudioDeviceType(std::move(fresh));
    open();
    return true;
}

void AndroidAudio::open()
{
    auto setup = manager.getAudioDeviceSetup();
    const auto usbIn = usbDevice(inputs), usbOut = usbDevice(outputs);

    // By name, an interface gives all its inputs; the system's default input is always one channel.
    setup.inputDeviceName = usbIn.isNotEmpty() ? usbIn : inputs[0];
    setup.outputDeviceName = usbOut.isNotEmpty() ? usbOut : outputs[0];
    setup.useDefaultInputChannels = false;
    setup.useDefaultOutputChannels = false;
    setup.inputChannels.clear();
    setup.inputChannels.setRange(0, usbIn.isNotEmpty() ? 2 : 1, true);
    setup.outputChannels.clear();
    setup.outputChannels.setRange(0, 2, true);
    setup.sampleRate = 48000.0;
    setup.bufferSize = preferredBlock;

    if (manager.setAudioDeviceSetup(setup, true).isNotEmpty())
    {
        setup.inputDeviceName = inputs[0]; // the system's own choice, then
        setup.outputDeviceName = outputs[0];
        setup.inputChannels.clear();
        setup.inputChannels.setRange(0, 1, true);
        manager.setAudioDeviceSetup(setup, true);
    }

    lastGlitches = 0;
    calmUpdates = 0;
}

void AndroidAudio::growBufferAfterGlitches()
{
    auto* device = manager.getCurrentAudioDevice();
    const int glitches = device->getXRunCount();

    // The first seconds do not count: models are loading.
    if (++calmUpdates < 8 || glitches < lastGlitches)
    {
        lastGlitches = glitches;
        return;
    }

    if (glitches - lastGlitches >= 3)
    {
        const int now = device->getCurrentBufferSizeSamples();

        for (const int size : device->getAvailableBufferSizes())
        {
            if (size > now && size <= largestAutomaticBlock)
            {
                auto setup = manager.getAudioDeviceSetup();
                setup.bufferSize = size;
                manager.setAudioDeviceSetup(setup, true);
                calmUpdates = 0;
                lastGlitches = 0;
                return;
            }
        }
    }

    lastGlitches = glitches;
}

bool AndroidAudio::wouldFeedBack() const
{
    if (usbDevice(inputs).isNotEmpty())
        return false;

    return usbDevice(outputs).isEmpty()
        && firstWith(outputs, { "wired headset", "wired headphones", "A2DP profile", "BLE headset", "BLE speaker", "hearing aid", "HDMI" }).isEmpty();
}

} // namespace dsg
