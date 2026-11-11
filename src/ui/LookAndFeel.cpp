#include "ui/LookAndFeel.h"

#include "ui/Fonts.h"
#include "ui/Painters.h"

namespace dsg::ui
{

LookAndFeel::LookAndFeel(const Theme& themeToUse)
    : theme(themeToUse)
{
    const auto onAccent = juce::Colours::black;
    const bool dark = theme.name == "Dark";
    const auto field = dark ? theme.raised : juce::Colours::white;
    const auto line = dark ? juce::Colours::white.withAlpha(0.08f) : juce::Colours::black.withAlpha(0.12f);

    setColour(juce::ResizableWindow::backgroundColourId, theme.background);
    setColour(juce::DocumentWindow::backgroundColourId, theme.background);

    setColour(juce::TextButton::buttonColourId, field);
    setColour(juce::TextButton::buttonOnColourId, theme.accent);
    setColour(juce::TextButton::textColourOffId, theme.text);
    setColour(juce::TextButton::textColourOnId, onAccent);
    setColour(juce::ComboBox::outlineColourId, line);

    setColour(juce::ComboBox::backgroundColourId, field);
    setColour(juce::ComboBox::textColourId, theme.text);
    setColour(juce::ComboBox::arrowColourId, theme.dimText);
    setColour(juce::ComboBox::focusedOutlineColourId, theme.accent);

    setColour(juce::PopupMenu::backgroundColourId, dark ? theme.surface : juce::Colours::white);
    setColour(juce::PopupMenu::textColourId, theme.text);
    setColour(juce::PopupMenu::headerTextColourId, theme.accentText);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, theme.accent);
    setColour(juce::PopupMenu::highlightedTextColourId, onAccent);

    setColour(juce::Label::textColourId, theme.text);
    setColour(juce::TextEditor::backgroundColourId, field);
    setColour(juce::TextEditor::textColourId, theme.text);
    setColour(juce::TextEditor::outlineColourId, line);
    setColour(juce::TextEditor::focusedOutlineColourId, theme.accent);
    setColour(juce::TextEditor::highlightColourId, theme.accent.withAlpha(0.35f));
    setColour(juce::CaretComponent::caretColourId, theme.accent);

    setColour(juce::ListBox::backgroundColourId, theme.surface);
    setColour(juce::ListBox::outlineColourId, line);
    setColour(juce::ScrollBar::thumbColourId, theme.dimText.withAlpha(0.5f));

    setColour(juce::ToggleButton::textColourId, theme.text);
    setColour(juce::ToggleButton::tickColourId, theme.accent);
    setColour(juce::ToggleButton::tickDisabledColourId, theme.dimText);

    setColour(juce::Slider::rotarySliderFillColourId, theme.accent);
    setColour(juce::Slider::textBoxTextColourId, theme.text);
    setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour(juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);

    setColour(juce::AlertWindow::backgroundColourId, dark ? theme.surface : juce::Colours::white);
    setColour(juce::AlertWindow::textColourId, theme.text);
    setColour(juce::AlertWindow::outlineColourId, theme.accent);
    setColour(juce::TooltipWindow::backgroundColourId, dark ? theme.raised : juce::Colours::white);
    setColour(juce::TooltipWindow::textColourId, theme.text);
    setColour(juce::TooltipWindow::outlineColourId, line);

    setColour(juce::HyperlinkButton::textColourId, theme.accentText);
}

juce::Typeface::Ptr LookAndFeel::getTypefaceForFont(const juce::Font& f)
{
    return font(f.getHeight(), f.isBold() ? Weight::semibold : Weight::regular).getTypefacePtr();
}

void LookAndFeel::drawButtonBackground(juce::Graphics& g, juce::Button& button, const juce::Colour& background, bool highlighted, bool down)
{
    const auto area = button.getLocalBounds().toFloat().reduced(0.5f);
    const float radius = std::min(10.0f, area.getHeight() * 0.3f);
    auto colour = button.getToggleState() ? findColour(juce::TextButton::buttonOnColourId) : background;

    if (! button.isEnabled())
        colour = colour.withMultipliedAlpha(0.5f);
    else if (down)
        colour = colour.darker(0.15f);
    else if (highlighted)
        colour = colour.brighter(theme.name == "Dark" ? 0.12f : 0.0f).darker(theme.name == "Dark" ? 0.0f : 0.04f);

    g.setColour(colour);
    g.fillRoundedRectangle(area, radius);

    if (! button.getToggleState())
    {
        g.setColour(findColour(juce::ComboBox::outlineColourId));
        g.drawRoundedRectangle(area, radius, 1.0f);
    }
}

juce::Font LookAndFeel::getTextButtonFont(juce::TextButton&, int buttonHeight)
{
    return font(std::min(15.0f, (float) buttonHeight * 0.48f), Weight::semibold);
}

void LookAndFeel::drawToggleButton(juce::Graphics& g, juce::ToggleButton& button, bool highlighted, bool)
{
    // A pill switch on the left, the text after it.
    auto area = button.getLocalBounds().toFloat();
    const float h = std::min(20.0f, area.getHeight() - 4.0f);
    const auto track = juce::Rectangle<float>(h * 1.8f, h).withCentre({ area.getX() + h * 0.9f + 1.0f, area.getCentreY() });
    const bool on = button.getToggleState();
    const float alpha = button.isEnabled() ? 1.0f : 0.45f;

    g.setColour((on ? theme.accent : (theme.name == "Dark" ? juce::Colour(0xff3a3a42) : juce::Colour(0xffd9cfd4))).withMultipliedAlpha(alpha));
    g.fillRoundedRectangle(track, h * 0.5f);

    const float knob = h - 4.0f;
    const auto thumb = juce::Rectangle<float>(knob, knob).withCentre({ on ? track.getRight() - h * 0.5f : track.getX() + h * 0.5f, track.getCentreY() });
    g.setColour(juce::Colours::white.withMultipliedAlpha(alpha));
    g.fillEllipse(thumb);

    if (highlighted)
    {
        g.setColour(theme.accent.withAlpha(0.35f));
        g.drawRoundedRectangle(track.expanded(1.5f), h * 0.5f + 1.5f, 1.5f);
    }

    g.setColour(button.findColour(juce::ToggleButton::textColourId).withMultipliedAlpha(alpha));
    g.setFont(font(std::min(15.0f, area.getHeight() * 0.62f)));
    g.drawText(button.getButtonText(), area.withTrimmedLeft(track.getWidth() + 8.0f), juce::Justification::centredLeft, true);
}

void LookAndFeel::drawComboBox(juce::Graphics& g, int width, int height, bool, int, int, int, int, juce::ComboBox& box)
{
    const auto area = juce::Rectangle<float>(0.0f, 0.0f, (float) width, (float) height).reduced(0.5f);
    const float radius = std::min(10.0f, area.getHeight() * 0.3f);
    g.setColour(box.findColour(juce::ComboBox::backgroundColourId).withMultipliedAlpha(box.isEnabled() ? 1.0f : 0.5f));
    g.fillRoundedRectangle(area, radius);
    g.setColour(box.hasKeyboardFocus(false) ? theme.accent : box.findColour(juce::ComboBox::outlineColourId));
    g.drawRoundedRectangle(area, radius, 1.0f);

    // Chevron
    const float cx = (float) width - (float) height * 0.45f, cy = (float) height * 0.5f, s = (float) height * 0.12f;
    juce::Path chevron;
    chevron.startNewSubPath(cx - s, cy - s * 0.5f);
    chevron.lineTo(cx, cy + s * 0.5f);
    chevron.lineTo(cx + s, cy - s * 0.5f);
    g.setColour(box.findColour(juce::ComboBox::arrowColourId));
    g.strokePath(chevron, juce::PathStrokeType(1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

juce::Font LookAndFeel::getComboBoxFont(juce::ComboBox& box)
{
    return font(std::min(15.0f, (float) box.getHeight() * 0.5f), Weight::medium);
}

void LookAndFeel::positionComboBoxText(juce::ComboBox& box, juce::Label& label)
{
    label.setBounds(8, 1, box.getWidth() - box.getHeight() - 8, box.getHeight() - 2);
    label.setFont(getComboBoxFont(box));
}

void LookAndFeel::drawPopupMenuBackground(juce::Graphics& g, int width, int height)
{
    g.fillAll(findColour(juce::PopupMenu::backgroundColourId));
    g.setColour(findColour(juce::ComboBox::outlineColourId));
    g.drawRect(0, 0, width, height);
}

juce::Font LookAndFeel::getPopupMenuFont()
{
    return font(15.0f);
}

void LookAndFeel::drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height, float position, float, float, juce::Slider&)
{
    const float size = (float) std::min(width, height);
    const auto bounds = juce::Rectangle<float>(size, size).withCentre(juce::Rectangle<float>((float) x, (float) y, (float) width, (float) height).getCentre());
    drawKnob(g, bounds, position, theme, size >= 110.0f);
}

void LookAndFeel::drawScrollbar(juce::Graphics& g, juce::ScrollBar&, int x, int y, int width, int height, bool vertical, int thumbStart,
                                int thumbSize, bool over, bool down)
{
    const auto thumb = vertical ? juce::Rectangle<float>((float) x + 2.0f, (float) thumbStart, (float) width - 4.0f, (float) thumbSize)
                                : juce::Rectangle<float>((float) thumbStart, (float) y + 2.0f, (float) thumbSize, (float) height - 4.0f);
    g.setColour(theme.dimText.withAlpha(down ? 0.8f : over ? 0.6f : 0.4f));
    g.fillRoundedRectangle(thumb, std::min(thumb.getWidth(), thumb.getHeight()) * 0.5f);
}

void LookAndFeel::fillTextEditorBackground(juce::Graphics& g, int width, int height, juce::TextEditor& editor)
{
    g.setColour(editor.findColour(juce::TextEditor::backgroundColourId));
    g.fillRoundedRectangle(juce::Rectangle<float>(0.0f, 0.0f, (float) width, (float) height), 8.0f);
}

void LookAndFeel::drawTextEditorOutline(juce::Graphics& g, int width, int height, juce::TextEditor& editor)
{
    if (! editor.isEnabled() || editor.isReadOnly())
        return;

    g.setColour(editor.hasKeyboardFocus(true) ? editor.findColour(juce::TextEditor::focusedOutlineColourId)
                                              : editor.findColour(juce::TextEditor::outlineColourId));
    g.drawRoundedRectangle(juce::Rectangle<float>(0.5f, 0.5f, (float) width - 1.0f, (float) height - 1.0f), 8.0f, 1.0f);
}

} // namespace dsg::ui
