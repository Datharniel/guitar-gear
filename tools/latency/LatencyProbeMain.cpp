// Loads an installed VST3 or AU plugin and prints the latency it reports to the
// host at 48 kHz and 128 samples. Used to compare D's Guitar Gear with the
// Archetype Gojira X (notes/ARQUITETURA.md, "Latência").
//
//   dsg_latency_probe "/Library/Audio/Plug-Ins/VST3/Archetype Gojira X.vst3"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_events/juce_events.h>

#include <iostream>

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::cerr << "Usage: dsg_latency_probe <plugin.vst3 | plugin.component> [sampleRate] [blockSize]" << std::endl;
        return 2;
    }

    juce::ScopedJuceInitialiser_GUI juceInit;
    const juce::String path = argv[1];
    const double rate = argc > 2 ? std::atof(argv[2]) : 48000.0;
    const int block = argc > 3 ? std::atoi(argv[3]) : 128;

    juce::AudioPluginFormatManager formats;
    juce::addDefaultFormatsToManager(formats);

    for (auto* format : formats.getFormats())
    {
        if (! format->fileMightContainThisPluginType(path))
            continue;

        juce::OwnedArray<juce::PluginDescription> found;
        format->findAllTypesForFile(found, path);

        for (auto* description : found)
        {
            juce::String error;
            auto instance = formats.createPluginInstance(*description, rate, block, error);

            if (instance == nullptr)
            {
                std::cerr << format->getName() << ": could not load " << description->name << ": " << error << std::endl;
                continue;
            }

            instance->enableAllBuses();
            instance->prepareToPlay(rate, block);
            std::cout << format->getName() << " | " << description->name << " " << description->version << " | "
                      << rate << " Hz, " << block << " samples | reported latency: " << instance->getLatencySamples()
                      << " samples (" << 1000.0 * instance->getLatencySamples() / rate << " ms)" << std::endl;
            instance->releaseResources();
        }
    }

    return 0;
}
