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

/** A thin vertical peak meter with a peak hold, -60 to 0 dBFS: a ladder of LEDs (pink, amber from -12, red at the top). */
class VerticalMeter final : public juce::Component
{
public:
    void push(float linearPeak);
    void paint(juce::Graphics& g) override;

private:
    float shownDb = -100.0f, heldDb = -100.0f;
    int holdFrames = 0;
};

/** A small dark hardware key with a jewel LED (lit when `lit`); right-click calls onRightClick. */
class HardwareKey final : public juce::Button
{
public:
    explicit HardwareKey(const juce::String& text) : juce::Button(text) {}
    bool lit = false;
    juce::Colour ledColour { 0xffff2e93 };
    std::function<void()> onRightClick;
    void mouseDown(const juce::MouseEvent& e) override;
    void paintButton(juce::Graphics& g, bool highlighted, bool down) override;
};

/**
    The metronome block in the header: a glass screen with the tempo and a dot for every beat of the
    bar (the beat lit as it clicks), a Click key (on/off) and a TAP key; beside them the drum machine's
    Drums key (start/stop) and Fill key (lit while a fill is coming or playing).
    - Change the tempo on the screen: drag up or down (Shift: fine), the mouse wheel, or double-click
      to type it. While the tempo comes from the host, the screen says HOST and follows it.
    - Right-click the screen: level, accent, MIDI Learn. Right-click TAP: MIDI Learn.
*/
class MetronomePanel final : public juce::Component,
                             public juce::SettableTooltipClient
{
public:
    explicit MetronomePanel(PluginProcessor& processor);

    /** Message thread, about 30 times a second. */
    void update();

    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void mouseDoubleClick(const juce::MouseEvent& e) override;
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;

private:
    static constexpr float keysWidth = 150.0f;
    juce::Rectangle<float> screenArea() const;
    void showMenu();
    void setTempo(double bpm);
    double tempoParameter() const;

    PluginProcessor& processor;
    HardwareKey click { "Click" }, tap { "TAP" }, drums { "Drums" }, fill { "Fill" };
    juce::TextEditor typing;
    double dragStartTempo = 120.0;
    bool dragging = false;

    int lastBeat = 0, beatInBar = 0, beatsPerBar = 4;
    juce::uint32 litUntil = 0;
    bool accent = false, on = false, fromHost = false;
    double shownTempo = 0.0;
};

/**
    Always visible: the name, input gain and meter, the input gate, the tuner
    switch and a small screen with the note being played, the metronome, the
    output volume and meter, and CPU and latency.
*/
class HeaderBar final : public juce::Component
{
public:
    explicit HeaderBar(PluginProcessor& processor);
    ~HeaderBar() override;

    /** Message thread, about 30 times a second. */
    void update();

    /** The note finder shared with the big tuner. */
    const TunerReader& getTunerReader() const noexcept { return tunerReader; }

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    /** The rack panel itself (metal, leopard inlay, screws, engraving): everything that never changes. */
    void paintPanel(juce::Graphics& g) const;
    juce::Rectangle<float> statusScreen() const;

    PluginProcessor& processor;
    juce::Image panel; // paintPanel() at the size and pixel scale it was last shown at
    float panelScale = 0.0f;
    juce::String panelTheme;
    ui::LookAndFeel rackLook { ui::Theme::dark() }; // the rack panel is dark in both themes
    ParameterKnob input, gateThreshold, output;
    VerticalMeter inputMeter, outputMeter;
    juce::ToggleButton gate { "Gate" };
    juce::AudioProcessorValueTreeState::ButtonAttachment gateAttachment;
    juce::TextButton tuner { "Tuner" };
    juce::AudioProcessorValueTreeState::ButtonAttachment tunerAttachment;
    TunerReader tunerReader;
    MiniTuner miniTuner { tunerReader };
    MetronomePanel metronome { processor };
    juce::String status;
    bool fault = false;
    juce::uint32 faultUntil = 0;
};

} // namespace dsg
