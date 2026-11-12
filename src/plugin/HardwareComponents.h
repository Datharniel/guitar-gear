#pragma once

#include "engine/GearLook.h"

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
    - right-click a control: MIDI Learn for its parameter;
    - right-click the gear itself (not a control): what it looks like (GearLookMenu.h).
*/
class HardwarePanel : public juce::Component,
                      public juce::TooltipClient
{
public:
    explicit HardwarePanel(PluginProcessor& processor);

    /** Message thread: repaints if any watched value changed. */
    void refresh();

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

    /** A click that hit no control. Returns true when it did something. */
    virtual bool backgroundClicked(const juce::MouseEvent&) { return false; }

    /** The hint shown while the mouse rests where there is no control. */
    virtual juce::String backgroundTooltip() const { return {}; }

    /** The menu of an amp or cab slot's looks, at the mouse. */
    void showLooksMenu(SlotKind kind, int slot);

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

    std::vector<float> lastValues;
    int dragging = -1;
    float dragStartValue = 0.0f;
    juce::String bubble;
    juce::Point<float> bubbleAt;
};

/** The amp head: five knobs, the A-D channel buttons (the amp slots) and Normalise. */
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
    bool backgroundClicked(const juce::MouseEvent& e) override;
    juce::String backgroundTooltip() const override;

    /** How the selected slot's amp is drawn: 0 speakers for a head, or a combo's. */
    GearLook look() const;
    int speakers() const;
};

/** The speaker cab and, beside it, a small box with its controls: Cab on, high-pass, low-pass, level. */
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
    bool backgroundClicked(const juce::MouseEvent& e) override;
    juce::String backgroundTooltip() const override;

    /** The place of a 4x12 (smaller cabs stand inside it), and the selected slot's look. */
    juce::Rectangle<float> cabRoom() const;
    GearLook look() const;
};

} // namespace dsg
