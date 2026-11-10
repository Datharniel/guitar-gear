#pragma once

#include "dsp/Tuner.h"
#include "engine/Engine.h"
#include "engine/MidiMonitor.h"
#include "plugin/RigPanels.h"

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
    static constexpr size_t maxLines = 12;

    void add(const MidiEvent& event, bool programNumbersStartAtOne);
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

/** A rotary knob with its name above and its value below, attached to a parameter. Right-click: MIDI. */
class Knob final : public juce::Component
{
public:
    Knob(PluginProcessor& processor, const char* parameterId, const juce::String& name);
    ~Knob() override;
    void resized() override;

private:
    juce::Slider slider;
    juce::Label label;
    juce::AudioProcessorValueTreeState::SliderAttachment attachment;
    PopupMenuTrigger learnTrigger;
};

/** A toggle attached to a bool parameter. Right-click: MIDI (without toggling). */
class Toggle final : public juce::Component
{
public:
    Toggle(PluginProcessor& processor, const char* parameterId, const juce::String& name);
    void resized() override { button.setBounds(getLocalBounds()); }

private:
    class Button final : public juce::ToggleButton
    {
    public:
        using juce::ToggleButton::ToggleButton;
        std::function<void()> onPopup;

        void mouseDown(const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu())
            {
                if (onPopup)
                    onPopup();
            }
            else
            {
                juce::ToggleButton::mouseDown(e);
            }
        }

        void mouseUp(const juce::MouseEvent& e) override
        {
            if (! e.mods.isPopupMenu())
                juce::ToggleButton::mouseUp(e);
        }
    };

    Button button;
    juce::AudioProcessorValueTreeState::ButtonAttachment attachment;
};

/**
    One row per slot (A-D): select button, file name and status, Load and Clear.
    Files can also be dropped onto a row.
*/
class SlotList final : public juce::Component,
                       public juce::FileDragAndDropTarget
{
public:
    SlotList(PluginProcessor& processor, SlotKind kind, const char* slotParameterId);

    void refresh();
    void resized() override;
    void paint(juce::Graphics& g) override;

    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void fileDragEnter(const juce::StringArray& files, int x, int y) override;
    void fileDragMove(const juce::StringArray& files, int x, int y) override;
    void fileDragExit(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

private:
    struct Row
    {
        juce::TextButton select, load { "Load..." }, clear { "Clear" };
        juce::Label name, detail;
    };

    void choose(int slot);
    void selectSlot(int slot);
    int rowAt(int y) const;
    bool accepts(const juce::File& file) const;

    PluginProcessor& processor;
    SlotKind kind;
    juce::RangedAudioParameter* slotParameter = nullptr;
    std::array<Row, Engine::numSlots> rows;
    std::unique_ptr<juce::FileChooser> chooser;
    int dragRow = -1;
};

/** Note name, octave, cents and a needle, refreshed from the tuner input. */
class TunerDisplay final : public juce::Component
{
public:
    explicit TunerDisplay(PluginProcessor& processor);

    /** Message thread, about 30 times a second. */
    void update(bool tunerOn, float referenceA4);
    void paint(juce::Graphics& g) override;

private:
    PluginProcessor& processor;
    PitchDetector detector;
    double detectorRate = 0.0;
    std::vector<float> window;
    std::deque<float> recent; // last readings, for a steady display
    bool active = false;
    bool hasReading = false;
    TunerReading reading;
    int framesWithoutPitch = 0;
};

/**
    Provisional editor (milestones 2 and 3): presets, scenes, amp and cab slots,
    MIDI. The real interface (themes, pages, pedals) is milestone 6.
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
    juce::AudioProcessorValueTreeState& state;

    // Presets, scenes, MIDI learn
    PresetBar presetBar;
    SceneBar sceneBar;
    juce::TextButton learnBanner;
    std::unique_ptr<SetupWizard> wizard;

    // Input and gate
    juce::ComboBox inputChannelBox;
    juce::AudioProcessorValueTreeState::ComboBoxAttachment inputChannelAttachment;
    Knob inputGain;
    Toggle gateOn;
    Knob gateThreshold, gateRelease, gateHysteresis;
    LevelMeter inputMeter { "In" };

    // Amp
    SlotList ampSlots;
    Knob ampGain, ampBass, ampMiddle, ampTreble, ampLevel;
    Toggle ampNormalise;

    // Cab
    SlotList cabSlots;
    Toggle cabOn;
    Knob cabHighPass, cabLowPass, cabLevel;

    // Output
    Knob outputVolume;
    LevelMeter outputMeter { "Out" };

    // Tuner
    Toggle tunerOn, tunerMute;
    Knob tunerReference;
    TunerDisplay tunerDisplay;

    // MIDI
    MidiPanel midiPanel;
    juce::TextButton clearMidiButton { "Clear" };
    MidiMonitorView midiView;

    int lastStatusVersion = -1;
    juce::uint32 faultVisibleUntil = 0;
    juce::String cpuText { "CPU -" }, limiterText { "Limiter idle" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginEditor)
};

} // namespace dsg
