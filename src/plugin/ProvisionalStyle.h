#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

/**
    Colours, fonts and sizes of the provisional editor (milestones 2 to 5).
    Milestone 6 replaces all of this with the LookAndFeel and the themes.
*/
namespace dsg::provisional
{

namespace colours
{
inline const juce::Colour background { 0xff0b0b0d };
inline const juce::Colour surface { 0xff17171b };
inline const juce::Colour raised { 0xff222228 };
inline const juce::Colour accent { 0xffff2e93 };
inline const juce::Colour text { 0xffffffff };
inline const juce::Colour dimText { 0xffb4b4bc };
inline const juce::Colour good { 0xff2ee59d };
inline const juce::Colour warning { 0xffffc23d };
inline const juce::Colour bad { 0xffff4d4d };
} // namespace colours

inline constexpr int knobWidth = 78;
inline constexpr int knobHeight = 96;

inline juce::Font uiFont(float height, int style = juce::Font::plain)
{
    return juce::Font(juce::FontOptions(height, style));
}

} // namespace dsg::provisional
