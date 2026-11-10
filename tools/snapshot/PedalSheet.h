#pragma once

#include "ui/Fonts.h"
#include "ui/PedalArt.h"
#include "ui/Theme.h"

#include <juce_gui_basics/juce_gui_basics.h>

/** Design sheet 3: realistic pedals in our colours, for the player to approve before every page is rebuilt. */
class PedalSheet final : public juce::Component
{
public:
    explicit PedalSheet(dsg::ui::Theme themeToUse)
        : theme(std::move(themeToUse))
    {
        setSize(1640, 720);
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

        struct Item
        {
            PedalLook look;
        };

        const juce::Colour white(0xfff6f1f3), pink(0xffff2e93), black(0xff161417);
        std::vector<PedalLook> pedals {
            { "Purr", PedalIcon::catHead, { juce::Colour(0xffd8357c), white, 0.55f, 3 }, { { "Drive", 0.4f }, { "Level", 0.7f }, { "Tone", 0.55f } }, true },
            { "Claw", PedalIcon::claw, { juce::Colour(0xff1d1b1f), pink, 0.6f, 5 }, { { "Gain", 0.65f }, { "Level", 0.5f }, { "Tone", 0.45f } }, false },
            { "Velvet", PedalIcon::paw, { juce::Colour(0xff5b1f3e), juce::Colour(0xffffc4dc), 0.45f, 8 },
              { { "Sustain", 0.5f }, { "Attack", 0.3f }, { "Level", 0.5f }, { "Blend", 0.8f } }, true },
            { "Pride", PedalIcon::mane, { juce::Colour(0xffb7798b), white, 0.5f, 11 }, { { "Rate", 0.3f }, { "Depth", 0.5f }, { "Mix", 0.5f } }, false },
            { "Savanna", PedalIcon::sun, { juce::Colour(0xffe6ddd1), black, 0.4f, 13 },
              { { "Decay", 0.4f }, { "Mix", 0.3f }, { "Pre-Delay", 0.2f }, { "Damping", 0.5f } }, true },
            { "Echo", PedalIcon::echo, { juce::Colour(0xff3b393e), juce::Colour(0xffff6cb0), 0.5f, 17 },
              { { "Time", 0.45f }, { "Feedback", 0.35f }, { "Mix", 0.3f }, { "Filter", 0.6f } }, false },
        };

        const float w = 250.0f, h = 404.0f;

        for (size_t i = 0; i < pedals.size(); ++i)
            drawPedal(g, { 30.0f + (float) i * (w + 12.0f), 60.0f, w, h }, pedals[i]);

        // Close-ups: knob, stomp switch, LEDs.
        const float y = 540.0f;
        drawPedalKnob(g, { 120.0f, y + 60.0f }, 52.0f, 0.62f);
        drawStompSwitch(g, { 320.0f, y + 60.0f }, 62.0f, false);
        drawJewelLed(g, { 470.0f, y + 60.0f }, 16.0f, true, pink);
        drawJewelLed(g, { 540.0f, y + 60.0f }, 16.0f, false, pink);

        g.setColour(theme.dimText);
        g.setFont(font(14.0f, Weight::regular));
        g.drawFittedText("Vector and procedural textures only (paint, grain, scratches, edge wear): sharp at any size, no images.\n"
                         "Each pedal has its own colour in our tones and its own hand-drawn icon; the knobs, switch and LED are shared.",
                         640, (int) y + 20, 960, 80, juce::Justification::topLeft, 3);
    }

private:
    dsg::ui::Theme theme;
};
