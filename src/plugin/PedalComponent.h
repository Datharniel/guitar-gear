#pragma once

#include "engine/SlotLoader.h"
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
    - toggle switches (on/off): click to flip;
    - displays (mode, sync, wave...): the step buttons beside the screen go to
      the previous or next choice; a click on the screen lists them all;
    - stomp switch: click to switch the pedal on or off;
    - treadle (wah, volume): drag up (toe down) or down (heel down);
    - right-click a control: MIDI Learn for it; elsewhere: `onPedalMenu`.
    - Copycat (NAM capture) and Space (room IR): a digital screen shows the
      file's name; click it for `onCaptureMenu`, or drop a file on the pedal.
    - Looper (Tail Chaser): the screen shows what the loop is doing; the
      footswitch records, plays and overdubs; Stop, Undo and Clear are push
      buttons. Right-click any of them for MIDI Learn.
*/
class PedalComponent final : public juce::Component,
                              public juce::FileDragAndDropTarget
{
public:
    PedalComponent(PluginProcessor& processor, PedalUnit unit);

    PedalType getType() const noexcept { return unit.type; }
    PedalUnit getUnit() const noexcept { return unit; }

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

    /** Copycat: a click on its screen (load, find on TONE3000, clear). */
    std::function<void(PedalComponent&)> onCaptureMenu;

    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void fileDragEnter(const juce::StringArray&, int, int) override;
    void fileDragExit(const juce::StringArray&) override;
    void filesDropped(const juce::StringArray& files, int, int) override;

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
        treadle,
        button,      // the looper's Stop, Undo, Clear
        display,     // a choice's screen
        displayStep  // its step buttons: index = display * 2 + (1 for next)
    };

    struct Hit
    {
        Part part = Part::none;
        int index = 0;
    };

    ui::PedalLook currentLook() const;

    /** Copycat: what its screen shows (the capture's name, or what is happening), and where the screen sits. */
    struct Screen
    {
        juce::String text, detail;
        int tone = 0; // 0 normal, 1 busy, 2 problem, 3 empty
        bool operator==(const Screen&) const = default;
    };

    Screen captureScreen() const;

    /** The pedals that hold a file (Copycat: a NAM capture; Space: a room IR) have a screen; so does the looper (its state). */
    bool hasScreen() const noexcept { return type == PedalType::capture || type == PedalType::space || isLooper(); }
    bool isLooper() const noexcept { return type == PedalType::looper; }
    Screen looperScreen() const;
    void looperButton(Hit hit, bool learn);
    SlotKind fileKind() const noexcept { return type == PedalType::space ? SlotKind::space : SlotKind::pedal; }
    juce::Rectangle<float> screenArea() const;
    void paintScreen(juce::Graphics& g);
    juce::Rectangle<float> pedalArea() const;
    Hit findPart(juce::Point<float> position) const;
    juce::RangedAudioParameter* parameterFor(Hit hit) const;
    void showChoices(juce::RangedAudioParameter& parameter, juce::Rectangle<float> screen);

    PluginProcessor& processor;
    PedalUnit unit;
    PedalType type; // unit.type
    ui::PedalControls controls;

    std::vector<float> lastValues;
    Screen lastScreen;
    bool dropHover = false;
    Hit dragging;
    Hit held; // the footswitch or push button the mouse holds down (drawn pressed)
    float dragStartValue = 0.0f;
    juce::String bubble; // value shown while dragging
    juce::Point<float> bubbleAt;
    bool looperFootswitchDown = false;

    // The switch this press flipped, and its value before: a touch held for the MIDI menu puts it back.
    juce::RangedAudioParameter* flipped = nullptr;
    float valueBeforeFlip = 0.0f;
};

} // namespace dsg
