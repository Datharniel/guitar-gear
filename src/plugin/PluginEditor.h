#pragma once

#include "dsp/Tuner.h"
#include "engine/Engine.h"
#include "engine/MidiMonitor.h"
#include "plugin/Controls.h"
#include "plugin/PedalboardView.h"
#include "plugin/RigPanels.h"
#include "plugin/Tone3000Page.h"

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

    /** The row's TONE3000 button: browse for this slot (toneId 0), or find a replacement for a missing tone. */
    std::function<void(SlotKind kind, int slot, int replaceToneId)> onTone3000;

    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void fileDragEnter(const juce::StringArray& files, int x, int y) override;
    void fileDragMove(const juce::StringArray& files, int x, int y) override;
    void fileDragExit(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

private:
    struct Row
    {
        juce::TextButton select, load { "Load..." }, clear { "Clear" }, tone3000 { "T3K" };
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
    Provisional editor (milestones 2 to 5): presets and scenes on top, then
    three pages: Rig (tuner, input, amp and cab slots, output, MIDI), Pedals
    and TONE3000.
    The real interface (themes, pages, pedal visuals) is milestone 6.
*/
class PluginEditor final : public juce::AudioProcessorEditor,
                           private juce::Timer
{
public:
    explicit PluginEditor(PluginProcessor& processorToUse);
    ~PluginEditor() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

    enum class Page
    {
        rig,
        pedals,
        tone3000
    };

    void showPage(Page page);

private:
    void timerCallback() override;
    std::vector<juce::Component*> rigPageComponents();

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

    // Pages
    PedalboardView pedalboardView;
    Tone3000Page tone3000Page;
    juce::TextButton rigPageButton { "Rig" }, pedalsPageButton { "Pedals" }, tone3000PageButton { "TONE3000" };
    Page currentPage = Page::rig;

    int lastStatusVersion = -1;
    juce::uint32 faultVisibleUntil = 0;
    juce::String cpuText { "CPU -" }, limiterText { "Limiter idle" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginEditor)
};

} // namespace dsg
