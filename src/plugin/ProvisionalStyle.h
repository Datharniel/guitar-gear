#pragma once

#include "ui/Fonts.h"
#include "ui/Theme.h"

#include <juce_gui_basics/juce_gui_basics.h>

/**
    Colours, fonts and sizes of the provisional editor (milestones 2 to 5).
    Milestone 6 replaces all of this with the LookAndFeel and the themes.
*/
namespace dsg::provisional
{

/** The current theme's colours (the theme can change while the editor is closed or rebuilt). */
namespace colours
{
inline juce::Colour background() { return ui::currentTheme().background; }
inline juce::Colour surface() { return ui::currentTheme().surface; }
inline juce::Colour raised() { return ui::currentTheme().raised; }
inline juce::Colour accent() { return ui::currentTheme().accent; }
inline juce::Colour accentText() { return ui::currentTheme().accentText; }
inline juce::Colour text() { return ui::currentTheme().text; }
inline juce::Colour dimText() { return ui::currentTheme().dimText; }
inline juce::Colour good() { return ui::currentTheme().good; }
inline juce::Colour warning() { return ui::currentTheme().warning; }
inline juce::Colour bad() { return ui::currentTheme().bad; }
inline juce::Colour onAccent() { return juce::Colours::black; } // text on a pink fill (dark text reads best on #FF2E93)
} // namespace colours

inline constexpr int knobWidth = 78;
inline constexpr int knobHeight = 96;

/** Inter: bold for juce::Font::bold, regular otherwise. */
inline juce::Font uiFont(float height, int style = juce::Font::plain)
{
    return ui::font(height, (style & juce::Font::bold) != 0 ? ui::Weight::semibold : ui::Weight::regular);
}

} // namespace dsg::provisional
