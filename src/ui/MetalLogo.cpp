#include "ui/MetalLogo.h"

#include <cmath>
#include <numbers>
#include <vector>

namespace dsg::ui
{
namespace
{
constexpr float pi = std::numbers::pi_v<float>;
constexpr float heavy = 0.2f; // a main stroke's width, in letter heights
constexpr float thin = 0.06f;

using P = juce::Point<float>;

struct Knot
{
    float t, width;
};

/** A centre line (a line, or a quadratic curve through a control point) and its width along it. */
struct Stroke
{
    std::vector<P> points;
    std::vector<Knot> knots;
};

P pointAt(const std::vector<P>& p, float t)
{
    if (p.size() == 2)
        return p[0] + (p[1] - p[0]) * t;

    const float u = 1.0f - t;
    return p[0] * (u * u) + p[1] * (2.0f * u * t) + p[2] * (t * t);
}

/** Between knots the width eases like a blade: swelling quickly, thinning to its point slowly at first. */
float widthAt(const std::vector<Knot>& knots, float t)
{
    for (size_t i = 1; i < knots.size(); ++i)
    {
        const auto a = knots[i - 1], b = knots[i];

        if (t <= b.t)
        {
            float f = b.t > a.t ? (t - a.t) / (b.t - a.t) : 1.0f;
            f = b.width > a.width ? std::sin(f * pi * 0.5f) : 1.0f - std::cos(f * pi * 0.5f);
            return a.width + (b.width - a.width) * f;
        }
    }

    return knots.back().width;
}

void addStroke(juce::Path& path, const Stroke& stroke)
{
    constexpr int steps = 40;
    std::vector<P> left, right;

    for (int i = 0; i <= steps; ++i)
    {
        const float t = (float) i / (float) steps;
        const auto along = pointAt(stroke.points, std::min(1.0f, t + 0.01f)) - pointAt(stroke.points, std::max(0.0f, t - 0.01f));
        const float length = std::max(1.0e-6f, along.getDistanceFromOrigin());
        const P normal { -along.y / length, along.x / length };
        const auto centre = pointAt(stroke.points, t);
        const float half = widthAt(stroke.knots, t) * 0.5f;
        left.push_back(centre + normal * half);
        right.push_back(centre - normal * half);
    }

    path.startNewSubPath(left.front());

    for (size_t i = 1; i < left.size(); ++i)
        path.lineTo(left[i]);

    for (size_t i = right.size(); i-- > 0;)
        path.lineTo(right[i]);

    path.closeSubPath();
}

// The kinds of stroke the letters are made of.
Stroke blade(std::vector<P> p, float w = heavy) { return { std::move(p), { { 0.0f, 0.0f }, { 0.5f, w }, { 1.0f, 0.0f } } }; }  // pointed both ends
Stroke stem(std::vector<P> p, float w = heavy, float a = 0.2f, float b = 0.8f) { return { std::move(p), { { 0.0f, 0.0f }, { a, w }, { b, w }, { 1.0f, 0.0f } } }; }
Stroke taper(std::vector<P> p, float from, float to) { return { std::move(p), { { 0.0f, from }, { 1.0f, to } } }; }
Stroke spike(std::vector<P> p, float w = heavy) { return { std::move(p), { { 0.0f, w }, { 1.0f, 0.0f } } }; }  // full, then a needle

/** A letter's strokes (x from its left edge) and how far the next one starts. */
std::vector<Stroke> letter(juce::juce_wchar c, float& advance)
{
    switch (c)
    {
        case 'D':
            advance = 0.62f;
            return { stem({ { 0.08f, -0.16f }, { 0.08f, 1.16f } }),
                     taper({ { 0.06f, 0.03f }, { 0.30f, -0.02f }, { 0.44f, 0.10f } }, thin, heavy * 0.7f),
                     blade({ { 0.40f, 0.04f }, { 0.66f, 0.5f }, { 0.40f, 0.96f } }),
                     taper({ { 0.44f, 0.90f }, { 0.30f, 1.02f }, { 0.06f, 0.97f } }, heavy * 0.7f, thin) };
        case 'A':
            advance = 0.62f;
            return { stem({ { 0.02f, 1.2f }, { 0.10f, 0.35f }, { 0.34f, -0.14f } }, heavy, 0.15f, 0.7f),
                     stem({ { 0.30f, -0.02f }, { 0.52f, 0.35f }, { 0.58f, 1.2f } }, heavy, 0.3f, 0.85f),
                     taper({ { 0.10f, 0.58f }, { 0.54f, 0.52f } }, thin * 1.2f, thin * 0.8f) };
        case 'R':
            advance = 0.64f;
            return { stem({ { 0.08f, -0.16f }, { 0.08f, 1.16f } }),
                     taper({ { 0.06f, 0.03f }, { 0.50f, -0.04f }, { 0.50f, 0.25f } }, thin, heavy * 0.8f),
                     taper({ { 0.51f, 0.22f }, { 0.46f, 0.50f }, { 0.08f, 0.52f } }, heavy * 0.8f, thin),
                     spike({ { 0.22f, 0.50f }, { 0.42f, 0.66f }, { 0.66f, 1.22f } }, heavy * 0.85f) };
        case 'K':
            advance = 0.62f;
            return { stem({ { 0.08f, -0.16f }, { 0.08f, 1.16f } }),
                     spike({ { 0.10f, 0.60f }, { 0.40f, 0.35f }, { 0.60f, -0.16f } }, heavy * 0.8f),
                     spike({ { 0.22f, 0.44f }, { 0.40f, 0.66f }, { 0.64f, 1.22f } }, heavy * 0.85f) };
        case 'P':
            advance = 0.60f;
            return { stem({ { 0.08f, -0.16f }, { 0.08f, 1.24f } }),
                     taper({ { 0.06f, 0.03f }, { 0.52f, -0.04f }, { 0.52f, 0.26f } }, thin, heavy * 0.8f),
                     taper({ { 0.53f, 0.22f }, { 0.48f, 0.52f }, { 0.08f, 0.54f } }, heavy * 0.8f, thin) };
        case 'O':
            advance = 0.68f;
            return { blade({ { 0.36f, -0.15f }, { -0.06f, 0.5f }, { 0.34f, 1.15f } }, heavy * 1.05f),
                     blade({ { 0.32f, -0.15f }, { 0.74f, 0.5f }, { 0.34f, 1.15f } }, heavy * 1.05f) };
        case 'W':
            advance = 0.86f;
            return { stem({ { 0.0f, -0.16f }, { 0.21f, 1.10f } }, heavy, 0.15f, 0.88f),
                     blade({ { 0.19f, 1.06f }, { 0.43f, 0.0f } }, thin * 2.0f),
                     stem({ { 0.43f, 0.0f }, { 0.63f, 1.10f } }, heavy, 0.18f, 0.88f),
                     spike({ { 0.61f, 1.04f }, { 0.74f, 0.5f }, { 0.88f, -0.18f } }, heavy * 0.6f) };
        case 'L':
            advance = 0.58f;
            return { stem({ { 0.08f, -0.16f }, { 0.08f, 1.05f } }, heavy, 0.2f, 0.9f),
                     spike({ { 0.06f, 0.97f }, { 0.40f, 0.92f }, { 0.62f, 1.24f } }, heavy * 0.8f) };
        case 'E':
            advance = 0.56f;
            return { stem({ { 0.08f, -0.16f }, { 0.08f, 1.16f } }),
                     spike({ { 0.06f, 0.03f }, { 0.32f, 0.02f }, { 0.56f, -0.16f } }, heavy * 0.6f),
                     taper({ { 0.08f, 0.50f }, { 0.40f, 0.47f } }, thin * 1.4f, thin * 0.6f),
                     spike({ { 0.06f, 0.97f }, { 0.32f, 0.98f }, { 0.58f, 1.18f } }, heavy * 0.6f) };
        case ' ':
            advance = 0.30f;
            return {};
        default:
            advance = 0.0f;
            return {};
    }
}
} // namespace

juce::Path metalLogo(const juce::String& text, float horns)
{
    constexpr float tracking = 0.07f;
    juce::Path path;
    float x = 0.0f, end = 0.0f;

    for (const auto c : text.toUpperCase())
    {
        float advance = 0.0f;

        for (auto stroke : letter(c, advance))
        {
            for (auto& p : stroke.points)
                p.x += x;

            addStroke(path, stroke);
        }

        if (advance > 0.0f)
        {
            end = x + advance;
            x = end + tracking;
        }
    }

    if (horns > 0.0f && end > 0.0f)
    {
        // Mirrored at the ends: one sweeping out and up, curling back in; one out and down.
        const float h = horns;

        for (const auto [side, root] : { std::pair { -1.0f, 0.08f }, std::pair { 1.0f, end - 0.08f } })
        {
            addStroke(path, spike({ { root, 0.40f }, { root + side * 0.80f * h, 0.40f - 0.30f * h }, { root + side * 0.22f * h, 0.40f - 1.35f * h } }, heavy * 1.1f));
            addStroke(path, spike({ { root, 0.66f }, { root + side * 0.70f * h, 0.66f + 0.29f * h }, { root + side * 0.38f * h, 0.66f + 1.19f * h } }, heavy * 0.9f));
        }
    }

    return path;
}

juce::Path metalLogo(const juce::String& text, juce::Rectangle<float> area, juce::Justification justification, float horns)
{
    auto path = metalLogo(text, horns);
    const auto bounds = path.getBounds();

    if (bounds.isEmpty() || area.isEmpty())
        return {};

    const float scale = std::min(area.getWidth() / bounds.getWidth(), area.getHeight() / bounds.getHeight());
    const auto placed = justification.appliedToRectangle(bounds * scale, area);
    path.applyTransform(juce::AffineTransform::translation(-bounds.getX(), -bounds.getY())
                            .scaled(scale)
                            .translated(placed.getX(), placed.getY()));
    return path;
}

} // namespace dsg::ui
