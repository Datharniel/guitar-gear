#include "ui/Painters.h"

#include <cmath>
#include <numbers>

namespace dsg::ui
{

namespace
{
constexpr float pi = std::numbers::pi_v<float>;
constexpr float knobStart = -0.75f * pi; // JUCE arcs: 0 = 12 o'clock, clockwise
constexpr float knobEnd = 0.75f * pi;

/** A smooth irregular blob: points on a jittered circle joined by quadratic curves. */
juce::Path makeBlob(float radius, juce::Random& random, int points = 8, float jitter = 0.25f)
{
    std::vector<juce::Point<float>> p;

    for (int i = 0; i < points; ++i)
    {
        const float angle = 2.0f * pi * ((float) i + random.nextFloat() * 0.4f) / (float) points;
        const float r = radius * (1.0f + jitter * (random.nextFloat() * 2.0f - 1.0f));
        p.emplace_back(r * std::sin(angle), -r * std::cos(angle));
    }

    juce::Path path;
    const auto mid = [&](size_t i) { return (p[i % p.size()] + p[(i + 1) % p.size()]) * 0.5f; };
    path.startNewSubPath(mid(0));

    for (size_t i = 1; i <= p.size(); ++i)
        path.quadraticTo(p[i % p.size()], mid(i));

    path.closeSubPath();
    return path;
}

/** One broken piece of a rosette ring, thick in the middle and tapered at the ends. */
juce::Path makeRingSegment(float radius, float thickness, float from, float to, juce::Random& random)
{
    constexpr int steps = 16;
    std::vector<juce::Point<float>> outer, inner;
    const float wobble = 0.35f;

    for (int i = 0; i <= steps; ++i)
    {
        const float t = (float) i / steps;
        const float angle = from + (to - from) * t;
        const float taper = std::max(0.18f, std::pow(std::sin(pi * t), 0.55f));
        const float half = 0.5f * thickness * taper * (1.0f + wobble * (random.nextFloat() - 0.5f));
        const float s = std::sin(angle), c = -std::cos(angle);
        outer.emplace_back((radius + half) * s, (radius + half) * c);
        inner.emplace_back((radius - half * 0.8f) * s, (radius - half * 0.8f) * c);
    }

    juce::Path path;
    path.startNewSubPath(outer.front());

    for (size_t i = 1; i < outer.size(); ++i)
        path.lineTo(outer[i]);

    for (auto it = inner.rbegin(); it != inner.rend(); ++it)
        path.lineTo(*it);

    path.closeSubPath();
    return path.createPathWithRoundedCorners(thickness * 0.3f);
}

void fillAt(juce::Graphics& g, juce::Path path, juce::Point<float> centre, float aspect, float rotation)
{
    path.applyTransform(juce::AffineTransform::scale(1.0f, aspect).rotated(rotation).translated(centre));
    g.fillPath(path);
}

void drawRosette(juce::Graphics& g, juce::Point<float> centre, float radius, float thickness, int minSegments,
                 int maxSegments, const Theme& theme, juce::Random& random)
{
    const float aspect = 0.65f + random.nextFloat() * 0.5f;
    const float rotation = random.nextFloat() * 2.0f * pi;

    g.setColour(theme.leopardCentre);
    fillAt(g, makeBlob(radius * 0.62f, random, 7, 0.3f), centre, aspect, rotation);

    g.setColour(theme.leopardSpot);
    const int segments = minSegments + random.nextInt(maxSegments - minSegments + 1);
    const float slice = 2.0f * pi / (float) segments;
    const float offset = random.nextFloat() * slice;

    for (int i = 0; i < segments; ++i)
    {
        const float gap = slice * (0.1f + random.nextFloat() * 0.3f);
        const float from = offset + slice * (float) i + gap * 0.5f;
        const float to = offset + slice * (float) (i + 1) - gap * 0.5f;
        fillAt(g, makeRingSegment(radius, thickness * (0.8f + random.nextFloat() * 0.4f), from, to, random),
               centre, aspect, rotation);
    }
}

juce::Path arc(juce::Point<float> centre, float radius, float from, float to)
{
    juce::Path path;
    path.addCentredArc(centre.x, centre.y, radius, radius, 0.0f, from, to, true);
    return path;
}

juce::Point<float> polar(juce::Point<float> centre, float radius, float angle)
{
    return { centre.x + radius * std::sin(angle), centre.y - radius * std::cos(angle) };
}

void glow(juce::Graphics& g, const juce::Path& path, juce::Colour colour, float thickness)
{
    for (const auto [widen, alpha] : { std::pair { 3.2f, 0.06f }, std::pair { 2.2f, 0.10f }, std::pair { 1.5f, 0.16f } })
    {
        g.setColour(colour.withAlpha(alpha));
        g.strokePath(path, juce::PathStrokeType(thickness * widen, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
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

    juce::Random random((juce::int64) seed);

    const float cell = scale * (variant == LeopardVariant::bold ? 80.0f : variant == LeopardVariant::fine ? 24.0f : 52.0f);
    const int rows = (int) std::ceil(area.getHeight() / (cell * 0.86f)) + 2;
    const int columns = (int) std::ceil(area.getWidth() / cell) + 2;

    for (int row = -1; row < rows; ++row)
    {
        for (int column = -1; column < columns; ++column)
        {
            const float x = area.getX() + ((float) column + (row % 2 != 0 ? 0.5f : 0.0f)) * cell
                          + (random.nextFloat() - 0.5f) * cell * 0.45f;
            const float y = area.getY() + (float) row * cell * 0.86f + (random.nextFloat() - 0.5f) * cell * 0.45f;
            const juce::Point<float> centre { x, y };
            const float size = 0.8f + random.nextFloat() * 0.4f;
            const float roll = random.nextFloat();

            switch (variant)
            {
                case LeopardVariant::rosettes:
                    if (roll < 0.78f)
                        drawRosette(g, centre, cell * 0.3f * size, cell * 0.12f * size, 3, 5, theme, random);
                    else
                    {
                        g.setColour(theme.leopardSpot);
                        fillAt(g, makeBlob(cell * 0.12f * size, random), centre, 0.8f, random.nextFloat() * pi);
                    }
                    break;

                case LeopardVariant::bold:
                    drawRosette(g, centre, cell * 0.32f * size, cell * 0.16f * size, 2, 4, theme, random);
                    break;

                case LeopardVariant::fine:
                    g.setColour(theme.leopardSpot);

                    if (roll < 0.55f)
                        fillAt(g, makeBlob(cell * 0.2f * size, random, 6, 0.3f), centre, 0.75f, random.nextFloat() * pi);
                    else
                        drawRosette(g, centre, cell * 0.28f * size, cell * 0.14f * size, 2, 3, theme, random);
                    break;
            }
        }
    }
}

//==============================================================================
void drawKnob(juce::Graphics& g, juce::Rectangle<float> bounds, float value, KnobStyle style, const Theme& theme,
              const juce::String& centreText)
{
    value = juce::jlimit(0.0f, 1.0f, value);
    const auto square = bounds.withSizeKeepingCentre(std::min(bounds.getWidth(), bounds.getHeight()),
                                                     std::min(bounds.getWidth(), bounds.getHeight()));
    const auto centre = square.getCentre();
    const float r = square.getWidth() * 0.5f;
    const float angle = knobStart + value * (knobEnd - knobStart);

    const auto body = [&](float radius)
    {
        // Soft shadow, then a vertically lit body and a thin edge.
        g.setColour(juce::Colours::black.withAlpha(theme.name == "Dark" ? 0.5f : 0.12f));
        g.fillEllipse(juce::Rectangle<float>(radius * 2.0f, radius * 2.0f).withCentre(centre.translated(0.0f, r * 0.05f)));
        g.setGradientFill(juce::ColourGradient(theme.knobBodyTop, centre.x, centre.y - radius, theme.knobBodyBottom,
                                               centre.x, centre.y + radius, false));
        g.fillEllipse(juce::Rectangle<float>(radius * 2.0f, radius * 2.0f).withCentre(centre));
        g.setColour(theme.knobEdge);
        g.drawEllipse(juce::Rectangle<float>(radius * 2.0f, radius * 2.0f).withCentre(centre), std::max(1.0f, r * 0.02f));
    };

    switch (style)
    {
        case KnobStyle::ring:
        {
            const float ringRadius = r * 0.86f;
            const float thickness = r * 0.12f;
            const juce::PathStrokeType stroke(thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
            g.setColour(theme.knobTrack);
            g.strokePath(arc(centre, ringRadius, knobStart, knobEnd), stroke);
            g.setColour(theme.accent);
            g.strokePath(arc(centre, ringRadius, knobStart, angle), stroke);

            body(r * 0.64f);
            g.setColour(theme.knobPointer);
            juce::Path pointer;
            pointer.startNewSubPath(polar(centre, r * 0.22f, angle));
            pointer.lineTo(polar(centre, r * 0.56f, angle));
            g.strokePath(pointer, juce::PathStrokeType(r * 0.07f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            break;
        }

        case KnobStyle::ticks:
        {
            constexpr int numTicks = 21;

            for (int i = 0; i < numTicks; ++i)
            {
                const float t = (float) i / (numTicks - 1);
                const float a = knobStart + t * (knobEnd - knobStart);
                const bool lit = t <= value + 1.0e-4f;
                const bool major = i % 5 == 0;
                g.setColour(lit ? theme.accent : theme.knobTrack);
                juce::Path tick;
                tick.startNewSubPath(polar(centre, r * (major ? 0.82f : 0.86f), a));
                tick.lineTo(polar(centre, r * 0.97f, a));
                g.strokePath(tick, juce::PathStrokeType(r * (major ? 0.06f : 0.04f), juce::PathStrokeType::curved,
                                                        juce::PathStrokeType::rounded));
            }

            body(r * 0.74f);                                 // skirt
            g.setGradientFill(juce::ColourGradient(theme.knobBodyTop.brighter(0.08f), centre.x, centre.y - r * 0.5f,
                                                   theme.knobBodyBottom, centre.x, centre.y + r * 0.5f, false));
            g.fillEllipse(juce::Rectangle<float>(r * 1.04f, r * 1.04f).withCentre(centre)); // cap
            g.setColour(theme.accent);
            g.fillEllipse(juce::Rectangle<float>(r * 0.16f, r * 0.16f).withCentre(polar(centre, r * 0.6f, angle)));
            break;
        }

        case KnobStyle::glow:
        {
            const float ringRadius = r * 0.74f;
            const float thickness = r * 0.2f;
            const juce::PathStrokeType stroke(thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
            g.setColour(theme.knobTrack);
            g.strokePath(arc(centre, ringRadius, knobStart, knobEnd), stroke);

            const auto valueArc = arc(centre, ringRadius, knobStart, angle);
            glow(g, valueArc, theme.accent, thickness);
            g.setGradientFill(juce::ColourGradient(theme.accent.darker(0.35f), square.getX(), square.getBottom(),
                                                   theme.accent.brighter(0.15f), square.getRight(), square.getY(), false));
            g.strokePath(valueArc, stroke);

            g.setColour(theme.text);
            g.setFont(juce::Font(juce::FontOptions(r * 0.42f, juce::Font::bold)));
            g.drawText(centreText.isNotEmpty() ? centreText : juce::String(value * 10.0f, 1),
                       square.withSizeKeepingCentre(r * 1.2f, r * 0.6f), juce::Justification::centred);
            break;
        }
    }
}

//==============================================================================
void drawFootswitch(juce::Graphics& g, juce::Rectangle<float> bounds, bool engaged, FootswitchStyle style,
                    const Theme& theme)
{
    const auto square = bounds.withSizeKeepingCentre(std::min(bounds.getWidth(), bounds.getHeight()),
                                                     std::min(bounds.getWidth(), bounds.getHeight()));
    const auto centre = square.getCentre();
    const float r = square.getWidth() * 0.5f;

    if (style == FootswitchStyle::stomp)
    {
        // Hex nut
        juce::Path hex;
        hex.addPolygon(centre, 6, r * 0.98f, pi / 6.0f);
        g.setGradientFill(juce::ColourGradient(theme.metalLight, centre.x, centre.y - r, theme.metalDark,
                                               centre.x, centre.y + r, false));
        g.fillPath(hex);
        g.setColour(theme.metalDark.darker(0.4f));
        g.strokePath(hex, juce::PathStrokeType(std::max(1.0f, r * 0.03f)));

        // Button: slightly lower and darker when engaged
        const float buttonRadius = r * (engaged ? 0.58f : 0.62f);
        const auto button = juce::Rectangle<float>(buttonRadius * 2.0f, buttonRadius * 2.0f).withCentre(centre);
        g.setGradientFill(juce::ColourGradient(engaged ? theme.metalLight.darker(0.15f) : juce::Colours::white,
                                               button.getX(), button.getY(), theme.metalDark, button.getRight(),
                                               button.getBottom(), false));
        g.fillEllipse(button);
        g.setColour(theme.metalDark.darker(0.3f));
        g.drawEllipse(button, std::max(1.0f, r * 0.025f));

        g.setColour(juce::Colours::white.withAlpha(0.55f));
        g.fillEllipse(button.reduced(buttonRadius * 0.55f).translated(-buttonRadius * 0.22f, -buttonRadius * 0.22f));
        return;
    }

    // Soft pad
    const auto pad = square.reduced(r * 0.06f);
    g.setColour(juce::Colours::black.withAlpha(theme.name == "Dark" ? 0.45f : 0.12f));
    g.fillRoundedRectangle(pad.translated(0.0f, r * 0.05f), r * 0.28f);
    g.setGradientFill(juce::ColourGradient(theme.rubber.brighter(0.12f), pad.getX(), pad.getY(), theme.rubber.darker(0.2f),
                                           pad.getX(), pad.getBottom(), false));
    g.fillRoundedRectangle(pad, r * 0.28f);

    g.setColour(theme.rubber.darker(theme.name == "Dark" ? 0.6f : 0.12f));

    for (int i = 1; i < 6; ++i)
    {
        const float y = pad.getY() + pad.getHeight() * (float) i / 6.0f;
        g.drawLine(pad.getX() + r * 0.25f, y, pad.getRight() - r * 0.25f, y, std::max(1.0f, r * 0.03f));
    }

    g.setColour(engaged ? theme.accent : theme.knobEdge);
    g.drawRoundedRectangle(pad, r * 0.28f, std::max(1.5f, r * (engaged ? 0.06f : 0.03f)));
}

void drawLed(juce::Graphics& g, juce::Rectangle<float> bounds, bool on, LedStyle style, const Theme& theme)
{
    const auto centre = bounds.getCentre();

    switch (style)
    {
        case LedStyle::dot:
        {
            const float r = std::min(bounds.getWidth(), bounds.getHeight()) * 0.3f;

            if (on)
                for (const auto [scale, alpha] : { std::pair { 2.6f, 0.08f }, std::pair { 1.9f, 0.15f }, std::pair { 1.4f, 0.25f } })
                {
                    g.setColour(theme.accent.withAlpha(alpha));
                    g.fillEllipse(juce::Rectangle<float>(r * 2.0f * scale, r * 2.0f * scale).withCentre(centre));
                }

            const auto led = juce::Rectangle<float>(r * 2.0f, r * 2.0f).withCentre(centre);
            g.setGradientFill(juce::ColourGradient(on ? theme.accent.brighter(0.5f) : theme.ledOff.brighter(0.1f),
                                                   centre.x - r * 0.3f, centre.y - r * 0.3f,
                                                   on ? theme.accent : theme.ledOff, centre.x + r, centre.y + r, true));
            g.fillEllipse(led);
            g.setColour(on ? theme.accent.darker(0.3f) : theme.knobEdge);
            g.drawEllipse(led, std::max(1.0f, r * 0.12f));
            break;
        }

        case LedStyle::ring:
        {
            const float r = std::min(bounds.getWidth(), bounds.getHeight()) * 0.32f;
            juce::Path ring;
            ring.addEllipse(juce::Rectangle<float>(r * 2.0f, r * 2.0f).withCentre(centre));

            if (on)
                glow(g, ring, theme.accent, r * 0.3f);

            g.setColour(on ? theme.accent : theme.ledOff);
            g.strokePath(ring, juce::PathStrokeType(r * 0.3f));
            break;
        }

        case LedStyle::bar:
        {
            const auto pill = bounds.withSizeKeepingCentre(bounds.getWidth() * 0.8f, bounds.getHeight() * 0.28f);
            juce::Path path;
            path.addRoundedRectangle(pill, pill.getHeight() * 0.5f);

            if (on)
                glow(g, path, theme.accent, pill.getHeight() * 0.5f);

            g.setColour(on ? theme.accent : theme.ledOff);
            g.fillPath(path);
            break;
        }
    }
}

} // namespace dsg::ui
