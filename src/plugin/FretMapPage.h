#pragma once

#include "engine/FretMapSession.h"
#include "plugin/HeaderBar.h"
#include "ui/LookAndFeel.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

namespace dsg
{

class PluginProcessor;
class TunerReader;

/** A small dark metal key without a jewel (roots, Prev and Next): lit, it glows pink round its edge. */
class FretKey final : public juce::Button
{
public:
    explicit FretKey(const juce::String& text) : juce::Button(text) {}
    bool lit = false;
    void paintButton(juce::Graphics& g, bool highlighted, bool down) override;
};

/**
    The FretMap page (milestone 13): a fretboard study tool, ported from the FretMap web app.

    The top is hardware (dark in both themes): the name plate, the mode keys (Chords, Scales,
    Arpeggios, Name a chord, Practice, Tuner), a screen with what is shown, the tuning screen (click
    for instruments and tunings), Edit and Lefty keys; root keys, the chord or scale screen with
    Prev/Next, and the display keys (notes or intervals, flats or sharps, frets). Under them the neck,
    the whole of it, and a row of keys for where on the neck (whole neck, part, one string, CAGED,
    3 notes per string) or the chord shape options, with the colour legend and the level.

    Under the hardware, two panels in the theme's colours explain what is shown: how it is built,
    the shapes to play, the chords of the key, possible names, the beat and speed trainer, the tuner.

    Sound: the page's notes go to the processor's FretMapAudio (after the drums, before the limiter).
    Practice lights one note per beat of the plugin's metronome or drums; the tuner reads the header's.
*/
class FretMapPage final : public juce::Component,
                          private juce::AsyncUpdater
{
public:
    FretMapPage(PluginProcessor& processor, const TunerReader& tuner);
    ~FretMapPage() override;

    /** Message thread, about 30 times a second while the page shows. */
    void update();

    void visibilityChanged() override;
    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    class Neck;
    class Screen;
    class InfoPanel;
    class ShapeStrip;

    struct Derived; // what the state leads to: shapes, positions, dots, names (worked out once per change)

    void handleAsyncUpdate() override;
    void rebuild();
    void rebuildKeys();
    void change(std::function<void(FretMapState&)> edit);
    void setMode(FretMapMode mode);
    void stepType(int delta);
    void stepBox(int delta);
    void showTypeMenu();
    void showTuningMenu();
    void showFretsMenu();
    void showBoxMenu();
    void neckClicked(int string, int fret);
    void playNote(int string, int fret, float delayMs = 0.0f);
    void playShape(const std::vector<int>& frets);
    void playWalk(float stepSeconds);
    void sendPractice();
    void updateTrainer();
    void setTempo(double bpm);
    void toggleParameter(const char* id);
    int beatsPerBar() const;
    void editTuning(std::function<void(fret::Tuning&)> edit);
    void saveTuning();

    /** The hardware top (metal, leopard inlay, screws, plate, engraving), cached. */
    void paintBody(juce::Graphics& g);

    HardwareKey& addKey(std::vector<std::unique_ptr<HardwareKey>>& group, const juce::String& text, const juce::String& tooltip, std::function<void()> onClick,
                        bool lit = false);

    PluginProcessor& processor;
    const TunerReader& tuner;
    ui::LookAndFeel rackLook { ui::Theme::dark() };
    std::unique_ptr<Derived> derived;

    std::unique_ptr<Neck> neck;
    std::unique_ptr<Screen> titleScreen, tuningScreen, typeScreen, fretsScreen, boxScreen;
    std::unique_ptr<InfoPanel> leftPanel, rightPanel, editorPanel;
    std::unique_ptr<ShapeStrip> shapes;
    juce::Viewport shapeViewport;

    std::vector<std::unique_ptr<HardwareKey>> modeKeys, rowBKeys, rowDKeys;
    std::vector<std::unique_ptr<FretKey>> rootKeys;
    HardwareKey editKey { "Edit" }, leftyKey { "Lefty" };
    FretKey previous { "Prev" }, next { "Next" }, boxPrevious { "Prev" }, boxNext { "Next" };
    HardwareKey notesKey { "Notes" }, intervalsKey { "Intervals" }, flatKey { "Flats" }, sharpKey { "Sharps" };
    juce::Slider level;

    std::unique_ptr<juce::AlertWindow> prompt;
    juce::Image bodyCache;
    float bodyScale = 0.0f;
    int builtVersion = -1;
    bool editing = false;
    juce::String message;
    juce::uint32 messageUntil = 0;

    // Practice and the speed trainer, on the message thread.
    int sentWalkId = 0;
    juce::String sentWalkKey;
    int trainerBeats = 0, lastMetronomeBeats = -1, lastDrumBeat = -1;
    juce::uint32 lastDefaultsWrite = 0;

    friend class Neck;
    friend class Screen;
    friend class InfoPanel;
    friend class ShapeStrip;
};

} // namespace dsg
