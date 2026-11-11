#pragma once

#include <juce_graphics/juce_graphics.h>

namespace dsg::ui
{

/**
    Every colour of a theme in one place. Milestone 6 builds the LookAndFeel
    on top of this; the values are a starting point for the player to tune.

    Contrast (WCAG): text colours reach at least 4.5:1 on background and
    surface. Hot pink #FF2E93 on white is only 3.5:1, so the light theme uses a
    deeper pink (#D1006F, 5.3:1) for pink text and keeps #FF2E93 for fills.
*/
struct Theme
{
    juce::String name;

    juce::Colour background, surface, raised;
    juce::Colour accent;     // fills: value rings, LEDs, highlights
    juce::Colour accentText; // pink text that must stay readable
    juce::Colour text, dimText;

    juce::Colour knobBodyTop, knobBodyBottom, knobEdge, knobTrack, knobPointer;
    juce::Colour leopardBase, leopardSpot, leopardCentre;
    juce::Colour ledOff, metalLight, metalDark, rubber;
    juce::Colour good, warning, bad; // meters and status text (readable on `surface`)
    juce::Colour floor;              // the pedalboard and amp area behind the gear

    static Theme dark()
    {
        Theme t;
        t.name = "Dark";
        t.background = juce::Colour(0xff0b0b0d);
        t.surface = juce::Colour(0xff17171b);
        t.raised = juce::Colour(0xff222228);
        t.accent = juce::Colour(0xffff2e93);
        t.accentText = juce::Colour(0xffff2e93);
        t.text = juce::Colour(0xffffffff);
        t.dimText = juce::Colour(0xffb4b4bc);
        t.knobBodyTop = juce::Colour(0xff2c2c33);
        t.knobBodyBottom = juce::Colour(0xff0f0f12);
        t.knobEdge = juce::Colour(0xff3a3a43);
        t.knobTrack = juce::Colour(0xff2e2e36);
        t.knobPointer = juce::Colour(0xffffffff);
        t.leopardBase = juce::Colour(0xffff2e93);
        t.leopardSpot = juce::Colour(0xff0b0b0d);
        t.leopardCentre = juce::Colour(0xffc2186b);
        t.ledOff = juce::Colour(0xff3a1a28);
        t.metalLight = juce::Colour(0xffd9d9df);
        t.metalDark = juce::Colour(0xff6b6b75);
        t.rubber = juce::Colour(0xff1e1e24);
        t.good = juce::Colour(0xff2ee59d);
        t.warning = juce::Colour(0xffffc23d);
        t.bad = juce::Colour(0xffff4d4d);
        t.floor = juce::Colour(0xff111113);
        return t;
    }

    static Theme light()
    {
        Theme t;
        t.name = "Light";
        t.background = juce::Colour(0xffffffff);
        t.surface = juce::Colour(0xfffff0f6);
        t.raised = juce::Colour(0xffffe0ee);
        t.accent = juce::Colour(0xffff2e93);
        t.accentText = juce::Colour(0xffd1006f);
        t.text = juce::Colour(0xff1a1a1f);
        t.dimText = juce::Colour(0xff5a5a66);
        t.knobBodyTop = juce::Colour(0xffffffff);
        t.knobBodyBottom = juce::Colour(0xffeee4e9);
        t.knobEdge = juce::Colour(0xffe2cfd8);
        t.knobTrack = juce::Colour(0xfff6d9e6);
        t.knobPointer = juce::Colour(0xff1a1a1f);
        t.leopardBase = juce::Colour(0xffffffff);
        t.leopardSpot = juce::Colour(0xffff2e93);
        t.leopardCentre = juce::Colour(0xffffc2dd);
        t.ledOff = juce::Colour(0xfff3d6e3);
        t.metalLight = juce::Colour(0xfff4f4f7);
        t.metalDark = juce::Colour(0xff9a9aa5);
        t.rubber = juce::Colour(0xfff4e4ec);
        t.good = juce::Colour(0xff0a7d4f);
        t.warning = juce::Colour(0xff8a5a00);
        t.bad = juce::Colour(0xffc0262d);
        t.floor = juce::Colour(0xffe9e4e7);
        return t;
    }
};

/** The theme the interface is drawn with now (dark by default). Message thread. */
const Theme& currentTheme();
void setCurrentTheme(const Theme& theme);

/** WCAG 2 contrast ratio between two colours (1 to 21). */
inline float contrastRatio(juce::Colour a, juce::Colour b)
{
    const auto luminance = [](juce::Colour c)
    {
        const auto channel = [](juce::uint8 v)
        {
            const float x = (float) v / 255.0f;
            return x <= 0.04045f ? x / 12.92f : std::pow((x + 0.055f) / 1.055f, 2.4f);
        };

        return 0.2126f * channel(c.getRed()) + 0.7152f * channel(c.getGreen()) + 0.0722f * channel(c.getBlue());
    };

    const float la = luminance(a), lb = luminance(b);
    return (std::max(la, lb) + 0.05f) / (std::min(la, lb) + 0.05f);
}

} // namespace dsg::ui
