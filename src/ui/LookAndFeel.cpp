#include "ui/LookAndFeel.h"

#include "ui/PedalArt.h"

#include "ui/Fonts.h"
#include "ui/MusicText.h"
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

namespace
{
constexpr float keyHeight = 3.5f; // how far a text button's cap stands off the panel

KeycapLook keycapFor(const juce::Button& button, juce::Colour background, juce::Colour onColour, bool dark, bool highlighted, bool down)
{
    const bool on = button.getToggleState();
    KeycapLook look;
    look.colour = on ? onColour : background;
    look.corner = std::min(9.0f, (float) button.getHeight() * 0.3f);
    look.height = keyHeight;
    look.pressed = down;
    look.hover = highlighted;
    look.enabled = button.isEnabled();
    look.darkPanel = dark;
    look.glow = on ? onColour : juce::Colour();
    return look;
}
} // namespace

void LookAndFeel::drawButtonBackground(juce::Graphics& g, juce::Button& button, const juce::Colour& background, bool highlighted, bool down)
{
    // A key you can press (Painters: drawKeycap): its front wall under it, a bevelled top lit from the
    // top left, a shadow. Pressed, it sinks. Lit (toggled on) keys glow.
    drawKeycap(g, button.getLocalBounds().toFloat(),
               keycapFor(button, background, findColour(juce::TextButton::buttonOnColourId), theme.name == "Dark", highlighted, down));
}

void LookAndFeel::drawButtonText(juce::Graphics& g, juce::TextButton& button, bool, bool down)
{
    // The legend sits on the key's top: it moves down with it, with a faint engraved shadow.
    const auto area = button.getLocalBounds().toFloat().reduced(0.5f).withTrimmedRight(1.5f).withTrimmedBottom(keyHeight).translated(0.0f, down ? keyHeight * 0.65f : 0.0f).reduced(4.0f, 0.0f);
    const auto colour = button.findColour(button.getToggleState() ? juce::TextButton::textColourOnId : juce::TextButton::textColourOffId)
                            .withMultipliedAlpha(button.isEnabled() ? 1.0f : 0.5f);
    g.setFont(getTextButtonFont(button, button.getHeight()));
    g.setColour(colour.getPerceivedBrightness() > 0.5f ? juce::Colours::black.withAlpha(0.35f) : juce::Colours::white.withAlpha(0.25f));
    g.drawFittedText(button.getButtonText(), area.translated(0.0f, 1.0f).toNearestInt(), juce::Justification::centred, 1, 0.8f);
    g.setColour(colour);
    g.drawFittedText(button.getButtonText(), area.toNearestInt(), juce::Justification::centred, 1, 0.8f);
}

juce::Font LookAndFeel::getTextButtonFont(juce::TextButton&, int buttonHeight)
{
    return font(std::min(15.0f, (float) buttonHeight * 0.48f), Weight::semibold);
}

void LookAndFeel::drawToggleButton(juce::Graphics& g, juce::ToggleButton& button, bool highlighted, bool)
{
    // Hardware, like the amp's Norm and Power: a chrome bat lever on a hex nut (up = on), a jewel LED
    // that lights with it, then the name.
    auto area = button.getLocalBounds().toFloat();
    const float h = std::min(22.0f, area.getHeight() - 2.0f);
    const bool on = button.getToggleState();
    const float alpha = button.isEnabled() ? 1.0f : 0.45f;
    const juce::Point<float> lever { area.getX() + h * 0.6f, area.getCentreY() };
    const juce::Point<float> led { area.getX() + h * 1.6f, area.getCentreY() };

    // The lever and its shadow reach past the button (letHardwareOverhang): when it flips, the panel
    // round it is drawn again too.
    if (auto& drawn = button.getProperties(); ! drawn.contains("leverUp") || (bool) drawn["leverUp"] != on)
    {
        const bool first = ! drawn.contains("leverUp");
        drawn.set("leverUp", on);

        if (auto* parent = button.getParentComponent(); parent != nullptr && ! first && button.isPaintingUnclipped())
            parent->repaint(button.getBounds().expanded((int) (h * 2.0f)));
    }

    {
        juce::Graphics::ScopedSaveState state(g);
        g.setOpacity(alpha);
        drawToggleSwitch(g, lever, h * 0.4f, on ? 0 : 1, 2);
        drawJewelLed(g, led, h * 0.19f, on && button.isEnabled(), theme.accent);
    }

    if (highlighted)
    {
        g.setColour(theme.accent.withAlpha(0.3f));
        g.drawEllipse(juce::Rectangle<float>(h * 1.05f, h * 1.05f).withCentre(lever), 1.2f);
    }

    g.setColour(button.findColour(juce::ToggleButton::textColourId).withMultipliedAlpha(alpha));
    g.setFont(font(std::min(15.0f, area.getHeight() * 0.62f)));
    g.drawText(button.getButtonText(), area.withTrimmedLeft(h * 2.15f), juce::Justification::centredLeft, true);
}

void LookAndFeel::drawComboBox(juce::Graphics& g, int width, int height, bool down, int, int, int, int, juce::ComboBox& box)
{
    // A selector: the choice shows in a pocket milled into the panel (darker inside, shaded by its top
    // wall, light on its bottom lip); beside it a raised cap, the part you press, carries the arrow.
    const bool dark = theme.name == "Dark";
    const float alpha = box.isEnabled() ? 1.0f : 0.5f;
    const auto area = juce::Rectangle<float>(0.0f, 0.0f, (float) width, (float) height).reduced(0.5f).withTrimmedBottom(1.0f);
    const float radius = std::min(8.0f, area.getHeight() * 0.28f);
    const auto base = box.findColour(juce::ComboBox::backgroundColourId);

    g.setColour(juce::Colours::white.withAlpha(dark ? 0.08f : 0.95f));
    g.fillRoundedRectangle(area.translated(0.0f, 1.0f), radius);
    g.setGradientFill(juce::ColourGradient(base.darker(dark ? 1.8f : 0.07f).withMultipliedAlpha(alpha), 0.0f, area.getY(),
                                           base.darker(dark ? 1.1f : 0.0f).withMultipliedAlpha(alpha), 0.0f, area.getBottom(), false));
    g.fillRoundedRectangle(area, radius);
    g.setGradientFill(juce::ColourGradient(juce::Colours::black.withAlpha(dark ? 0.6f : 0.14f), 0.0f, area.getY(), juce::Colours::transparentBlack, 0.0f,
                                           area.getY() + std::min(7.0f, area.getHeight() * 0.3f), false));
    g.fillRoundedRectangle(area, radius);
    g.setColour(box.hasKeyboardFocus(false) ? theme.accent : juce::Colours::black.withAlpha(dark ? 0.85f : 0.2f));
    g.drawRoundedRectangle(area, radius, 1.0f);

    // The cap: lit from above, sinking a little when pressed.
    const float capSize = area.getHeight() - 6.0f;
    auto cap = juce::Rectangle<float>(area.getRight() - capSize - 3.0f, area.getY() + 3.0f, capSize, capSize);
    const float capRadius = std::min(5.0f, capSize * 0.25f);
    g.setColour(juce::Colours::black.withAlpha((dark ? 0.7f : 0.22f) * alpha));
    g.fillRoundedRectangle(cap.translated(0.5f, 1.5f), capRadius);

    if (down)
        cap = cap.translated(0.0f, 1.0f);

    g.setGradientFill(juce::ColourGradient((dark ? juce::Colour(0xff403e47) : juce::Colours::white).withMultipliedAlpha(alpha), 0.0f, cap.getY(),
                                           (dark ? juce::Colour(0xff222127) : juce::Colour(0xffe6dce2)).withMultipliedAlpha(alpha), 0.0f, cap.getBottom(), false));
    g.fillRoundedRectangle(cap, capRadius);
    g.setColour(juce::Colours::white.withAlpha((dark ? 0.16f : 0.95f) * alpha));
    g.drawLine(cap.getX() + capRadius, cap.getY() + 1.0f, cap.getRight() - capRadius, cap.getY() + 1.0f, 1.0f);
    g.setColour(juce::Colours::black.withAlpha(dark ? 0.75f : 0.24f));
    g.drawRoundedRectangle(cap, capRadius, 0.8f);

    const float cx = cap.getCentreX(), cy = cap.getCentreY() + 0.5f, s = std::min(4.5f, capSize * 0.19f);
    juce::Path chevron;
    chevron.startNewSubPath(cx - s, cy - s * 0.5f);
    chevron.lineTo(cx, cy + s * 0.5f);
    chevron.lineTo(cx + s, cy - s * 0.5f);
    g.setColour((dark ? juce::Colour(0xffe2dfe8) : theme.text.withAlpha(0.85f)).withMultipliedAlpha(alpha));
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
    // A plate like the panels: lit along its top edge, darker towards the bottom, a fine dark outline.
    const bool dark = theme.name == "Dark";
    const auto base = findColour(juce::PopupMenu::backgroundColourId);
    g.setGradientFill(juce::ColourGradient(base.brighter(dark ? 0.1f : 0.0f), 0.0f, 0.0f, base.darker(dark ? 0.2f : 0.03f), 0.0f, (float) height, false));
    g.fillAll();
    g.setColour(juce::Colours::white.withAlpha(dark ? 0.12f : 0.9f));
    g.fillRect(1, 1, width - 2, 1);
    g.setColour(juce::Colours::black.withAlpha(dark ? 0.8f : 0.25f));
    g.drawRect(0, 0, width, height);
}

void LookAndFeel::drawPopupMenuItem(juce::Graphics& g, const juce::Rectangle<int>& area, bool isSeparator, bool isActive, bool isHighlighted,
                                    bool isTicked, bool hasSubMenu, const juce::String& text, const juce::String& shortcutKeyText,
                                    const juce::Drawable* icon, const juce::Colour* textColour)
{
    if (isSeparator || ! hasAccidentals(text))
    {
        LookAndFeel_V4::drawPopupMenuItem(g, area, isSeparator, isActive, isHighlighted, isTicked, hasSubMenu, text, shortcutKeyText, icon, textColour);
        return;
    }

    // A name with flat or sharp signs (the FretMap's tunings and strings): JUCE draws the rest of the item,
    // the text goes where JUCE would put it, with the signs drawn as shapes.
    LookAndFeel_V4::drawPopupMenuItem(g, area, isSeparator, isActive, isHighlighted, isTicked, hasSubMenu, {}, shortcutKeyText, icon, textColour);

    auto r = area.reduced(1);
    r.reduce(std::min(5, area.getWidth() / 20), 0);
    auto menuFont = getPopupMenuFont();
    const float maxFontHeight = (float) r.getHeight() / 1.3f;

    if (menuFont.getHeight() > maxFontHeight)
        menuFont.setHeight(maxFontHeight);

    r.removeFromLeft(juce::roundToInt(maxFontHeight));

    if (icon != nullptr)
        r.removeFromLeft(juce::roundToInt(maxFontHeight * 0.5f));

    if (hasSubMenu)
        r.removeFromRight((int) (0.6f * getPopupMenuFont().getAscent()));

    r.removeFromRight(3);

    if (shortcutKeyText.isNotEmpty())
        r.removeFromRight(juce::roundToInt(juce::GlyphArrangement::getStringWidth(menuFont.withHeight(menuFont.getHeight() * 0.75f), shortcutKeyText)) + 8);

    const auto colour = isHighlighted && isActive ? findColour(juce::PopupMenu::highlightedTextColourId)
                                                  : (textColour == nullptr ? findColour(juce::PopupMenu::textColourId) : *textColour)
                                                        .withMultipliedAlpha(isActive ? 1.0f : 0.5f);
    g.setColour(colour);
    g.setFont(menuFont);
    drawMusicText(g, text, r, juce::Justification::centredLeft);
}

#if JUCE_IOS || JUCE_ANDROID
void LookAndFeel::getIdealPopupMenuItemSize(const juce::String& text, bool isSeparator, int standardHeight, int& width, int& height)
{
    LookAndFeel_V4::getIdealPopupMenuItemSize(text, isSeparator, standardHeight, width, height);

    // The interface is drawn smaller on a phone than on an iPad, so it needs more of its own units there.
   #if JUCE_ANDROID
    constexpr int lowest = 42;
   #else
    constexpr int lowest = 36;
   #endif

    if (! isSeparator && height < lowest)
    {
        width += (lowest - height) * 2;
        height = lowest;
    }
}
#endif

juce::Font LookAndFeel::getPopupMenuFont()
{
#if JUCE_ANDROID
    return font(18.0f);
#else
    return font(15.0f);
#endif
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
    // A slot milled into the panel, and a metal slider in it with three grip lines.
    const bool dark = theme.name == "Dark";
    const auto track = juce::Rectangle<float>((float) x, (float) y, (float) width, (float) height).reduced(vertical ? 2.5f : 0.0f, vertical ? 0.0f : 2.5f);
    const float trackRadius = std::min(track.getWidth(), track.getHeight()) * 0.5f;
    g.setColour(juce::Colours::black.withAlpha(dark ? 0.45f : 0.08f));
    g.fillRoundedRectangle(track, trackRadius);
    g.setColour(juce::Colours::white.withAlpha(dark ? 0.05f : 0.7f));
    g.drawRoundedRectangle(track.translated(0.0f, 0.6f), trackRadius, 0.6f);

    const auto thumb = vertical ? juce::Rectangle<float>((float) x + 1.5f, (float) thumbStart, (float) width - 3.0f, (float) thumbSize)
                                : juce::Rectangle<float>((float) thumbStart, (float) y + 1.5f, (float) thumbSize, (float) height - 3.0f);
    const float radius = std::min(thumb.getWidth(), thumb.getHeight()) * 0.5f;
    const float lift = down ? 0.25f : over ? 0.12f : 0.0f;
    const auto light = (dark ? juce::Colour(0xff6a6872) : juce::Colour(0xffffffff)).brighter(lift);
    const auto shade = (dark ? juce::Colour(0xff34323a) : juce::Colour(0xffcfc3ca)).brighter(lift);
    g.setGradientFill(vertical ? juce::ColourGradient(light, thumb.getX(), 0.0f, shade, thumb.getRight(), 0.0f, false)
                               : juce::ColourGradient(light, 0.0f, thumb.getY(), shade, 0.0f, thumb.getBottom(), false));
    g.fillRoundedRectangle(thumb, radius);
    g.setColour(juce::Colours::black.withAlpha(dark ? 0.7f : 0.25f));
    g.drawRoundedRectangle(thumb, radius, 0.8f);

    if (thumbSize > 24)
    {
        const auto c = thumb.getCentre();

        for (const float offset : { -3.0f, 0.0f, 3.0f })
        {
            g.setColour(juce::Colours::black.withAlpha(dark ? 0.55f : 0.25f));

            if (vertical)
                g.fillRect(thumb.getX() + 2.0f, c.y + offset, thumb.getWidth() - 4.0f, 1.0f);
            else
                g.fillRect(c.x + offset, thumb.getY() + 2.0f, 1.0f, thumb.getHeight() - 4.0f);
        }
    }
}

void LookAndFeel::fillTextEditorBackground(juce::Graphics& g, int width, int height, juce::TextEditor& editor)
{
    // A pocket in the panel, like the selectors: the editor's own colour, shaded by its top wall.
    const bool dark = theme.name == "Dark";
    const auto area = juce::Rectangle<float>(0.0f, 0.0f, (float) width, (float) height);
    const auto base = editor.findColour(juce::TextEditor::backgroundColourId);
    const bool pocket = ! editor.isReadOnly() && base.getAlpha() > 0 && height <= 60;
    g.setColour(pocket && dark ? base.darker(0.6f) : base);
    g.fillRoundedRectangle(area, 8.0f);

    if (pocket)
    {
        g.setGradientFill(juce::ColourGradient(juce::Colours::black.withAlpha(dark ? 0.55f : 0.13f), 0.0f, 0.0f, juce::Colours::transparentBlack, 0.0f,
                                               std::min(7.0f, (float) height * 0.3f), false));
        g.fillRoundedRectangle(area, 8.0f);
    }
}

void LookAndFeel::drawTextEditorOutline(juce::Graphics& g, int width, int height, juce::TextEditor& editor)
{
    if (! editor.isEnabled() || editor.isReadOnly())
        return;

    const bool dark = theme.name == "Dark";
    const bool focused = editor.hasKeyboardFocus(true);
    g.setColour(focused ? editor.findColour(juce::TextEditor::focusedOutlineColourId) : juce::Colours::black.withAlpha(dark ? 0.85f : 0.2f));
    g.drawRoundedRectangle(juce::Rectangle<float>(0.5f, 0.5f, (float) width - 1.0f, (float) height - 1.0f), 8.0f, 1.0f);
}

} // namespace dsg::ui
