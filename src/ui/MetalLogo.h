#pragma once

#include <juce_graphics/juce_graphics.h>

namespace dsg::ui
{

/**
    Our name lettered like a metal band's logo: our own drawing, no font. Every stroke is a blade that tapers to a
    point, the stems run out into spikes above and below, the O is two blades, and with `horns` above zero the word is
    framed by mirrored horns at its ends (1 = full size). Capitals only, and only the letters our names use
    (A D E K L O P R W and the space); anything else is left out.

    The outline is in units of the letters' height, the top of the capitals at y = 0.
*/
juce::Path metalLogo(const juce::String& text, float horns = 1.0f);

/** The same outline scaled to fit `area` (keeping its proportions) and placed by `justification`. */
juce::Path metalLogo(const juce::String& text, juce::Rectangle<float> area, juce::Justification justification, float horns = 1.0f);

} // namespace dsg::ui
