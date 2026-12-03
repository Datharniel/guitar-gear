#include "plugin/FoldBar.h"

#include "ui/Fonts.h"
#include "ui/Painters.h"
#include "ui/PedalArt.h"
#include "ui/Theme.h"

namespace dsg
{

namespace
{
/** A chevron in `area`, pointing down (open me) or up (fold me). */
void drawChevron(juce::Graphics& g, juce::Rectangle<float> area, bool up, juce::Colour colour)
{
    const auto c = area.getCentre();
    const float w = std::min(area.getWidth(), area.getHeight()) * 0.32f, h = w * 0.55f;
    const float tip = up ? -h : h;
    juce::Path chevron;
    chevron.startNewSubPath(c.x - w, c.y - tip * 0.5f);
    chevron.lineTo(c.x, c.y + tip * 0.5f);
    chevron.lineTo(c.x + w, c.y - tip * 0.5f);
    g.setColour(colour);
    g.strokePath(chevron, juce::PathStrokeType(1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}
} // namespace

FoldedStrip::FoldedStrip(const juce::String& title)
    : juce::Button(title)
{
    setTooltip("Show the " + title.toLowerCase() + " again");
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
}

void FoldedStrip::setSummary(const juce::String& newSummary)
{
    if (newSummary != summary)
    {
        summary = newSummary;
        repaint();
    }
}

void FoldedStrip::setBeacon(bool lit)
{
    if (lit != beacon)
    {
        beacon = lit;
        repaint();
    }
}

void FoldedStrip::paintButton(juce::Graphics& g, bool highlighted, bool down)
{
    const auto& theme = ui::currentTheme();
    auto area = getLocalBounds().toFloat();
    ui::drawRecess(g, area, area.getHeight() * 0.5f);

    if (highlighted || down)
    {
        g.setColour(theme.accent.withAlpha(down ? 0.16f : 0.09f));
        g.fillRoundedRectangle(area.reduced(1.0f), area.getHeight() * 0.5f);
    }

    area = area.reduced(10.0f, 0.0f);

    if (beacon)
        ui::drawJewelLed(g, { area.getRight() - 6.0f, area.getCentreY() }, 4.0f, true, juce::Colour(0xff2ee59d));

    drawChevron(g, area.removeFromLeft(14.0f), false, highlighted ? theme.accentText : theme.dimText);
    area.removeFromLeft(6.0f);

    g.setColour(theme.accentText);
    g.setFont(ui::font(10.0f, ui::Weight::bold, 0.14f));
    const auto title = getButtonText().toUpperCase();
    const float titleWidth = juce::GlyphArrangement::getStringWidth(g.getCurrentFont(), title) + 2.0f;
    g.drawText(title, area.removeFromLeft(titleWidth), juce::Justification::centredLeft);
    area.removeFromLeft(12.0f);

    g.setColour(theme.text.withAlpha(0.82f));
    g.setFont(ui::font(12.0f, ui::Weight::medium));
    g.drawText(summary, area, juce::Justification::centredLeft, true);
}

FoldKey::FoldKey(const juce::String& barName)
    : juce::Button("Fold " + barName)
{
    setTooltip("Fold the " + barName + " away (click the strip to show it again)");
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
}

void FoldKey::paintButton(juce::Graphics& g, bool highlighted, bool down)
{
    const auto& theme = ui::currentTheme();
    const bool dark = theme.name == "Dark";
    ui::KeycapLook look;
    look.colour = dark ? juce::Colour(0xff1f1d23) : juce::Colour(0xfff3eef1);
    look.corner = 7.0f;
    look.height = 3.0f;
    look.pressed = down;
    look.hover = highlighted;
    look.darkPanel = dark;
    const auto top = ui::drawKeycap(g, getLocalBounds().toFloat().reduced(1.0f, 0.5f), look);
    drawChevron(g, top, true, highlighted ? theme.accentText : theme.text.withAlpha(0.8f));
}

} // namespace dsg
