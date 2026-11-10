#include "plugin/PluginProcessor.h"

#include "DsgIdentity.h"
#include "plugin/Parameters.h"
#include "plugin/PluginEditor.h"

namespace dsg
{

namespace
{
const juce::Identifier stateVersionProperty { "stateVersion" };
} // namespace

PluginProcessor::PluginProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      parameters(*this, nullptr, "DsGuitarGear", params::createLayout())
{
    inputChannel = dynamic_cast<juce::AudioParameterChoice*>(parameters.getParameter(params::id::inputChannel));
    jassert(inputChannel != nullptr);
}

const juce::String PluginProcessor::getName() const
{
    return juce::CharPointer_UTF8(identity::pluginName);
}

//==============================================================================
void PluginProcessor::prepareToPlay(double, int)
{
    // Everything the audio thread needs is allocated here (nothing yet in milestone 1).
    samplePosition = 0;
    setLatencySamples(0);
}

void PluginProcessor::releaseResources()
{
}

bool PluginProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto mono = juce::AudioChannelSet::mono();
    const auto stereo = juce::AudioChannelSet::stereo();
    const auto in = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();

    if (in != mono && in != stereo)
        return false;

    if (out != mono && out != stereo)
        return false;

    // Supported: mono -> mono, mono -> stereo, stereo -> stereo.
    return ! (in == stereo && out == mono);
}

//==============================================================================
void PluginProcessor::storePeak(std::atomic<float>& target, float blockPeak) noexcept
{
    // Keep the highest value until the UI takes it. A lost update only affects a meter.
    if (blockPeak > target.load(std::memory_order_relaxed))
        target.store(blockPeak, std::memory_order_relaxed);
}

void PluginProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    const int numInputs = getTotalNumInputChannels();
    const int numOutputs = getTotalNumOutputChannels();

    // MIDI: everything goes to the monitor. Nothing is passed on (no MIDI output).
    for (const auto metadata : midi)
        midiMonitor.push(MidiEvent::fromMessage(metadata.getMessage(), samplePosition + metadata.samplePosition));

    midi.clear();
    samplePosition += numSamples;

    if (numSamples == 0 || numOutputs == 0)
        return;

    // Input: the chosen channel becomes the mono guitar signal in channel 0.
    float* guitar = buffer.getWritePointer(0);

    if (numInputs == 0)
    {
        buffer.clear();
    }
    else if (numInputs >= 2)
    {
        switch ((params::InputChannel) inputChannel->getIndex())
        {
            case params::InputChannel::first:
                break;

            case params::InputChannel::second:
                buffer.copyFrom(0, 0, buffer, 1, 0, numSamples);
                break;

            case params::InputChannel::both:
                buffer.addFrom(0, 0, buffer, 1, 0, numSamples);
                buffer.applyGain(0, 0, numSamples, 0.5f);
                break;
        }
    }

    storePeak(inputPeak, buffer.getMagnitude(0, 0, numSamples));

    // The signal chain (gate, pedals, amp, cab...) goes here from milestone 2.

    if (outputGuard.process(guitar, numSamples))
        outputFault.store(true, std::memory_order_relaxed);

    // Mono guitar to every output channel.
    for (int channel = 1; channel < buffer.getNumChannels(); ++channel)
    {
        if (channel < numOutputs)
            buffer.copyFrom(channel, 0, buffer, 0, 0, numSamples);
        else
            buffer.clear(channel, 0, numSamples);
    }

    storePeak(outputPeak, buffer.getMagnitude(0, 0, numSamples));
}

//==============================================================================
juce::AudioProcessorEditor* PluginProcessor::createEditor()
{
    return new PluginEditor(*this);
}

void PluginProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = parameters.copyState();
    state.setProperty(stateVersionProperty, stateVersion, nullptr);

    if (const auto xml = state.createXml())
        copyXmlToBinary(*xml, destData);
}

void PluginProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    // A state we cannot read is never fatal: keep the current settings.
    const auto xml = getXmlFromBinary(data, sizeInBytes);

    if (xml == nullptr || ! xml->hasTagName(parameters.state.getType()))
        return;

    auto state = juce::ValueTree::fromXml(*xml);

    // Parameters missing from an older state keep their current values,
    // because replaceState only touches the parameters it finds.
    parameters.replaceState(state);
}

} // namespace dsg

//==============================================================================
// Called by every plugin wrapper (VST3, AU, Standalone) to create the processor.
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new dsg::PluginProcessor();
}
