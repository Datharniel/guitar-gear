#include "ui/MusicText.h"

#include <algorithm>
#include <vector>

namespace dsg::ui
{
namespace
{
constexpr juce::juce_wchar flat = 0x266d, sharp = 0x266f;

bool isSign(juce::juce_wchar c) { return c == flat || c == sharp; }

/** The capitals' height: the Inter's caps are three quarters of its ascent. */
float capHeight(const juce::Font& font) { return font.getAscent() * 0.75f; }

/** How far a sign advances the pen, in cap heights (its width and a little air either side). */
float signAdvance(juce::juce_wchar sign) { return sign == flat ? 0.56f : 0.66f; }

/** A run of plain text, or one sign. */
struct Run
{
    juce::String text;
    juce::juce_wchar sign = 0;
};

std::vector<Run> split(const juce::String& text)
{
    std::vector<Run> runs;
    juce::String plain;

    for (auto p = text.getCharPointer(); ! p.isEmpty(); ++p)
    {
        const auto c = *p;

        if (isSign(c))
        {
            if (plain.isNotEmpty())
                runs.push_back({ plain, 0 });

            plain.clear();
            runs.push_back({ {}, c });
        }
        else
        {
            plain += juce::String::charToString(c);
        }
    }

    if (plain.isNotEmpty())
        runs.push_back({ plain, 0 });

    return runs;
}

float runWidth(const juce::Font& font, const Run& run)
{
    return run.sign != 0 ? signAdvance(run.sign) * capHeight(font) : juce::GlyphArrangement::getStringWidth(font, run.text);
}

/** A flat: a thin stem from above the capitals to the baseline, and a bowl on its lower right. `x` is the pen position. */
void drawFlat(juce::Graphics& g, float x, float baseline, float cap)
{
    const float stem = std::max(0.9f, cap * 0.085f);
    const float left = x + cap * 0.1f + stem * 0.5f;
    g.drawLine(left, baseline - cap * 1.14f, left, baseline + stem * 0.3f, stem);

    juce::Path bowl;
    bowl.startNewSubPath(left, baseline - cap * 0.42f);
    bowl.cubicTo(left + cap * 0.14f, baseline - cap * 0.6f, left + cap * 0.42f, baseline - cap * 0.6f, left + cap * 0.38f, baseline - cap * 0.36f);
    bowl.cubicTo(left + cap * 0.35f, baseline - cap * 0.18f, left + cap * 0.16f, baseline - cap * 0.05f, left, baseline);
    g.strokePath(bowl, juce::PathStrokeType(std::max(1.0f, cap * 0.12f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

/** A sharp: two upright strokes crossed by two thick bars rising to the right. */
void drawSharp(juce::Graphics& g, float x, float baseline, float cap)
{
    const float stem = std::max(0.9f, cap * 0.08f);
    const float left = x + cap * 0.2f, right = x + cap * 0.44f;
    g.drawLine(left, baseline - cap * 1.02f, left, baseline + cap * 0.2f, stem);
    g.drawLine(right, baseline - cap * 1.12f, right, baseline + cap * 0.1f, stem);

    const float bar = std::max(1.2f, cap * 0.15f), from = x + cap * 0.06f, to = x + cap * 0.58f, rise = cap * 0.14f;

    for (const float at : { 0.3f, 0.7f })
    {
        juce::Path p;
        const float y = baseline - cap * at;
        p.startNewSubPath(from, y + rise * 0.5f + bar * 0.5f);
        p.lineTo(from, y + rise * 0.5f - bar * 0.5f);
        p.lineTo(to, y - rise * 0.5f - bar * 0.5f);
        p.lineTo(to, y - rise * 0.5f + bar * 0.5f);
        p.closeSubPath();
        g.fillPath(p);
    }
}
} // namespace

bool hasAccidentals(const juce::String& text)
{
    return text.containsChar(flat) || text.containsChar(sharp);
}

float musicTextWidth(const juce::Font& font, const juce::String& text)
{
    if (! hasAccidentals(text))
        return juce::GlyphArrangement::getStringWidth(font, text);

    float width = 0.0f;

    for (const auto& run : split(text))
        width += runWidth(font, run);

    return width;
}

void drawMusicText(juce::Graphics& g, const juce::String& text, juce::Rectangle<float> area, juce::Justification justification, bool useEllipsesIfTooBig)
{
    if (! hasAccidentals(text))
    {
        g.drawText(text, area, justification, useEllipsesIfTooBig);
        return;
    }

    const auto original = g.getCurrentFont();
    auto font = original;
    float width = musicTextWidth(font, text);

    if (width > area.getWidth() && width > 0.0f) // too wide: a smaller font, as drawFittedText would
    {
        font = font.withHeight(font.getHeight() * std::max(0.7f, area.getWidth() / width));
        width = musicTextWidth(font, text);
    }

    // Where JUCE would put the line: its box is the font's height, its baseline the ascent below the top.
    float x = area.getX();

    if (justification.testFlags(juce::Justification::horizontallyCentred))
        x = area.getCentreX() - width * 0.5f;
    else if (justification.testFlags(juce::Justification::right))
        x = area.getRight() - width;

    float top = area.getCentreY() - font.getHeight() * 0.5f;

    if (justification.testFlags(juce::Justification::top))
        top = area.getY();
    else if (justification.testFlags(juce::Justification::bottom))
        top = area.getBottom() - font.getHeight();

    const float baseline = top + font.getAscent(), cap = capHeight(font);
    const juce::Graphics::ScopedSaveState state(g);
    g.setFont(font);

    for (const auto& run : split(text))
    {
        const float w = runWidth(font, run);

        if (run.sign == flat)
            drawFlat(g, x, baseline, cap);
        else if (run.sign == sharp)
            drawSharp(g, x, baseline, cap);
        else
        {
            juce::GlyphArrangement glyphs;
            glyphs.addLineOfText(font, run.text, x, baseline);
            glyphs.draw(g);
        }

        x += w;
    }
}

void drawMusicText(juce::Graphics& g, const juce::String& text, juce::Rectangle<int> area, juce::Justification justification, bool useEllipsesIfTooBig)
{
    drawMusicText(g, text, area.toFloat(), justification, useEllipsesIfTooBig);
}

} // namespace dsg::ui
