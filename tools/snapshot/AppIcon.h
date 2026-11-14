#pragma once

#include "ui/AmpArt.h"
#include "ui/Painters.h"
#include "ui/PedalArt.h"
#include "ui/Theme.h"

#include <juce_gui_basics/juce_gui_basics.h>

/**
    The app's icon (assets/icon/DarkProwler-1024.png, ICON_BIG in CMakeLists.txt): our cat in pink neon on a
    dark, lacquered tile with a faint leopard print, on the macOS icon grid (an 824-pixel tile in 1024, room
    for its shadow). JUCE turns it into the .icns of the Mac app and the .ico of the Windows one.
*/
class AppIcon final : public juce::Component
{
public:
    AppIcon() { setSize(1024, 1024); }

    void paint(juce::Graphics& g) override
    {
        using namespace dsg::ui;
        const juce::Colour pink(0xffff2e93);
        const auto tile = juce::Rectangle<float>(100.0f, 92.0f, 824.0f, 824.0f);
        juce::Path shape;
        shape.addRoundedRectangle(tile, 185.0f);

        juce::DropShadow(juce::Colours::black.withAlpha(0.45f), 36, { 0, 14 }).drawForPath(g, shape);

        {
            juce::Graphics::ScopedSaveState state(g);
            g.reduceClipRegion(shape);

            // Deep plum to black, a faint leopard print under the lacquer, and a pink haze behind the cat.
            g.setGradientFill(juce::ColourGradient(juce::Colour(0xff2b1121), tile.getX(), tile.getY(), juce::Colour(0xff09080b),
                                                   tile.getX(), tile.getBottom(), false));
            g.fillRect(tile);

            {
                // The print on its own image, then laid on faintly (the painter fills its own pink base).
                juce::Image print(juce::Image::ARGB, getWidth(), getHeight(), true);
                {
                    juce::Graphics printGraphics(print);
                    drawLeopard(printGraphics, tile, LeopardVariant::large, Theme::dark(), 41, 2.4f);
                }
                g.setOpacity(0.07f);
                g.drawImageAt(print, 0, 0);
                g.setOpacity(1.0f);
            }

            g.setGradientFill(juce::ColourGradient(pink.withAlpha(0.32f), tile.getCentreX(), tile.getCentreY() + 40.0f, pink.withAlpha(0.0f),
                                                   tile.getCentreX() + 430.0f, tile.getCentreY() + 40.0f, true));
            g.fillRect(tile);

            // The cat, in neon: its glow first, then the tube itself, lighter at its core.
            const auto catArea = juce::Rectangle<float>(540.0f, 540.0f).withCentre({ tile.getCentreX(), tile.getCentreY() + 30.0f });
            juce::Image cat(juce::Image::ARGB, getWidth(), getHeight(), true);
            {
                juce::Graphics catGraphics(cat);
                drawPedalIcon(catGraphics, catArea, PedalIcon::catHead, pink, pink, 11); // one colour: a tube, not worn paint
            }

            juce::DropShadow(pink.withAlpha(0.85f), 70, {}).drawForImage(g, cat.createCopy());
            juce::DropShadow(pink, 18, {}).drawForImage(g, cat.createCopy());
            g.drawImageAt(cat, 0, 0);
            g.setColour(juce::Colours::white.withAlpha(0.35f)); // the hot core of the tube
            g.drawImageAt(cat, 0, 0, true);

            // Lacquer: a soft gloss over the top half.
            g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(0.13f), tile.getX(), tile.getY(), juce::Colours::white.withAlpha(0.0f),
                                                   tile.getX(), tile.getCentreY(), false));
            g.fillRect(tile.withHeight(tile.getHeight() * 0.5f));
        }

        // A fine edge: light at the top, the tile's own darker rim below.
        g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(0.22f), tile.getX(), tile.getY(), juce::Colours::black.withAlpha(0.4f),
                                               tile.getX(), tile.getBottom(), false));
        g.strokePath(shape, juce::PathStrokeType(3.0f));
    }
};
