#pragma once

#include "engine/Pedalboard.h"
#include "plugin/Controls.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>
#include <vector>

namespace dsg
{

class PluginProcessor;

/**
    One pedal on the provisional pedalboard page: its name, an on/off switch
    and its controls. Drag the name bar to move it; right-click it for more.
*/
class PedalCard final : public juce::Component
{
public:
    PedalCard(PluginProcessor& processor, PedalType type);
    ~PedalCard() override;

    PedalType getType() const noexcept { return type; }

    /** Width this pedal needs for its controls. */
    int preferredWidth() const;

    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;

    /** Message thread: refreshes the on/off look. */
    void refresh();

private:
    int columns() const;
    void showMenu();

    PluginProcessor& processor;
    PedalType type;
    Toggle onSwitch;
    std::vector<std::unique_ptr<juce::Component>> controls;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>> choiceAttachments;
    bool isOn = false;
};

/**
    Provisional pedalboard page: tempo and tap, then the pedals before the amp
    and after the cab, each zone a scrolling row. Pedals move by dragging
    (also between zones); "Add pedal" brings back removed ones.
*/
class PedalboardView final : public juce::Component,
                             public juce::DragAndDropContainer
{
public:
    explicit PedalboardView(PluginProcessor& processor);
    ~PedalboardView() override;

    /** Message thread: rebuilds the rows when the layout changed, refreshes switches. */
    void refresh();

    void paint(juce::Graphics& g) override;
    void resized() override;

    void dragOperationStarted(const juce::DragAndDropTarget::SourceDetails&) override;
    void dragOperationEnded(const juce::DragAndDropTarget::SourceDetails&) override;

private:
    class Zone;
    class RemoveTarget;

    void rebuild();
    void showAddMenu();

    /** Left-click taps; right-click opens the MIDI menu (and does not tap). */
    class TapButton final : public juce::TextButton
    {
    public:
        TapButton() : juce::TextButton("Tap") {}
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
                juce::TextButton::mouseDown(e);
            }
        }

        void mouseUp(const juce::MouseEvent& e) override
        {
            if (! e.mods.isPopupMenu())
                juce::TextButton::mouseUp(e);
        }
    };

    PluginProcessor& processor;
    Knob tempo;
    Toggle followHost;
    TapButton tap;
    juce::TextButton addPedal { "Add pedal..." };
    juce::Label hint;
    std::unique_ptr<Zone> pre, post;
    std::unique_ptr<RemoveTarget> removeTarget;
    BoardLayout shownLayout;
    bool built = false;
};

} // namespace dsg
