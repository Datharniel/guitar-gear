#pragma once

#include "plugin/ChainStrip.h"
#include "ui/InterfaceSettings.h"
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
    the size are remembered in Interface.json. Full screen: the standalone
    window goes full screen (macOS), with the drawing scaled to fit and centred;
    in a host, which owns the window, the button makes the editor as big as the
    screen allows and back.
*/
class PluginEditor final : public juce::AudioProcessorEditor,
                           private juce::Timer
{
public:
    static constexpr int baseWidth = 1280;
    static constexpr int baseHeight = 820;

    enum class Page
    {
        rig,
        presets,
        tone3000,
        settings,
        drums,  // milestone 11; its tab sits between Presets and TONE3000
        fretMap // milestone 13; its tab sits after Drums
    };

    explicit PluginEditor(PluginProcessor& processor);
    ~PluginEditor() override;

    void showPage(Page page);
    void showRigSection(ChainStrip::Section section);

    /** For snapshots: read the processor once, as the timer would. */
    void refreshNow();

    /** For snapshots: draw with this theme from now on. */
    void setTheme(const juce::String& themeName);

    /** Standalone: full screen on or off. In a host: as big as the screen allows, or back to the size before. */
    void toggleFullScreen();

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

    PluginProcessor& pluginProcessor;
    ui::InterfaceSettings settings;
    std::unique_ptr<ui::LookAndFeel> lookAndFeel;
    std::unique_ptr<Content> content;
    Page page = Page::rig;
    ChainStrip::Section section = ChainStrip::Section::amp;
    bool settingSize = false;
    int settleTicks = 0;
    float savedScale = 1.0f;
    float scaleBeforeFit = 0.0f; // in a host: the size to go back to (0: not fitted)
    bool wasFullScreen = false;
    Constrainer constrainer { *this };
    juce::TooltipWindow tooltips { this, 700 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginEditor)
};

} // namespace dsg
