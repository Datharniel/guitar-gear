#include "plugin/PluginProcessor.h"

#include "DsgIdentity.h"
#include "plugin/Parameters.h"
#include "plugin/PluginEditor.h"

#include <algorithm>
#include <cmath>

namespace dsg
{

namespace
{
const juce::Identifier stateVersionProperty { "stateVersion" };
constexpr int engineUpdateHz = 20;
} // namespace

PluginProcessor::PluginProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      parameters(*this, nullptr, "DsGuitarGear", params::createLayout())
{
    const auto raw = [this](const char* id)
    {
        auto* value = parameters.getRawParameterValue(id);
        jassert(value != nullptr);
        return value;
    };

    p.inputChannel = raw(params::id::inputChannel);
    p.inputGain = raw(params::id::inputGain);
    p.calibrationOn = raw(params::id::calibrationOn);
    p.calibrationInputDbu = raw(params::id::calibrationInputDbu);
    p.gateOn = raw(params::id::gateOn);
    p.gateThreshold = raw(params::id::gateThreshold);
    p.gateRelease = raw(params::id::gateRelease);
    p.gateHysteresis = raw(params::id::gateHysteresis);
    p.ampSlot = raw(params::id::ampSlot);
    p.ampGain = raw(params::id::ampGain);
    p.ampBass = raw(params::id::ampBass);
    p.ampMiddle = raw(params::id::ampMiddle);
    p.ampTreble = raw(params::id::ampTreble);
    p.ampLevel = raw(params::id::ampLevel);
    p.ampNormalise = raw(params::id::ampNormalise);
    p.cabSlot = raw(params::id::cabSlot);
    p.cabOn = raw(params::id::cabOn);
    p.cabHighPass = raw(params::id::cabHighPass);
    p.cabLowPass = raw(params::id::cabLowPass);
    p.cabLevel = raw(params::id::cabLevel);
    p.outputVolume = raw(params::id::outputVolume);
    p.tunerOn = raw(params::id::tunerOn);
    p.tunerMute = raw(params::id::tunerMute);

    // NAM registers its architectures at static-initialisation time; if linking dropped
    // them, every capture would fail to load. Catch that build problem early.
    jassert(namArchitecturesRegistered());

    startTimerHz(engineUpdateHz);
}

PluginProcessor::~PluginProcessor()
{
    stopTimer();
}

const juce::String PluginProcessor::getName() const
{
    return juce::CharPointer_UTF8(identity::pluginName);
}

//==============================================================================
void PluginProcessor::prepareToPlay(double sampleRate, int maximumExpectedSamplesPerBlock)
{
    // Everything the audio thread needs is allocated here.
    preparedBlockSize = juce::jmax(16, maximumExpectedSamplesPerBlock);
    engine.prepare(sampleRate, preparedBlockSize);
    limiter.prepare(sampleRate);
    loadMeasurer.reset(sampleRate, preparedBlockSize);
    samplePosition = 0;
    setLatencySamples(engine.getLatencySamples());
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
Engine::Settings PluginProcessor::readSettings() const noexcept
{
    const auto on = [](const std::atomic<float>* value) { return value->load(std::memory_order_relaxed) > 0.5f; };
    const auto get = [](const std::atomic<float>* value) { return value->load(std::memory_order_relaxed); };

    Engine::Settings s;
    s.inputGainDb = get(p.inputGain);

    s.gate.enabled = on(p.gateOn);
    s.gate.thresholdDb = get(p.gateThreshold);
    s.gate.releaseMs = get(p.gateRelease);
    s.gate.hysteresisDb = get(p.gateHysteresis);

    s.amp.activeSlot = juce::roundToInt(get(p.ampSlot));
    s.amp.gainDb = get(p.ampGain);
    s.amp.bass = get(p.ampBass);
    s.amp.middle = get(p.ampMiddle);
    s.amp.treble = get(p.ampTreble);
    s.amp.levelDb = get(p.ampLevel);
    s.amp.normalise = on(p.ampNormalise);
    s.amp.calibrate = on(p.calibrationOn);
    s.amp.interfaceInputDbu = get(p.calibrationInputDbu);

    s.cab.activeSlot = juce::roundToInt(get(p.cabSlot));
    s.cab.enabled = on(p.cabOn);
    s.cab.highPassHz = get(p.cabHighPass);
    s.cab.lowPassHz = get(p.cabLowPass);
    s.cab.levelDb = get(p.cabLevel);

    s.outputVolumeDb = get(p.outputVolume);
    s.muted = on(p.tunerOn) && on(p.tunerMute);
    return s;
}

void PluginProcessor::storePeak(std::atomic<float>& target, float blockPeak) noexcept
{
    // Keep the highest value until the UI takes it. A lost update only affects a meter.
    if (blockPeak > target.load(std::memory_order_relaxed))
        target.store(blockPeak, std::memory_order_relaxed);
}

void PluginProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const juce::AudioProcessLoadMeasurer::ScopedTimer cpuTimer(loadMeasurer, buffer.getNumSamples());

    const int numSamples = buffer.getNumSamples();
    const int numInputs = getTotalNumInputChannels();
    const int numOutputs = getTotalNumOutputChannels();

    // MIDI: everything goes to the monitor. Nothing is passed on (no MIDI output).
    for (const auto metadata : midi)
        midiMonitor.push(MidiEvent::fromMessage(metadata.getMessage(), samplePosition + metadata.samplePosition));

    midi.clear();
    samplePosition += numSamples;

    if (numSamples == 0 || numOutputs == 0 || preparedBlockSize == 0)
    {
        buffer.clear();
        return;
    }

    // Input: the chosen channel becomes the mono guitar signal in channel 0.
    if (numInputs == 0)
    {
        buffer.clear();
    }
    else if (numInputs >= 2)
    {
        switch ((params::InputChannel) juce::roundToInt(p.inputChannel->load(std::memory_order_relaxed)))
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

    float* guitar = buffer.getWritePointer(0);

    // Invalid input (NaN or infinity from the host) would poison every filter: silence it.
    if (! std::all_of(guitar, guitar + numSamples, [](float s) { return std::isfinite(s); }))
    {
        std::fill(guitar, guitar + numSamples, 0.0f);
        outputFault.store(true, std::memory_order_relaxed);
    }

    storePeak(inputPeak, buffer.getMagnitude(0, 0, numSamples));

    // The mono chain, in chunks no larger than prepared (hosts may send bigger blocks).
    const auto settings = readSettings();

    for (int offset = 0; offset < numSamples; offset += preparedBlockSize)
        engine.process(guitar + offset, juce::jmin(preparedBlockSize, numSamples - offset), settings);

    // Mono guitar to every output channel (stereo pedals arrive in milestone 4).
    for (int channel = 1; channel < buffer.getNumChannels(); ++channel)
    {
        if (channel < numOutputs)
            buffer.copyFrom(channel, 0, buffer, 0, 0, numSamples);
        else
            buffer.clear(channel, 0, numSamples);
    }

    limiter.process(buffer.getArrayOfWritePointers(), numOutputs, numSamples);
    limiterReduction.store(limiter.getGainReductionDb(), std::memory_order_relaxed);

    bool fault = false;

    for (int channel = 0; channel < numOutputs; ++channel)
        fault = outputGuard.process(buffer.getWritePointer(channel), numSamples) || fault;

    if (fault)
    {
        // A stage produced invalid audio: silence the block and restart the filters.
        buffer.clear();
        engine.resetAfterFault();
        outputFault.store(true, std::memory_order_relaxed);
    }

    storePeak(outputPeak, buffer.getMagnitude(0, 0, numSamples));
}

//==============================================================================
void PluginProcessor::updateFromEngine()
{
    if (engine.update())
        slotStatusVersion.fetch_add(1, std::memory_order_relaxed);

    const int latency = engine.getLatencySamples();

    if (latency != getLatencySamples())
        setLatencySamples(latency);
}

juce::AudioProcessorEditor* PluginProcessor::createEditor()
{
    return new PluginEditor(*this);
}

void PluginProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = parameters.copyState();
    state.setProperty(stateVersionProperty, stateVersion, nullptr);

    state.removeChild(state.getChildWithName(Engine::slotsTreeType), nullptr);
    state.appendChild(engine.saveSlots(), nullptr);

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

    // Version 1 states have no slots; restoring an empty list clears them, as it should.
    const auto slots = state.getChildWithName(Engine::slotsTreeType);
    state.removeChild(slots, nullptr);

    // Parameters missing from an older state keep their current values,
    // because replaceState only touches the parameters it finds.
    parameters.replaceState(state);
    engine.restoreSlots(slots.isValid() ? slots : juce::ValueTree(Engine::slotsTreeType));
    slotStatusVersion.fetch_add(1, std::memory_order_relaxed);
}

} // namespace dsg

//==============================================================================
// Called by every plugin wrapper (VST3, AU, Standalone) to create the processor.
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new dsg::PluginProcessor();
}
