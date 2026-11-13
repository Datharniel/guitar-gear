#pragma once

#include "dsp/drums/DrumPattern.h"
#include "engine/DrumKitDownloader.h"
#include "plugin/HeaderBar.h"
#include "plugin/ParameterKnob.h"
#include "ui/LookAndFeel.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <memory>

namespace dsg
{

class PluginProcessor;
struct NamedDrumPattern;

/**
    The Drums page (milestone 11): the drum machine "Purrcussion", drawn as hardware (dark in both themes).

    - Screen: the pattern (click for the list), its style, tempo, time and swing, the beat that plays,
      and FILL while a fill comes. Prev / Next step through the patterns.
    - Start (start/stop) and Fill, as in the header; right-click either for MIDI Learn.
    - Time: Beats (per bar) and Grid (8ths, triplets, 16ths, 16th triplets); Swing and Level knobs.
    - Edit: the groove bar or the fill bar; Save (the player's own patterns), Save as, and More (clear,
      copy one bar to the other, delete).
    - Kit: the synthesized kit or a recorded one from DrumKits (loading progress, then its name,
      author and licence, the credits its licence asks for). Click for the list.
    - The grid: a lane per piece of the kit (click the name to hear it) and a pad per step.
      Click a pad to add or remove a hit (drag to paint), Shift-click for an accent, Alt-click for a
      ghost note, right-click to go through hit / accent / ghost. The step playing lights up.
*/
class DrumsPage final : public juce::Component
{
public:
    explicit DrumsPage(PluginProcessor& processor);
    ~DrumsPage() override;

    /** Message thread, about 30 times a second while the page shows. */
    void update();

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    class Screen;
    class StepGrid;
    class KitStrip;

    void edit(const DrumPattern& pattern);
    void step(int delta);
    void showPatternMenu();
    void showBeatsMenu();
    void showGridMenu();
    void showMoreMenu();
    void showKitMenu();
    void save();
    void saveAs();
    void setShownPart(int part);
    void refreshControls();

    /** The machine's body (metal, leopard inlay, screws, name plate, engraving): everything that never changes. */
    void paintBody(juce::Graphics& g);

    PluginProcessor& processor;
    ui::LookAndFeel rackLook { ui::Theme::dark() }; // hardware: dark in both themes
    std::unique_ptr<Screen> screen;
    std::unique_ptr<StepGrid> grid;
    std::unique_ptr<KitStrip> kitStrip;
    HardwareKey start { "Start" }, fill { "Fill" }, previous { "Prev" }, next { "Next" };
    HardwareKey beats { "Beats" }, gridKey { "Grid" }, grooveBar { "Groove bar" }, fillBar { "Fill bar" };
    HardwareKey saveKey { "Save" }, saveAsKey { "Save as" }, more { "More" };
    ParameterKnob level;
    juce::Slider swing;
    std::unique_ptr<juce::AlertWindow> prompt;
    juce::Image bodyCache; // paintBody() at the size and pixel scale it was last shown at
    float bodyScale = 0.0f;
    int shownPart = DrumPattern::groove;
    int lastVersion = -1, lastStatus = -1;
    int lastDownloadsFinished = -1;                 // the downloader's finished count last seen
    DrumKitDownloader::Status::State lastDownloadState {};
    juce::String shownDownloadFailure;              // a failure already seen (cleared by the next download)
    juce::String message;
    juce::uint32 messageUntil = 0;

    friend class Screen;
    friend class StepGrid;
    friend class KitStrip;
};

} // namespace dsg
