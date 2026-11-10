#include "dsp/SmallBlocks.h"
#include "plugin/Parameters.h"
#include "plugin/PluginProcessor.h"
#include "plugin/Rig.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <cmath>
#include <limits>
#include <vector>

namespace
{

using Layout = juce::AudioProcessor::BusesLayout;

Layout makeLayout(const juce::AudioChannelSet& in, const juce::AudioChannelSet& out)
{
    Layout layout;
    layout.inputBuses.add(in);
    layout.outputBuses.add(out);
    return layout;
}

struct Harness
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    dsg::PluginProcessor processor;

    Harness(const Layout& layout, double sampleRate, int maxBlock)
    {
        // A new instance starts on the starter rig (gate and cab filters on in the Distortion scene).
        // These tests measure the clean path, so every parameter goes back to its default.
        for (auto* parameter : processor.juce::AudioProcessor::getParameters())
            parameter->setValueNotifyingHost(parameter->getDefaultValue());

        REQUIRE(processor.setBusesLayout(layout));
        processor.setRateAndBufferSizeDetails(sampleRate, maxBlock);
        processor.prepareToPlay(sampleRate, maxBlock);
    }

    ~Harness() { processor.releaseResources(); }

    void setInputChannel(dsg::params::InputChannel choice)
    {
        auto* param = processor.getParameters().getParameter(dsg::params::id::inputChannel);
        REQUIRE(param != nullptr);
        param->setValueNotifyingHost(param->convertTo0to1((float) choice));
    }

    int bufferChannels() const
    {
        return juce::jmax(processor.getTotalNumInputChannels(), processor.getTotalNumOutputChannels());
    }
};

// Distinct, deterministic test signals for input 1 and input 2.
float signal1(std::int64_t n, double sampleRate) { return 0.5f * (float) std::sin(2.0 * juce::MathConstants<double>::pi * 110.0 * (double) n / sampleRate); }
float signal2(std::int64_t n, double sampleRate) { return 0.3f * (float) std::sin(2.0 * juce::MathConstants<double>::pi * 41.2 * (double) n / sampleRate); }

/**
    Runs `totalSamples` through the processor in blocks of the given sizes (cycled) and checks every
    output sample. With empty slots the only thing the chain changes is the amp stage's 5 Hz DC
    blocker, so the expected signal goes through one too.
*/
template <typename Expected>
void runAndCheck(Harness& h, double sampleRate, const std::vector<int>& blockSizes, int totalSamples, Expected expected)
{
    juce::MidiBuffer midi;
    std::int64_t position = 0;
    size_t blockIndex = 0;
    const int numOutputs = h.processor.getTotalNumOutputChannels();
    dsg::DcBlocker dcBlocker;
    dcBlocker.prepare(sampleRate);

    while (position < totalSamples)
    {
        const int blockSize = blockSizes[blockIndex++ % blockSizes.size()];
        juce::AudioBuffer<float> buffer(h.bufferChannels(), blockSize);
        buffer.clear();

        for (int i = 0; i < blockSize; ++i)
        {
            buffer.setSample(0, i, signal1(position + i, sampleRate));

            if (h.processor.getTotalNumInputChannels() > 1)
                buffer.setSample(1, i, signal2(position + i, sampleRate));
        }

        h.processor.processBlock(buffer, midi);

        std::vector<float> want((size_t) blockSize);

        for (int i = 0; i < blockSize; ++i)
            want[(size_t) i] = expected(position + i);

        dcBlocker.process(want.data(), blockSize);

        for (int channel = 0; channel < numOutputs; ++channel)
            for (int i = 0; i < blockSize; ++i)
            {
                const float out = buffer.getSample(channel, i);
                REQUIRE(std::isfinite(out));
                REQUIRE(std::abs(out - want[(size_t) i]) < 1.0e-5f);
            }

        position += blockSize;
    }
}

} // namespace

TEST_CASE("With empty slots, input 1 reaches every output unchanged, at every rate and block size", "[processor]")
{
    const double sampleRate = GENERATE(44100.0, 48000.0, 96000.0);
    const int blockSize = GENERATE(16, 128, 4096);

    Harness h(makeLayout(juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo()), sampleRate, blockSize);
    runAndCheck(h, sampleRate, { blockSize }, 3 * blockSize,
                [&](std::int64_t n) { return signal1(n, sampleRate); });
}

TEST_CASE("Variable block sizes, and blocks larger than prepared, keep the signal intact", "[processor]")
{
    constexpr double sampleRate = 48000.0;
    Harness h(makeLayout(juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo()), sampleRate, 1024);
    runAndCheck(h, sampleRate, { 16, 37, 128, 1, 4096, 500, 64, 2048 }, 20000,
                [&](std::int64_t n) { return signal1(n, sampleRate); });
}

TEST_CASE("Input channel choice selects input 2 or the average of both", "[processor]")
{
    constexpr double sampleRate = 48000.0;
    Harness h(makeLayout(juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo()), sampleRate, 256);

    SECTION("Input 2")
    {
        h.setInputChannel(dsg::params::InputChannel::second);
        runAndCheck(h, sampleRate, { 256 }, 1024, [&](std::int64_t n) { return signal2(n, sampleRate); });
    }

    SECTION("Inputs 1+2")
    {
        h.setInputChannel(dsg::params::InputChannel::both);
        runAndCheck(h, sampleRate, { 256 }, 1024,
                    [&](std::int64_t n) { return (signal1(n, sampleRate) + signal2(n, sampleRate)) * 0.5f; });
    }
}

TEST_CASE("Supported bus layouts: mono->mono, mono->stereo, stereo->stereo", "[processor]")
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    dsg::PluginProcessor processor;
    const auto mono = juce::AudioChannelSet::mono();
    const auto stereo = juce::AudioChannelSet::stereo();

    REQUIRE(processor.checkBusesLayoutSupported(makeLayout(mono, mono)));
    REQUIRE(processor.checkBusesLayoutSupported(makeLayout(mono, stereo)));
    REQUIRE(processor.checkBusesLayoutSupported(makeLayout(stereo, stereo)));
    REQUIRE_FALSE(processor.checkBusesLayoutSupported(makeLayout(stereo, mono)));
    REQUIRE_FALSE(processor.checkBusesLayoutSupported(makeLayout(juce::AudioChannelSet::create5point1(), stereo)));
}

TEST_CASE("Mono input reaches both outputs of a mono->stereo layout", "[processor]")
{
    constexpr double sampleRate = 48000.0;
    Harness h(makeLayout(juce::AudioChannelSet::mono(), juce::AudioChannelSet::stereo()), sampleRate, 512);
    REQUIRE(h.processor.getTotalNumInputChannels() == 1);
    REQUIRE(h.processor.getTotalNumOutputChannels() == 2);

    runAndCheck(h, sampleRate, { 512 }, 2048, [&](std::int64_t n) { return signal1(n, sampleRate); });
}

TEST_CASE("Mono->mono layout passes audio", "[processor]")
{
    constexpr double sampleRate = 44100.0;
    Harness h(makeLayout(juce::AudioChannelSet::mono(), juce::AudioChannelSet::mono()), sampleRate, 64);
    runAndCheck(h, sampleRate, { 64, 16, 33 }, 1000, [&](std::int64_t n) { return signal1(n, sampleRate); });
}

TEST_CASE("Silence in gives silence out", "[processor]")
{
    Harness h(makeLayout(juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo()), 48000.0, 128);
    juce::AudioBuffer<float> buffer(2, 128);
    juce::MidiBuffer midi;

    for (int block = 0; block < 10; ++block)
    {
        buffer.clear();
        h.processor.processBlock(buffer, midi);
        REQUIRE(buffer.getMagnitude(0, 128) == 0.0f);
    }
}

TEST_CASE("Invalid input is silenced and reported, then audio recovers", "[processor]")
{
    Harness h(makeLayout(juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo()), 48000.0, 64);
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> buffer(2, 64);

    buffer.clear();
    buffer.setSample(0, 10, std::numeric_limits<float>::quiet_NaN());
    h.processor.processBlock(buffer, midi);

    REQUIRE(buffer.getMagnitude(0, 64) == 0.0f);
    REQUIRE(h.processor.takeOutputFault());
    REQUIRE_FALSE(h.processor.takeOutputFault()); // reported once

    buffer.clear();
    buffer.setSample(0, 0, 0.25f);
    h.processor.processBlock(buffer, midi);
    REQUIRE(std::abs(buffer.getSample(0, 0) - 0.25f) < 1.0e-6f);
    REQUIRE(std::abs(buffer.getSample(1, 0) - 0.25f) < 1.0e-6f);
    REQUIRE_FALSE(h.processor.takeOutputFault());
}

TEST_CASE("Output never exceeds the safety ceiling", "[processor]")
{
    Harness h(makeLayout(juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo()), 48000.0, 32);
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> buffer(2, 32);

    for (int i = 0; i < 32; ++i)
        buffer.setSample(0, i, (i % 2 == 0) ? 8.0f : -8.0f);

    h.processor.processBlock(buffer, midi);
    REQUIRE(buffer.getMagnitude(0, 32) <= 0.8912510f); // safety limiter: -1 dBFS
    REQUIRE(buffer.getMagnitude(1, 0, 32) <= 0.8912510f);
}

TEST_CASE("Every MIDI message reaches the monitor, including repeated CC 0", "[processor][midi]")
{
    Harness h(makeLayout(juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo()), 48000.0, 128);
    juce::AudioBuffer<float> buffer(2, 128);
    buffer.clear();

    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::programChange(1, 3), 0);
    midi.addEvent(juce::MidiMessage::controllerEvent(1, 20, 127), 5);
    midi.addEvent(juce::MidiMessage::controllerEvent(1, 20, 0), 6);
    midi.addEvent(juce::MidiMessage::controllerEvent(1, 24, 0), 50);
    midi.addEvent(juce::MidiMessage::controllerEvent(1, 24, 0), 51);
    midi.addEvent(juce::MidiMessage::noteOn(10, 40, (juce::uint8) 90), 100);

    h.processor.processBlock(buffer, midi);
    REQUIRE(midi.isEmpty()); // the plugin produces no MIDI

    std::vector<dsg::MidiEvent> received;
    h.processor.getMidiMonitorQueue().popAll([&](const dsg::MidiEvent& e) { received.push_back(e); });

    REQUIRE(received.size() == 6);
    REQUIRE(received[0].type == dsg::MidiEvent::Type::programChange);
    REQUIRE(received[0].number == 3);
    REQUIRE(received[1].value == 127);
    REQUIRE(received[2].value == 0);
    REQUIRE(received[3].number == 24);
    REQUIRE(received[4].number == 24);
    REQUIRE(received[4].value == 0);
    REQUIRE(received[5].type == dsg::MidiEvent::Type::noteOn);
    REQUIRE(received[5].channel == 10);
    REQUIRE(received[5].sampleTime == 100);

    // Timestamps keep counting across blocks.
    midi.addEvent(juce::MidiMessage::programChange(1, 4), 7);
    h.processor.processBlock(buffer, midi);
    received.clear();
    h.processor.getMidiMonitorQueue().popAll([&](const dsg::MidiEvent& e) { received.push_back(e); });
    REQUIRE(received.size() == 1);
    REQUIRE(received[0].sampleTime == 128 + 7);
}

TEST_CASE("The plugin reports zero latency when no pedal with latency is in use, and the reverb's tail", "[processor]")
{
    Harness h(makeLayout(juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo()), 48000.0, 128);
    h.processor.getRig().loadPreset(dsg::Preset {}, {}); // a new preset: no pedals
    h.processor.updateFromEngine();
    REQUIRE(h.processor.getLatencySamples() == 0);
    REQUIRE(h.processor.getTailLengthSeconds() == 0.0);

    h.processor.getRig().loadPreset(dsg::Preset::starterRig(), {}); // its board has the reverb
    REQUIRE(h.processor.getTailLengthSeconds() > 10.0);
}

TEST_CASE("State saves and restores the input channel", "[processor][state]")
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    juce::MemoryBlock saved;

    {
        dsg::PluginProcessor source;
        auto* param = source.getParameters().getParameter(dsg::params::id::inputChannel);
        param->setValueNotifyingHost(param->convertTo0to1((float) dsg::params::InputChannel::both));
        source.getStateInformation(saved);
    }

    dsg::PluginProcessor restored;
    restored.setStateInformation(saved.getData(), (int) saved.getSize());

    auto* param = dynamic_cast<juce::AudioParameterChoice*>(
        restored.getParameters().getParameter(dsg::params::id::inputChannel));
    REQUIRE(param != nullptr);
    REQUIRE(param->getIndex() == (int) dsg::params::InputChannel::both);

    // The saved state carries its version number.
    const auto xml = juce::AudioProcessor::getXmlFromBinary(saved.getData(), (int) saved.getSize());
    REQUIRE(xml != nullptr);
    REQUIRE(xml->getIntAttribute("stateVersion") == dsg::PluginProcessor::stateVersion);
}

TEST_CASE("Unreadable or foreign state is ignored without crashing", "[processor][state]")
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    dsg::PluginProcessor processor;

    const char garbage[] = "this is not a plugin state";
    processor.setStateInformation(garbage, (int) sizeof(garbage));

    juce::MemoryBlock foreign;
    juce::AudioProcessor::copyXmlToBinary(juce::XmlElement("SomeOtherPlugin"), foreign);
    processor.setStateInformation(foreign.getData(), (int) foreign.getSize());

    processor.setStateInformation(nullptr, 0);

    auto* param = dynamic_cast<juce::AudioParameterChoice*>(
        processor.getParameters().getParameter(dsg::params::id::inputChannel));
    REQUIRE(param->getIndex() == (int) dsg::params::InputChannel::first);
}

TEST_CASE("The editor opens and closes without the host", "[processor][ui]")
{
    Harness h(makeLayout(juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo()), 48000.0, 128);
    std::unique_ptr<juce::AudioProcessorEditor> editor(h.processor.createEditorAndMakeActive());
    REQUIRE(editor != nullptr);
    REQUIRE(editor->getWidth() > 0);
    // Deleting the editor tells the processor itself (AudioProcessorEditor destructor).
}
