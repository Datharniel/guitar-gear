#pragma once

#include "ui/Fonts.h"
#include "ui/PedalArt.h"
#include "ui/PedalLooks.h"
#include "ui/Theme.h"

#include <juce_gui_basics/juce_gui_basics.h>

/** Design sheet 3: realistic pedals in our colours, for the player to approve before every page is rebuilt. */
class PedalSheet final : public juce::Component
{
public:
    explicit PedalSheet(dsg::ui::Theme themeToUse)
        : theme(std::move(themeToUse))
    {
        setSize(1640, 1320);
    }

    void paint(juce::Graphics& g) override
    {
        using namespace dsg::ui;

        // The pedalboard floor.
        const bool dark = theme.name == "Dark";
        g.setGradientFill(juce::ColourGradient(dark ? juce::Colour(0xff1a1a1d) : juce::Colour(0xffe9e6e8), 0.0f, 0.0f,
                                               dark ? juce::Colour(0xff0b0b0d) : juce::Colour(0xffd5d0d3), 0.0f, (float) getHeight(), false));
        g.fillAll();

        g.setColour(theme.dimText);
        g.setFont(font(15.0f, Weight::semibold, 0.12f));
        g.drawText("DESIGN SHEET 3  -  PEDALS  (" + theme.name.toUpperCase() + ")", 30, 18, 800, 24, juce::Justification::centredLeft);

        // Every pedal, at its defaults, a few switched on.
        const juce::Colour pink(0xffff2e93);
        const float h = 330.0f, w = h * 0.62f, gap = 12.0f;
        float x = 30.0f, y = 56.0f;

        for (int t = 0; t < dsg::numPedalTypes; ++t)
        {
            const auto type = (dsg::PedalType) t;
            const float width = w * widthFactor(type);

            if (x + width > (float) getWidth() - 20.0f)
            {
                x = 30.0f;
                y += h + 26.0f;
            }

            drawPedal(g, { x, y, width, h }, lookFor(type, nullptr, t % 3 == 0));
            g.setColour(theme.dimText);
            g.setFont(font(12.0f, Weight::medium, 0.08f));
            g.drawText(juce::String(dsg::describe(type).displayName) + "  (" + dsg::describe(type).typeName + ")",
                       juce::Rectangle<float>(x, y + h - 14.0f, width, 16.0f), juce::Justification::centred);
            x += width + gap;
        }

        // Milestone 7 previews: the octaver and the whammy-style pitch shifter (looks only; no sound yet).
        {
            PedalLook litter;
            litter.name = "Litter";
            litter.icon = PedalIcon::litter;
            litter.finish = { juce::Colour(0xff9c2a5f), juce::Colour(0xfff6f1f3), 0.5f, 401 };
            litter.knobs = { { "Oct Down", 0.7f }, { "Oct Up", 0.3f }, { "Dry", 0.8f } };
            litter.on = true;

            PedalLook yowl;
            yowl.name = "Yowl";
            yowl.icon = PedalIcon::yowl;
            yowl.form = PedalForm::expression;
            yowl.finish = { juce::Colour(0xffff2e93), juce::Colour(0xff141216), 0.5f, 403 };
            yowl.knobs = { { "Mix", 1.0f } };
            yowl.toggles = { { "Interval", "+1 Oct", 0, 3 } };
            yowl.treadle = 0.35f;

            if (x + w * 2.45f + gap > (float) getWidth() - 20.0f)
            {
                x = 30.0f;
                y += h + 26.0f;
            }

            drawPedal(g, { x, y, w, h }, litter);
            g.setColour(theme.dimText);
            g.setFont(font(12.0f, Weight::medium, 0.08f));
            g.drawText("Litter  (Octaver, milestone 7)", juce::Rectangle<float>(x, y + h - 14.0f, w, 16.0f), juce::Justification::centred);
            x += w + gap;
            drawPedal(g, { x, y, w * 1.45f, h }, yowl);
            g.setColour(theme.dimText);
            g.setFont(font(12.0f, Weight::medium, 0.08f));
            g.drawText("Yowl  (Pitch Shifter, milestone 7)", juce::Rectangle<float>(x, y + h - 14.0f, w * 1.45f, 16.0f), juce::Justification::centred);
        }

        // Close-ups: knob, stomp switch, LEDs.
        y += h + 30.0f;
        drawPedalKnob(g, { 120.0f, y + 60.0f }, 52.0f, 0.62f);
        drawStompSwitch(g, { 320.0f, y + 60.0f }, 62.0f, false);
        drawJewelLed(g, { 470.0f, y + 60.0f }, 16.0f, true, pink);
        drawJewelLed(g, { 540.0f, y + 60.0f }, 16.0f, false, pink);
        drawToggleSwitch(g, { 610.0f, y + 60.0f }, 16.0f, 0, 3);

        g.setColour(theme.dimText);
        g.setFont(font(14.0f, Weight::regular));
        g.drawFittedText("Vector and procedural textures only (paint, grain, scratches, edge wear): sharp at any size, no images.\n"
                         "Each pedal has its own colour in our tones and its own hand-drawn icon; the knobs, switch and LED are shared.",
                         680, (int) y + 20, 920, 80, juce::Justification::topLeft, 3);
    }

private:
    dsg::ui::Theme theme;
};
