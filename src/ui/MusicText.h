#pragma once

#include <juce_graphics/juce_graphics.h>

/*
    Text with flat and sharp signs (U+266D, U+266F). The Inter has neither, and a system font that
    has them is not on every computer, so the signs are drawn here as shapes, sized to the font's
    capitals and set close to the letter before them. Text without them is drawn exactly as
    juce::Graphics::drawText would. Single lines only. Message thread only.
*/
namespace dsg::ui
{

/** True when the text has a flat or a sharp sign. */
bool hasAccidentals(const juce::String& text);

/** The width of a single line of text in this font, signs drawn as shapes. */
float musicTextWidth(const juce::Font& font, const juce::String& text);

/** Like g.drawText (the current font and colour): one line, placed in the area by the justification; too wide, the font shrinks to fit (down to 70%). */
void drawMusicText(juce::Graphics& g, const juce::String& text, juce::Rectangle<float> area, juce::Justification justification,
                   bool useEllipsesIfTooBig = true);

void drawMusicText(juce::Graphics& g, const juce::String& text, juce::Rectangle<int> area, juce::Justification justification,
                   bool useEllipsesIfTooBig = true);

} // namespace dsg::ui
