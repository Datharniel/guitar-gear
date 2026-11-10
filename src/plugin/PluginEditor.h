#pragma once

#include "engine/MidiMonitor.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <deque>

namespace dsg
{

class PluginProcessor;

/** Horizontal peak meter, -60 dBFS to 0 dBFS. */
class LevelMeter final : public juce::Component
{
public:
    explicit LevelMeter(juce::String labelText);

    /** Message thread. Linear peak since the last update. */
    void pushPeak(float linearPeak);

    void paint(juce::Graphics& g) override;

private:
    juce::String label;
    float displayedDb = -100.0f;
    float heldDb = -100.0f;
    int holdFrames = 0;
};

/** Shows the most recent MIDI messages, newest at the top. */
class MidiMonitorView final : public juce::Component
{
public:
    static constexpr size_t maxLines = 18;

    void add(const MidiEvent& event);
    void clear();
    void setDroppedCount(std::uint32_t count);

    void paint(juce::Graphics& g) override;

private:
    struct Line
    {
        juce::String time;
        juce::String text;
    };

    std::deque<Line> lines;
    std::uint32_t dropped = 0;
};

/**
    Provisional editor for milestone 1. The real interface (themes, pages,
    pedals) is built in milestone 6.
*/
class PluginEditor final : public juce::AudioProcessorEditor,
                           private juce::Timer
{
public:
    explicit PluginEditor(PluginProcessor& processorToUse);
    ~PluginEditor() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void timerCallback() override;

    PluginProcessor& pluginProcessor;

    juce::Label inputLabel;
    juce::ComboBox inputChannelBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> inputChannelAttachment;

    LevelMeter inputMeter { "Input" };
    LevelMeter outputMeter { "Output" };

    juce::Label midiTitle;
    juce::TextButton clearMidiButton { "Clear" };
    MidiMonitorView midiView;

    juce::uint32 faultVisibleUntil = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginEditor)
};

} // namespace dsg
