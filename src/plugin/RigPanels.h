#pragma once

#include "engine/MidiMapping.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace dsg
{

class PluginProcessor;

/** Shows the right-click MIDI menu for a target: Learn, the current mapping, its mode, Remove. */
void showMidiLearnMenu(PluginProcessor& processor, const MidiTarget& target, juce::Component* anchor);

/** The panel that calibrates an expression pedal's heel and toe (shown from the pedal's MIDI menu). */
std::unique_ptr<juce::Component> createPedalCalibration(PluginProcessor& processor, const MidiMapping& mapping);

/** Asks for a name; calls `onOk` with it. The window lives in `holder` until closed. */
void promptForText(std::unique_ptr<juce::AlertWindow>& holder, const juce::String& title, const juce::String& initial,
                   const juce::String& okText, std::function<void(const juce::String&)> onOk);

/** Calls `onPopup` on right-click (or ctrl-click) instead of passing it to the component. */
class PopupMenuTrigger final : public juce::MouseListener
{
public:
    explicit PopupMenuTrigger(std::function<void()> onPopupToUse) : onPopup(std::move(onPopupToUse)) {}

    void mouseDown(const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
            onPopup();
    }

private:
    std::function<void()> onPopup;
};

/** The preset's number and name glowing on a glass screen, like a floor unit's display. Click for the preset list. */
class PresetDisplay final : public juce::Button
{
public:
    PresetDisplay() : juce::Button({}) {}
    void show(const juce::String& numberText, const juce::String& nameText, bool isModified);
    void paintButton(juce::Graphics& g, bool highlighted, bool down) override;

private:
    juce::String number, title;
    bool modified = false;
};

/** Preset name and list, previous/next, Save. */
class PresetBar final : public juce::Component
{
public:
    explicit PresetBar(PluginProcessor& processor);
    void refresh();
    void resized() override;
    void paint(juce::Graphics& g) override;

private:
    void showPresetMenu();
    void saveAsNew();

    PluginProcessor& processor;
    juce::TextButton previous { "<" }, next { ">" }, save;
    PresetDisplay name;
    std::unique_ptr<juce::AlertWindow> prompt;
};

/** The eight scenes. Click selects; double-click renames; right-click for more. */
class SceneBar final : public juce::Component
{
public:
    explicit SceneBar(PluginProcessor& processor);
    ~SceneBar() override;
    void refresh();
    void resized() override;
    void paintOverChildren(juce::Graphics& g) override;

private:
    class SceneButton;
    void showSceneMenu(int scene);
    void rename(int scene);

    // Dragging a scene to another position.
    void dragScene(int scene, juce::Point<int> positionInBar);
    void dropScene(int scene, juce::Point<int> positionInBar);
    int dropIndexFor(juce::Point<int> positionInBar) const;
    int draggedScene = -1, dropIndex = -1;

    PluginProcessor& processor;
    std::vector<std::unique_ptr<SceneButton>> buttons;
    std::unique_ptr<juce::AlertWindow> prompt;
};

/** MIDI options, learned mappings and Bluetooth pairing (standalone). */
class MidiPanel final : public juce::Component,
                        private juce::ListBoxModel
{
public:
    explicit MidiPanel(PluginProcessor& processor);
    void refresh();
    void resized() override;
    void paint(juce::Graphics& g) override;

private:
    int getNumRows() override;
    void paintListBoxItem(int row, juce::Graphics& g, int width, int height, bool selected) override;
    void listBoxItemClicked(int row, const juce::MouseEvent& e) override;

    PluginProcessor& processor;
    juce::Label title;
    juce::ComboBox programChangeMode, programNumbering;
    juce::ListBox list;
    void showCopyMenu();

    juce::TextButton remove { "Remove" }, pairBluetooth { "Pair Bluetooth MIDI..." }, expressionPedal { "Expression pedal..." },
        copyToPresets { "Copy to presets..." };
    juce::Label hint;
};

/** First use: asks for a distortion amp, a clean amp and a cab. */
class SetupWizard final : public juce::Component
{
public:
    SetupWizard(PluginProcessor& processor, std::function<void()> onClose);
    void refresh();
    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    struct Step
    {
        juce::Label label, status;
        juce::TextButton load { "Choose file..." };
    };

    void choose(int step);

    PluginProcessor& processor;
    std::function<void()> onClose;
    std::array<Step, 3> steps;
    juce::TextButton done { "Done" };
    std::unique_ptr<juce::FileChooser> chooser;
};

} // namespace dsg
