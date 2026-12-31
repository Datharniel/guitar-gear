#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace dsg::ui
{

/**
    Touch screens: holding a finger still on a control is a right-click on it, so every menu made for the
    right button (MIDI Learn, scenes, pedals) opens by touch without each control knowing about it.

    Add it to the editor as a mouse listener for all its children. After `holdMs` without moving, it takes the
    press back (without clicking a button; a knob is let go) and presses again with the right button;
    lifting the finger releases that. A mouse is left alone. Message thread only.
*/
class LongPress final : public juce::MouseListener,
                        private juce::Timer
{
public:
    static constexpr int holdMs = 550;
    static constexpr float maxMovement = 10.0f; // pixels on screen: a finger is never quite still

    LongPress() = default;

    /** While the right-click it makes is being delivered: a control whose press already did something can undo it. */
    static bool isPressing() noexcept { return pressing; }

    /** Called from a mouseDown: holding this press means something else there (the looper's footswitch), so no menu. */
    static void ignoreThisPress() noexcept { ignored = true; }

    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;

private:
    void timerCallback() override;

    juce::Component::SafePointer<juce::Component> pressed;
    juce::Point<float> screenPosition;
    int sourceIndex = -1;

    static inline bool pressing = false, ignored = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(LongPress)
};

} // namespace dsg::ui
