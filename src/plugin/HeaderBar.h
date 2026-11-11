#pragma once

#include "plugin/ParameterKnob.h"
#include "plugin/RigPanels.h"
#include "plugin/TunerViews.h"
#include "ui/LookAndFeel.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

namespace dsg
{

class PluginProcessor;

/** A thin vertical peak meter with a peak hold, -60 to 0 dBFS. */
class VerticalMeter final : public juce::Component
{
public:
    void push(float linearPeak);
    void paint(juce::Graphics& g) override;

private:
    float shownDb = -100.0f, heldDb = -100.0f;
    int holdFrames = 0;
};

/**
    The metronome under the Tuner button: a light that flashes on every click and the tempo.
    Click: on or off. Right-click: level, accent, MIDI Learn.
*/
class MetronomeButton final : public juce::Component,
                              public juce::SettableTooltipClient
{
public:
    explicit MetronomeButton(PluginProcessor& processor);

    /** Message thread, about 30 times a second. */
    void update();

    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;

private:
    void showMenu();

    PluginProcessor& processor;
    int lastBeat = 0;
    juce::uint32 litUntil = 0;
    bool accent = false, wasOn = false;
    int shownBpm = 0;
};

/**
    Always visible: the name, input gain and meter, the input gate, the tuner
    switch, the metronome and a small screen with the note being played, the preset bar, the
    output volume and meter, and CPU and latency.
*/
class HeaderBar final : public juce::Component
{
public:
    explicit HeaderBar(PluginProcessor& processor);
    ~HeaderBar() override;

    /** Message thread, about 30 times a second. */
    void update();
    void refreshPresets() { presets.refresh(); }

    /** The note finder shared with the big tuner. */
    const TunerReader& getTunerReader() const noexcept { return tunerReader; }

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    PluginProcessor& processor;
    ui::LookAndFeel rackLook { ui::Theme::dark() }; // the rack panel is dark in both themes
    ParameterKnob input, gateThreshold, output;
    VerticalMeter inputMeter, outputMeter;
    juce::ToggleButton gate { "Gate" };
    juce::AudioProcessorValueTreeState::ButtonAttachment gateAttachment;
    juce::TextButton tuner { "Tuner" };
    juce::AudioProcessorValueTreeState::ButtonAttachment tunerAttachment;
    TunerReader tunerReader;
    MiniTuner miniTuner { tunerReader };
    MetronomeButton metronome { processor };
    PresetBar presets;
    juce::String status;
    bool fault = false;
    juce::uint32 faultUntil = 0;
};

} // namespace dsg
