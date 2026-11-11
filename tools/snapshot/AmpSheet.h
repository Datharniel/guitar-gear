#pragma once

#include "ui/AmpArt.h"
#include "ui/Fonts.h"
#include "ui/PedalArt.h"
#include "ui/PedalLooks.h"
#include "ui/Theme.h"

#include <juce_gui_basics/juce_gui_basics.h>

/** Design sheet 4: the amp head, the speaker cab and the pedalboard with patch cables. */
class AmpSheet final : public juce::Component
{
public:
    explicit AmpSheet(dsg::ui::Theme themeToUse)
        : theme(std::move(themeToUse))
    {
        setSize(1640, 1240);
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
        drawSpeakerCab(g, { 1090.0f, 60.0f, 500.0f, 470.0f }, CabLook { "4x12 V30", true });

        // Amp head off (valves cold) at a smaller size.
        AmpHeadLook off = amp;
        off.on = false;
        off.channel = 0;
        drawAmpHead(g, { 60.0f, 520.0f, 600.0f, 250.0f }, off);

        // Pedalboard with four pedals and patch cables between them.
        const juce::Rectangle<float> board(700.0f, 600.0f, 900.0f, 600.0f);
        drawPedalboard(g, board);

        const dsg::PedalType chain[] { dsg::PedalType::compressor, dsg::PedalType::overdrive, dsg::PedalType::chorus, dsg::PedalType::digitalDelay };
        const float h = 340.0f, w = h * 0.62f;
        float x = board.getX() + 40.0f;
        std::vector<juce::Rectangle<float>> faces;

        for (size_t i = 0; i < std::size(chain); ++i)
        {
            const juce::Rectangle<float> bounds(x, board.getY() + 150.0f, w, h);
            faces.push_back(pedalFace(bounds));
            drawPedal(g, bounds, lookFor(chain[i], nullptr, i != 2));
            x += w + 4.0f;
        }

        const juce::Colour cables[] { juce::Colour(0xffff2e93), juce::Colour(0xff1c1c20), juce::Colour(0xffff2e93) };

        for (size_t i = 0; i + 1 < faces.size(); ++i)
            drawPatchCable(g, { faces[i].getRight() - 14.0f, faces[i].getY() + 10.0f }, { faces[i + 1].getX() + 14.0f, faces[i + 1].getY() + 10.0f }, cables[i]);
    }

private:
    dsg::ui::Theme theme;
};
