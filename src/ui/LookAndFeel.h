#pragma once

#include "ui/Theme.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace dsg::ui
{

/**
    The plugin's look: every colour from the theme, Inter everywhere, rounded
    buttons and fields, pill switches for toggles, the chosen knob (fluted
    skirt, metal cap, glowing pink scale) for rotary sliders.
*/
class LookAndFeel final : public juce::LookAndFeel_V4
{
public:
    explicit LookAndFeel(const Theme& theme);

    const Theme& getTheme() const noexcept { return theme; }

    juce::Typeface::Ptr getTypefaceForFont(const juce::Font& font) override;

    void drawButtonBackground(juce::Graphics& g, juce::Button& button, const juce::Colour& background, bool highlighted, bool down) override;
    juce::Font getTextButtonFont(juce::TextButton& button, int buttonHeight) override;

    void drawToggleButton(juce::Graphics& g, juce::ToggleButton& button, bool highlighted, bool down) override;
    void drawButtonText(juce::Graphics& g, juce::TextButton& button, bool highlighted, bool down) override;

    void drawComboBox(juce::Graphics& g, int width, int height, bool down, int buttonX, int buttonY, int buttonW, int buttonH,
                      juce::ComboBox& box) override;
    juce::Font getComboBoxFont(juce::ComboBox& box) override;
    void positionComboBoxText(juce::ComboBox& box, juce::Label& label) override;

    void drawPopupMenuBackground(juce::Graphics& g, int width, int height) override;
    void drawPopupMenuItem(juce::Graphics& g, const juce::Rectangle<int>& area, bool isSeparator, bool isActive, bool isHighlighted, bool isTicked,
                           bool hasSubMenu, const juce::String& text, const juce::String& shortcutKeyText, const juce::Drawable* icon,
                           const juce::Colour* textColour) override;
    juce::Font getPopupMenuFont() override;
#if JUCE_IOS || JUCE_ANDROID
    void getIdealPopupMenuItemSize(const juce::String& text, bool isSeparator, int standardHeight, int& width, int& height) override; // room for a finger
#endif

    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height, float position, float startAngle, float endAngle,
                          juce::Slider& slider) override;

    void drawScrollbar(juce::Graphics& g, juce::ScrollBar& bar, int x, int y, int width, int height, bool vertical, int thumbStart,
                       int thumbSize, bool over, bool down) override;
    int getDefaultScrollbarWidth() override { return 10; }

    void fillTextEditorBackground(juce::Graphics& g, int width, int height, juce::TextEditor& editor) override;
    void drawTextEditorOutline(juce::Graphics& g, int width, int height, juce::TextEditor& editor) override;

private:
    Theme theme;
};

/**
    Lets a control's drawing reach past its bounds: a knob's or a lever's shadow falls on the panel
    beside it. For sliders and toggle buttons drawn by this LookAndFeel.
*/
inline void letHardwareOverhang(juce::Component& control)
{
    control.setPaintingIsUnclipped(true);
}

} // namespace dsg::ui
