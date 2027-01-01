#pragma once

#include "plugin/Credits.h"
#include "plugin/ParameterKnob.h"
#include "plugin/RigPanels.h"
#include "plugin/RigWidgets.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace dsg
{

class PluginProcessor;

/** Presets on the left (load, save as new, the folder); MIDI on the right (settings, mappings, monitor). */
class PresetsPage final : public juce::Component,
                          private juce::ListBoxModel
{
public:
    explicit PresetsPage(PluginProcessor& processor);

    void refresh();
    /** Message thread, 30 times a second: the MIDI monitor. */
    void update();

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    int getNumRows() override;
    void paintListBoxItem(int row, juce::Graphics& g, int width, int height, bool selected) override;
    void listBoxItemDoubleClicked(int row, const juce::MouseEvent&) override;
    void loadSelected();

    PluginProcessor& processor;
    juce::ListBox list;
#if JUCE_MAC
    static constexpr const char* folderLabel = "Show in Finder";
#elif JUCE_WINDOWS
    static constexpr const char* folderLabel = "Show in Explorer";
#elif JUCE_IOS
    static constexpr const char* folderLabel = "Show in Files";
#elif JUCE_ANDROID
    static constexpr const char* folderLabel = "Add a file...";
    void addPresetFile();
    std::unique_ptr<juce::FileChooser> chooser;
#else
    static constexpr const char* folderLabel = "Show folder";
#endif
    juce::TextButton load { "Load" }, saveAs { "Save as new..." }, folder { folderLabel };
    MidiPanel midi;
    MidiMonitorView monitor;
    juce::TextButton clearMonitor { "Clear" };
    std::unique_ptr<juce::AlertWindow> prompt;
    juce::String message;
};

/** Appearance, input, tuner, tempo, Bluetooth MIDI (standalone) and credits. */
class SettingsPage final : public juce::Component
{
public:
    SettingsPage(PluginProcessor& processor, const juce::String& theme, float scale);

    std::function<void(const juce::String& theme)> onThemeChange;
    std::function<void(float scale)> onScaleChange;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    PluginProcessor& processor;
    juce::TextButton dark { "Dark" }, light { "Light" };
    juce::ComboBox size, inputChannel;
    juce::TextButton audioSettings { "Audio settings..." }; // the iPad app, instead of the window's size
    juce::AudioProcessorValueTreeState::ComboBoxAttachment inputChannelAttachment;
    juce::ToggleButton calibrate { "Input calibration" }, tunerMute { "Mute while tuning" }, followHost { "Follow host tempo" };
    juce::AudioProcessorValueTreeState::ButtonAttachment calibrateAttachment, tunerMuteAttachment, followHostAttachment;
    ParameterKnob interfaceLevel, tunerReference, tempo;

    /** Tap tempo: click on the beat (from the second tap); right-click to learn a footswitch for it. */
    class TapButton final : public juce::TextButton
    {
    public:
        explicit TapButton(PluginProcessor& p) : juce::TextButton("Tap"), processor(p) {}
        void mouseDown(const juce::MouseEvent& e) override;

    private:
        PluginProcessor& processor;
    };

    TapButton tap { processor };

    /** Metronome on/off: click to switch; right-click to learn a footswitch for it. */
    class MetronomeSwitch final : public juce::ToggleButton
    {
    public:
        explicit MetronomeSwitch(PluginProcessor& p) : juce::ToggleButton("Metronome"), processor(p) {}
        void mouseDown(const juce::MouseEvent& e) override;

    private:
        PluginProcessor& processor;
    };

    /** A jewel LED that flashes on every click (brighter on the accent). */
    class BeatLight final : public juce::Component, private juce::Timer
    {
    public:
        explicit BeatLight(PluginProcessor& p) : processor(p) { startTimerHz(60); }
        void paint(juce::Graphics& g) override;

    private:
        void timerCallback() override;
        PluginProcessor& processor;
        int lastBeat = 0;
        double litUntil = 0.0;
        bool accent = false;
    };

    MetronomeSwitch metronome { processor };
    juce::AudioProcessorValueTreeState::ButtonAttachment metronomeAttachment;
    ParameterKnob metronomeLevel;
    juce::ComboBox metronomeAccent;
    juce::AudioProcessorValueTreeState::ComboBoxAttachment metronomeAccentAttachment;
    BeatLight beatLight { processor };
    juce::TextButton bluetooth { "Pair Bluetooth MIDI..." };

    // About: the author's credit, the licence and the third-party credits (they open in the system browser).
    juce::HyperlinkButton projectLink { credits::projectUrl, juce::URL(credits::projectUrl) };
    juce::HyperlinkButton licenceLink { "Licence (GNU AGPLv3)", juce::URL(credits::licenceUrl) };
    juce::HyperlinkButton thirdPartyLink { "Credits and licences (THIRD_PARTY.md)", juce::URL(credits::thirdPartyUrl) };
    juce::HyperlinkButton tone3000Link { "tone3000.com", juce::URL("https://www.tone3000.com") };
};

} // namespace dsg
