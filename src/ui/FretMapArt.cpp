#include "ui/FretMapArt.h"

#include "ui/Fonts.h"
#include "ui/MusicText.h"

#include <cmath>

namespace dsg::ui
{

namespace
{
constexpr float labelWidth = 36.0f, openWidth = 34.0f, nutWidth = 7.0f, numbersHeight = 18.0f;
constexpr float fretRatio = 0.963f; // narrower than a real neck's 0.944, so the high frets stay playable on screen

bool isInlay(int fret) { return fret == 3 || fret == 5 || fret == 7 || fret == 9 || fret == 15 || fret == 17 || fret == 19 || fret == 21 || fret == 27; }
bool isDoubleInlay(int fret) { return fret == 12 || fret == 24; }

/** A string's thickness on screen from its open note (a plain high E is thinnest), and whether it is wound. */
float gaugeOf(int midi) { return juce::jlimit(1.0f, 4.6f, 1.0f + (float) (64 - midi) * 0.085f); }
bool isWound(int midi) { return midi <= 51; }

/** Pearl: a white disc with a soft pink and blue shimmer, set flush in the wood. */
void drawPearl(juce::Graphics& g, juce::Point<float> c, float r, juce::uint32 seed)
{
    juce::Random random((juce::int64) seed);
    g.setColour(juce::Colours::black.withAlpha(0.55f));
    g.fillEllipse(c.x - r - 1.0f, c.y - r - 0.5f, 2.0f * r + 2.0f, 2.0f * r + 2.0f);
    juce::ColourGradient pearl(juce::Colour(0xffe8e1d6), c.x - r * 0.35f, c.y - r * 0.4f, juce::Colour(0xff8f877e), c.x + r, c.y + r, true);
    pearl.addColour(0.55, juce::Colour(0xffc4bcb1));
    g.setGradientFill(pearl);
    g.fillEllipse(c.x - r, c.y - r, 2.0f * r, 2.0f * r);

    // The shimmer: a few translucent tints at random angles, as mother of pearl catches light in flakes.
    juce::Graphics::ScopedSaveState state(g);
    juce::Path disc;
    disc.addEllipse(c.x - r, c.y - r, 2.0f * r, 2.0f * r);
    g.reduceClipRegion(disc);

    for (int k = 0; k < 5; ++k)
    {
        const float angle = random.nextFloat() * juce::MathConstants<float>::twoPi;
        const auto tint = k % 2 == 0 ? juce::Colour(0xffff9ccc) : juce::Colour(0xff9cd8ff);
        const juce::Point<float> p { c.x + std::cos(angle) * r * 0.45f, c.y + std::sin(angle) * r * 0.45f };
        g.setColour(tint.withAlpha(0.18f + 0.12f * random.nextFloat()));
        g.fillEllipse(p.x - r * 0.5f, p.y - r * 0.3f, r, r * 0.6f);
    }

    g.setColour(juce::Colours::white.withAlpha(0.45f));
    g.fillEllipse(c.x - r * 0.55f, c.y - r * 0.6f, r * 0.55f, r * 0.4f);
}

/** The wood: dark rosewood with long grain lines, pores, and edges rolled into shade. */
void drawWood(juce::Graphics& g, juce::Rectangle<float> board, juce::uint32 seed)
{
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff311d14), 0.0f, board.getY(), juce::Colour(0xff1b0f0a), 0.0f, board.getBottom(), false));
    g.fillRect(board);

    juce::Graphics::ScopedSaveState state(g);
    g.reduceClipRegion(board.toNearestInt());
    juce::Random random((juce::int64) seed);

    // Grain: long, gently wandering lines, some lighter (the open grain catching light), most darker.
    for (int k = 0; k < (int) (board.getHeight() * 0.9f); ++k)
    {
        const float y = board.getY() + random.nextFloat() * board.getHeight();
        const bool light = random.nextFloat() < 0.35f;
        const float amplitude = 0.6f + 2.2f * random.nextFloat();
        const float wavelength = 120.0f + 380.0f * random.nextFloat();
        const float phase = random.nextFloat() * 6.28f;
        juce::Path line;
        line.startNewSubPath(board.getX(), y);

        for (float x = board.getX(); x <= board.getRight(); x += 12.0f)
            line.lineTo(x, y + amplitude * std::sin(phase + (x - board.getX()) / wavelength * 6.28f));

        g.setColour(light ? juce::Colour(0xff6b4330).withAlpha(0.08f + 0.12f * random.nextFloat())
                          : juce::Colours::black.withAlpha(0.1f + 0.2f * random.nextFloat()));
        g.strokePath(line, juce::PathStrokeType(0.5f + 1.1f * random.nextFloat()));
    }

    // Pores: short dark dashes along the grain.
    for (int k = 0; k < (int) (board.getWidth() * board.getHeight() / 160.0f); ++k)
    {
        const float x = board.getX() + random.nextFloat() * board.getWidth();
        const float y = board.getY() + random.nextFloat() * board.getHeight();
        const float length = 2.0f + 7.0f * random.nextFloat();
        g.setColour(juce::Colours::black.withAlpha(0.2f + 0.3f * random.nextFloat()));
        g.fillRect(x, y, length, 0.8f);
    }

    // A warm sheen across the middle, and the edges rolled off into shade.
    juce::ColourGradient sheen(juce::Colours::transparentWhite, 0.0f, board.getY(), juce::Colours::transparentBlack, 0.0f, board.getBottom(), false);
    sheen.addColour(0.12, juce::Colour(0xffffd2b0).withAlpha(0.05f));
    sheen.addColour(0.4, juce::Colours::transparentWhite);
    sheen.addColour(0.85, juce::Colours::black.withAlpha(0.18f));
    g.setGradientFill(sheen);
    g.fillRect(board);
}

/** A fret wire seen from above: a nickel crown lit along its ridge, its shadow on the wood beside it. */
void drawFret(juce::Graphics& g, float x, float top, float bottom, float width, bool mirrored)
{
    // The shadow falls away from the light (from the top left; mirrored necks keep the light where it is).
    const float shadowSide = mirrored ? -1.0f : 1.0f;
    g.setGradientFill(juce::ColourGradient(juce::Colours::black.withAlpha(0.55f), x + shadowSide * width * 0.5f, 0.0f, juce::Colours::transparentBlack,
                                           x + shadowSide * (width * 0.5f + 5.0f), 0.0f, false));
    g.fillRect(juce::Rectangle<float>(std::min(x + shadowSide * width * 0.5f, x + shadowSide * (width * 0.5f + 5.0f)), top, 5.0f, bottom - top));

    const auto wire = juce::Rectangle<float>(x - width * 0.5f, top - 1.0f, width, bottom - top + 2.0f);
    juce::ColourGradient crown(juce::Colour(0xff55575e), wire.getX(), 0.0f, juce::Colour(0xff6c6e75), wire.getRight(), 0.0f, false);
    crown.addColour(0.3, juce::Colour(0xffb8bac1));
    crown.addColour(0.45, juce::Colour(0xfff7f8fb));
    crown.addColour(0.62, juce::Colour(0xffc4c6cc));
    g.setGradientFill(crown);
    g.fillRoundedRectangle(wire, width * 0.5f);

    // Light glinting along the crown, brightest a third of the way down.
    juce::ColourGradient glint(juce::Colours::white.withAlpha(0.0f), 0.0f, top, juce::Colours::white.withAlpha(0.0f), 0.0f, bottom, false);
    glint.addColour(0.3, juce::Colours::white.withAlpha(0.85f));
    glint.addColour(0.55, juce::Colours::white.withAlpha(0.15f));
    g.setGradientFill(glint);
    g.fillRect(x - 0.5f, top, 1.0f, bottom - top);
}

/** A string from x1 to x2: its shadow on the board, then the metal, wound or plain, catching the light. */
void drawString(juce::Graphics& g, float x1, float x2, float y, int midi)
{
    const float t = gaugeOf(midi);
    const bool wound = isWound(midi);

    g.setColour(juce::Colours::black.withAlpha(0.45f));
    g.fillRect(x1, y + t * 0.5f + 1.2f, x2 - x1, std::max(1.0f, t * 0.7f));
    g.setColour(juce::Colours::black.withAlpha(0.2f));
    g.fillRect(x1, y + t * 0.5f + 0.6f, x2 - x1, t + 2.0f);

    const auto body = juce::Rectangle<float>(x1, y - t * 0.5f, x2 - x1, t);
    const auto top = wound ? juce::Colour(0xfff1e7d2) : juce::Colour(0xfff6f7fa);
    const auto mid = wound ? juce::Colour(0xffb2a58a) : juce::Colour(0xffb9bcc4);
    const auto bottom = wound ? juce::Colour(0xff5b5141) : juce::Colour(0xff5e6068);
    juce::ColourGradient metal(top, 0.0f, body.getY(), bottom, 0.0f, body.getBottom(), false);
    metal.addColour(0.45, mid);
    g.setGradientFill(metal);
    g.fillRect(body);

    if (wound && t > 1.6f)
    {
        // The windings: fine diagonal grooves all along the string.
        const float pitch = std::max(1.3f, t * 0.55f);
        juce::Path grooves;

        for (float x = x1; x < x2; x += pitch)
        {
            grooves.startNewSubPath(x, body.getY());
            grooves.lineTo(x + t * 0.45f, body.getBottom());
        }

        g.setColour(juce::Colours::black.withAlpha(0.32f));
        g.strokePath(grooves, juce::PathStrokeType(0.55f));
    }

    // Light running along the top, strongest over the middle of the neck.
    juce::ColourGradient glint(juce::Colours::white.withAlpha(0.15f), x1, 0.0f, juce::Colours::white.withAlpha(0.2f), x2, 0.0f, false);
    glint.addColour(0.35, juce::Colours::white.withAlpha(0.9f));
    glint.addColour(0.6, juce::Colours::white.withAlpha(0.45f));
    g.setGradientFill(glint);
    g.fillRect(x1, body.getY() + t * 0.18f, x2 - x1, std::max(0.5f, t * 0.22f));
}
} // namespace

juce::Colour familyColour(fret::Family family)
{
    switch (family)
    {
        case fret::Family::root: return juce::Colour(0xffff2e93);
        case fret::Family::third: return juce::Colour(0xffffb53d);
        case fret::Family::fifth: return juce::Colour(0xffa97bff);
        case fret::Family::seventh: return juce::Colour(0xff45c9f2);
        case fret::Family::other: return juce::Colour(0xffd9d3e2);
    }

    return juce::Colours::white;
}

//==============================================================================
NeckGeometry::NeckGeometry(juce::Rectangle<float> areaToUse, int numStrings, int numFrets, bool isLeftHanded)
    : area(areaToUse), strings(std::max(1, numStrings)), frets(std::max(1, numFrets)), leftHanded(isLeftHanded)
{
    const float available = area.getHeight() - numbersHeight - 4.0f;
    gap = strings > 1 ? std::min(32.0f, (available - 24.0f) / (float) (strings - 1)) : 32.0f;
    const float boardHeight = (float) (strings - 1) * gap + 24.0f;
    boardTop = area.getY() + 2.0f + (available - boardHeight) * 0.5f;
    boardBottom = boardTop + boardHeight;

    labelRight = area.getX() + labelWidth;
    nutX = labelRight + openWidth;
    const float width = area.getRight() - 4.0f - nutX;
    const float first = width * (1.0f - fretRatio) / (1.0f - std::pow(fretRatio, (float) frets));
    wires.resize((size_t) frets + 1);

    for (int f = 0; f <= frets; ++f)
        wires[(size_t) f] = nutX + first * (1.0f - std::pow(fretRatio, (float) f)) / (1.0f - fretRatio);
}

juce::Point<float> NeckGeometry::noteCentre(int string, int fret) const
{
    const float x = fret == 0 ? nutX - nutWidth - (openWidth - nutWidth) * 0.5f : (wires[(size_t) fret - 1] + wires[(size_t) fret]) * 0.5f;
    return { mirror(x), stringY(string) };
}

juce::Rectangle<float> NeckGeometry::board() const
{
    const float a = mirror(nutX), b = mirror(wires.back());
    return { std::min(a, b), boardTop, std::abs(b - a), boardBottom - boardTop };
}

std::optional<fret::FretPosition> NeckGeometry::hit(juce::Point<float> p) const
{
    const float x = mirror(p.x);
    const int string = juce::roundToInt((boardBottom - 12.0f - p.y) / gap);

    if (string < 0 || string >= strings || std::abs(stringY(string) - p.y) > gap * 0.5f + 2.0f)
        return std::nullopt;

    if (x >= labelRight && x < nutX)
        return fret::FretPosition { string, 0 };

    for (int f = 1; f <= frets; ++f)
        if (x >= wires[(size_t) f - 1] && x < wires[(size_t) f])
            return fret::FretPosition { string, f };

    return std::nullopt;
}

//==============================================================================
void drawNeck(juce::Graphics& g, const NeckGeometry& n, const fret::Tuning& tuning, fret::Accidentals accidentals)
{
    const auto board = n.board();
    const bool mirrored = n.leftHanded;

    // The neck's own shadow on the panel, then the wood and its cream binding along both edges.
    g.setColour(juce::Colours::black.withAlpha(0.5f));
    g.fillRoundedRectangle(board.expanded(2.0f, 3.0f).translated(2.0f, 4.0f), 4.0f);
    drawWood(g, board, 1337u + (juce::uint32) n.frets);

    for (const float y : { board.getY(), board.getBottom() - 2.5f })
    {
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xfff3ead6), 0.0f, y, juce::Colour(0xffb9ab90), 0.0f, y + 2.5f, false));
        g.fillRect(board.getX(), y, board.getWidth(), 2.5f);
    }

    g.setColour(juce::Colours::black.withAlpha(0.5f));
    g.fillRect(board.getX(), board.getY() + 2.5f, board.getWidth(), 0.8f);

    // Inlays: pearl dots, two at the 12th and 24th.
    const float centreY = (n.stringY(0) + n.stringY(n.strings - 1)) * 0.5f;
    const float inlay = juce::jlimit(3.5f, 7.0f, n.gap * 0.26f);
    const float spread = (n.stringY(0) - n.stringY(n.strings - 1)) * 0.25f;

    for (int f = 1; f <= n.frets; ++f)
    {
        const float x = n.noteCentre(0, f).x;

        if (isInlay(f))
            drawPearl(g, { x, centreY }, inlay, (juce::uint32) f * 31u);
        else if (isDoubleInlay(f))
            for (const float dy : { -spread, spread })
                drawPearl(g, { x, centreY + dy }, inlay, (juce::uint32) f * 31u + (dy > 0 ? 7u : 0u));
    }

    // Frets: wider low on the neck, a little finer up high.
    for (int f = 1; f <= n.frets; ++f)
        drawFret(g, n.wireX(f), board.getY() + 1.0f, board.getBottom() - 1.0f, juce::jlimit(2.6f, 4.2f, (n.wires[(size_t) f] - n.wires[(size_t) f - 1]) * 0.07f),
                 mirrored);

    // The bone nut: off-white, rounded, with a slot under each string.
    {
        const float x = mirrored ? n.mirror(n.nutX) : n.nutX - nutWidth;
        const auto nut = juce::Rectangle<float>(x, board.getY() - 2.0f, nutWidth, board.getHeight() + 4.0f);
        g.setColour(juce::Colours::black.withAlpha(0.5f));
        g.fillRoundedRectangle(nut.translated(mirrored ? -2.0f : 2.0f, 2.0f), 2.0f);
        juce::ColourGradient bone(juce::Colour(0xffd8cdb4), nut.getX(), 0.0f, juce::Colour(0xffbfb296), nut.getRight(), 0.0f, false);
        bone.addColour(mirrored ? 0.65 : 0.35, juce::Colour(0xfffaf4e6));
        g.setGradientFill(bone);
        g.fillRoundedRectangle(nut, 2.0f);
        g.setColour(juce::Colour(0xff8f8269));
        g.drawRoundedRectangle(nut, 2.0f, 0.8f);

        for (int s = 0; s < n.strings; ++s)
        {
            g.setColour(juce::Colour(0xff6d604a).withAlpha(0.8f));
            g.fillRect(nut.getX() + 1.0f, n.stringY(s) - 0.8f, nut.getWidth() - 2.0f, 1.6f);
        }
    }

    // Strings: from beyond the open notes, over the nut, to the end of the board.
    const float startX = n.mirror(n.labelRight + 4.0f), endX = n.mirror(n.wires.back());

    for (int s = 0; s < n.strings; ++s)
    {
        const int midi = s < (int) tuning.size() ? tuning[(size_t) s] : 40;
        drawString(g, std::min(startX, endX), std::max(startX, endX), n.stringY(s), midi);
    }

    // The strings fade in from the dark where the headstock would be.
    {
        const float a = n.mirror(n.labelRight), b = n.mirror(n.labelRight + 18.0f);
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff17161a), a, 0.0f, juce::Colour(0xff17161a).withAlpha(0.0f), b, 0.0f, false));
        g.fillRect(juce::Rectangle<float>(std::min(a, b), board.getY() - 4.0f, std::abs(b - a), board.getHeight() + 8.0f));
    }

    // The string names, engraved beside the strings: note, then octave.
    for (int s = 0; s < n.strings; ++s)
    {
        const int midi = s < (int) tuning.size() ? tuning[(size_t) s] : 40;
        const auto name = fret::pitchClassName(midi, accidentals);
        const auto octave = juce::String((int) std::floor(midi / 12.0) - 1);
        const float y = n.stringY(s);
        const auto cell = juce::Rectangle<float>(mirrored ? n.mirror(n.labelRight) : n.area.getX(), y - 8.0f, labelWidth - 4.0f, 16.0f);
        juce::GlyphArrangement glyphs;
        const auto nameFont = font(n.gap < 22.0f ? 11.5f : 13.0f, Weight::bold);
        const auto octaveFont = font(9.0f, Weight::semibold);
        const float nameWidth = musicTextWidth(nameFont, name);
        const float total = nameWidth + musicTextWidth(octaveFont, octave) + 1.0f;
        const float x = mirrored ? cell.getX() + 4.0f : cell.getRight() - total - 2.0f;

        g.setFont(nameFont);
        g.setColour(juce::Colours::black.withAlpha(0.8f));
        drawMusicText(g, name, juce::Rectangle<float>(x, cell.getY() + 1.0f, nameWidth + 2.0f, cell.getHeight()), juce::Justification::centredLeft);
        g.setColour(juce::Colour(0xffe6e2ea));
        drawMusicText(g, name, juce::Rectangle<float>(x, cell.getY(), nameWidth + 2.0f, cell.getHeight()), juce::Justification::centredLeft);
        g.setFont(octaveFont);
        g.setColour(juce::Colour(0xff8e8a96));
        drawMusicText(g, octave, juce::Rectangle<float>(x + nameWidth + 1.0f, cell.getY() + 3.0f, 14.0f, cell.getHeight()), juce::Justification::centredLeft);
    }

    // Fret numbers under the board: the inlaid frets bright.
    for (int f = 1; f <= n.frets; ++f)
    {
        const bool strong = isInlay(f) || isDoubleInlay(f);
        const auto cell = juce::Rectangle<float>(n.noteCentre(0, f).x - 14.0f, n.boardBottom + 4.0f, 28.0f, 14.0f);
        g.setFont(font(strong ? 11.0f : 10.0f, strong ? Weight::bold : Weight::semibold, 0.04f));
        g.setColour(juce::Colours::black.withAlpha(0.8f));
        drawMusicText(g, juce::String(f), cell.translated(0.0f, 1.0f), juce::Justification::centred);
        g.setColour(strong ? juce::Colour(0xffe6e2ea) : juce::Colour(0xff77737f));
        drawMusicText(g, juce::String(f), cell, juce::Justification::centred);
    }
}

void drawNoteLed(juce::Graphics& g, juce::Point<float> c, float radius, juce::Colour colour, const juce::String& label, bool dim, bool root, float emphasis)
{
    const float r = radius * (1.0f + 0.3f * emphasis) * (dim ? 0.72f : 1.0f);

    if (dim)
    {
        // Off: a dark lens in its bezel, the colour only a tint.
        g.setColour(juce::Colours::black.withAlpha(0.6f));
        g.fillEllipse(c.x - r - 1.2f, c.y - r - 0.6f, 2.0f * r + 2.4f, 2.0f * r + 2.4f);
        g.setGradientFill(juce::ColourGradient(colour.withMultipliedBrightness(0.42f).withMultipliedSaturation(0.8f), c.x - r * 0.3f, c.y - r * 0.4f,
                                               colour.withMultipliedBrightness(0.16f), c.x + r, c.y + r, true));
        g.fillEllipse(c.x - r, c.y - r, 2.0f * r, 2.0f * r);
        g.setColour(colour.withAlpha(0.45f));
        g.drawEllipse(c.x - r, c.y - r, 2.0f * r, 2.0f * r, 0.8f);

        if (label.isNotEmpty() && r > 5.0f)
        {
            g.setFont(font(label.length() > 2 ? r * 0.85f : r * 1.05f, Weight::bold));
            g.setColour(colour.withAlpha(0.85f));
            drawMusicText(g, label, juce::Rectangle<float>(c.x - r * 1.4f, c.y - r, r * 2.8f, r * 2.0f), juce::Justification::centred);
        }

        return;
    }

    // The glow on the wood round it: wider for the root and for a note just played.
    const float halo = r * (root ? 2.3f : 1.8f) * (1.0f + 0.5f * emphasis);
    juce::ColourGradient glow(colour.withAlpha(root ? 0.55f : 0.38f), c.x, c.y, colour.withAlpha(0.0f), c.x + halo, c.y, true);
    g.setGradientFill(glow);
    g.fillEllipse(c.x - halo, c.y - halo, 2.0f * halo, 2.0f * halo);

    // The bezel, then the lit lens: a hot core, the colour, a deeper edge.
    g.setColour(juce::Colours::black.withAlpha(0.7f));
    g.fillEllipse(c.x - r - 1.4f, c.y - r - 0.8f, 2.0f * r + 2.8f, 2.0f * r + 2.8f);
    juce::ColourGradient lens(colour.brighter(0.9f).withSaturation(colour.getSaturation() * 0.45f), c.x - r * 0.15f, c.y - r * 0.25f,
                              colour.darker(0.55f), c.x + r, c.y + r, true);
    lens.addColour(0.45, colour.brighter(0.1f));
    g.setGradientFill(lens);
    g.fillEllipse(c.x - r, c.y - r, 2.0f * r, 2.0f * r);

    // A reflection on the dome.
    g.setColour(juce::Colours::white.withAlpha(0.42f));
    g.fillEllipse(c.x - r * 0.55f, c.y - r * 0.78f, r * 0.85f, r * 0.45f);

    if (root || emphasis > 0.01f)
    {
        g.setColour(juce::Colours::white.withAlpha(emphasis > 0.01f ? 0.95f : 0.75f));
        g.drawEllipse(c.x - r - 0.4f, c.y - r - 0.4f, 2.0f * r + 0.8f, 2.0f * r + 0.8f, emphasis > 0.01f ? 2.0f : 1.2f);
    }

    if (label.isNotEmpty())
    {
        const bool darkInk = colour.getPerceivedBrightness() > 0.62f;
        g.setFont(font(label.length() > 2 ? r * 0.78f : r * 0.98f, Weight::bold));

        if (! darkInk)
        {
            g.setColour(juce::Colours::black.withAlpha(0.45f));
            drawMusicText(g, label, juce::Rectangle<float>(c.x - r * 1.4f, c.y - r + 0.8f, r * 2.8f, r * 2.0f), juce::Justification::centred);
        }

        g.setColour(darkInk ? juce::Colour(0xff1d0d16) : juce::Colours::white);
        drawMusicText(g, label, juce::Rectangle<float>(c.x - r * 1.4f, c.y - r, r * 2.8f, r * 2.0f), juce::Justification::centred);
    }
}

void drawFretMapSymbol(juce::Graphics& g, juce::Rectangle<float> area, bool lit)
{
    // A slice of rosewood with a fret either side of a pink LED dot, and a string across it.
    const auto slice = area.withSizeKeepingCentre(std::min(area.getWidth(), area.getHeight() * 1.2f), std::min(area.getHeight(), area.getWidth() / 1.2f));
    const float corner = slice.getHeight() * 0.14f;
    g.setColour(juce::Colours::black.withAlpha(0.55f));
    g.fillRoundedRectangle(slice.translated(0.0f, 1.0f).expanded(0.8f), corner);
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff4a2c1e), 0.0f, slice.getY(), juce::Colour(0xff22130c), 0.0f, slice.getBottom(), false));
    g.fillRoundedRectangle(slice, corner);
    g.setColour(juce::Colour(0xff6b4330).withAlpha(0.6f));
    g.drawLine(slice.getX() + 1.0f, slice.getY() + slice.getHeight() * 0.3f, slice.getRight() - 1.0f, slice.getY() + slice.getHeight() * 0.36f, 0.6f);
    g.drawLine(slice.getX() + 1.0f, slice.getY() + slice.getHeight() * 0.72f, slice.getRight() - 1.0f, slice.getY() + slice.getHeight() * 0.68f, 0.6f);

    const float fretWidth = std::max(1.4f, slice.getWidth() * 0.075f);

    for (const float t : { 0.3f, 0.78f })
    {
        const float x = slice.getX() + slice.getWidth() * t;
        juce::ColourGradient crown(juce::Colour(0xff6a6c73), x - fretWidth * 0.5f, 0.0f, juce::Colour(0xff7b7d84), x + fretWidth * 0.5f, 0.0f, false);
        crown.addColour(0.45, juce::Colour(0xfff4f5f8));
        g.setGradientFill(crown);
        g.fillRect(x - fretWidth * 0.5f, slice.getY(), fretWidth, slice.getHeight());
    }

    const float stringY = slice.getY() + slice.getHeight() * 0.5f;
    g.setColour(juce::Colour(0xffd9dce2).withAlpha(0.8f));
    g.fillRect(slice.getX(), stringY - 0.5f, slice.getWidth(), 1.0f);

    const juce::Point<float> dot { slice.getX() + slice.getWidth() * 0.54f, stringY };
    const float r = slice.getHeight() * 0.25f;
    const juce::Colour pink(0xffff2e93);

    if (lit)
    {
        g.setGradientFill(juce::ColourGradient(pink.withAlpha(0.6f), dot.x, dot.y, pink.withAlpha(0.0f), dot.x + r * 2.4f, dot.y, true));
        g.fillEllipse(dot.x - r * 2.4f, dot.y - r * 2.4f, r * 4.8f, r * 4.8f);
    }

    juce::ColourGradient lens(lit ? juce::Colour(0xffffd0e6) : juce::Colour(0xffd76aa0), dot.x - r * 0.2f, dot.y - r * 0.3f, lit ? juce::Colour(0xffc4146d) : juce::Colour(0xff6e1c45),
                              dot.x + r, dot.y + r, true);
    lens.addColour(0.45, lit ? pink : juce::Colour(0xffa83273));
    g.setGradientFill(lens);
    g.fillEllipse(dot.x - r, dot.y - r, 2.0f * r, 2.0f * r);
    g.setColour(juce::Colours::white.withAlpha(0.5f));
    g.fillEllipse(dot.x - r * 0.5f, dot.y - r * 0.75f, r * 0.8f, r * 0.42f);
}

void drawChordChart(juce::Graphics& g, juce::Rectangle<float> area, const std::vector<int>& frets, const fret::Tuning& tuning, const std::array<int, 12>& intervals,
                    const fret::Fingering& fingering, bool leftHanded, juce::Colour ink)
{
    const int n = (int) frets.size();

    if (n < 2)
        return;

    int low = 99, high = 0;

    for (const int f : frets)
    {
        if (f > 0)
        {
            low = std::min(low, f);
            high = std::max(high, f);
        }
    }

    if (high == 0)
        low = high = 1;

    const int start = high <= 4 ? 1 : low;
    const int rows = std::max(4, high - start + 1);
    const float marks = 11.0f;
    auto grid = area.withTrimmedTop(marks + 3.0f).withTrimmedLeft(12.0f).withTrimmedRight(4.0f);
    const float column = grid.getWidth() / (float) (n - 1);
    const float row = grid.getHeight() / (float) rows;
    const auto columnX = [&](int s) { return grid.getX() + column * (float) (leftHanded ? n - 1 - s : s); };

    // Frets across (the nut thick when the chart starts at the first fret), strings down.
    for (int r = 0; r <= rows; ++r)
    {
        const float y = grid.getY() + row * (float) r;
        g.setColour(ink.withAlpha(r == 0 && start == 1 ? 0.95f : 0.4f));
        g.fillRect(grid.getX(), y - (r == 0 && start == 1 ? 1.5f : 0.5f), grid.getWidth(), r == 0 && start == 1 ? 3.0f : 1.0f);
    }

    for (int s = 0; s < n; ++s)
    {
        g.setColour(ink.withAlpha(0.55f));
        g.fillRect(columnX(s) - 0.5f, grid.getY(), 1.0f, grid.getHeight());
    }

    if (start > 1)
    {
        g.setFont(font(9.5f, Weight::bold));
        g.setColour(ink.withAlpha(0.85f));
        drawMusicText(g, juce::String(start), juce::Rectangle<float>(area.getX() - 2.0f, grid.getY(), 12.0f, row), juce::Justification::centred);
    }

    const float dot = std::min(column, row) * 0.42f;

    if (fingering.barre)
    {
        const auto& b = *fingering.barre;
        const float y = grid.getY() + ((float) (b.fret - start) + 0.5f) * row;
        const float a = columnX(b.lowString), c = columnX(b.highString);
        g.setColour(juce::Colour(0xffff2e93).withAlpha(0.85f));
        g.fillRoundedRectangle(std::min(a, c) - dot, y - dot * 0.8f, std::abs(c - a) + 2.0f * dot, dot * 1.6f, dot * 0.8f);
    }

    for (int s = 0; s < n; ++s)
    {
        const float x = columnX(s);
        const int f = frets[(size_t) s];
        const int midi = s < (int) tuning.size() ? tuning[(size_t) s] + std::max(0, f) : 0;
        const int interval = intervals[(size_t) fret::mod12(midi)];
        const auto colour = familyColour(interval >= 0 ? fret::familyOf(interval) : fret::Family::other);

        if (f < 0)
        {
            g.setColour(ink.withAlpha(0.6f));
            const float k = 3.0f, y = area.getY() + marks * 0.5f;
            g.drawLine(x - k, y - k, x + k, y + k, 1.2f);
            g.drawLine(x + k, y - k, x - k, y + k, 1.2f);
        }
        else if (f == 0)
        {
            g.setColour(colour);
            g.drawEllipse(x - 3.2f, area.getY() + marks * 0.5f - 3.2f, 6.4f, 6.4f, 1.5f);
        }
        else
        {
            const float y = grid.getY() + ((float) (f - start) + 0.5f) * row;
            g.setColour(colour);
            g.fillEllipse(x - dot, y - dot, 2.0f * dot, 2.0f * dot);
            const int finger = s < (int) fingering.fingers.size() ? fingering.fingers[(size_t) s] : -1;

            if (finger > 0 && dot > 3.5f)
            {
                g.setFont(font(dot * 1.35f, Weight::bold));
                g.setColour(colour.getPerceivedBrightness() > 0.62f ? juce::Colour(0xff1d0d16) : juce::Colours::white);
                drawMusicText(g, juce::String(finger), juce::Rectangle<float>(x - dot, y - dot, 2.0f * dot, 2.0f * dot), juce::Justification::centred);
            }
        }
    }
}

} // namespace dsg::ui
