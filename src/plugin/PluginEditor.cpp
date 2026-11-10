#include "plugin/PluginEditor.h"

#include "DsgIdentity.h"
#include "plugin/Parameters.h"
#include "plugin/PluginProcessor.h"

namespace dsg
{

namespace
{
// Provisional colours, close to the dark theme in PLANO.md. Milestone 6 moves
// every colour into the LookAndFeel.
namespace colours
{
const juce::Colour background { 0xff0b0b0d };
const juce::Colour surface { 0xff17171b };
const juce::Colour accent { 0xffff2e93 };
const juce::Colour text { 0xffffffff };
const juce::Colour dimText { 0xffb4b4bc };
const juce::Colour meterGreen { 0xff2ee59d };
const juce::Colour meterAmber { 0xffffc23d };
const juce::Colour meterRed { 0xffff4d4d };
} // namespace colours

constexpr int editorWidth = 760;
constexpr int editorHeight = 480;
constexpr int refreshRateHz = 30;

juce::Font uiFont(float height, int style = juce::Font::plain)
{
    return juce::Font(juce::FontOptions(height, style));
}

juce::Font monoFont(float height)
{
    return juce::Font(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), height, juce::Font::plain));
}

float gainToDb(float gain)
{
    return juce::Decibels::gainToDecibels(gain, -100.0f);
}
} // namespace

//==============================================================================
LevelMeter::LevelMeter(juce::String labelText)
    : label(std::move(labelText))
{
}

void LevelMeter::pushPeak(float linearPeak)
{
    const float peakDb = gainToDb(linearPeak);

    // Instant attack, about 20 dB per second release at 30 Hz.
    displayedDb = juce::jmax(peakDb, displayedDb - 0.7f);

    if (peakDb >= heldDb)
    {
        heldDb = peakDb;
        holdFrames = refreshRateHz; // hold the peak marker for one second
    }
    else if (--holdFrames <= 0)
    {
        heldDb = displayedDb;
    }

    repaint();
}

void LevelMeter::paint(juce::Graphics& g)
{
    constexpr float minDb = -60.0f;
    auto area = getLocalBounds().toFloat();

    g.setColour(colours::dimText);
    g.setFont(uiFont(13.0f));
    g.drawText(label, area.removeFromLeft(56.0f), juce::Justification::centredLeft);

    const auto valueText = displayedDb <= minDb ? juce::String("-inf") : juce::String(displayedDb, 1);
    g.drawText(valueText + " dB", area.removeFromRight(72.0f), juce::Justification::centredRight);

    auto bar = area.reduced(4.0f, 6.0f);
    g.setColour(colours::surface);
    g.fillRoundedRectangle(bar, 3.0f);

    const auto proportion = [](float db) { return juce::jlimit(0.0f, 1.0f, (db - minDb) / -minDb); };
    const float level = proportion(displayedDb);
    const auto colour = displayedDb > -1.0f ? colours::meterRed
                      : displayedDb > -12.0f ? colours::meterAmber
                                             : colours::meterGreen;

    g.setColour(colour);
    g.fillRoundedRectangle(bar.withWidth(bar.getWidth() * level), 3.0f);

    if (heldDb > minDb)
    {
        g.setColour(colours::text);
        const float x = bar.getX() + bar.getWidth() * proportion(heldDb);
        g.fillRect(juce::Rectangle<float>(x - 1.0f, bar.getY(), 2.0f, bar.getHeight()));
    }
}

//==============================================================================
void MidiMonitorView::add(const MidiEvent& event)
{
    // Program Change numbers start at 0 (option to start at 1 comes in milestone 3).
    lines.push_front({ juce::Time::getCurrentTime().formatted("%H:%M:%S"), event.describe(false) });

    while (lines.size() > maxLines)
        lines.pop_back();

    repaint();
}

void MidiMonitorView::clear()
{
    lines.clear();
    repaint();
}

void MidiMonitorView::setDroppedCount(std::uint32_t count)
{
    if (count != dropped)
    {
        dropped = count;
        repaint();
    }
}

void MidiMonitorView::paint(juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat();

    g.setColour(colours::surface);
    g.fillRoundedRectangle(area, 6.0f);

    auto content = getLocalBounds().reduced(12, 10);

    if (lines.empty())
    {
        g.setColour(colours::dimText);
        g.setFont(uiFont(14.0f));
        g.drawFittedText("No MIDI received yet.\nPress a footswitch or move a controller.",
                         content, juce::Justification::centred, 2);
        return;
    }

    g.setFont(monoFont(13.0f));
    constexpr int lineHeight = 19;

    for (const auto& line : lines)
    {
        if (content.getHeight() < lineHeight)
            break;

        auto row = content.removeFromTop(lineHeight);
        g.setColour(colours::dimText);
        g.drawText(line.time, row.removeFromLeft(76), juce::Justification::centredLeft);
        g.setColour(colours::text);
        g.drawText(line.text, row, juce::Justification::centredLeft);
    }

    if (dropped > 0)
    {
        g.setColour(colours::meterAmber);
        g.setFont(uiFont(12.0f));
        g.drawText(juce::String(dropped) + " messages dropped (too many at once)",
                   getLocalBounds().reduced(12, 6), juce::Justification::bottomRight);
    }
}

//==============================================================================
PluginEditor::PluginEditor(PluginProcessor& processorToUse)
    : AudioProcessorEditor(processorToUse),
      pluginProcessor(processorToUse)
{
    inputLabel.setText("Guitar input", juce::dontSendNotification);
    inputLabel.setFont(uiFont(14.0f));
    inputLabel.setColour(juce::Label::textColourId, colours::dimText);
    addAndMakeVisible(inputLabel);

    // Items must exist before the attachment connects the parameter.
    if (auto* choice = dynamic_cast<juce::AudioParameterChoice*>(
            pluginProcessor.getParameters().getParameter(params::id::inputChannel)))
        inputChannelBox.addItemList(choice->choices, 1);

    inputChannelAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        pluginProcessor.getParameters(), params::id::inputChannel, inputChannelBox);
    addAndMakeVisible(inputChannelBox);

    addAndMakeVisible(inputMeter);
    addAndMakeVisible(outputMeter);

    midiTitle.setText("MIDI monitor", juce::dontSendNotification);
    midiTitle.setFont(uiFont(15.0f, juce::Font::bold));
    midiTitle.setColour(juce::Label::textColourId, colours::text);
    addAndMakeVisible(midiTitle);

    clearMidiButton.onClick = [this] { midiView.clear(); };
    addAndMakeVisible(clearMidiButton);
    addAndMakeVisible(midiView);

    setSize(editorWidth, editorHeight);
    startTimerHz(refreshRateHz);
}

PluginEditor::~PluginEditor()
{
    stopTimer();
}

void PluginEditor::timerCallback()
{
    inputMeter.pushPeak(pluginProcessor.takeInputPeak());
    outputMeter.pushPeak(pluginProcessor.takeOutputPeak());

    pluginProcessor.getMidiMonitorQueue().popAll([this](const MidiEvent& event) { midiView.add(event); });
    midiView.setDroppedCount(pluginProcessor.getMidiMonitorQueue().getDroppedCount());

    if (pluginProcessor.takeOutputFault())
    {
        faultVisibleUntil = juce::Time::getMillisecondCounter() + 3000;
        repaint();
    }
    else if (faultVisibleUntil != 0 && juce::Time::getMillisecondCounter() > faultVisibleUntil)
    {
        faultVisibleUntil = 0;
        repaint();
    }
}

void PluginEditor::paint(juce::Graphics& g)
{
    g.fillAll(colours::background);

    auto header = getLocalBounds().removeFromTop(64).reduced(24, 0);
    g.setColour(colours::accent);
    g.setFont(uiFont(26.0f, juce::Font::bold));
    g.drawText(juce::CharPointer_UTF8(identity::pluginName), header, juce::Justification::centredLeft);

    g.setColour(colours::dimText);
    g.setFont(uiFont(13.0f));
    g.drawText(juce::String("v") + identity::version + "  |  milestone 1: clean pass-through",
               header, juce::Justification::centredRight);

    g.setColour(colours::accent.withAlpha(0.6f));
    g.fillRect(24, 64, getWidth() - 48, 2);

    // Engine info, left column under the meters.
    auto info = juce::Rectangle<int>(24, 250, 330, 90);
    g.setColour(colours::dimText);
    g.setFont(uiFont(13.0f));

    const auto sampleRate = pluginProcessor.getSampleRate();
    const auto rateText = sampleRate > 0.0 ? juce::String(sampleRate / 1000.0, 1) + " kHz" : juce::String("not running");
    g.drawText("Sample rate: " + rateText, info.removeFromTop(22), juce::Justification::centredLeft);
    g.drawText("Block size: " + juce::String(pluginProcessor.getBlockSize()) + " samples", info.removeFromTop(22),
               juce::Justification::centredLeft);
    g.drawText("Latency added: " + juce::String(pluginProcessor.getLatencySamples()) + " samples", info.removeFromTop(22),
               juce::Justification::centredLeft);

    if (faultVisibleUntil != 0)
    {
        auto banner = getLocalBounds().removeFromBottom(40).reduced(24, 6);
        g.setColour(colours::meterRed);
        g.fillRoundedRectangle(banner.toFloat(), 5.0f);
        g.setColour(colours::text);
        g.setFont(uiFont(14.0f, juce::Font::bold));
        g.drawText("Output muted: the signal contained invalid values (NaN). Please report this.",
                   banner, juce::Justification::centred);
    }
}

void PluginEditor::resized()
{
    auto left = juce::Rectangle<int>(24, 88, 330, 150);
    inputLabel.setBounds(left.removeFromTop(24));
    inputChannelBox.setBounds(left.removeFromTop(30).withWidth(200));
    left.removeFromTop(16);
    inputMeter.setBounds(left.removeFromTop(32));
    left.removeFromTop(6);
    outputMeter.setBounds(left.removeFromTop(32));

    auto right = juce::Rectangle<int>(380, 84, getWidth() - 404, getHeight() - 140);
    auto titleRow = right.removeFromTop(32);
    clearMidiButton.setBounds(titleRow.removeFromRight(70).reduced(0, 3));
    midiTitle.setBounds(titleRow);
    right.removeFromTop(6);
    midiView.setBounds(right);
}

} // namespace dsg
