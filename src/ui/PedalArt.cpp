#include "ui/PedalArt.h"

#include "ui/Fonts.h"
#include "ui/Painters.h"
#include "ui/Theme.h"

#include <cmath>
#include <map>
#include <mutex>
#include <numbers>
#include <tuple>

namespace dsg::ui
{

namespace
{
constexpr float pi = std::numbers::pi_v<float>;
const juce::Point<float> lightDirection { -0.6f, -0.8f }; // from the top left

juce::Rectangle<float> circle(juce::Point<float> c, float r)
{
    return { c.x - r, c.y - r, 2.0f * r, 2.0f * r };
}

/** 0..1: how much a surface facing `angle` (0 = up, clockwise) faces the light. */
float lit(float angle)
{
    const juce::Point<float> normal { std::sin(angle), -std::cos(angle) };
    return 0.5f + 0.5f * (normal.x * lightDirection.x + normal.y * lightDirection.y);
}

/** A soft cast shadow under a rounded box: stacked, growing, fading layers (no hard edge on light floors). */
void layeredShadow(juce::Graphics& g, juce::Rectangle<float> box, float corner, juce::Point<float> offset, float spread, float alpha)
{
    constexpr int layers = 28;
    const bool lightFloor = currentTheme().name != "Dark";
    const float strength = lightFloor ? alpha * 1.1f : alpha * 1.6f;

    for (int i = layers; i > 0; --i)
    {
        const float t = (float) i / (float) layers;
        g.setColour(juce::Colours::black.withAlpha(std::min(1.0f, strength * (1.0f - t) * (1.0f - t) * 0.15f)));
        g.fillRoundedRectangle(box.translated(offset.x * t, offset.y * t).expanded(spread * t), corner + spread * t);
    }
}

void softShadow(juce::Graphics& g, const juce::Path& shape, float radius, juce::Point<int> offset, float alpha)
{
    juce::DropShadow(juce::Colours::black.withAlpha(alpha), std::max(1, (int) radius), offset).drawForPath(g, shape);
}

//==============================================================================
// Brush strokes for the screen-printed icons

/** A tapered, slightly ragged brush stroke along `points`. */
void brush(juce::Graphics& g, const std::vector<juce::Point<float>>& points, float width, juce::Colour ink, juce::Colour paint,
           juce::Random& random, bool closed = false)
{
    if (points.size() < 2)
        return;

    const size_t n = points.size();
    std::vector<juce::Point<float>> left, right;

    for (size_t i = 0; i < n; ++i)
    {
        const auto prev = points[i == 0 ? (closed ? n - 1 : 0) : i - 1];
        const auto next = points[i == n - 1 ? (closed ? 0 : n - 1) : i + 1];
        auto tangent = next - prev;
        const float length = std::max(0.001f, tangent.getDistanceFromOrigin());
        tangent /= length;
        const juce::Point<float> normal { -tangent.y, tangent.x };

        const float t = (float) i / (float) (n - 1);
        const float taper = closed ? 1.0f : std::max(0.18f, std::pow(std::sin(pi * t), 0.45f));
        const float w = width * taper * (0.88f + 0.24f * random.nextFloat());
        left.push_back(points[i] + normal * (w * 0.5f));
        right.push_back(points[i] - normal * (w * 0.5f));
    }

    juce::Path stroke;
    stroke.startNewSubPath(left[0]);

    for (size_t i = 1; i < n; ++i)
        stroke.lineTo(left[i]);

    for (size_t i = n; i-- > 0;)
        stroke.lineTo(right[i]);

    stroke.closeSubPath();

    if (closed)
    {
        // A ring: outer outline minus inner one.
        juce::Path ring;
        ring.startNewSubPath(left[0]);

        for (size_t i = 1; i < n; ++i)
            ring.lineTo(left[i]);

        ring.closeSubPath();
        ring.startNewSubPath(right[0]);

        for (size_t i = 1; i < n; ++i)
            ring.lineTo(right[i]);

        ring.closeSubPath();
        ring.setUsingNonZeroWinding(false);
        stroke = ring;
    }

    g.setColour(ink);

    if (closed)
        g.fillPath(stroke); // the even-odd ring: rounding would lose its winding rule and fill the hole
    else
        g.fillPath(stroke.createPathWithRoundedCorners(width * 0.25f));

    // Dry-brush gaps: specks of the paint showing through.
    for (int k = 0; k < (int) n * 2; ++k)
    {
        const auto& p = points[(size_t) random.nextInt((int) n)];
        const auto speck = p + juce::Point<float>((random.nextFloat() - 0.5f) * width, (random.nextFloat() - 0.5f) * width);
        g.setColour(paint.withAlpha(0.35f + 0.4f * random.nextFloat()));
        g.fillEllipse(circle(speck, width * (0.03f + 0.06f * random.nextFloat())));
    }
}

/** Points of a parametric curve in unit coordinates, mapped into `area`. */
template <typename Fn>
std::vector<juce::Point<float>> curve(juce::Rectangle<float> area, int steps, Fn&& fn)
{
    std::vector<juce::Point<float>> points;

    for (int i = 0; i <= steps; ++i)
    {
        const auto p = fn((float) i / (float) steps);
        points.push_back({ area.getX() + p.x * area.getWidth(), area.getY() + p.y * area.getHeight() });
    }

    return points;
}

std::vector<juce::Point<float>> line(juce::Rectangle<float> area, juce::Point<float> a, juce::Point<float> b, float bend = 0.0f)
{
    return curve(area, 16, [=](float t)
    {
        const auto p = a + (b - a) * t;
        const juce::Point<float> normal { -(b - a).y, (b - a).x };
        return p + normal * (bend * std::sin(pi * t));
    });
}

std::vector<juce::Point<float>> arc(juce::Rectangle<float> area, juce::Point<float> centre, float rx, float ry, float from, float to)
{
    return curve(area, 28, [=](float t)
    {
        const float a = from + (to - from) * t;
        return juce::Point<float> { centre.x + rx * std::cos(a), centre.y + ry * std::sin(a) };
    });
}

/** A rough filled blob (paw pads, rosette spots). */
void blob(juce::Graphics& g, juce::Point<float> centre, float rx, float ry, juce::Colour ink, juce::Random& random)
{
    juce::Path p;

    for (int i = 0; i < 18; ++i)
    {
        const float a = 2.0f * pi * (float) i / 18.0f;
        const float r = 0.88f + 0.2f * random.nextFloat();
        const juce::Point<float> q { centre.x + rx * r * std::cos(a), centre.y + ry * r * std::sin(a) };

        if (i == 0)
            p.startNewSubPath(q);
        else
            p.lineTo(q);
    }

    p.closeSubPath();
    g.setColour(ink);
    g.fillPath(p.createPathWithRoundedCorners(std::min(rx, ry) * 0.6f));
}

//==============================================================================
// Knob positions on the face, by knob count (unit coordinates of the face)

struct KnobPlace
{
    juce::Point<float> centre;
    float radius;      // relative to the face width
    bool labelAbove;
};

std::vector<KnobPlace> knobPlaces(size_t count)
{
    switch (count)
    {
        case 1: return { { { 0.5f, 0.2f }, 0.11f, true } }; // label above: the screen pedals have their screen below
        case 2: return { { { 0.26f, 0.2f }, 0.11f, true }, { { 0.74f, 0.2f }, 0.11f, true } };
        case 3: return { { { 0.25f, 0.195f }, 0.105f, true }, { { 0.75f, 0.195f }, 0.105f, true }, { { 0.5f, 0.345f }, 0.105f, false } };
        default: return { { { 0.26f, 0.19f }, 0.1f, true }, { { 0.74f, 0.19f }, 0.1f, true },
                          { { 0.26f, 0.36f }, 0.1f, false }, { { 0.74f, 0.36f }, 0.1f, false } };
    }
}
} // namespace

//==============================================================================
juce::Image paintedSurface(int width, int height, juce::Colour paint, float wear, juce::uint32 seed)
{
    static std::mutex mutex;
    static std::map<std::tuple<int, int, juce::uint32, juce::uint32, int>, juce::Image> cache;
    const auto key = std::make_tuple(width, height, paint.getARGB(), seed, (int) (wear * 100.0f));

    const std::lock_guard<std::mutex> lock(mutex);

    if (const auto it = cache.find(key); it != cache.end())
        return it->second;

    width = std::max(1, width);
    height = std::max(1, height);
    juce::Image image(juce::Image::ARGB, width, height, true);
    juce::Random random((juce::int64) seed * 7919 + 13);

    {
        juce::Graphics g(image);
        g.fillAll(paint);

        // Mottling: a few large soft blotches, lighter and darker.
        for (int i = 0; i < 26; ++i)
        {
            const float r = (0.15f + 0.35f * random.nextFloat()) * (float) std::max(width, height);
            const juce::Point<float> c { random.nextFloat() * (float) width, random.nextFloat() * (float) height };
            const auto tint = random.nextBool() ? juce::Colours::white : juce::Colours::black;
            g.setGradientFill(juce::ColourGradient(tint.withAlpha(0.03f + 0.035f * random.nextFloat()), c.x, c.y,
                                                   tint.withAlpha(0.0f), c.x + r, c.y, true));
            g.fillEllipse(circle(c, r));
        }

        // Scratches: thin, mostly straight, lighter (bare metal) or darker.
        const int scratches = (int) (40 + 160 * wear) * (width * height) / (300 * 450);

        for (int i = 0; i < scratches; ++i)
        {
            const juce::Point<float> a { random.nextFloat() * (float) width, random.nextFloat() * (float) height };
            const float angle = random.nextFloat() * 2.0f * pi;
            const float length = (0.05f + 0.35f * random.nextFloat() * random.nextFloat()) * (float) width;
            const juce::Point<float> b = a + juce::Point<float>(std::cos(angle), std::sin(angle)) * length;
            const auto bend = juce::Point<float>(-(b - a).y, (b - a).x) * ((random.nextFloat() - 0.5f) * 0.2f);
            juce::Path p;
            p.startNewSubPath(a);
            p.quadraticTo((a + b) * 0.5f + bend, b);
            const bool light = random.nextFloat() < 0.75f;
            const auto scratchColour = light ? paint.interpolatedWith(juce::Colours::white, 0.55f) : paint.darker(0.9f);
            g.setColour(scratchColour.withAlpha(0.1f + 0.32f * random.nextFloat() * (0.4f + wear)));
            g.strokePath(p, juce::PathStrokeType(0.4f + 0.7f * random.nextFloat()));
        }

        // Edge wear: specks of bare metal near the borders.
        const int specks = (int) (400 * wear) * (width + height) / 750;

        for (int i = 0; i < specks; ++i)
        {
            const float edge = std::pow(random.nextFloat(), 3.0f) * 0.08f;
            juce::Point<float> p;

            switch (random.nextInt(4))
            {
                case 0: p = { random.nextFloat() * (float) width, edge * (float) height }; break;
                case 1: p = { random.nextFloat() * (float) width, (1.0f - edge) * (float) height }; break;
                case 2: p = { edge * (float) width, random.nextFloat() * (float) height }; break;
                default: p = { (1.0f - edge) * (float) width, random.nextFloat() * (float) height }; break;
            }

            g.setColour(juce::Colour(0xffb9b9be).withAlpha(0.15f + 0.5f * random.nextFloat()));
            g.fillEllipse(circle(p, 0.3f + 1.4f * random.nextFloat() * random.nextFloat()));
        }
    }

    // Fine grain, per pixel.
    {
        juce::Image::BitmapData data(image, juce::Image::BitmapData::readWrite);

        for (int y = 0; y < height; ++y)
        {
            for (int x = 0; x < width; ++x)
            {
                const auto c = data.getPixelColour(x, y);
                const float n = (random.nextFloat() - 0.5f) * 0.06f;
                data.setPixelColour(x, y, n > 0.0f ? c.brighter(n * 2.0f) : c.darker(-n * 2.0f));
            }
        }
    }

    if (cache.size() > 64)
        cache.clear();

    cache[key] = image;
    return image;
}

//==============================================================================
void drawPedalKnob(juce::Graphics& g, juce::Point<float> c, float r, float value)
{
    // Contact shadow on the paint, then the cast shadow, down and to the right.
    g.setGradientFill(juce::ColourGradient(juce::Colours::black.withAlpha(0.5f), c.x, c.y, juce::Colours::black.withAlpha(0.0f), c.x + r * 1.45f,
                                           c.y, true));
    g.fillEllipse(circle(c.translated(r * 0.08f, r * 0.12f), r * 1.45f));

    juce::Path disc;
    disc.addEllipse(circle(c, r));
    softShadow(g, disc, r * 0.8f, { (int) (r * 0.25f), (int) (r * 0.42f) }, 0.8f);

    // The knob the player chose (fluted skirt, brushed metal cap, glowing pink ticks).
    // Its skirt is 0.735 of the drawing radius without the numbered scale.
    static const auto knobTheme = Theme::dark();
    drawKnob(g, circle(c, r / 0.735f), value, knobTheme, false);
}

void drawStompSwitch(juce::Graphics& g, juce::Point<float> c, float r, bool pressed)
{
    // A 3PDT footswitch seen from above: a big chrome hex nut (each facet lit on its own, with a bright
    // bevel on its edges), a knurled ring, and the plunger: a chrome cylinder with a domed top that
    // reflects the room (light above, dark floor below). Pressed, it sits lower and darker.
    juce::Path hex;

    for (int i = 0; i < 6; ++i)
    {
        const float a = pi / 6.0f + (float) i * pi / 3.0f;
        const juce::Point<float> p { c.x + r * std::sin(a), c.y - r * std::cos(a) };

        if (i == 0)
            hex.startNewSubPath(p);
        else
            hex.lineTo(p);
    }

    hex.closeSubPath();
    softShadow(g, hex, r * 0.55f, { (int) (r * 0.18f), (int) (r * 0.35f) }, 0.75f);

    for (int i = 0; i < 6; ++i)
    {
        const float a0 = pi / 6.0f + (float) i * pi / 3.0f;
        const float a1 = a0 + pi / 3.0f;
        juce::Path facet;
        facet.startNewSubPath(c);
        facet.lineTo({ c.x + r * std::sin(a0), c.y - r * std::cos(a0) });
        facet.lineTo({ c.x + r * std::sin(a1), c.y - r * std::cos(a1) });
        facet.closeSubPath();
        const float light = lit((a0 + a1) * 0.5f);
        const auto mid = juce::Point<float>(c.x + r * 0.9f * std::sin((a0 + a1) * 0.5f), c.y - r * 0.9f * std::cos((a0 + a1) * 0.5f));
        const auto base = juce::Colour(0xff3a3a40).interpolatedWith(juce::Colour(0xffdcdce2), light * light);
        g.setGradientFill(juce::ColourGradient(base.brighter(0.2f), mid.x, mid.y, base.darker(0.25f), c.x, c.y, false));
        g.fillPath(facet);

        // The nut's chamfered edge catches a thin line of light on the lit side.
        g.setColour(juce::Colours::white.withAlpha(0.45f * light * light));
        g.drawLine(c.x + r * 0.97f * std::sin(a0), c.y - r * 0.97f * std::cos(a0), c.x + r * 0.97f * std::sin(a1), c.y - r * 0.97f * std::cos(a1),
                   std::max(0.6f, r * 0.03f));
    }

    g.setColour(juce::Colours::black.withAlpha(0.6f));
    g.strokePath(hex, juce::PathStrokeType(r * 0.03f));

    // Knurled ring: fine radial ridges round a steel collar.
    const float ring = r * 0.74f;
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xffd0d0d6), c.x - ring, c.y - ring, juce::Colour(0xff3a3a42), c.x + ring, c.y + ring, false));
    g.fillEllipse(circle(c, ring));

    for (int i = 0; i < 48; ++i)
    {
        const float a = (float) i * 2.0f * pi / 48.0f;
        const juce::Point<float> d { std::sin(a), -std::cos(a) };
        g.setColour((i % 2 == 0 ? juce::Colours::black : juce::Colours::white).withAlpha(i % 2 == 0 ? 0.35f : 0.12f));
        g.drawLine(c.x + d.x * ring * 0.8f, c.y + d.y * ring * 0.8f, c.x + d.x * ring * 0.98f, c.y + d.y * ring * 0.98f, std::max(0.5f, r * 0.02f));
    }

    g.setColour(juce::Colours::black.withAlpha(0.55f));
    g.drawEllipse(circle(c, ring * 0.8f), r * 0.025f);

    // The plunger: its side wall, then the domed top.
    const float cap = r * (pressed ? 0.52f : 0.56f);
    const auto top = c.translated(0.0f, pressed ? r * 0.02f : -r * 0.03f);
    juce::Path plunger;
    plunger.addEllipse(circle(top, cap));
    softShadow(g, plunger, r * 0.22f, { 0, (int) (r * 0.08f) }, 0.65f);
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff5a5a62), top.x - cap, top.y, juce::Colour(0xff1a1a1e), top.x + cap, top.y, false));
    g.fillEllipse(circle(top.translated(0.0f, cap * 0.08f), cap));

    // The dome: shaded round from the light (top left), with the room reflected in it as a curved horizon.
    const float domeR = cap * 0.94f;
    const auto light = top.translated(-domeR * 0.32f, -domeR * 0.38f);
    juce::ColourGradient dome(juce::Colour(0xfffcfcff), light.x, light.y, juce::Colour(0xff4a4a52), light.x + domeR * 1.45f, light.y, true);
    dome.addColour(0.3, juce::Colour(0xffd6d6dc));
    dome.addColour(0.65, juce::Colour(0xff9a9aa2));
    g.setGradientFill(dome);
    g.fillEllipse(circle(top, domeR));

    {
        juce::Graphics::ScopedSaveState state(g);
        juce::Path clip;
        clip.addEllipse(circle(top, domeR));
        g.reduceClipRegion(clip);

        // The horizon bends with the dome; below it, the darker floor.
        juce::Path floor;
        floor.addEllipse(juce::Rectangle<float>(domeR * 3.2f, domeR * 2.2f).withCentre(top.translated(domeR * 0.15f, domeR * 1.55f)));
        g.setColour(juce::Colour(0xff2a2a30).withAlpha(0.45f));
        g.fillPath(floor);
        g.setColour(juce::Colours::white.withAlpha(0.35f));
        g.strokePath(floor, juce::PathStrokeType(std::max(0.6f, domeR * 0.05f)));
    }

    // A specular spot and a soft window reflection, top left.
    g.setColour(juce::Colours::white.withAlpha(0.9f));
    g.fillEllipse(circle(light.translated(-domeR * 0.02f, 0.0f), domeR * 0.14f));
    g.setColour(juce::Colours::white.withAlpha(0.25f));
    g.fillEllipse(juce::Rectangle<float>(domeR * 0.95f, domeR * 0.36f).withCentre(top.translated(-domeR * 0.1f, -domeR * 0.5f)));
    g.setColour(juce::Colours::black.withAlpha(pressed ? 0.12f : 0.0f));
    g.fillEllipse(circle(top, domeR));
    g.setColour(juce::Colours::black.withAlpha(0.55f));
    g.drawEllipse(circle(top, cap * 0.94f), r * 0.025f);
}

void drawJewelLed(juce::Graphics& g, juce::Point<float> c, float r, bool on, juce::Colour glow)
{
    if (on)
    {
        g.setGradientFill(juce::ColourGradient(glow.withAlpha(0.55f), c.x, c.y, glow.withAlpha(0.0f), c.x + r * 4.0f, c.y, true));
        g.fillEllipse(circle(c, r * 4.0f));
    }

    g.setGradientFill(juce::ColourGradient(juce::Colour(0xffe6e6ea), c.x - r, c.y - r, juce::Colour(0xff3a3a40), c.x + r, c.y + r, false));
    g.fillEllipse(circle(c, r));

    const float lens = r * 0.68f;

    if (on)
        g.setGradientFill(juce::ColourGradient(juce::Colours::white, c.x - lens * 0.2f, c.y - lens * 0.2f, glow, c.x + lens, c.y + lens, true));
    else
        g.setGradientFill(juce::ColourGradient(glow.darker(1.6f).withSaturation(0.4f), c.x - lens * 0.3f, c.y - lens * 0.3f,
                                               juce::Colour(0xff120a0e), c.x + lens, c.y + lens, true));

    g.fillEllipse(circle(c, lens));
    g.setColour(juce::Colours::white.withAlpha(on ? 0.8f : 0.35f));
    g.fillEllipse(circle(c.translated(-lens * 0.3f, -lens * 0.35f), lens * 0.25f));
}

//==============================================================================
void drawPedalIcon(juce::Graphics& g, juce::Rectangle<float> a, PedalIcon icon, juce::Colour ink, juce::Colour paint, juce::uint32 seed)
{
    juce::Random random((juce::int64) seed * 31 + 7);
    const float w = a.getWidth() * 0.075f; // brush width
    const auto stroke = [&](std::vector<juce::Point<float>> p, float scale = 1.0f, bool closed = false)
    { brush(g, p, w * scale, ink, paint, random, closed); };
    const auto unit = [&](float u, float v) { return juce::Point<float> { a.getX() + u * a.getWidth(), a.getY() + v * a.getHeight() }; };

    switch (icon)
    {
        case PedalIcon::catHead:
            stroke(line(a, { 0.2f, 0.5f }, { 0.24f, 0.08f }, 0.05f));
            stroke(line(a, { 0.24f, 0.1f }, { 0.44f, 0.3f }, -0.05f));
            stroke(line(a, { 0.8f, 0.5f }, { 0.76f, 0.08f }, -0.05f));
            stroke(line(a, { 0.76f, 0.1f }, { 0.56f, 0.3f }, 0.05f));
            stroke(arc(a, { 0.5f, 0.52f }, 0.33f, 0.36f, 0.95f * pi, 0.05f * pi)); // the face, under the ears
            stroke(line(a, { 0.33f, 0.5f }, { 0.43f, 0.55f }), 0.7f);
            stroke(line(a, { 0.67f, 0.5f }, { 0.57f, 0.55f }), 0.7f);
            break;

        case PedalIcon::claw:
            for (int k = 0; k < 3; ++k)
                stroke(line(a, { 0.36f + 0.2f * (float) k, 0.05f }, { 0.16f + 0.2f * (float) k, 0.95f }, 0.08f), 1.2f);
            break;

        case PedalIcon::paw:
            blob(g, unit(0.5f, 0.66f), a.getWidth() * 0.2f, a.getHeight() * 0.17f, ink, random);

            for (int k = 0; k < 4; ++k)
            {
                const float u = 0.2f + 0.2f * (float) k;
                const float v = k == 0 || k == 3 ? 0.38f : 0.22f;
                blob(g, unit(u, v), a.getWidth() * 0.075f, a.getHeight() * 0.1f, ink, random);
            }
            break;

        case PedalIcon::hairball:
            stroke(curve(a, 90, [](float t)
            {
                const float angle = t * 7.0f * pi;
                const float r = 0.1f + 0.33f * t;
                return juce::Point<float> { 0.5f + r * std::cos(angle) * (1.0f + 0.15f * std::sin(5.0f * angle)),
                                            0.5f + r * std::sin(angle) };
            }), 0.55f);
            break;

        case PedalIcon::pounce:
            stroke(arc(a, { 0.5f, 0.85f }, 0.38f, 0.65f, pi * 1.05f, pi * 1.95f));
            stroke(line(a, { 0.88f, 0.86f }, { 0.68f, 0.72f }), 0.8f);
            stroke(line(a, { 0.88f, 0.86f }, { 0.92f, 0.62f }), 0.8f);
            break;

        case PedalIcon::prowl:
            stroke(line(a, { 0.08f, 0.35f }, { 0.42f, 0.55f }, 0.06f));
            stroke(line(a, { 0.92f, 0.35f }, { 0.58f, 0.55f }, -0.06f));
            stroke(arc(a, { 0.5f, 0.5f }, 0.42f, 0.32f, 0.15f * pi, 0.85f * pi), 0.7f);
            break;

        case PedalIcon::hush:
            stroke(arc(a, { 0.5f, 0.35f }, 0.38f, 0.28f, 0.1f * pi, 0.9f * pi));

            for (int k = 0; k < 5; ++k)
            {
                const float angle = (0.2f + 0.15f * (float) k) * pi;
                const juce::Point<float> base { 0.5f + 0.38f * std::cos(angle), 0.35f + 0.28f * std::sin(angle) };
                stroke(line(a, base, base + juce::Point<float>(std::cos(angle), std::sin(angle)) * 0.18f), 0.5f);
            }
            break;

        case PedalIcon::mane:
            for (int k = 0; k < 3; ++k)
                stroke(curve(a, 40, [k](float t)
                {
                    return juce::Point<float> { 0.05f + 0.9f * t, 0.3f + 0.2f * (float) k + 0.12f * std::sin(t * 2.0f * pi + (float) k * 0.9f) };
                }), 0.8f);
            break;

        case PedalIcon::rosette:
            for (int k = 0; k < 6; ++k)
            {
                const float angle = (float) k * pi / 3.0f + 0.3f;
                blob(g, unit(0.5f + 0.33f * std::cos(angle), 0.5f + 0.33f * std::sin(angle)), a.getWidth() * 0.11f,
                     a.getHeight() * 0.075f, ink, random);
            }

            blob(g, unit(0.5f, 0.5f), a.getWidth() * 0.07f, a.getHeight() * 0.07f, ink, random);
            break;

        case PedalIcon::whiskers:
            for (int side = 0; side < 2; ++side)
                for (int k = 0; k < 3; ++k)
                {
                    const float s = side == 0 ? -1.0f : 1.0f;
                    stroke(line(a, { 0.5f + s * 0.08f, 0.45f + 0.05f * (float) k }, { 0.5f + s * 0.48f, 0.25f + 0.25f * (float) k },
                                0.05f * s), 0.55f);
                }
            break;

        case PedalIcon::tail:
            stroke(curve(a, 50, [](float t)
            {
                return juce::Point<float> { 0.25f + 0.5f * t + 0.18f * std::sin(t * 2.5f * pi), 0.92f - 0.85f * t };
            }), 1.1f);
            break;

        case PedalIcon::nine:
            stroke(arc(a, { 0.5f, 0.32f }, 0.24f, 0.24f, 0.0f, 2.0f * pi), 0.9f, true);
            stroke(line(a, { 0.73f, 0.36f }, { 0.4f, 0.95f }, -0.05f), 0.9f);
            break;

        case PedalIcon::echo:
            for (int k = 0; k < 3; ++k)
                stroke(arc(a, { 0.18f, 0.5f }, 0.22f + 0.24f * (float) k, 0.18f + 0.22f * (float) k, -0.38f * pi, 0.38f * pi),
                       1.0f - 0.15f * (float) k);
            break;

        case PedalIcon::tape:
            stroke(arc(a, { 0.28f, 0.42f }, 0.2f, 0.2f, 0.0f, 2.0f * pi), 0.8f, true);
            stroke(arc(a, { 0.72f, 0.42f }, 0.2f, 0.2f, 0.0f, 2.0f * pi), 0.8f, true);
            stroke(line(a, { 0.12f, 0.82f }, { 0.88f, 0.82f }), 0.7f);
            break;

        case PedalIcon::sun:
            stroke(arc(a, { 0.5f, 0.42f }, 0.26f, 0.26f, pi, 2.0f * pi), 1.0f);

            for (int k = 0; k < 3; ++k)
                stroke(line(a, { 0.12f + 0.12f * (float) k, 0.58f + 0.15f * (float) k }, { 0.88f - 0.12f * (float) k, 0.58f + 0.15f * (float) k }),
                       0.75f);
            break;

        case PedalIcon::stripes:
            for (int k = 0; k < 7; ++k)
            {
                const float h = 0.25f + 0.6f * (0.5f + 0.5f * std::sin((float) k * 1.3f + 0.4f));
                stroke(line(a, { 0.08f + 0.14f * (float) k, 0.95f }, { 0.08f + 0.14f * (float) k, 0.95f - h }), 0.9f);
            }
            break;

        case PedalIcon::litter:
            // A big cat and two kittens: the note and its octaves.
            for (int k = 0; k < 3; ++k)
            {
                const float size = k == 1 ? 0.42f : 0.26f;
                const float cx = k == 0 ? 0.17f : (k == 1 ? 0.5f : 0.83f);
                const float base = k == 1 ? 0.85f : 0.8f;
                stroke(arc(a, { cx, base - size * 0.45f }, size * 0.5f, size * 0.42f, 0.9f * pi, 0.1f * pi), k == 1 ? 0.9f : 0.6f);
                stroke(line(a, { cx - size * 0.45f, base - size * 0.45f }, { cx - size * 0.38f, base - size * 1.05f }), k == 1 ? 0.8f : 0.55f);
                stroke(line(a, { cx + size * 0.45f, base - size * 0.45f }, { cx + size * 0.38f, base - size * 1.05f }), k == 1 ? 0.8f : 0.55f);
            }
            break;

        case PedalIcon::yowl:
            // An open mouth with sound rising out of it.
            stroke(arc(a, { 0.3f, 0.6f }, 0.2f, 0.26f, 0.0f, 2.0f * pi), 0.9f, true);

            for (int k = 0; k < 3; ++k)
                stroke(arc(a, { 0.3f, 0.6f }, 0.34f + 0.16f * (float) k, 0.4f + 0.16f * (float) k, -0.35f * pi, 0.05f * pi), 0.8f - 0.12f * (float) k);
            break;

        case PedalIcon::copycat:
            // A cat and its copy: two heads, the second one fainter.
            for (int k = 0; k < 2; ++k)
            {
                const auto half = k == 0 ? a.withWidth(a.getWidth() * 0.5f) : a.withTrimmedLeft(a.getWidth() * 0.5f);
                const auto head = half.withSizeKeepingCentre(half.getWidth() * 0.9f, half.getWidth() * 0.9f);
                const float weight = k == 0 ? 0.75f : 0.5f;
                brush(g, line(head, { 0.2f, 0.5f }, { 0.24f, 0.1f }, 0.05f), w * weight, ink, paint, random, false);
                brush(g, line(head, { 0.24f, 0.12f }, { 0.44f, 0.3f }, -0.05f), w * weight, ink, paint, random, false);
                brush(g, line(head, { 0.8f, 0.5f }, { 0.76f, 0.1f }, -0.05f), w * weight, ink, paint, random, false);
                brush(g, line(head, { 0.76f, 0.12f }, { 0.56f, 0.3f }, 0.05f), w * weight, ink, paint, random, false);
                brush(g, arc(head, { 0.5f, 0.52f }, 0.33f, 0.36f, 0.95f * pi, 0.05f * pi), w * weight, ink, paint, random, false);
            }
            break;

        case PedalIcon::alley:
            // A doorway at the end of an alley, a moon above it, and two eyes in the dark.
            stroke(arc(a, { 0.5f, 0.55f }, 0.22f, 0.24f, pi, 2.0f * pi), 0.9f);
            stroke(line(a, { 0.28f, 0.55f }, { 0.28f, 0.95f }), 0.9f);
            stroke(line(a, { 0.72f, 0.55f }, { 0.72f, 0.95f }), 0.9f);
            stroke(arc(a, { 0.84f, 0.14f }, 0.1f, 0.1f, 0.6f * pi, 1.6f * pi), 0.6f);
            blob(g, unit(0.44f, 0.72f), a.getWidth() * 0.03f, a.getHeight() * 0.025f, ink, random);
            blob(g, unit(0.56f, 0.72f), a.getWidth() * 0.03f, a.getHeight() * 0.025f, ink, random);
            break;

        case PedalIcon::tiptoe:
            for (int k = 0; k < 3; ++k)
            {
                const auto c = unit(0.22f + 0.28f * (float) k, 0.8f - 0.3f * (float) k);
                blob(g, c, a.getWidth() * 0.08f, a.getHeight() * 0.07f, ink, random);

                for (int t = 0; t < 3; ++t)
                    blob(g, c + juce::Point<float>((-0.06f + 0.06f * (float) t) * a.getWidth(), -0.1f * a.getHeight()),
                         a.getWidth() * 0.025f, a.getHeight() * 0.03f, ink, random);
            }
            break;
    }
}

//==============================================================================
juce::Rectangle<float> pedalFace(juce::Rectangle<float> b)
{
    return b.withTrimmedLeft(b.getWidth() * 0.06f)
        .withTrimmedRight(b.getWidth() * 0.06f)
        .withTrimmedTop(b.getHeight() * 0.025f)
        .withTrimmedBottom(b.getHeight() * 0.14f); // room for the side wall and the shadow
}

namespace
{
/** The enclosure: cast shadow, side wall in the paint colour, painted and lit face, bevel. */
void drawEnclosure(juce::Graphics& g, juce::Rectangle<float> face, float depth, const PedalFinish& finish)
{
    const float fw = face.getWidth();
    const float corner = std::min(fw, face.getHeight()) * 0.04f;

    juce::Path enclosure;
    const auto body = face.withHeight(face.getHeight() + depth);
    enclosure.addRoundedRectangle(body, corner);
    layeredShadow(g, body, corner, { fw * 0.06f, fw * 0.1f }, fw * 0.12f, 1.0f);

    // The side wall in the pedal's own colour, in shade: lit along its top edge, darker towards the floor.
    juce::ColourGradient wall(finish.paint.darker(0.35f), face.getX(), face.getBottom(), finish.paint.darker(1.5f), face.getX(),
                              face.getBottom() + depth, false);
    wall.addColour(0.12, finish.paint.darker(0.6f));
    g.setGradientFill(wall);
    g.fillPath(enclosure);

    // The wall is curved: lighter on the left, where the light comes from.
    g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(0.1f), face.getX(), 0.0f, juce::Colours::black.withAlpha(0.15f),
                                           face.getRight(), 0.0f, false));
    g.fillPath(enclosure);

    juce::Path top;
    top.addRoundedRectangle(face, corner);
    {
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(top);
        const auto scale = g.getInternalContext().getPhysicalPixelScaleFactor();
        const auto surface = paintedSurface((int) std::ceil(face.getWidth() * scale), (int) std::ceil(face.getHeight() * scale),
                                            finish.paint, finish.wear, finish.seed);
        g.setOpacity(1.0f); // drawImage uses the current colour's opacity
        g.drawImage(surface, face, juce::RectanglePlacement::stretchToFit);

        // Light from the top left; darker towards the bottom right.
        g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(0.12f), face.getX(), face.getY(),
                                               juce::Colours::black.withAlpha(0.2f), face.getRight(), face.getBottom(), false));
        g.fillRect(face);

        // A soft diagonal sheen across the paint.
        juce::ColourGradient sheen(juce::Colours::white.withAlpha(0.0f), face.getX(), face.getY() + face.getHeight() * 0.1f,
                                   juce::Colours::white.withAlpha(0.0f), face.getRight(), face.getY() + face.getHeight() * 0.55f, false);
        sheen.addColour(0.42, juce::Colours::white.withAlpha(0.0f));
        sheen.addColour(0.5, juce::Colours::white.withAlpha(0.07f));
        sheen.addColour(0.58, juce::Colours::white.withAlpha(0.0f));
        g.setGradientFill(sheen);
        g.fillRect(face);
    }

    // The cast edge: a rounded band round the face, lit at the top left and in shade at the bottom right.
    {
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(top);
        const float band = fw * 0.03f;
        juce::ColourGradient edge(juce::Colours::white.withAlpha(0.3f), face.getX(), face.getY(), juce::Colours::black.withAlpha(0.4f), face.getRight(),
                                  face.getBottom(), false);
        edge.addColour(0.5, juce::Colours::white.withAlpha(0.02f));
        g.setGradientFill(edge);
        g.strokePath(top, juce::PathStrokeType(band));

        // Where the edge turns into the face: a soft dark line, so the face reads as slightly raised.
        g.setColour(juce::Colours::black.withAlpha(0.12f));
        g.drawRoundedRectangle(face.reduced(band * 0.5f), corner * 0.6f, fw * 0.004f);
    }

    // A thin bright line where the light glances off the top edge, and a dark outline.
    g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(0.55f), face.getX(), face.getY(), juce::Colours::white.withAlpha(0.0f),
                                           face.getX(), face.getY() + face.getHeight() * 0.25f, false));
    g.strokePath(top, juce::PathStrokeType(fw * 0.005f));
    g.setColour(juce::Colours::black.withAlpha(0.6f));
    g.drawRoundedRectangle(face.expanded(fw * 0.003f), corner, fw * 0.006f);

    // The side wall's top edge catches the light too.
    g.setColour(juce::Colours::white.withAlpha(0.12f));
    g.drawLine(face.getX() + corner, face.getBottom() + fw * 0.006f, face.getRight() - corner, face.getBottom() + fw * 0.006f, fw * 0.004f);
}

void drawLabel(juce::Graphics& g, const juce::String& text, juce::Rectangle<float> area, float height, juce::Colour ink,
               Weight weight = Weight::semibold)
{
    g.setColour(ink);
    g.setFont(font(height, weight, 0.14f));
    g.drawText(text.toUpperCase(), area, juce::Justification::centred);
}

/** A knob's printed name (above or below its scale). Returns where it was printed. */
juce::Rectangle<float> drawKnobLabel(juce::Graphics& g, juce::Point<float> centre, float radius, const PedalKnobInfo& knob, bool labelAbove, float fw,
                                     juce::Colour ink)
{
    const float labelHeight = fw * 0.06f;
    const float ring = radius / 0.735f;
    const auto label = juce::Rectangle<float>(centre.x - fw * 0.25f, labelAbove ? centre.y - ring - labelHeight * 1.05f : centre.y + ring + labelHeight * 0.05f,
                                              fw * 0.5f, labelHeight);
    drawLabel(g, knob.label, label, fw * 0.05f, ink);
    return label.withSizeKeepingCentre(fw * 0.04f * (float) knob.label.length(), labelHeight * 0.8f);
}

/** A toggle's printed name above it. */
void drawToggleLabels(juce::Graphics& g, juce::Point<float> centre, float size, const PedalToggleInfo& toggle, float fw, juce::Colour ink)
{
    drawLabel(g, toggle.label, juce::Rectangle<float>(fw * 0.3f, fw * 0.045f).withCentre(centre.translated(0.0f, -size * 2.35f)), fw * 0.036f, ink);
}

/** Where a display's printed name goes: just above its screen. */
juce::Rectangle<float> displayLabelArea(const PedalParts::Display& display, float labelScale)
{
    return juce::Rectangle<float>(labelScale * 0.4f, labelScale * 0.045f)
        .withCentre({ display.screen.getCentreX(), display.screen.getY() - labelScale * 0.042f });
}

/** A small black rubber push button with an arrow moulded into its cap. */
void drawStepButton(juce::Graphics& g, juce::Point<float> c, float radius, bool next)
{
    drawPushButton(g, c, radius);
    const float s = radius * 0.32f * (next ? 1.0f : -1.0f);
    juce::Path arrow;
    arrow.addTriangle(c.x + s, c.y, c.x - s * 0.6f, c.y - std::abs(s) * 0.9f, c.x - s * 0.6f, c.y + std::abs(s) * 0.9f);
    g.setColour(juce::Colours::black.withAlpha(0.6f));
    g.fillPath(arrow, juce::AffineTransform::translation(0.0f, radius * 0.06f));
    g.setColour(juce::Colours::white.withAlpha(0.3f));
    g.fillPath(arrow);
}

/** A choice on its small glass screen, glowing pink, with its two step buttons. */
void drawDisplayHardware(juce::Graphics& g, const PedalParts::Display& display, float buttonRadius, const PedalDisplayInfo& info)
{
    const auto screen = display.screen;
    drawGlassScreen(g, screen, screen.getHeight() * 0.14f, false);

    const auto inner = screen.reduced(screen.getHeight() * 0.22f, 0.0f);
    auto textFont = font(screen.getHeight() * 0.6f, Weight::bold, 0.06f);
    const float width = juce::GlyphArrangement::getStringWidth(textFont, info.text);

    if (width > inner.getWidth())
        textFont = textFont.withHeight(textFont.getHeight() * inner.getWidth() / width);

    g.setFont(textFont);
    drawScreenText(g, info.text, inner, juce::Justification::centred, juce::Colour(0xffff4fa6));

    drawStepButton(g, display.previous, buttonRadius, false);
    drawStepButton(g, display.next, buttonRadius, true);
}

void drawKnobWithLabel(juce::Graphics& g, juce::Point<float> centre, float radius, const PedalKnobInfo& knob, bool labelAbove, float fw,
                       juce::Colour ink)
{
    drawPedalKnob(g, centre, radius, knob.value);
    const float labelHeight = fw * 0.06f;
    const float ring = radius / 0.735f; // the knob's glowing scale reaches this far
    const auto label = juce::Rectangle<float>(centre.x - fw * 0.25f, labelAbove ? centre.y - ring - labelHeight * 1.05f
                                                                               : centre.y + ring + labelHeight * 0.05f,
                                              fw * 0.5f, labelHeight);
    drawLabel(g, knob.label, label, fw * 0.05f, ink);
}

void drawToggleWithLabels(juce::Graphics& g, juce::Point<float> centre, float size, const PedalToggleInfo& toggle, float fw, juce::Colour ink)
{
    drawToggleSwitch(g, centre, size, toggle.position, toggle.positions);
    drawToggleLabels(g, centre, size, toggle, fw, ink);
}

/** Where a pedal's toggles go, by knob count (unit coordinates of the face). */
std::vector<juce::Point<float>> togglePlaces(size_t knobs, size_t toggles)
{
    if (toggles == 0)
        return {};

    switch (knobs)
    {
        case 3: return toggles == 1 ? std::vector<juce::Point<float>> { { 0.5f, 0.16f } }
                                    : std::vector<juce::Point<float>> { { 0.42f, 0.16f }, { 0.58f, 0.16f } };
        case 4: return toggles == 1 ? std::vector<juce::Point<float>> { { 0.5f, 0.275f } }
                                    : std::vector<juce::Point<float>> { { 0.5f, 0.2f }, { 0.5f, 0.355f } };
        default: return toggles == 1 ? std::vector<juce::Point<float>> { { 0.5f, 0.37f } }
                                     : std::vector<juce::Point<float>> { { 0.36f, 0.37f }, { 0.64f, 0.37f } };
    }
}

juce::Rectangle<float> expressionFace(juce::Rectangle<float> bounds)
{
    return bounds.withTrimmedLeft(bounds.getWidth() * 0.04f)
        .withTrimmedRight(bounds.getWidth() * 0.06f)
        .withTrimmedTop(bounds.getHeight() * 0.025f)
        .withTrimmedBottom(bounds.getHeight() * 0.14f);
}

/**
    Wear on the print: small chips of the pedal's paint over the screen-printed areas only (labels, icon,
    name), so the print looks rubbed where feet and cables have been. Deterministic per pedal.
*/
void chipPrint(juce::Graphics& g, const std::vector<juce::Rectangle<float>>& areas, const PedalFinish& finish, float fw)
{
    juce::Random random((juce::int64) finish.seed * 31 + 7);
    const auto chip = finish.paint;

    for (const auto& area : areas)
    {
        const int count = (int) (area.getWidth() * area.getHeight() / (fw * fw) * 900.0f * (0.3f + finish.wear));

        for (int i = 0; i < count; ++i)
        {
            const float size = fw * (0.002f + 0.006f * random.nextFloat() * random.nextFloat());
            const juce::Point<float> at { area.getX() + random.nextFloat() * area.getWidth(), area.getY() + random.nextFloat() * area.getHeight() };
            g.setColour(chip.withAlpha(0.55f + 0.4f * random.nextFloat()));
            g.fillEllipse(at.x, at.y, size * (1.0f + random.nextFloat()), size);
        }
    }
}

/** A jack socket sticking out of the side of the enclosure: a chrome hex nut round a dark hole, seen from the front. */
void drawSideJack(juce::Graphics& g, juce::Rectangle<float> face, float y, bool right, float fw)
{
    const float w = fw * 0.045f, h = fw * 0.11f;
    const auto nut = juce::Rectangle<float>(w, h).withCentre({ right ? face.getRight() + w * 0.42f : face.getX() - w * 0.42f, y });
    g.setColour(juce::Colours::black.withAlpha(0.45f));
    g.fillRoundedRectangle(nut.translated(fw * 0.006f, fw * 0.012f), w * 0.25f);
    juce::ColourGradient chrome(juce::Colour(0xfff2f2f6), nut.getX(), nut.getY(), juce::Colour(0xff44444c), nut.getX(), nut.getBottom(), false);
    chrome.addColour(0.45, juce::Colour(0xffb4b4bc));
    chrome.addColour(0.55, juce::Colour(0xff6e6e76));
    g.setGradientFill(chrome);
    g.fillRoundedRectangle(nut, w * 0.25f);
    g.setColour(juce::Colours::black.withAlpha(0.35f));

    for (const float t : { 0.33f, 0.66f }) // the hex nut's flats
        g.fillRect(nut.getX(), nut.getY() + nut.getHeight() * t, nut.getWidth(), std::max(0.6f, fw * 0.003f));

    g.setColour(juce::Colours::white.withAlpha(0.5f));
    g.fillRect(nut.getX() + w * 0.15f, nut.getY() + h * 0.08f, w * 0.12f, h * 0.84f);
}

void drawStompbox(juce::Graphics& g, juce::Rectangle<float> bounds, const PedalLook& look)
{
    const auto parts = pedalParts(bounds, look);
    const auto face = parts.face;
    const float fw = face.getWidth();
    const auto& finish = look.finish;

    drawEnclosure(g, face, bounds.getHeight() * 0.075f, finish);

    // The jacks on the sides (input on the right, output on the left), after the enclosure's shadow.
    drawSideJack(g, face, face.getY() + face.getHeight() * 0.2f, true, fw);
    drawSideJack(g, face, face.getY() + face.getHeight() * 0.2f, false, fw);

    // The print: legends, labels, icon and name. Worn a little (chips) before the hardware goes on top.
    std::vector<juce::Rectangle<float>> printed;

    // The power jack on the top edge, with its legend.
    {
        const auto dc = juce::Rectangle<float>(fw * 0.09f, fw * 0.035f).withCentre({ face.getCentreX(), face.getY() + fw * 0.005f });
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff3a3a40), dc.getX(), dc.getY(), juce::Colour(0xff0a0a0c), dc.getX(), dc.getBottom(), false));
        g.fillRoundedRectangle(dc, dc.getHeight() * 0.3f);
        g.setColour(finish.ink.withAlpha(0.7f));
        g.setFont(font(fw * 0.028f, Weight::semibold, 0.14f));
        const auto legend = face.withHeight(fw * 0.06f).translated(0.0f, fw * 0.022f);
        g.drawText(juce::String::fromUTF8("\xe2\x96\xb2   9V DC   \xe2\x96\xbc"), legend, juce::Justification::centred);
        printed.push_back(legend.withSizeKeepingCentre(fw * 0.4f, legend.getHeight() * 0.6f));
    }

    for (size_t i = 0; i < parts.sliders.size(); ++i)
    {
        const auto label = juce::Rectangle<float>(parts.sliders[i].getWidth() * 3.2f, fw * 0.05f)
                               .withCentre({ parts.sliders[i].getCentreX(), parts.sliders[i].getBottom() + fw * 0.045f });
        drawLabel(g, look.sliders[i].label, label, fw * 0.03f, finish.ink);
        printed.push_back(label.withSizeKeepingCentre(label.getWidth() * 0.5f, label.getHeight()));
    }

    for (size_t i = 0; i < parts.knobs.size(); ++i)
        printed.push_back(drawKnobLabel(g, parts.knobs[i].centre, parts.knobs[i].radius, look.knobs[i], parts.knobs[i].labelAbove, fw, finish.ink));

    for (size_t i = 0; i < parts.toggles.size(); ++i)
        drawToggleLabels(g, parts.toggles[i], parts.toggleSize, look.toggles[i], fw, finish.ink);

    for (size_t i = 0; i < parts.displays.size(); ++i)
    {
        const auto label = displayLabelArea(parts.displays[i], fw);
        drawLabel(g, look.displays[i].label, label, fw * 0.036f, finish.ink);
        printed.push_back(label.withSizeKeepingCentre(fw * 0.03f * (float) look.displays[i].label.length(), label.getHeight() * 0.8f));
    }

    // The icon, screen-printed in the middle (or the names of the push buttons). A display takes the
    // top of that room, so the icon shrinks into what is left above the switch.
    if (parts.buttons.empty())
    {
        auto iconArea = juce::Rectangle<float>(fw * 0.4f, fw * 0.34f).withCentre({ face.getCentreX(), face.getY() + face.getHeight() * 0.6f });

        if (! parts.displays.empty())
        {
            const float top = parts.displays.back().screen.getBottom() + fw * 0.02f;
            const float bottom = parts.stomp.y - parts.stompRadius * 1.15f;
            const float height = std::max(fw * 0.08f, bottom - top);
            iconArea = juce::Rectangle<float>(height * 1.25f, height).withCentre({ face.getCentreX(), (top + bottom) * 0.5f });
        }

        drawPedalIcon(g, iconArea, look.icon, finish.ink, finish.paint, finish.seed);
        printed.push_back(iconArea);
    }

    for (size_t i = 0; i < parts.buttons.size(); ++i)
        drawLabel(g, look.buttons[i], juce::Rectangle<float>(fw * 0.26f, fw * 0.05f).withCentre(parts.buttons[i].translated(0.0f, -parts.buttonRadius * 1.75f)),
                  fw * 0.034f, finish.ink);

    const auto nameArea = juce::Rectangle<float>(face.getX(), face.getY() + face.getHeight() * 0.9f, fw, fw * 0.09f);
    drawLabel(g, look.name, nameArea, fw * 0.07f, finish.ink);
    printed.push_back(nameArea.withSizeKeepingCentre(fw * 0.6f, nameArea.getHeight() * 0.7f));
    chipPrint(g, printed, finish, fw);

    // The hardware on top.
    for (size_t i = 0; i < parts.sliders.size(); ++i)
        drawFader(g, parts.sliders[i], look.sliders[i].value, finish.ink);

    for (size_t i = 0; i < parts.knobs.size(); ++i)
        drawPedalKnob(g, parts.knobs[i].centre, parts.knobs[i].radius, look.knobs[i].value);

    for (size_t i = 0; i < parts.toggles.size(); ++i)
        drawToggleSwitch(g, parts.toggles[i], parts.toggleSize, look.toggles[i].position, look.toggles[i].positions);

    for (size_t i = 0; i < parts.buttons.size(); ++i)
        drawPushButton(g, parts.buttons[i], parts.buttonRadius);

    for (size_t i = 0; i < parts.displays.size(); ++i)
        drawDisplayHardware(g, parts.displays[i], parts.displayButtonRadius, look.displays[i]);

    // Stomp switch on its washer, and the LED.
    const auto stomp = parts.stomp;
    g.setGradientFill(juce::ColourGradient(juce::Colours::black.withAlpha(0.45f), stomp.x, stomp.y, juce::Colours::black.withAlpha(0.0f),
                                           stomp.x + fw * 0.2f, stomp.y, true));
    g.fillEllipse(circle(stomp.translated(fw * 0.01f, fw * 0.02f), fw * 0.2f));
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff8a8a92), stomp.x - parts.stompRadius, stomp.y - parts.stompRadius, juce::Colour(0xff26262c),
                                           stomp.x + parts.stompRadius, stomp.y + parts.stompRadius, false));
    g.fillEllipse(circle(stomp, parts.stompRadius * 1.07f)); // the washer under the nut
    drawStompSwitch(g, stomp, parts.stompRadius, look.on);
    drawJewelLed(g, stomp.translated(fw * 0.21f, 0.0f), fw * 0.032f, look.on, juce::Colour(0xffff2e93));
}

/**
    A treadle pedal: the rubber-covered rocker on the left, hinged at the heel,
    its controls, LED and switch in a column on the right. The treadle's
    shading and the shadow under its toe show where it is (heel or toe down).
*/
void drawExpression(juce::Graphics& g, juce::Rectangle<float> bounds, const PedalLook& look)
{
    const auto parts = pedalParts(bounds, look);
    const auto face = parts.face;
    const float fw = face.getWidth();
    const auto& finish = look.finish;
    drawEnclosure(g, face, bounds.getHeight() * 0.075f, finish);

    // Treadle: a metal frame around ribbed rubber.
    const float toeDown = juce::jlimit(0.0f, 1.0f, look.treadle);
    auto treadle = parts.treadle;
    treadle = treadle.withTrimmedTop(treadle.getHeight() * 0.035f * toeDown); // a raised toe looks a little longer
    const float r = fw * 0.04f;

    juce::Path frame;
    frame.addRoundedRectangle(treadle, r);
    softShadow(g, frame, fw * 0.08f, { (int) (fw * 0.02f), (int) (fw * (0.02f + 0.05f * (1.0f - toeDown))) }, 0.85f);

    g.setGradientFill(juce::ColourGradient(juce::Colour(0xffd6d6dc), treadle.getX(), treadle.getY(), juce::Colour(0xff3c3c42), treadle.getRight(),
                                           treadle.getBottom(), false));
    g.fillPath(frame);

    const auto rubber = treadle.reduced(fw * 0.028f);
    juce::Path pad;
    pad.addRoundedRectangle(rubber, r * 0.6f);
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff2a2a2f).brighter(0.25f * (1.0f - toeDown)), rubber.getX(), rubber.getY(),
                                           juce::Colour(0xff0d0d10), rubber.getX(), rubber.getBottom(), false));
    g.fillPath(pad);

    {
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(pad);
        const int ribs = 22;

        for (int i = 0; i < ribs; ++i)
        {
            const float y = rubber.getY() + rubber.getHeight() * ((float) i + 0.5f) / (float) ribs;
            g.setColour(juce::Colours::white.withAlpha(0.07f));
            g.fillRect(rubber.getX(), y - fw * 0.006f, rubber.getWidth(), fw * 0.004f);
            g.setColour(juce::Colours::black.withAlpha(0.5f));
            g.fillRect(rubber.getX(), y, rubber.getWidth(), fw * 0.006f);
        }

        drawPedalIcon(g, juce::Rectangle<float>(rubber.getWidth() * 0.55f, rubber.getWidth() * 0.45f)
                             .withCentre({ rubber.getCentreX(), rubber.getY() + rubber.getHeight() * 0.25f }),
                      look.icon, finish.ink.withAlpha(0.85f), juce::Colour(0xff111114), finish.seed);
    }

    g.setColour(juce::Colours::black.withAlpha(0.6f));
    g.drawRoundedRectangle(rubber, r * 0.6f, fw * 0.006f);

    const float labelScale = fw * 0.7f;

    for (size_t i = 0; i < parts.knobs.size(); ++i)
        drawKnobWithLabel(g, parts.knobs[i].centre, parts.knobs[i].radius, look.knobs[i], false, labelScale, finish.ink);

    for (size_t i = 0; i < parts.toggles.size(); ++i)
        drawToggleWithLabels(g, parts.toggles[i], parts.toggleSize, look.toggles[i], labelScale, finish.ink);

    for (size_t i = 0; i < parts.displays.size(); ++i)
    {
        drawLabel(g, look.displays[i].label, displayLabelArea(parts.displays[i], labelScale), labelScale * 0.036f, finish.ink);
        drawDisplayHardware(g, parts.displays[i], parts.displayButtonRadius, look.displays[i]);
    }

    drawStompSwitch(g, parts.stomp, parts.stompRadius, look.on);
    drawJewelLed(g, parts.stomp.translated(-fw * 0.12f, 0.0f), fw * 0.02f, look.on, juce::Colour(0xffff2e93));
    drawLabel(g, look.name, juce::Rectangle<float>(parts.stomp.x - fw * 0.18f, face.getY() + face.getHeight() * 0.9f, fw * 0.36f, fw * 0.07f),
              fw * 0.05f, finish.ink);
}
} // namespace

PedalParts pedalParts(juce::Rectangle<float> bounds, const PedalLook& look)
{
    PedalParts parts;

    if (look.form == PedalForm::expression)
    {
        const auto face = expressionFace(bounds);
        const float fw = face.getWidth(), fh = face.getHeight();
        parts.face = face;
        parts.treadle = { face.getX() + fw * 0.06f, face.getY() + fh * 0.05f, fw * 0.54f, fh * 0.9f };

        const float cx = face.getX() + fw * 0.8f;
        const float knobR = fw * 0.062f;
        const float labelScale = fw * 0.7f;
        float y = face.getY() + fh * 0.07f;

        for (size_t i = 0; i < look.knobs.size(); ++i)
        {
            parts.knobs.push_back({ { cx, y + knobR / 0.735f }, knobR, false });
            y += knobR / 0.735f * 2.0f + labelScale * 0.09f;
        }

        parts.toggleSize = fw * 0.024f;

        for (size_t i = 0; i < look.toggles.size(); ++i)
        {
            y += labelScale * 0.07f;
            parts.toggles.push_back({ cx, y + labelScale * 0.03f });
            y += labelScale * 0.16f;
        }

        // Displays: the name, the screen, and the two step buttons under it.
        parts.displayButtonRadius = fw * 0.026f;

        for (size_t i = 0; i < look.displays.size(); ++i)
        {
            y += labelScale * 0.075f;
            const auto screen = juce::Rectangle<float>(fw * 0.3f, fw * 0.066f).withPosition(cx - fw * 0.15f, y);
            const float buttons = screen.getBottom() + fw * 0.045f;
            parts.displays.push_back({ screen, { cx - fw * 0.07f, buttons }, { cx + fw * 0.07f, buttons } });
            y = buttons + fw * 0.05f;
        }

        parts.stomp = { cx, face.getY() + fh * 0.8f };
        parts.stompRadius = fw * 0.08f;
        return parts;
    }

    const auto face = pedalFace(bounds);
    const float fw = face.getWidth(), fh = face.getHeight();
    parts.face = face;
    const auto at = [&](juce::Point<float> unit) { return juce::Point<float> { face.getX() + unit.x * fw, face.getY() + unit.y * fh }; };

    if (! look.sliders.empty())
    {
        const auto row = juce::Rectangle<float>(face.getX() + fw * 0.07f, face.getY() + fh * 0.07f, fw * 0.86f, fh * 0.36f);
        const float step = row.getWidth() / (float) look.sliders.size();

        for (size_t i = 0; i < look.sliders.size(); ++i)
            parts.sliders.push_back(row.withX(row.getX() + step * (float) i).withWidth(step).withTrimmedBottom(fw * 0.07f).reduced(step * 0.32f, 0.0f));
    }
    else
    {
        const auto places = knobPlaces(std::min<size_t>(4, std::max<size_t>(1, look.knobs.size())));

        for (size_t i = 0; i < places.size() && i < look.knobs.size(); ++i)
            parts.knobs.push_back({ at(places[i].centre), places[i].radius * fw, places[i].labelAbove });
    }

    parts.toggleSize = fw * 0.035f;

    for (const auto& place : togglePlaces(std::min<size_t>(4, look.knobs.size()), std::min<size_t>(2, look.toggles.size())))
        parts.toggles.push_back(at(place));

    parts.stomp = { face.getCentreX(), face.getY() + fh * 0.8f };
    parts.stompRadius = fw * 0.12f;

    // Push buttons in a row where the icon goes.
    const float step = 0.26f;

    for (size_t i = 0; i < look.buttons.size(); ++i)
        parts.buttons.push_back(at({ 0.5f + step * ((float) i - (float) (look.buttons.size() - 1) * 0.5f), 0.615f }));

    parts.buttonRadius = fw * 0.055f;

    // A display where the icon goes: its screen in the middle, a step button on each side.
    parts.displayButtonRadius = fw * 0.042f;

    for (size_t i = 0; i < look.displays.size() && i < 1; ++i)
    {
        // Three knobs put one in the middle, with its name under it: the display goes a little lower.
        const float y = look.knobs.size() == 3 ? 0.585f : 0.555f;
        const auto screen = juce::Rectangle<float>(fw * 0.44f, fw * 0.1f).withCentre(at({ 0.5f, y }));
        const float offset = screen.getWidth() * 0.5f + fw * 0.085f;
        parts.displays.push_back({ screen, screen.getCentre().translated(-offset, 0.0f), screen.getCentre().translated(offset, 0.0f) });
    }

    return parts;
}

void drawPushButton(juce::Graphics& g, juce::Point<float> c, float radius)
{
    // Shadow, chrome bezel, black rubber cap with a soft top light.
    g.setColour(juce::Colours::black.withAlpha(0.45f));
    g.fillEllipse(circle(c.translated(radius * 0.08f, radius * 0.18f), radius * 1.12f));
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xfff2f2f6), c.x - radius, c.y - radius, juce::Colour(0xff4a4a52), c.x + radius, c.y + radius,
                                           false));
    g.fillEllipse(circle(c, radius));
    const float cap = radius * 0.76f;
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff3a383e), c.x, c.y - cap, juce::Colour(0xff0b0a0d), c.x, c.y + cap, false));
    g.fillEllipse(circle(c, cap));
    g.setColour(juce::Colours::white.withAlpha(0.12f));
    g.drawEllipse(circle(c.translated(0.0f, -cap * 0.08f), cap * 0.86f), radius * 0.06f);
}

void drawToggleSwitch(juce::Graphics& g, juce::Point<float> c, float size, int position, int positions)
{
    // A miniature toggle seen from above: a serrated lock washer, a chrome hex nut with each facet lit on
    // its own, the threaded bushing, and the bat lever (a tapered chrome cylinder with a rounded tip)
    // leaning up, straight at us (middle) or down, casting its shadow on the panel.
    const float lean = positions <= 1 ? 0.0f : (positions == 2 ? (position == 0 ? -1.0f : 1.0f) : (float) (position - 1));

    // Lock washer: dark steel with teeth round its edge.
    const float washer = size * 1.28f;
    g.setColour(juce::Colours::black.withAlpha(0.4f));
    g.fillEllipse(circle(c.translated(size * 0.12f, size * 0.22f), washer * 1.05f));
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff8c8c94), c.x - washer, c.y - washer, juce::Colour(0xff2a2a30), c.x + washer, c.y + washer, false));
    g.fillEllipse(circle(c, washer));
    g.setColour(juce::Colours::black.withAlpha(0.35f));

    for (int i = 0; i < 24; ++i)
    {
        const float a = (float) i * 2.0f * pi / 24.0f;
        const juce::Point<float> d { std::sin(a), -std::cos(a) };
        g.drawLine(c.x + d.x * washer * 0.84f, c.y + d.y * washer * 0.84f, c.x + d.x * washer, c.y + d.y * washer, std::max(0.5f, size * 0.05f));
    }

    // Hex nut: six facets, each lit by the angle it faces.
    for (int i = 0; i < 6; ++i)
    {
        const float a0 = (float) i * pi / 3.0f, a1 = a0 + pi / 3.0f;
        juce::Path facet;
        facet.startNewSubPath(c);
        facet.lineTo({ c.x + size * std::sin(a0), c.y - size * std::cos(a0) });
        facet.lineTo({ c.x + size * std::sin(a1), c.y - size * std::cos(a1) });
        facet.closeSubPath();
        const float light = lit((a0 + a1) * 0.5f);
        g.setColour(juce::Colour(0xff45454c).interpolatedWith(juce::Colour(0xffe6e6ec), light * light));
        g.fillPath(facet);
    }

    // The bushing: a round chrome boss with its thread showing as fine rings.
    const float boss = size * 0.62f;
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xfff0f0f4), c.x - boss, c.y - boss, juce::Colour(0xff4a4a52), c.x + boss, c.y + boss, false));
    g.fillEllipse(circle(c, boss));
    g.setColour(juce::Colours::black.withAlpha(0.3f));

    for (const float k : { 0.92f, 0.78f })
        g.drawEllipse(circle(c, boss * k), std::max(0.4f, size * 0.035f));

    g.setColour(juce::Colour(0xff151518));
    g.fillEllipse(circle(c, boss * 0.42f)); // the hole the lever comes out of

    // The lever: from the bushing to its tip (foreshortened when it points straight at us).
    const float length = size * (std::abs(lean) > 0.5f ? 2.0f : 0.35f) * (lean < 0.0f ? -1.0f : 1.0f);
    const juce::Point<float> tip { c.x + size * 0.18f * std::abs(lean), c.y + length };
    const float baseHalf = size * 0.17f, tipHalf = size * 0.3f;

    // Its shadow on the panel, falling down and to the right.
    {
        juce::Path shadow;
        const auto offset = juce::Point<float>(size * 0.35f, size * 0.55f);
        shadow.startNewSubPath(c.translated(-baseHalf, 0.0f) + offset);
        shadow.lineTo(c.translated(baseHalf, 0.0f) + offset);
        shadow.lineTo(tip.translated(tipHalf, 0.0f) + offset);
        shadow.lineTo(tip.translated(-tipHalf, 0.0f) + offset);
        shadow.closeSubPath();
        softShadow(g, shadow, size * 0.5f, { 0, 0 }, 0.45f);
    }

    if (std::abs(lean) > 0.5f)
    {
        juce::Path lever;
        lever.startNewSubPath(c.translated(-baseHalf, 0.0f));
        lever.lineTo(c.translated(baseHalf, 0.0f));
        lever.lineTo(tip.translated(tipHalf, 0.0f));
        lever.lineTo(tip.translated(-tipHalf, 0.0f));
        lever.closeSubPath();

        // Cylindrical chrome: dark edges, a bright line left of centre, a softer reflection on the right.
        juce::ColourGradient chrome(juce::Colour(0xff2e2e34), c.x - tipHalf, c.y, juce::Colour(0xff2a2a30), c.x + tipHalf + size * 0.18f, c.y, false);
        chrome.addColour(0.28, juce::Colour(0xfff8f8fb));
        chrome.addColour(0.45, juce::Colour(0xffa4a4ac));
        chrome.addColour(0.72, juce::Colour(0xffd0d0d6));
        g.setGradientFill(chrome);
        g.fillPath(lever);
        g.setColour(juce::Colours::black.withAlpha(0.4f));
        g.strokePath(lever, juce::PathStrokeType(std::max(0.5f, size * 0.04f)));
    }

    // The rounded tip: a chrome ball end, lit from the top left.
    const float ball = tipHalf * 1.1f;
    g.setGradientFill(juce::ColourGradient(juce::Colours::white, tip.x - ball * 0.4f, tip.y - ball * 0.45f, juce::Colour(0xff3a3a42), tip.x + ball * 0.7f,
                                           tip.y + ball * 0.8f, true));
    g.fillEllipse(circle(tip, ball));
    g.setColour(juce::Colours::white.withAlpha(0.85f));
    g.fillEllipse(circle(tip.translated(-ball * 0.32f, -ball * 0.35f), ball * 0.22f));
    g.setColour(juce::Colours::black.withAlpha(0.45f));
    g.drawEllipse(circle(tip, ball), std::max(0.5f, size * 0.04f));
}

void drawFader(juce::Graphics& g, juce::Rectangle<float> slot, float value, juce::Colour ink)
{
    const float w = slot.getWidth();
    const auto groove = slot.withSizeKeepingCentre(w * 0.28f, slot.getHeight());
    g.setColour(juce::Colour(0xff0b0b0d));
    g.fillRoundedRectangle(groove, groove.getWidth() * 0.5f);
    g.setColour(juce::Colours::white.withAlpha(0.15f));
    g.drawRoundedRectangle(groove.translated(0.0f, 1.0f), groove.getWidth() * 0.5f, 1.0f);

    // Centre (0 dB) mark.
    g.setColour(ink.withAlpha(0.7f));
    g.fillRect(slot.getX() - w * 0.1f, slot.getCentreY() - 0.5f, w * 1.2f, 1.0f);

    const float capH = w * 0.55f;
    const float y = slot.getBottom() - capH * 0.5f - juce::jlimit(0.0f, 1.0f, value) * (slot.getHeight() - capH);
    const auto cap = juce::Rectangle<float>(w * 1.15f, capH).withCentre({ slot.getCentreX(), y });
    juce::Path capPath;
    capPath.addRoundedRectangle(cap, w * 0.12f);
    softShadow(g, capPath, w * 0.4f, { (int) (w * 0.1f), (int) (w * 0.25f) }, 0.7f);
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff3a3a40), cap.getX(), cap.getY(), juce::Colour(0xff0d0d10), cap.getX(), cap.getBottom(), false));
    g.fillPath(capPath);
    g.setColour(juce::Colour(0xfff4f4f4));
    g.fillRect(cap.getX() + w * 0.12f, cap.getCentreY() - w * 0.035f, cap.getWidth() - w * 0.24f, w * 0.07f);
}

void drawPedal(juce::Graphics& g, juce::Rectangle<float> bounds, const PedalLook& look)
{
    if (look.form == PedalForm::expression)
        drawExpression(g, bounds, look);
    else
        drawStompbox(g, bounds, look);
}

} // namespace dsg::ui
