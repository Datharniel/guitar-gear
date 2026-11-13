#pragma once

#include "ui/AmpArt.h"
#include "ui/Fonts.h"
#include "ui/PedalArt.h"
#include "ui/PedalLooks.h"
#include "ui/Theme.h"

#include <juce_gui_basics/juce_gui_basics.h>

/** Design sheet 4: the amp head, the combos, the six cabs and the pedalboard. */
class AmpSheet final : public juce::Component
{
public:
    explicit AmpSheet(dsg::ui::Theme themeToUse)
        : theme(std::move(themeToUse))
    {
        setSize(1640, 2060);
    }

    void paint(juce::Graphics& g) override
    {
        using namespace dsg::ui;
        setCurrentTheme(theme);

        const bool dark = theme.name == "Dark";
        g.setGradientFill(juce::ColourGradient(dark ? juce::Colour(0xff1a1a1d) : juce::Colour(0xffe9e6e8), 0.0f, 0.0f,
                                               dark ? juce::Colour(0xff0b0b0d) : juce::Colour(0xffd5d0d3), 0.0f, (float) getHeight(), false));
        g.fillAll();

        g.setColour(theme.dimText);
        g.setFont(font(15.0f, Weight::semibold, 0.12f));
        g.drawText("DESIGN SHEET 4  -  AMP, CAB, PEDALBOARD  (" + theme.name.toUpperCase() + ")", 30, 18, 900, 24, juce::Justification::centredLeft);

        // Amp head on, channel B lit.
        AmpHeadLook amp;
        amp.title = "Example capture";
        amp.knobs = { { "Gain", 0.62f }, { "Bass", 0.5f }, { "Middle", 0.55f }, { "Treble", 0.6f }, { "Level", 0.5f } };
        amp.channel = 1;
        amp.channelLoaded = { true, true, false, true };
        amp.normalise = true;
        drawAmpHead(g, { 60.0f, 60.0f, 960.0f, 400.0f }, amp);

        // Cab beside it.
        drawSpeakerCab(g, { 1090.0f, 60.0f, 500.0f, 470.0f }, CabLook { "4x12 V30", true, 4, 12 });

        // The combos: the amp and its speakers in one box.
        g.setColour(theme.dimText);
        g.setFont(font(13.0f, Weight::semibold, 0.12f));
        g.drawText("COMBOS  (AMP LOOKS: HEAD ABOVE, OR A COMBO BY ITS SPEAKERS)", 30, 548, 900, 20, juce::Justification::centredLeft);
        const struct { int speakers, inches; } sizes[] { { 4, 12 }, { 2, 12 }, { 1, 12 }, { 4, 10 }, { 2, 10 }, { 1, 10 } };
        float x = 60.0f;

        for (size_t i = 1; i < std::size(sizes); ++i)
        {
            AmpHeadLook combo = amp;
            combo.speakers = sizes[i].speakers;
            combo.speakerInches = sizes[i].inches;
            combo.channel = (int) i % 2;
            const float height = 290.0f, width = std::min(height * ampAspect(combo.speakers, combo.speakerInches), 285.0f);
            const float h = width / ampAspect(combo.speakers, combo.speakerInches);
            drawAmpHead(g, { x, 590.0f + (height - h), width, h }, combo);
            g.setColour(theme.dimText);
            g.drawText("COMBO " + juce::String(sizes[i].speakers) + "x" + juce::String(sizes[i].inches), juce::Rectangle<float>(x, 935.0f, width, 18.0f), juce::Justification::centred);
            x += width + 26.0f;
        }

        // The six cabs, side by side on one floor, at their sizes next to the 4x12.
        g.drawText("CABS  (CAB LOOKS)", 30, 980, 900, 20, juce::Justification::centredLeft);
        x = 40.0f;

        for (const auto& size : sizes)
        {
            const float room = 265.0f;
            const auto bounds = cabBounds({ x, 1020.0f, room * 1.04f, room }, size.speakers, size.inches).withX(x);
            drawSpeakerCab(g, bounds, CabLook { {}, size.speakers != 2, size.speakers, size.inches });
            x += bounds.getWidth() + 18.0f;
        }

        // Amp head off (valves cold) at a smaller size.
        AmpHeadLook off = amp;
        off.on = false;
        off.channel = 0;
        drawAmpHead(g, { 60.0f, 1400.0f, 600.0f, 250.0f }, off);

        // Pedalboard with four pedals.
        const juce::Rectangle<float> board(700.0f, 1420.0f, 900.0f, 600.0f);
        drawPedalboard(g, board);

        const dsg::PedalType chain[] { dsg::PedalType::compressor, dsg::PedalType::overdrive, dsg::PedalType::chorus, dsg::PedalType::digitalDelay };
        const float h = 340.0f, w = h * 0.62f;
        x = board.getX() + 40.0f;

        for (size_t i = 0; i < std::size(chain); ++i)
        {
            const juce::Rectangle<float> bounds(x, board.getY() + 150.0f, w, h);
            drawPedal(g, bounds, lookFor(chain[i], nullptr, i != 2));
            x += w + 4.0f;
        }
    }

private:
    dsg::ui::Theme theme;
};
