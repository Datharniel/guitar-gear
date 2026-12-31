#pragma once

#include "engine/GearLook.h"
#include "plugin/RigWidgets.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <vector>

namespace dsg
{

class PluginProcessor;

/**
    Drawn hardware with controls bound to parameters (the amp head, the cab's
    control box). The same handling as the pedals:
    - knobs: drag up or down (Shift for fine steps), double-click for the default;
      the value shows while you drag;
    - switches: click to flip; buttons of a choice (the A-D channels): click to pick;
    - right-click a control: MIDI Learn for its parameter.

    The hardware also shows the slot it plays (an amp capture, a cab's impulse response) on a glass
    screen: click the screen, or right-click the gear itself, for the slot's menu (load a file, find one
    on TONE3000, clear, and what the gear looks like: GearLookMenu.h). A file dropped on the hardware
    goes into the selected slot.
*/
class HardwarePanel : public juce::Component,
                      public juce::TooltipClient,
                      public juce::FileDragAndDropTarget
{
public:
    explicit HardwarePanel(PluginProcessor& processor);

    /** Message thread: repaints if any watched value changed. */
    void refresh();

    /** Browse TONE3000 for the selected slot (toneId 0), or find a replacement for a missing tone. */
    std::function<void(SlotKind kind, int slot, int replaceToneId)> onTone3000;

    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void fileDragEnter(const juce::StringArray& files, int x, int y) override;
    void fileDragExit(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void mouseDoubleClick(const juce::MouseEvent& e) override;
    void mouseMove(const juce::MouseEvent& e) override;
    void paintOverChildren(juce::Graphics& g) override;
    juce::String getTooltip() override;

protected:
    struct Control
    {
        enum class Kind
        {
            knob,
            toggle,
            choice
        };

        Kind kind = Kind::knob;
        juce::String parameterId;
        juce::Point<float> centre;
        float radius = 0.0f; // hit radius
        int choice = 0;      // choice buttons: the index they pick
    };

    /** Where the controls are now (computed from the current bounds). */
    virtual std::vector<Control> controls() const = 0;

    /** The slots this hardware plays and the parameter that picks one. */
    virtual SlotKind slotKind() const = 0;
    virtual const char* slotParameterId() const = 0;

    /** The glass screen with the selected slot's name (click: the slot's menu), and the gear itself (right-click: the same menu). */
    virtual juce::Rectangle<float> screenArea() const = 0;
    virtual juce::Rectangle<float> gearArea() const = 0;

    int selectedSlot() const;
    void paintSlotScreen(juce::Graphics& g) const;
    void showSlotMenu();

    /** Values whose change needs a repaint; by default every control's parameter. */
    virtual std::vector<float> watchedValues() const;

    /** A parameter's normalised value (0..1). */
    float valueOf(const juce::String& id) const;

    /** A choice parameter's index. */
    int indexOf(const juce::String& id) const;

    PluginProcessor& processor;

private:
    int findControl(juce::Point<float> position) const;
    juce::RangedAudioParameter* parameterOf(const Control& control) const;
    void chooseFile();

    std::vector<float> lastValues;
    SlotDescription lastDescription;
    std::unique_ptr<juce::FileChooser> chooser;
    bool dropHover = false;
    int dragging = -1;
    float dragStartValue = 0.0f;

    // The switch this press flipped, and its value before: a touch held for the MIDI menu puts it back.
    juce::RangedAudioParameter* flipped = nullptr;
    float valueBeforeFlip = 0.0f;
    juce::String bubble;
    juce::Point<float> bubbleAt;
};

/** The amp (a head or a combo): the channel's screen, the A-D channel buttons (the amp slots), five knobs, Normalise and Power. */
class AmpHeadComponent final : public HardwarePanel
{
public:
    explicit AmpHeadComponent(PluginProcessor& processor);

    /** The amp's own area inside the component (the rest is room for the cable and the shadow). */
    juce::Rectangle<float> headArea() const;

    void paint(juce::Graphics& g) override;

private:
    std::vector<Control> controls() const override;
    std::vector<float> watchedValues() const override;
    SlotKind slotKind() const override { return SlotKind::amp; }
    const char* slotParameterId() const override;
    juce::Rectangle<float> screenArea() const override;
    juce::Rectangle<float> gearArea() const override { return headArea(); }

    /** How the selected slot's amp is drawn: 0 speakers for a head, or a combo's. */
    GearLook look() const;
    int speakers() const;
};

/** The speaker cab and, beside it, a box with its controls: the slot's screen, the A-D slot keys, Cab on, high-pass, low-pass, level. */
class CabComponent final : public HardwarePanel
{
public:
    explicit CabComponent(PluginProcessor& processor);

    juce::Rectangle<float> cabArea() const;
    juce::Rectangle<float> plateArea() const;

    void paint(juce::Graphics& g) override;

private:
    std::vector<Control> controls() const override;
    std::vector<float> watchedValues() const override;
    SlotKind slotKind() const override { return SlotKind::cab; }
    const char* slotParameterId() const override;
    juce::Rectangle<float> screenArea() const override;
    juce::Rectangle<float> gearArea() const override { return cabArea(); }

    /** The place of a 4x12 (smaller cabs stand inside it), and the selected slot's look. */
    juce::Rectangle<float> cabRoom() const;
    GearLook look() const;
};

} // namespace dsg
