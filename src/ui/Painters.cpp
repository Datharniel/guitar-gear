#include "ui/Painters.h"

#include "ui/Fonts.h"

#include <array>
#include <cmath>
#include <map>
#include <tuple>
#include <numbers>
#include <vector>

namespace dsg::ui
{

namespace
{
constexpr float pi = std::numbers::pi_v<float>;
constexpr float twoPi = 2.0f * pi;
constexpr float knobStart = -0.75f * pi; // JUCE arcs: 0 = 12 o'clock, clockwise
constexpr float knobEnd = 0.75f * pi;
constexpr float lightAngle = -0.25f * pi; // light from the top left

juce::Point<float> polar(juce::Point<float> centre, float radius, float angle)
{
    return { centre.x + radius * std::sin(angle), centre.y - radius * std::cos(angle) };
}

juce::Rectangle<float> circle(juce::Point<float> centre, float radius)
{
    return { centre.x - radius, centre.y - radius, radius * 2.0f, radius * 2.0f };
}

/** Joins points into a smooth closed outline (quadratic curves through the midpoints). */
juce::Path smoothClosed(const std::vector<juce::Point<float>>& p)
{
    juce::Path path;
    const auto mid = [&](size_t i) { return (p[i % p.size()] + p[(i + 1) % p.size()]) * 0.5f; };
    path.startNewSubPath(mid(0));

    for (size_t i = 1; i <= p.size(); ++i)
        path.quadraticTo(p[i % p.size()], mid(i));

    path.closeSubPath();
    return path;
}

/**
    Outline of an organic shape: a superellipse (fuller than an ellipse, with
    rounded ends) whose radius wobbles with a few random low harmonics.
*/
std::vector<juce::Point<float>> organicOutline(float rx, float ry, juce::Random& random, float irregularity, int points = 28)
{
    constexpr float exponent = 2.0f / 2.8f; // superellipse n = 2.8
    float amplitude[3], phase[3];

    for (int k = 0; k < 3; ++k)
    {
        amplitude[k] = irregularity * (0.3f + 0.7f * random.nextFloat()) / (float) (k + 1);
        phase[k] = random.nextFloat() * twoPi;
    }

    std::vector<juce::Point<float>> p;

    for (int i = 0; i < points; ++i)
    {
        const float theta = twoPi * (float) i / (float) points;
        float m = 1.0f;

        for (int k = 0; k < 3; ++k)
            m += amplitude[k] * std::sin((float) (k + 2) * theta + phase[k]);

        const float c = std::cos(theta), s = std::sin(theta);
        p.emplace_back(rx * m * std::copysign(std::pow(std::abs(c), exponent), c),
                       ry * m * std::copysign(std::pow(std::abs(s), exponent), s));
    }

    return p;
}

juce::Path organicBlob(float rx, float ry, juce::Random& random, float irregularity, int points = 28)
{
    return smoothClosed(organicOutline(rx, ry, random, irregularity, points));
}

/** A rosette spot: an organic shape bent along the ring, so it curves like a kidney. */
juce::Path ringSpot(float ringRadius, float centreAngle, float halfLength, float halfThickness, juce::Random& random)
{
    auto points = organicOutline(halfLength, halfThickness, random, 0.18f, 24);

    for (auto& point : points)
        point = polar({}, ringRadius + point.y, centreAngle + point.x / ringRadius);

    return smoothClosed(points);
}

void fill(juce::Graphics& g, juce::Path path, const juce::AffineTransform& transform)
{
    path.applyTransform(transform);
    g.fillPath(path);
}

void glow(juce::Graphics& g, const juce::Path& path, juce::Colour colour, float thickness)
{
    for (const auto [widen, alpha] : { std::pair { 4.0f, 0.05f }, std::pair { 2.6f, 0.09f }, std::pair { 1.7f, 0.16f } })
    {
        g.setColour(colour.withAlpha(alpha));
        g.strokePath(path, juce::PathStrokeType(thickness * widen, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
}

//==============================================================================
struct LeopardParameters
{
    float radius;         // rosette ring radius
    int minSpots, maxSpots;
    float openChance;     // share of "C"-shaped open rosettes
    float spotThickness;  // relative to radius
    float spacing;        // > 1 leaves more base colour between rosettes
    float smallSpots;     // relative number of small solid spots
};

LeopardParameters parametersFor(LeopardVariant variant, float scale)
{
    switch (variant)
    {
        case LeopardVariant::dense: return { 15.0f * scale, 3, 5, 0.6f, 0.6f, 1.0f, 1.6f };
        case LeopardVariant::large: return { 34.0f * scale, 4, 6, 0.5f, 0.55f, 1.08f, 0.8f };
        case LeopardVariant::classic: break;
    }

    return { 23.0f * scale, 3, 5, 0.65f, 0.62f, 1.05f, 1.0f };
}

void drawRosette(juce::Graphics& g, juce::Point<float> centre, float radius, const LeopardParameters& p,
                 const Theme& theme, juce::Random& random)
{
    const auto shape = juce::AffineTransform::scale(1.0f, 0.75f + 0.45f * random.nextFloat())
                           .rotated(random.nextFloat() * twoPi)
                           .translated(centre);

    // Centre: a little darker than the base, like a real leopard.
    g.setColour(theme.leopardCentre);
    fill(g, organicBlob(radius * 0.9f, radius * 0.85f, random, 0.12f), shape);

    // Ring: 3-6 irregular spots around it, often leaving one side open ("C" shape).
    g.setColour(theme.leopardSpot);
    const bool open = random.nextFloat() < p.openChance;
    const float coverage = twoPi * (open ? 0.6f + 0.22f * random.nextFloat() : 0.88f + 0.1f * random.nextFloat());
    const int count = p.minSpots + random.nextInt(p.maxSpots - p.minSpots + 1);

    std::vector<float> weights((size_t) count);
    float total = 0.0f;

    for (auto& w : weights)
        total += (w = 0.6f + random.nextFloat());

    float angle = random.nextFloat() * twoPi;

    for (const float w : weights)
    {
        const float span = coverage * w / total;
        const float at = angle + span * 0.5f;
        angle += span;

        const float ringRadius = radius * (0.95f + 0.12f * random.nextFloat());
        const float length = span * ringRadius * (0.62f + 0.25f * random.nextFloat());
        const float thickness = radius * p.spotThickness * (0.8f + 0.4f * random.nextFloat());

        fill(g, ringSpot(ringRadius, at, length * 0.5f, thickness * 0.5f, random), shape);
    }

    // Now and then a small dot inside the centre.
    if (random.nextFloat() < 0.12f)
        fill(g, organicBlob(radius * 0.14f, radius * 0.12f, random, 0.2f, 12),
             juce::AffineTransform::translation(radius * 0.2f * (random.nextFloat() - 0.5f), 0.0f).followedBy(shape));
}
} // namespace

//==============================================================================
void drawLeopard(juce::Graphics& g, juce::Rectangle<float> area, LeopardVariant variant, const Theme& theme,
                 juce::uint32 seed, float scale)
{
    const juce::Graphics::ScopedSaveState saved(g);
    g.reduceClipRegion(area.getSmallestIntegerContainer());
    g.setColour(theme.leopardBase);
    g.fillRect(area);

    const auto p = parametersFor(variant, scale);
    juce::Random random((juce::int64) seed);

    struct Item
    {
        juce::Point<float> centre;
        float extent; // radius including the ring spots
        float radius;
        bool rosette;
    };

    std::vector<Item> items;
    const auto zone = area.expanded(p.radius * 1.5f);

    const auto fits = [&](juce::Point<float> c, float extent, float spacing)
    {
        for (const auto& item : items)
            if (item.centre.getDistanceFrom(c) < (item.extent + extent) * spacing)
                return false;

        return true;
    };

    // Rosettes, by dart throwing: natural spacing without a visible grid.
    const int attempts = (int) (zone.getWidth() * zone.getHeight() / (p.radius * p.radius) * 6.0f);

    for (int i = 0; i < attempts; ++i)
    {
        const float radius = p.radius * (0.65f + 0.7f * random.nextFloat());
        const juce::Point<float> c { zone.getX() + random.nextFloat() * zone.getWidth(),
                                     zone.getY() + random.nextFloat() * zone.getHeight() };

        if (fits(c, radius * 1.25f, p.spacing))
            items.push_back({ c, radius * 1.25f, radius, true });
    }

    // Small solid spots in the gaps.
    const int spotAttempts = (int) ((float) attempts * 2.0f * p.smallSpots);

    for (int i = 0; i < spotAttempts; ++i)
    {
        const float radius = p.radius * (0.12f + 0.2f * random.nextFloat());
        const juce::Point<float> c { zone.getX() + random.nextFloat() * zone.getWidth(),
                                     zone.getY() + random.nextFloat() * zone.getHeight() };

        if (fits(c, radius, 1.4f))
            items.push_back({ c, radius, radius, false });
    }

    for (const auto& item : items)
    {
        if (item.rosette)
        {
            drawRosette(g, item.centre, item.radius, p, theme, random);
        }
        else
        {
            g.setColour(theme.leopardSpot);
            fill(g, organicBlob(item.radius, item.radius * (0.65f + 0.3f * random.nextFloat()), random, 0.25f, 16),
                 juce::AffineTransform::rotation(random.nextFloat() * pi).translated(item.centre));
        }
    }
}

//==============================================================================
void drawKnob(juce::Graphics& g, juce::Rectangle<float> bounds, float value, const Theme& theme, bool showScale)
{
    value = juce::jlimit(0.0f, 1.0f, value);
    const float size = std::min(bounds.getWidth(), bounds.getHeight());
    const auto centre = bounds.getCentre();
    const float r = size * 0.5f;
    const float angle = knobStart + value * (knobEnd - knobStart);
    const bool numbers = showScale && r >= 40.0f;
    const bool dark = theme.name == "Dark";

    const float tickOuter = numbers ? 0.79f * r : 0.98f * r;
    const float tickMajor = numbers ? 0.69f * r : 0.85f * r;
    const float tickMinor = numbers ? 0.73f * r : 0.89f * r;
    const float arcRadius = numbers ? 0.655f * r : 0.80f * r;
    const float skirt = numbers ? 0.60f * r : 0.735f * r;
    const float cap = skirt * 0.64f;

    // 1. Scale: 0-10 with half steps; lit ticks glow pink up to the value.
    juce::Path lit, unlit;

    for (int i = 0; i <= 20; ++i)
    {
        const float t = (float) i / 20.0f;
        const float a = knobStart + t * (knobEnd - knobStart);
        auto& path = t <= value + 1.0e-4f ? lit : unlit;
        path.startNewSubPath(polar(centre, i % 2 == 0 ? tickMajor : tickMinor, a));
        path.lineTo(polar(centre, tickOuter, a));
    }

    const float tickWidth = std::max(1.2f, r * 0.035f);
    const juce::PathStrokeType tickStroke(tickWidth, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    g.setColour(theme.dimText.withAlpha(dark ? 0.35f : 0.45f));
    g.strokePath(unlit, tickStroke);
    glow(g, lit, theme.accent, tickWidth);
    g.setColour(theme.accent);
    g.strokePath(lit, tickStroke);

    if (numbers)
    {
        g.setFont(juce::Font(juce::FontOptions(r * 0.13f, juce::Font::bold)));

        for (int n = 0; n <= 10; ++n)
        {
            const float t = (float) n / 10.0f;
            g.setColour(t <= value + 1.0e-4f ? theme.accentText : theme.dimText);
            g.drawText(juce::String(n), circle(polar(centre, 0.90f * r, knobStart + t * (knobEnd - knobStart)), r * 0.12f),
                       juce::Justification::centred);
        }
    }

    // 2. Thin glowing value arc just outside the knob (the glow of style 3).
    {
        juce::Path track, valueArc;
        track.addCentredArc(centre.x, centre.y, arcRadius, arcRadius, 0.0f, knobStart, knobEnd, true);
        valueArc.addCentredArc(centre.x, centre.y, arcRadius, arcRadius, 0.0f, knobStart, angle, true);
        const float w = std::max(1.0f, r * 0.028f);
        g.setColour(theme.knobTrack);
        g.strokePath(track, juce::PathStrokeType(w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        glow(g, valueArc, theme.accent, w);
        g.setColour(theme.accent);
        g.strokePath(valueArc, juce::PathStrokeType(w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // 3. Shadow on the panel.
    for (const auto [grow, alpha] : { std::pair { 1.10f, dark ? 0.25f : 0.06f }, std::pair { 1.04f, dark ? 0.35f : 0.10f } })
    {
        g.setColour(juce::Colours::black.withAlpha(alpha));
        g.fillEllipse(circle(centre.translated(0.0f, skirt * 0.10f), skirt * grow));
    }

    // 4. Fluted skirt: body gradient, then ridges lit from the top left.
    g.setGradientFill(juce::ColourGradient(theme.knobBodyTop, centre.x, centre.y - skirt, theme.knobBodyBottom,
                                           centre.x, centre.y + skirt, false));
    g.fillEllipse(circle(centre, skirt));

    constexpr int flutes = 44;
    const float fluteWidth = std::max(0.8f, twoPi * skirt / (float) flutes * 0.38f);

    for (int i = 0; i < flutes; ++i)
    {
        const float a = twoPi * (float) i / (float) flutes;
        const float facing = std::cos(a - lightAngle); // 1 = towards the light
        juce::Path ridge;
        ridge.startNewSubPath(polar(centre, skirt * 0.80f, a));
        ridge.lineTo(polar(centre, skirt * 0.985f, a));
        g.setColour(juce::Colours::white.withAlpha(juce::jlimit(0.0f, 1.0f, (dark ? 0.05f : 0.35f) + (dark ? 0.12f : 0.25f) * facing)));
        g.strokePath(ridge, juce::PathStrokeType(fluteWidth));

        juce::Path groove;
        groove.startNewSubPath(polar(centre, skirt * 0.80f, a + pi / (float) flutes));
        groove.lineTo(polar(centre, skirt * 0.985f, a + pi / (float) flutes));
        g.setColour(juce::Colours::black.withAlpha(dark ? 0.45f : 0.12f));
        g.strokePath(groove, juce::PathStrokeType(fluteWidth * 0.8f));
    }

    g.setColour(theme.knobEdge);
    g.drawEllipse(circle(centre, skirt), std::max(1.0f, r * 0.012f));

    // Step between skirt and cap: a lit bevel.
    g.setGradientFill(juce::ColourGradient(theme.knobBodyTop.brighter(dark ? 0.35f : 0.0f), centre.x, centre.y - skirt * 0.8f,
                                           theme.knobBodyBottom.darker(0.2f), centre.x, centre.y + skirt * 0.8f, false));
    g.fillEllipse(circle(centre, cap * 1.14f));

    // 5. Brushed metal cap with concentric lines and a soft highlight.
    g.setGradientFill(juce::ColourGradient(theme.metalLight, centre.x - cap, centre.y - cap, theme.metalDark,
                                           centre.x + cap, centre.y + cap, false));
    g.fillEllipse(circle(centre, cap));

    for (int i = 1; i < 14; ++i)
    {
        g.setColour((i % 2 == 0 ? juce::Colours::white : juce::Colours::black).withAlpha(0.07f));
        g.drawEllipse(circle(centre, cap * (float) i / 14.0f), std::max(0.5f, cap * 0.03f));
    }

    // Spun aluminium: the light makes two opposite bright wedges across the turned rings (along the
    // light's direction), fading towards the rim, and two darker ones across.
    {
        juce::Graphics::ScopedSaveState state(g);
        juce::Path capClip;
        capClip.addEllipse(circle(centre, cap));
        g.reduceClipRegion(capClip);

        for (int pass = 0; pass < 2; ++pass)
        {
            const float axis = -0.75f + (pass == 0 ? 0.0f : pi * 0.5f); // up-left / down-right; then across
            const bool bright = pass == 0;

            for (const float side : { 0.0f, pi })
            {
                juce::Path wedge;
                wedge.startNewSubPath(centre);
                wedge.lineTo(polar(centre, cap * 1.2f, axis + side - 0.22f));
                wedge.lineTo(polar(centre, cap * 1.2f, axis + side + 0.22f));
                wedge.closeSubPath();
                g.setGradientFill(juce::ColourGradient((bright ? juce::Colours::white : juce::Colours::black).withAlpha(bright ? 0.32f : 0.14f), centre.x,
                                                       centre.y, juce::Colours::transparentWhite, centre.x + cap, centre.y, true));
                g.fillPath(wedge);
            }
        }
    }

    g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(0.4f), centre.x - cap * 0.35f, centre.y - cap * 0.4f,
                                           juce::Colours::white.withAlpha(0.0f), centre.x - cap * 0.35f + cap * 0.7f,
                                           centre.y - cap * 0.4f + cap * 0.7f, true));
    g.fillEllipse(circle(centre, cap));

    // The cap's chamfered rim: bright where it faces the light, dark opposite.
    g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(0.7f), centre.x - cap * 0.7f, centre.y - cap * 0.7f, theme.metalDark.darker(0.5f),
                                           centre.x + cap * 0.7f, centre.y + cap * 0.7f, false));
    g.drawEllipse(circle(centre, cap * 0.97f), std::max(0.8f, cap * 0.06f));
    g.setColour(theme.metalDark.darker(0.4f));
    g.drawEllipse(circle(centre, cap), std::max(0.8f, r * 0.012f));

    // 6. Pointer: dark engraved line on the cap, light line on the skirt, pink dot at the tip.
    const float pointerWidth = std::max(1.5f, r * 0.045f);
    const juce::PathStrokeType pointerStroke(pointerWidth, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    juce::Path onCap, onSkirt;
    onCap.startNewSubPath(polar(centre, cap * 0.25f, angle));
    onCap.lineTo(polar(centre, cap * 0.92f, angle));
    onSkirt.startNewSubPath(polar(centre, cap * 1.2f, angle));
    onSkirt.lineTo(polar(centre, skirt * 0.72f, angle));
    g.setColour(juce::Colour(0xff1a1a1f));
    g.strokePath(onCap, pointerStroke);
    g.setColour(theme.knobPointer);
    g.strokePath(onSkirt, pointerStroke);

    const auto tip = polar(centre, skirt * 0.86f, angle);
    juce::Path dot;
    dot.addEllipse(circle(tip, r * 0.035f));
    glow(g, dot, theme.accent, r * 0.05f);
    g.setColour(theme.accent);
    g.fillPath(dot);
}

//==============================================================================
void drawFootswitch(juce::Graphics& g, juce::Rectangle<float> bounds, bool engaged, const Theme& theme)
{
    const float size = std::min(bounds.getWidth(), bounds.getHeight());
    const auto centre = bounds.getCentre();
    const float r = size * 0.5f;
    const bool dark = theme.name == "Dark";

    // Shadow on the enclosure.
    g.setColour(juce::Colours::black.withAlpha(dark ? 0.5f : 0.15f));
    juce::Path shadow;
    shadow.addPolygon(centre.translated(r * 0.04f, r * 0.08f), 6, r * 0.97f, pi / 6.0f);
    g.fillPath(shadow);

    // Hex nut: chamfered sides shaded by the direction they face, then the flat top.
    std::array<juce::Point<float>, 6> outer, inner;

    for (int i = 0; i < 6; ++i)
    {
        const float a = pi / 6.0f + (float) i * pi / 3.0f;
        outer[(size_t) i] = polar(centre, r * 0.95f, a);
        inner[(size_t) i] = polar(centre, r * 0.82f, a);
    }

    for (int i = 0; i < 6; ++i)
    {
        const auto j = (size_t) ((i + 1) % 6);
        const float faceAngle = pi / 6.0f + ((float) i + 0.5f) * pi / 3.0f;
        const float facing = std::cos(faceAngle - lightAngle);
        juce::Path side;
        side.startNewSubPath(outer[(size_t) i]);
        side.lineTo(outer[j]);
        side.lineTo(inner[j]);
        side.lineTo(inner[(size_t) i]);
        side.closeSubPath();
        g.setColour(theme.metalDark.interpolatedWith(theme.metalLight, 0.5f + 0.45f * facing));
        g.fillPath(side);
    }

    juce::Path top;
    top.addPolygon(centre, 6, r * 0.82f, pi / 6.0f);
    g.setGradientFill(juce::ColourGradient(theme.metalLight, centre.x - r, centre.y - r, theme.metalDark,
                                           centre.x + r, centre.y + r, false));
    g.fillPath(top);
    g.setColour(theme.metalDark.darker(0.5f));
    juce::Path outline;
    outline.addPolygon(centre, 6, r * 0.95f, pi / 6.0f);
    g.strokePath(outline, juce::PathStrokeType(std::max(1.0f, r * 0.02f)));

    // Circular chamfer of the nut and the threaded collar.
    g.setGradientFill(juce::ColourGradient(theme.metalLight.brighter(0.1f), centre.x, centre.y - r * 0.7f,
                                           theme.metalDark, centre.x, centre.y + r * 0.7f, false));
    g.fillEllipse(circle(centre, r * 0.70f));
    g.setColour(juce::Colour(0xff3c3c44));
    g.fillEllipse(circle(centre, r * 0.58f));

    for (int i = 0; i < 5; ++i)
    {
        g.setColour((i % 2 == 0 ? juce::Colours::white.withAlpha(0.18f) : juce::Colours::black.withAlpha(0.35f)));
        g.drawEllipse(circle(centre, r * (0.48f + 0.022f * (float) i)), std::max(0.6f, r * 0.012f));
    }

    // Domed chrome button: pressed in (smaller, darker) when engaged.
    const float button = r * (engaged ? 0.40f : 0.44f);
    const auto buttonCentre = centre.translated(0.0f, engaged ? r * 0.01f : 0.0f);
    const auto top_ = buttonCentre.translated(-button * 0.35f, -button * 0.4f);
    g.setGradientFill(juce::ColourGradient(engaged ? juce::Colour(0xffd4d4da) : juce::Colours::white, top_.x, top_.y,
                                           engaged ? juce::Colour(0xff4a4a52) : juce::Colour(0xff5e5e68),
                                           buttonCentre.x + button, buttonCentre.y + button, true));
    g.fillEllipse(circle(buttonCentre, button));
    g.setColour(juce::Colour(0xff2a2a30));
    g.drawEllipse(circle(buttonCentre, button), std::max(1.0f, r * 0.02f));

    // Reflections: a sharp highlight and a soft bounce from below.
    g.setColour(juce::Colours::white.withAlpha(engaged ? 0.55f : 0.85f));
    g.fillEllipse(circle(top_, button * 0.18f));
    juce::Path bounce;
    bounce.addCentredArc(buttonCentre.x, buttonCentre.y, button * 0.75f, button * 0.75f, 0.0f, 0.65f * pi, 1.15f * pi, true);
    g.setColour(juce::Colours::white.withAlpha(0.25f));
    g.strokePath(bounce, juce::PathStrokeType(button * 0.12f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

//==============================================================================
void drawLed(juce::Graphics& g, juce::Rectangle<float> bounds, bool on, const Theme& theme)
{
    const auto centre = bounds.getCentre();
    const float r = std::min(bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const float bezel = r * 0.62f;
    const float lens = bezel * 0.66f;

    if (on)
    {
        for (const auto [scale, alpha] : { std::pair { 1.6f, 0.07f }, std::pair { 1.3f, 0.12f }, std::pair { 1.05f, 0.2f } })
        {
            g.setColour(theme.accent.withAlpha(alpha));
            g.fillEllipse(circle(centre, r * scale * 0.95f));
        }
    }

    // Chrome bezel.
    g.setGradientFill(juce::ColourGradient(theme.metalLight, centre.x, centre.y - bezel, theme.metalDark,
                                           centre.x, centre.y + bezel, false));
    g.fillEllipse(circle(centre, bezel));
    g.setColour(juce::Colour(0xff2a2a30));
    g.drawEllipse(circle(centre, bezel), std::max(0.8f, r * 0.03f));
    g.fillEllipse(circle(centre, lens * 1.12f));

    // Lens.
    const auto hot = centre.translated(-lens * 0.25f, -lens * 0.3f);
    g.setGradientFill(juce::ColourGradient(on ? juce::Colour(0xffffe3f0) : theme.ledOff.brighter(0.25f), hot.x, hot.y,
                                           on ? theme.accent : theme.ledOff.darker(0.3f), centre.x + lens, centre.y + lens, true));
    g.fillEllipse(circle(centre, lens));
    g.setColour(juce::Colours::white.withAlpha(on ? 0.8f : 0.45f));
    g.fillEllipse(circle(hot, lens * 0.22f));
}

void drawGlassScreen(juce::Graphics& g, juce::Rectangle<float> area, float corner, bool pixelRows)
{
    // The bezel: a dark lip standing off the panel (its shadow falls down and to the right), lit along its
    // top edge.
    g.setColour(juce::Colours::black.withAlpha(0.5f));
    g.fillRoundedRectangle(area.expanded(3.0f).translated(0.5f, 1.2f), corner + 3.0f);
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff4a4550), area.getX(), area.getY() - 2.0f, juce::Colour(0xff121014), area.getX(),
                                           area.getBottom() + 2.0f, false));
    g.fillRoundedRectangle(area.expanded(2.0f), corner + 2.0f);
    g.setColour(juce::Colours::white.withAlpha(0.10f));
    g.drawLine(area.getX() + corner, area.getY() - 1.5f, area.getRight() - corner, area.getY() - 1.5f, 0.8f);

    // The glass, a little below the bezel: the bezel's top and left walls shade it.
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff060407), area.getX(), area.getY(), juce::Colour(0xff150b12), area.getX(), area.getBottom(), false));
    g.fillRoundedRectangle(area, corner);

    const float wall = std::min(6.0f, area.getHeight() * 0.25f);
    g.setGradientFill(juce::ColourGradient(juce::Colours::black.withAlpha(0.75f), area.getX(), area.getY(), juce::Colours::transparentBlack, area.getX(),
                                           area.getY() + wall, false));
    g.fillRoundedRectangle(area, corner);
    g.setGradientFill(juce::ColourGradient(juce::Colours::black.withAlpha(0.45f), area.getX(), area.getY(), juce::Colours::transparentBlack,
                                           area.getX() + wall, area.getY(), false));
    g.fillRoundedRectangle(area, corner);

    if (pixelRows)
    {
        g.setColour(juce::Colours::white.withAlpha(0.022f));

        for (float y = area.getY() + 2.0f; y < area.getBottom() - 1.0f; y += 2.0f)
            g.fillRect(area.getX() + 2.0f, y, area.getWidth() - 4.0f, 0.6f);
    }

    // Reflections on the glass: the room's light across the top, and (on screens big enough to show it) a
    // soft diagonal streak, as a window would leave.
    const float sheen = std::min(area.getHeight() * 0.42f, 60.0f);
    g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(0.055f), area.getX(), area.getY(), juce::Colours::white.withAlpha(0.0f),
                                           area.getX(), area.getY() + sheen, false));
    g.fillRoundedRectangle(area.reduced(2.0f).withHeight(sheen), corner);

    if (area.getWidth() >= 90.0f && area.getHeight() >= 26.0f)
    {
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(area.reduced(1.5f).toNearestInt());
        const float lean = area.getHeight() * 0.55f;

        for (const auto [at, width, alpha] : { std::tuple { 0.74f, 0.12f, 0.03f }, std::tuple { 0.9f, 0.035f, 0.022f } })
        {
            const float x = area.getX() + area.getWidth() * at;
            const float w = std::min(area.getWidth() * width, 90.0f);
            juce::Path streak;
            streak.startNewSubPath(x, area.getY());
            streak.lineTo(x + w, area.getY());
            streak.lineTo(x + w - lean, area.getBottom());
            streak.lineTo(x - lean, area.getBottom());
            streak.closeSubPath();
            g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(alpha), x, area.getY(), juce::Colours::white.withAlpha(0.0f), x - lean,
                                                   area.getBottom(), false));
            g.fillPath(streak);
        }
    }

    // The glass edge, and light on the bezel's lower inner lip.
    g.setColour(juce::Colours::black);
    g.drawRoundedRectangle(area.reduced(0.5f), corner, 1.0f);
    g.setColour(juce::Colours::white.withAlpha(0.07f));
    g.drawLine(area.getX() + corner, area.getBottom() + 0.6f, area.getRight() - corner, area.getBottom() + 0.6f, 0.8f);
}

void drawScreenText(juce::Graphics& g, const juce::String& text, juce::Rectangle<float> area, juce::Justification justification,
                    juce::Colour colour, bool glow)
{
    if (glow)
    {
        g.setColour(colour.withAlpha(0.14f));

        for (const auto offset : { juce::Point<float>(1.2f, 0.0f), juce::Point<float>(-1.2f, 0.0f), juce::Point<float>(0.0f, 1.0f) })
            g.drawText(text, area.translated(offset.x, offset.y), justification, true);
    }

    g.setColour(colour);
    g.drawText(text, area, justification, true);
}

void drawScrew(juce::Graphics& g, juce::Point<float> c, float r, juce::uint32 seed)
{
    // The countersink: light on its lower right lip, shadow inside.
    g.setColour(juce::Colours::white.withAlpha(0.10f));
    g.fillEllipse(circle(c.translated(0.5f, 0.7f), r + 1.1f));
    g.setColour(juce::Colours::black.withAlpha(0.7f));
    g.fillEllipse(circle(c.translated(0.0f, 0.1f), r + 1.0f));

    // The domed head: bright towards the light, falling off to the far rim.
    const auto hot = c.translated(-r * 0.4f, -r * 0.45f);
    juce::ColourGradient head(juce::Colour(0xfff4f4f8), hot.x, hot.y, juce::Colour(0xff2e2e36), hot.x + r * 1.9f, hot.y, true);
    head.addColour(0.45, juce::Colour(0xffa2a2ac));
    g.setGradientFill(head);
    g.fillEllipse(circle(c, r));
    g.setColour(juce::Colours::black.withAlpha(0.45f));
    g.drawEllipse(circle(c, r - 0.2f), 0.5f);

    // The slot at its own angle: dark inside, its far wall (the one facing the light) lit.
    const float angle = (float) (seed % 180u) * pi / 180.0f;
    const auto d = juce::Point<float>(std::cos(angle), std::sin(angle)) * (r * 0.78f);
    auto n = juce::Point<float>(-std::sin(angle), std::cos(angle));

    if (n.x * 0.6f + n.y * 0.8f < 0.0f)
        n = n * -1.0f;

    g.setColour(juce::Colours::white.withAlpha(0.4f));
    g.drawLine(c.x - d.x + n.x * r * 0.2f, c.y - d.y + n.y * r * 0.2f, c.x + d.x + n.x * r * 0.2f, c.y + d.y + n.y * r * 0.2f, std::max(0.5f, r * 0.14f));
    g.setColour(juce::Colour(0xff121215));
    g.drawLine(c.x - d.x, c.y - d.y, c.x + d.x, c.y + d.y, std::max(0.8f, r * 0.34f));
}

void drawCastShadow(juce::Graphics& g, juce::Rectangle<float> part, float corner, float height, float strength)
{
    // Three layers: wide and faint further out, tight and dark where the part meets the surface.
    for (const auto [t, alpha] : { std::pair { 1.0f, 0.10f }, std::pair { 0.55f, 0.18f }, std::pair { 0.2f, 0.34f } })
    {
        g.setColour(juce::Colours::black.withAlpha(juce::jlimit(0.0f, 1.0f, alpha * strength)));
        g.fillRoundedRectangle(part.translated(height * 0.45f * t, height * t).expanded(height * 0.35f * t), corner + height * 0.35f * t);
    }
}

void drawRecess(juce::Graphics& g, juce::Rectangle<float> area, float corner, bool hardware)
{
    const bool dark = hardware || currentTheme().name == "Dark";

    // Light catches the lip under the pocket; its top lip is in its own shadow.
    g.setColour(juce::Colours::white.withAlpha(dark ? 0.08f : 0.95f));
    g.fillRoundedRectangle(area.translated(0.0f, 1.0f), corner);

    // The floor.
    g.setGradientFill(juce::ColourGradient(dark ? juce::Colour(0xff0b0a0d) : juce::Colour(0xffeadfe5), area.getX(), area.getY(),
                                           dark ? juce::Colour(0xff17161b) : juce::Colour(0xfff8f1f5), area.getX(), area.getBottom(), false));
    g.fillRoundedRectangle(area, corner);

    // The shadows of the top wall and (fainter) the left wall.
    const float depth = std::min(12.0f, std::min(area.getHeight(), area.getWidth()) * 0.3f);
    g.setGradientFill(juce::ColourGradient(juce::Colours::black.withAlpha(dark ? 0.7f : 0.16f), area.getX(), area.getY(), juce::Colours::transparentBlack,
                                           area.getX(), area.getY() + depth, false));
    g.fillRoundedRectangle(area, corner);
    g.setGradientFill(juce::ColourGradient(juce::Colours::black.withAlpha(dark ? 0.4f : 0.08f), area.getX(), area.getY(), juce::Colours::transparentBlack,
                                           area.getX() + depth * 0.7f, area.getY(), false));
    g.fillRoundedRectangle(area, corner);

    g.setColour(juce::Colours::black.withAlpha(dark ? 0.85f : 0.16f));
    g.drawRoundedRectangle(area.reduced(0.5f), corner, 1.0f);
}

void drawJackSocket(juce::Graphics& g, juce::Point<float> c, float r)
{
    // Shadow on the panel, then the serrated washer under the nut.
    g.setColour(juce::Colours::black.withAlpha(0.55f));
    g.fillEllipse(circle(c.translated(r * 0.1f, r * 0.2f), r * 1.2f));

    const float washer = r * 1.14f;
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff9a9aa4), c.x - washer, c.y - washer, juce::Colour(0xff2a2a30), c.x + washer, c.y + washer, false));
    g.fillEllipse(circle(c, washer));
    g.setColour(juce::Colours::black.withAlpha(0.4f));

    for (int i = 0; i < 20; ++i)
    {
        const float a = twoPi * (float) i / 20.0f;
        g.drawLine(juce::Line<float>(polar(c, washer * 0.86f, a), polar(c, washer, a)), std::max(0.5f, r * 0.06f));
    }

    // The hex nut: each facet shaded by how it faces the light, a bright chamfer on the lit edges.
    for (int i = 0; i < 6; ++i)
    {
        const float a0 = (float) i * pi / 3.0f, a1 = a0 + pi / 3.0f;
        const float facing = 0.5f + 0.5f * std::cos((a0 + a1) * 0.5f - lightAngle);
        juce::Path facet;
        facet.startNewSubPath(c);
        facet.lineTo(polar(c, r, a0));
        facet.lineTo(polar(c, r, a1));
        facet.closeSubPath();
        g.setColour(juce::Colour(0xff3e3e46).interpolatedWith(juce::Colour(0xffe8e8ee), facing * facing));
        g.fillPath(facet);
        g.setColour(juce::Colours::white.withAlpha(0.5f * facing * facing));
        g.drawLine(juce::Line<float>(polar(c, r * 0.96f, a0), polar(c, r * 0.96f, a1)), std::max(0.5f, r * 0.05f));
    }

    // The threaded sleeve standing out of the nut.
    const float sleeve = r * 0.66f;
    g.setColour(juce::Colours::black.withAlpha(0.35f));
    g.fillEllipse(circle(c.translated(r * 0.04f, r * 0.08f), sleeve * 1.06f));
    juce::ColourGradient chrome(juce::Colour(0xfffafafc), c.x - sleeve * 0.5f, c.y - sleeve * 0.55f, juce::Colour(0xff3c3c44), c.x + sleeve, c.y + sleeve, true);
    chrome.addColour(0.5, juce::Colour(0xffb0b0ba));
    g.setGradientFill(chrome);
    g.fillEllipse(circle(c, sleeve));
    g.setColour(juce::Colours::black.withAlpha(0.28f));

    for (const float k : { 0.9f, 0.76f })
        g.drawEllipse(circle(c, sleeve * k), std::max(0.4f, r * 0.04f));

    // The bore: dark, darkest under its top left rim, with a glint on the contact inside.
    const float bore = r * 0.4f;
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff020203), c.x - bore * 0.5f, c.y - bore * 0.5f, juce::Colour(0xff1f1e24), c.x + bore, c.y + bore, true));
    g.fillEllipse(circle(c, bore));
    juce::Path glint;
    glint.addCentredArc(c.x, c.y, bore * 0.72f, bore * 0.72f, 0.0f, 0.55f * pi, 0.95f * pi, true);
    g.setColour(juce::Colours::white.withAlpha(0.3f));
    g.strokePath(glint, juce::PathStrokeType(std::max(0.5f, bore * 0.16f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour(juce::Colours::white.withAlpha(0.55f));
    g.drawEllipse(circle(c.translated(-0.2f, -0.2f), bore), std::max(0.4f, r * 0.03f));
}

namespace
{
/** Fine horizontal brushing for the panels, cached per size and theme. */
juce::Image brushedGrain(int width, int height, bool dark)
{
    static std::map<std::tuple<int, int, bool>, juce::Image> cache;
    const auto key = std::make_tuple(width, height, dark);

    if (const auto it = cache.find(key); it != cache.end())
        return it->second;

    if (cache.size() > 48)
        cache.clear();

    juce::Image image(juce::Image::ARGB, std::max(1, width), std::max(1, height), true);
    juce::Graphics g(image);
    juce::Random random((juce::int64) width * 7919 + height);

    for (int y = 0; y < height; ++y)
    {
        // Streaks of varying length and brightness, like a satin finish: light and dark ones, so the
        // metal keeps its tone (the light theme's satin is finer than the dark one's).
        for (int streak = 0; streak < 4; ++streak)
        {
            const float x = random.nextFloat() * (float) width;
            const float length = (float) width * (0.15f + 0.85f * random.nextFloat());
            const bool light = streak % 2 == 0;
            const float alpha = dark ? (light ? 0.006f + random.nextFloat() * 0.016f : 0.03f + random.nextFloat() * 0.07f)
                                     : (light ? 0.10f + random.nextFloat() * 0.25f : 0.003f + random.nextFloat() * 0.009f);
            g.setColour((light ? juce::Colours::white : juce::Colours::black).withAlpha(alpha));
            g.fillRect(x - length * 0.5f, (float) y, length, 1.0f);
        }
    }

    cache[key] = image;
    return image;
}

/** A tile of powder coat: fine light and dark speckles. */
juce::Image powderTile(bool dark)
{
    static juce::Image tiles[2];
    auto& tile = tiles[dark ? 0 : 1];

    if (tile.isValid())
        return tile;

    constexpr int size = 128;
    tile = juce::Image(juce::Image::ARGB, size, size, true);
    juce::Image::BitmapData pixels(tile, juce::Image::BitmapData::writeOnly);
    juce::Random random(dark ? 0x0c0a7 : 0x0c0a8);

    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x)
        {
            // Mostly nothing; now and then a grain catching the light, or the pit beside one.
            const float roll = random.nextFloat();
            const float strength = random.nextFloat();
            juce::Colour colour = juce::Colours::transparentBlack;

            if (roll < 0.22f)
                colour = juce::Colours::white.withAlpha((dark ? 0.035f : 0.5f) * strength);
            else if (roll < 0.44f)
                colour = juce::Colours::black.withAlpha((dark ? 0.22f : 0.035f) * strength);

            pixels.setPixelColour(x, y, colour);
        }

    return tile;
}
} // namespace

void drawPowderCoat(juce::Graphics& g, juce::Rectangle<float> area, const Theme& theme)
{
    g.setTiledImageFill(powderTile(theme.name == "Dark"), 0, 0, 1.0f);
    g.fillRect(area);
}

void drawPanel(juce::Graphics& g, juce::Rectangle<float> area, const juce::String& title, float corner)
{
    const auto& theme = currentTheme();
    const bool dark = theme.name == "Dark";
    const juce::Colour pink(0xffff2e93);

    // The plate stands off the chassis: its shadow falls down and to the right.
    drawCastShadow(g, area, corner, 6.0f, dark ? 1.0f : 0.3f);

    // The surface, with a slight fall-off towards the bottom.
    g.setGradientFill(juce::ColourGradient(theme.surface.brighter(dark ? 0.08f : 0.0f), area.getX(), area.getY(), theme.surface.darker(dark ? 0.16f : 0.035f),
                                           area.getX(), area.getBottom(), false));
    g.fillRoundedRectangle(area, corner);

    // Brushed metal grain, clipped to the panel.
    {
        juce::Graphics::ScopedSaveState state(g);
        juce::Path clip;
        clip.addRoundedRectangle(area, corner);
        g.reduceClipRegion(clip);
        g.setOpacity(1.0f);
        g.drawImageAt(brushedGrain((int) area.getWidth(), (int) area.getHeight(), dark), (int) area.getX(), (int) area.getY());
    }

    // A soft light from above, fading into the panel; and the sheen of brushed metal: the light
    // stretches across the brushing into a broad vertical band, left of centre.
    g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(dark ? 0.04f : 0.3f), area.getCentreX(), area.getY(), juce::Colours::transparentWhite,
                                           area.getCentreX(), area.getY() + std::min(140.0f, area.getHeight() * 0.5f), false));
    g.fillRoundedRectangle(area, corner);

    {
        juce::ColourGradient sheen(juce::Colours::transparentWhite, area.getX(), area.getY(), juce::Colours::transparentWhite, area.getRight(), area.getY(), false);
        sheen.addColour(0.3, juce::Colours::white.withAlpha(dark ? 0.045f : 0.35f));
        sheen.addColour(0.62, juce::Colours::transparentWhite);
        sheen.addColour(0.88, juce::Colours::black.withAlpha(dark ? 0.06f : 0.012f));
        g.setGradientFill(sheen);
        g.fillRoundedRectangle(area, corner);
    }

    // The chamfered edge: lit along the top and left, dark along the bottom and right.
    {
        juce::ColourGradient chamfer(juce::Colours::white.withAlpha(dark ? 0.2f : 1.0f), area.getX(), area.getY(), juce::Colours::black.withAlpha(dark ? 0.6f : 0.13f),
                                     area.getX() + area.getHeight() * 0.35f, area.getBottom(), false);
        chamfer.addColour(0.12, juce::Colours::white.withAlpha(dark ? 0.05f : 0.5f));
        chamfer.addColour(0.8, juce::Colours::black.withAlpha(dark ? 0.25f : 0.04f));
        g.setGradientFill(chamfer);
        g.drawRoundedRectangle(area.reduced(1.25f), corner - 1.0f, 1.5f);
    }

    g.setColour(dark ? juce::Colours::black.withAlpha(0.75f) : juce::Colour(0xffb98aa3).withAlpha(0.55f));
    g.drawRoundedRectangle(area.reduced(0.5f), corner, 1.0f);

    // A screw in each corner (each slot at its own angle).
    if (area.getWidth() > 80.0f && area.getHeight() > 60.0f)
    {
        const float inset = 10.0f;
        juce::uint32 seed = (juce::uint32) (area.getX() * 13.0f + area.getY() * 7.0f);

        for (const auto corner2 : { area.getTopLeft(), area.getTopRight(), area.getBottomLeft(), area.getBottomRight() })
        {
            const juce::Point<float> c { corner2.x + (corner2.x > area.getCentreX() ? -inset : inset), corner2.y + (corner2.y > area.getCentreY() ? -inset : inset) };
            drawScrew(g, c, 3.6f, seed += 47u);
        }
    }

    if (title.isEmpty())
        return;

    // The title: a small pink light pipe, then the name engraved in the metal, and a groove under it.
    auto row = area.reduced(18.0f, 14.0f).removeFromTop(18.0f);
    const auto pipe = row.removeFromLeft(4.0f).reduced(0.0f, 2.0f);
    g.setColour(pink.withAlpha(0.22f));
    g.fillRoundedRectangle(pipe.expanded(3.0f, 2.0f), 4.0f); // its glow on the metal
    g.setColour(juce::Colours::black.withAlpha(dark ? 0.7f : 0.2f));
    g.fillRoundedRectangle(pipe.expanded(1.0f), 3.0f);
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xffff8cc4), pipe.getX(), pipe.getY(), pink, pipe.getX(), pipe.getBottom(), false));
    g.fillRoundedRectangle(pipe, 2.0f);
    row.removeFromLeft(9.0f);
    g.setFont(font(13.0f, Weight::bold, 0.18f));
    g.setColour(dark ? juce::Colours::black.withAlpha(0.7f) : juce::Colours::white.withAlpha(0.9f)); // engraved: shade above (dark), light below
    g.drawText(title.toUpperCase(), row.translated(0.0f, dark ? -1.0f : 1.0f), juce::Justification::centredLeft);
    g.setColour(theme.accentText);
    g.drawText(title.toUpperCase(), row, juce::Justification::centredLeft);

    // A groove under the title, fading out to the right: dark, with pink light on its lower edge.
    const float y = area.getY() + 40.0f;
    g.setGradientFill(juce::ColourGradient(juce::Colours::black.withAlpha(dark ? 0.6f : 0.12f), area.getX() + 18.0f, y, juce::Colours::transparentBlack,
                                           area.getRight() - 18.0f, y, false));
    g.fillRect(area.getX() + 18.0f, y - 1.0f, area.getWidth() - 36.0f, 1.0f);
    g.setGradientFill(juce::ColourGradient(pink.withAlpha(0.45f), area.getX() + 18.0f, y, pink.withAlpha(0.0f), area.getRight() - 18.0f, y, false));
    g.fillRect(area.getX() + 18.0f, y, area.getWidth() - 36.0f, 1.0f);
}

} // namespace dsg::ui
