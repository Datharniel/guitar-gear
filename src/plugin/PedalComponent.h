#pragma once

#include "ui/PedalLooks.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace dsg
{

class PluginProcessor;

/**
    One realistic pedal you can play with:
    - knobs and faders: drag up or down (Shift for fine steps), double-click
      for the default; the value shows while you drag;
    - toggle switches: click for the next choice;
    - stomp switch: click to switch the pedal on or off;
    - treadle (wah, volume): drag up (toe down) or down (heel down);
    - right-click a control: MIDI Learn for it; elsewhere: `onPedalMenu`.
*/
class PedalComponent final : public juce::Component
{
public:
    PedalComponent(PluginProcessor& processor, PedalType type);

    PedalType getType() const noexcept { return type; }

    /** Room on the right and below for the pedal's cast shadow, as fractions of the pedal's size. */
    static constexpr float shadowRight = 0.2f, shadowBelow = 0.1f;

    /** Width for a given height (treadles are wider), shadow room included. */
    static float widthFor(PedalType type, float height)
    {
        return height / (1.0f + shadowBelow) * 0.62f * ui::widthFactor(type) * (1.0f + shadowRight);
    }

    /** Message thread: re-reads the parameters and repaints if anything changed. */
    void refresh();

    /** Right-click away from the controls (move, remove...). */
    std::function<void(PedalComponent&)> onPedalMenu;

    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void mouseDoubleClick(const juce::MouseEvent& e) override;
    void mouseMove(const juce::MouseEvent& e) override;

private:
    enum class Part
    {
        none,
        knob,
        toggle,
        slider,
        stomp,
        treadle
    };

    struct Hit
    {
        Part part = Part::none;
        int index = 0;
    };

    ui::PedalLook currentLook() const;
    juce::Rectangle<float> pedalArea() const;
    Hit findPart(juce::Point<float> position) const;
    juce::RangedAudioParameter* parameterFor(Hit hit) const;

    PluginProcessor& processor;
    PedalType type;
    ui::PedalControls controls;

    std::vector<float> lastValues;
    Hit dragging;
    float dragStartValue = 0.0f;
    juce::String bubble; // value shown while dragging
    juce::Point<float> bubbleAt;
};

} // namespace dsg
