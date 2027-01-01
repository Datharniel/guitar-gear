#pragma once

#include "plugin/ChainStrip.h"
#include "ui/InterfaceSettings.h"
#include "ui/LongPress.h"
#include "ui/LookAndFeel.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

namespace dsg
{

class PluginProcessor;

/**
    The plugin's interface (milestone 6).

    Always visible: the header (input, gate, tuner, presets, output, CPU), the
    page tabs and the scene bar. Pages: Rig (chain strip and one section in
    focus: Pre, Amp, Cab, Post), Presets (library and MIDI), TONE3000 and
    Settings (theme, size, input, tuner, tempo, about).

    Drawn at 1280 x 820 and scaled as a whole from 75% to 200%; the theme and
    the size are remembered in Interface.json. Full screen (the standalone
    window's own title-bar button, macOS), and always on the iPad: the drawing is scaled to fit and centred.
*/
class PluginEditor final : public juce::AudioProcessorEditor,
                           private juce::Timer
{
public:
    static constexpr int baseWidth = 1280;
    static constexpr int baseHeight = 820;

    /** On a phone or tablet the drawing takes the screen's shape: as wide as always, this low at least. */
    static constexpr int lowestHeight = 560;

    enum class Page
    {
        rig,
        presets,
        tone3000,
        settings,
        drums,  // milestone 11; the tab order is tabPages (PluginEditor.cpp), not this
        fretMap // milestone 13
    };

    explicit PluginEditor(PluginProcessor& processor);
    ~PluginEditor() override;

    void showPage(Page page);
    void showRigSection(ChainStrip::Section section);

    /** For snapshots: read the processor once, as the timer would. */
    void refreshNow();

    /** The height the interface is laid out at (the width is always baseWidth). Android: follows the screen's shape. */
    void setLayoutHeight(int height);

    /** For snapshots: draw with this theme from now on. */
    void setTheme(const juce::String& themeName);

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    class Content;

    /** The usual limits and aspect ratio, except in full screen, where the window decides the size. */
    class Constrainer final : public juce::ComponentBoundsConstrainer
    {
    public:
        explicit Constrainer(PluginEditor& ownerToUse) : owner(ownerToUse) {}

        void checkBounds(juce::Rectangle<int>& bounds, const juce::Rectangle<int>& previous, const juce::Rectangle<int>& limits, bool isStretchingTop,
                         bool isStretchingLeft, bool isStretchingBottom, bool isStretchingRight) override;

    private:
        PluginEditor& owner;
    };

    /** Standalone only: whether the app window is full screen now. */
    bool isFullScreen() const;

    void timerCallback() override;
    void rebuild();
    void applyScale(float scale);

    /** Where the drawing goes: everything, less what a phone's camera cuts out. */
    juce::Rectangle<int> usableArea() const;

    PluginProcessor& pluginProcessor;
    ui::InterfaceSettings settings;
    std::unique_ptr<ui::LookAndFeel> lookAndFeel;
    std::unique_ptr<Content> content;
    int layoutHeight = baseHeight;
    Page page = Page::rig;
    ChainStrip::Section section = ChainStrip::Section::amp;
    bool settingSize = false;
    int settleTicks = 0;
    float savedScale = 1.0f;
    bool wasFullScreen = false;
    Constrainer constrainer { *this };
    juce::TooltipWindow tooltips { this, 700 };
    ui::LongPress longPress; // touch and hold = right-click

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginEditor)
};

} // namespace dsg
