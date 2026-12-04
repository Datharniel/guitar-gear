#include "ui/Rendered.h"

#include <array>
#include <cmath>
#include <map>
#include <numbers>
#include <vector>

namespace dsg::ui
{

namespace
{
constexpr float pi = std::numbers::pi_v<float>;
constexpr float twoPi = 2.0f * pi;

//==============================================================================
// Small maths for the tracer

struct Vec
{
    float x, y, z;
};

float dot(Vec a, Vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

Vec normalised(Vec v)
{
    const float k = 1.0f / std::sqrt(std::max(1.0e-12f, dot(v, v)));
    return { v.x * k, v.y * k, v.z * k };
}

struct Rgb
{
    float r, g, b;
};

Rgb operator*(Rgb c, float k) { return { c.r * k, c.g * k, c.b * k }; }
Rgb operator+(Rgb a, float k) { return { a.r + k, a.g + k, a.b + k }; }
Rgb mix(Rgb a, Rgb b, float t) { return { a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t }; }
Rgb rgbOf(juce::Colour c) { return { c.getFloatRed(), c.getFloatGreen(), c.getFloatBlue() }; }

float saturate(float v) { return juce::jlimit(0.0f, 1.0f, v); }

/** 0 at `from`, 1 at `to` (either order), eased. */
float smooth(float from, float to, float v)
{
    const float t = saturate((v - from) / (to - from));
    return t * t * (3.0f - 2.0f * t);
}

float square(float v) { return v * v; }

//==============================================================================
// The scene. World space: x right, y down the panel (towards us), z up off the panel. We look from the
// front and a little from above, as the pedals are drawn: a point at height z shows `viewSlope * z`
// further up the screen. The lamp is above, to the left and behind.

constexpr float viewSlope = 0.34f;
const Vec viewDir = normalised({ 0.0f, viewSlope, 1.0f }); // from the part to the eye
const Vec keyLight = normalised({ -0.50f, -0.64f, 0.62f });
const Vec fillLight = normalised({ 0.6f, 0.55f, 0.45f });  // the room, from the other side
const Vec halfVector = normalised({ keyLight.x + viewDir.x, keyLight.y + viewDir.y, keyLight.z + viewDir.z });
const float shadowX = -keyLight.x / keyLight.z;            // where the shadow of a point lands, per unit of height
const float shadowY = -keyLight.y / keyLight.z;
const float lightFlat = std::sqrt(1.0f - keyLight.z * keyLight.z);
const float lightAzimuth = std::atan2(keyLight.x, -keyLight.y); // 0 = up the panel, clockwise

/** How soft a shadow's edge is, `rise` above the surface it falls on: sharp at the foot, wide far away. */
float softness(float rise)
{
    return std::min(0.34f, 0.012f + 0.2f * rise);
}

/**
    What polished metal with normal `n` shows: the room reflected in it. Looking
    up, the ceiling; lower, the walls (bright on the lamp's side, dark opposite);
    under the horizon, the panel it stands on (lit, but darker than the room);
    and the lamp itself, a soft box with a hot middle. 0 (black) to about 1.7.
*/
float chrome(Vec n)
{
    const float facing = dot(n, viewDir);
    const Vec r { 2.0f * facing * n.x - viewDir.x, 2.0f * facing * n.y - viewDir.y, 2.0f * facing * n.z - viewDir.z };
    const float flat = std::sqrt(r.x * r.x + r.y * r.y);
    const float side = flat > 1.0e-5f ? (r.x * keyLight.x + r.y * keyLight.y) / (flat * lightFlat) : 0.0f; // 1 = the lamp's side
    const float lamp = dot(r, keyLight);

    const float ceiling = 0.6f + 0.18f * side * flat;
    const float walls = 0.4f + 0.36f * side;
    const float panel = 0.2f + 0.14f * side;

    float b = panel + (walls - panel) * smooth(-0.1f, 0.05f, r.z);
    b += (ceiling - b) * smooth(0.3f, 0.72f, r.z);
    return b + 0.28f * smooth(0.5f, 0.95f, lamp) + 0.8f * smooth(0.955f, 0.992f, lamp);
}

/** Metal turned on a lathe, flat on: two bright fans along the light, two fainter ones from the room. */
float spunMetal(float angle)
{
    const float a = angle - lightAzimuth;
    const float fans = std::exp(-6.0f * square(std::sin(a))) * (0.84f + 0.16f * std::cos(a));
    const float room = std::exp(-11.0f * square(std::sin(a - 1.25f)));
    return 0.24f + 0.68f * fans + 0.2f * room;
}

/** A metal's colour for a brightness: deep shade, the metal's own tone, then towards white. */
struct MetalRamp
{
    Rgb deep, mid, bright;

    Rgb at(float b) const
    {
        b = std::max(0.0f, b);
        return b < 0.5f ? mix(deep, mid, b * 2.0f) : mix(mid, bright, std::min(1.0f, (b - 0.5f) * 1.6f));
    }
};

const MetalRamp steel { { 0.07f, 0.07f, 0.085f }, { 0.5f, 0.5f, 0.54f }, { 0.985f, 0.985f, 1.0f } };

/** A cheap, repeatable noise value in -1..1 for a pixel. */
float grain(int x, int y)
{
    auto h = (juce::uint32) x * 374761393u + (juce::uint32) y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float) ((h ^ (h >> 16)) & 0xffffu) / 32767.5f - 1.0f;
}

/** Random brightness per turned ring (two values per pixel of radius), a little smoothed. */
std::vector<float> turnedRings(float radiusPx, juce::int64 seed)
{
    std::vector<float> rings((size_t) std::max(4, (int) std::ceil(radiusPx * 2.0f) + 4));
    juce::Random random(seed);

    for (auto& ring : rings)
        ring = random.nextFloat() * 2.0f - 1.0f;

    for (size_t i = 0; i + 1 < rings.size(); ++i)
        rings[i] = 0.65f * rings[i] + 0.35f * rings[i + 1];

    return rings;
}

float ringAt(const std::vector<float>& rings, float radiusPx)
{
    const float at = juce::jlimit(0.0f, (float) rings.size() - 1.001f, radiusPx * 2.0f);
    const auto i = (size_t) at;
    const float t = at - (float) i;
    return rings[i] * (1.0f - t) + rings[i + 1] * t;
}

float hexDistance(float x, float y)
{
    // Flats at the top and bottom; 0.866 on the outline of a hexagon of circumradius 1.
    return std::max(std::abs(y), std::max(std::abs(0.8660254f * x + 0.5f * y), std::abs(0.8660254f * x - 0.5f * y)));
}

/** A quarter-round: 0 at u = 0, 1 at u = 1, leaving level (for edges rounded over). */
float rounded(float u)
{
    u = saturate(u);
    return 1.0f - std::sqrt(std::max(0.0f, 1.0f - u * u));
}

//==============================================================================
// The tracer
//
// A solid is described by its horizontal sections: `section(x, y, z, detail)` is the distance from
// (x, y) to the solid's outline at height z, negative inside (`detail` off leaves out fine relief, for
// shadows). From that the tracer finds what each pixel sees, the surface's slope there (the gradient of
// the same function), the lamp's soft shadow on the part and on the panel around it, and how enclosed
// the spot is; the solid's own `shade` then gives the colour.

struct Rendered
{
    juce::Image image;
    float originX = 0.0f, originY = 0.0f; // the pixel the part stands on
};

struct Sample
{
    Rgb colour;  // not premultiplied
    float cover; // the part's own coverage, 0 or 1
    float shade; // black shadow on the panel around it, 0..1
};

/** How much of the lamp a point sees past the solid above it: 0 in full shadow. */
template <typename Solid>
float visibility(const Solid& solid, Vec p)
{
    const float span = solid.top() - p.z;

    if (span <= 0.006f)
        return 1.0f;

    const int steps = solid.shadowSteps();
    float shadow = 0.0f;

    for (int i = 0; i < steps; ++i)
    {
        const float t = ((float) i + 0.5f) / (float) steps;
        const float rise = 0.004f + (span - 0.004f) * t * (0.35f + 0.65f * t); // closer together near the point
        const float blur = softness(rise);
        const float s = solid.section(p.x - rise * shadowX, p.y - rise * shadowY, p.z + rise, false);

        if (s < blur)
            shadow = std::max(shadow, smooth(blur, -blur, s));
    }

    return 1.0f - shadow;
}

template <typename Solid>
Sample trace(const Solid& solid, float x, float y, float eps, int px, int py)
{
    const float top = solid.top();
    const float bound = solid.bound();
    float z = -1.0f;

    // What the eye sees first, coming down its line of sight from the solid's top.
    if (std::abs(x) <= bound && y <= bound && y + viewSlope * top >= -bound)
    {
        const auto inside = [&](float at) { return solid.section(x, y + viewSlope * at, at, true) < 0.0f; };
        const int steps = solid.marchSteps();
        float above = top;

        for (int i = 0; i <= steps; ++i)
        {
            const float at = i == 0 ? top - 1.0e-4f : top * (1.0f - (float) i / (float) steps);

            if (inside(at))
            {
                float low = at, high = above;

                for (int k = 0; k < 7; ++k)
                {
                    const float mid = 0.5f * (low + high);
                    (inside(mid) ? low : high) = mid;
                }

                z = 0.5f * (low + high);
                break;
            }

            above = at;
        }
    }

    if (z < 0.0f)
    {
        // The panel: the part's cast shadow, and the darker ring where it meets the panel.
        const float light = visibility(solid, { x, y, 0.0f });
        const float contact = smooth(0.16f, 0.0f, solid.section(x, y, 0.012f, false));
        return { {}, 0.0f, 1.0f - (1.0f - 0.5f * contact) * (0.38f + 0.62f * light) };
    }

    const Vec p { x, y + viewSlope * z, z };
    const auto s = [&](float dx, float dy, float dz) { return solid.section(p.x + dx, p.y + dy, std::max(0.0f, p.z + dz), true); };
    const Vec n = normalised({ s(eps, 0.0f, 0.0f) - s(-eps, 0.0f, 0.0f), s(0.0f, eps, 0.0f) - s(0.0f, -eps, 0.0f), s(0.0f, 0.0f, eps) - s(0.0f, 0.0f, -eps) });
    const float light = dot(n, keyLight) > 0.0f ? visibility(solid, p) : 0.0f;

    // How open the spot is: less when another part of the solid stands just in front of the surface,
    // and at the foot of a wall, next to the panel.
    constexpr float reach = 0.07f;
    const float open = smooth(0.0f, reach, solid.section(p.x + n.x * reach, p.y + n.y * reach, p.z + n.z * reach, false));
    const float occlusion = (0.5f + 0.5f * open) * (1.0f - 0.4f * (1.0f - std::max(0.0f, n.z)) * smooth(0.16f, 0.0f, p.z));

    return { solid.shade(p, n, light, occlusion, px, py), 1.0f, 0.0f };
}

template <typename Solid>
Rendered render(const Solid& solid, float unitPx, float shadowStrength)
{
    // Room for the part (its top shows higher up the screen) and for its shadow, down and to the right.
    const float top = solid.top(), bound = solid.bound();
    const float blur = softness(top);
    const int originX = (int) std::ceil((bound + 0.2f) * unitPx) + 1;
    const int originY = (int) std::ceil((bound + viewSlope * top + 0.04f) * unitPx) + 1;
    const int width = originX + (int) std::ceil((bound + shadowX * top + blur) * unitPx) + 1;
    const int height = originY + (int) std::ceil((bound + shadowY * top + blur) * unitPx) + 1;

    // Sample positions inside a pixel: four on a rotated grid, eight for small parts.
    static constexpr std::array<juce::Point<float>, 4> four { { { 0.375f, 0.125f }, { 0.875f, 0.375f }, { 0.125f, 0.625f }, { 0.625f, 0.875f } } };
    static constexpr std::array<juce::Point<float>, 8> eight { { { 0.5625f, 0.3125f }, { 0.4375f, 0.6875f }, { 0.8125f, 0.5625f }, { 0.3125f, 0.1875f },
                                                                 { 0.1875f, 0.8125f }, { 0.0625f, 0.4375f }, { 0.6875f, 0.9375f }, { 0.9375f, 0.0625f } } };
    const bool fine = unitPx < 15.0f;
    const auto* offsets = fine ? eight.data() : four.data();
    const int count = fine ? 8 : 4;
    const float weight = 1.0f / (float) count;
    const float unit = 1.0f / unitPx;
    const float eps = std::max(0.003f, 0.2f * unit);

    Rendered result { juce::Image(juce::Image::ARGB, width, height, true), (float) originX, (float) originY };
    juce::Image::BitmapData pixels(result.image, juce::Image::BitmapData::writeOnly);

    for (int py = 0; py < height; ++py)
    {
        for (int px = 0; px < width; ++px)
        {
            float r = 0.0f, g = 0.0f, b = 0.0f, a = 0.0f;

            for (int i = 0; i < count; ++i)
            {
                const Sample sample = trace(solid, ((float) (px - originX) + offsets[i].x) * unit, ((float) (py - originY) + offsets[i].y) * unit, eps, px, py);
                r += saturate(sample.colour.r) * sample.cover;
                g += saturate(sample.colour.g) * sample.cover;
                b += saturate(sample.colour.b) * sample.cover;
                a += sample.cover + saturate(sample.shade * shadowStrength) * (1.0f - sample.cover);
            }

            if (a > 0.0f)
                ((juce::PixelARGB*) pixels.getPixelPointer(px, py))
                    ->setARGB((juce::uint8) juce::roundToInt(a * weight * 255.0f), (juce::uint8) juce::roundToInt(r * weight * 255.0f),
                              (juce::uint8) juce::roundToInt(g * weight * 255.0f), (juce::uint8) juce::roundToInt(b * weight * 255.0f));
        }
    }

    return result;
}

//==============================================================================
// The knob (all sizes in radii of its base)

struct KnobSolid
{
    static constexpr float height = 0.53f;     // the plastic top
    static constexpr float capHeight = 0.065f; // the metal cap stands this far above it
    static constexpr float lip = 0.045f;       // the thin base the skirt stands on
    static constexpr float wallFoot = 0.95f, wallHead = 0.875f, shoulder = 0.05f;
    static constexpr float capRadius = 0.56f, capFace = 0.505f, gap = 0.59f, fluteDepth = 0.028f;

    int flutes = 44;
    float turn = 0.0f;
    Rgb body {};
    MetalRamp metal {};
    bool dark = true;
    std::vector<float> rings;
    float unitPx = 1.0f;

    float top() const { return height + capHeight; }
    float bound() const { return 1.0f; }
    int marchSteps() const { return 30; }
    int shadowSteps() const { return 16; }

    float ridgeAt(float x, float y) const { return 0.5f + 0.5f * std::cos((float) flutes * (std::atan2(x, -y) - turn)); }

    float section(float x, float y, float z, bool detail) const
    {
        const float rho = std::sqrt(x * x + y * y);

        if (z > height + capHeight)
            return rho + 1.0f;

        if (z > height)
        {
            // The cap: a short wall, then its chamfer.
            const float t = (z - height) / capHeight;
            return rho - (t < 0.4f ? capRadius : capRadius - (capRadius - capFace) * (t - 0.4f) / 0.6f);
        }

        if (z < lip)
            return rho - (1.0f - lip * 0.5f * rounded((z - lip * 0.5f) / (lip * 0.5f)));

        // The skirt: tapering a little, rounded over into the top, with flutes all the way up.
        float radius = wallFoot + (wallHead - wallFoot) * (z - lip) / (height - lip) - shoulder * rounded((z - (height - shoulder)) / shoulder);

        if (! detail)
            return rho - (radius - fluteDepth * 0.4f);

        if (std::abs(rho - radius) < 0.09f)
        {
            const float groove = 1.0f - ridgeAt(x, y);
            radius -= fluteDepth * groove * (0.3f + 0.7f * groove); // broad ribs, narrower grooves
        }

        return rho - radius;
    }

    Rgb shade(Vec p, Vec n, float light, float occlusion, int px, int py) const
    {
        const float rho = std::sqrt(p.x * p.x + p.y * p.y);

        if (p.z > height + 0.004f)
        {
            if (n.z < 0.985f)
                return metal.at(chrome(n) * 0.95f); // the cap's wall and chamfer

            // The spun face: fans of light across the turned rings, a turning point in the middle.
            const float centre = smooth(0.0f, 0.1f, rho / capFace);
            float face = 0.55f + (spunMetal(std::atan2(p.x, -p.y)) - 0.55f) * centre;
            face *= 1.0f + 0.09f * ringAt(rings, rho * unitPx);
            face *= 1.0f - 0.35f * smooth(0.05f, 0.015f, rho / capFace);
            return metal.at(face);
        }

        if (p.z > height - 0.004f && rho < gap)
            return dark ? Rgb { 0.015f, 0.015f, 0.02f } : Rgb { 0.3f, 0.27f, 0.29f }; // the gap round the cap

        // Satin plastic.
        float grooves = 1.0f;

        if (p.z > lip && n.z < 0.9f)
        {
            const float groove = 1.0f - ridgeAt(p.x, p.y);
            grooves = 1.0f - (dark ? 0.5f : 0.22f) * groove * groove; // the ribs shade the grooves
        }

        // The cap's shadow and the dark line where it meets the plastic.
        const float underCap = p.z > height - 0.004f ? 1.0f - 0.35f * smooth(gap + 0.05f, gap, rho) : 1.0f;
        const float enclosed = occlusion * grooves * underCap;
        const float key = std::max(0.0f, dot(n, keyLight)) * light;
        const float fill = std::max(0.0f, dot(n, fillLight));
        const float gloss = std::max(0.0f, dot(n, halfVector));
        const float gloss8 = square(square(square(gloss)));
        const float gloss48 = square(square(gloss8)) * square(gloss8) * gloss8;
        const Rgb albedo = body + 0.012f * grain(px, py);

        if (dark)
            return albedo * ((0.4f + 0.34f * fill) * enclosed + 1.4f * key) + (0.6f * gloss48 + 0.09f * gloss8) * light * enclosed;

        return albedo * ((0.72f + 0.04f * fill) * enclosed + 0.42f * key) + 0.25f * gloss48 * light;
    }
};

//==============================================================================
// The footswitch (sizes in radii of the nut, corner to corner)

struct FootswitchSolid
{
    static constexpr float washer = 0.035f, washerRadius = 1.03f;
    static constexpr float nutTop = 0.27f, flat = 0.8660254f;
    static constexpr float collarTop = 0.37f, collarRadius = 0.74f;
    static constexpr float bushingTop = 0.45f, bushingRadius = 0.61f;
    static constexpr float plungerRadius = 0.5f, dome = 0.2f;

    float plungerTop = 0.94f;
    int knurls = 40;
    float ridges = 1.0f; // 0 when the knurling would be finer than the pixels
    std::vector<float> rings;
    float unitPx = 1.0f;

    float top() const { return plungerTop; }
    float bound() const { return washerRadius; }
    int marchSteps() const { return 36; }
    int shadowSteps() const { return 20; }

    float section(float x, float y, float z, bool detail) const
    {
        const float rho = std::sqrt(x * x + y * y);

        if (z > plungerTop)
            return rho + 1.0f;

        if (z > bushingTop)
            return rho - plungerRadius * std::sqrt(std::max(0.0f, 1.0f - square(saturate((z - (plungerTop - dome)) / dome)))); // a domed cylinder

        if (z > collarTop)
            return rho - (bushingRadius - 0.02f * rounded((z - (bushingTop - 0.02f)) / 0.02f));

        if (z > nutTop)
        {
            float radius = collarRadius - 0.035f * rounded((z - (collarTop - 0.035f)) / 0.035f);

            if (detail && std::abs(rho - radius) < 0.06f)
                radius -= ridges * 0.011f * (1.0f - std::cos((float) knurls * std::atan2(x, -y)));

            return rho - radius;
        }

        if (z > washer)
        {
            // The nut: six flats, its corners turned off, more so towards its top and bottom faces.
            const float chamfer = std::max(saturate((z - (nutTop - 0.055f)) / 0.055f), saturate(((washer + 0.03f) - z) / 0.03f) * 0.5f);
            return std::max(hexDistance(x, y) - flat, rho - (0.985f - 0.075f * chamfer));
        }

        return rho - washerRadius;
    }

    Rgb shade(Vec p, Vec n, float light, float occlusion, int, int) const
    {
        const float rho = std::sqrt(p.x * p.x + p.y * p.y);
        const float lit = 0.42f + 0.58f * light;

        if (p.z > bushingTop + 0.004f)
            return steel.at(chrome(n) * (0.55f + 0.45f * occlusion)); // the plunger: polished

        if (p.z > collarTop + 0.004f)
            return steel.at(chrome(n) * 0.55f * occlusion * lit);

        if (p.z > nutTop + 0.004f)
        {
            const float tooth = 0.5f + 0.5f * std::cos((float) knurls * std::atan2(p.x, -p.y));
            return steel.at(chrome(n) * (1.0f - ridges * 0.3f * (1.0f - tooth)) * (0.45f + 0.55f * occlusion) * (0.6f + 0.4f * lit));
        }

        if (p.z > washer + 0.004f)
        {
            if (n.z < 0.97f)
                return steel.at(chrome(n) * (0.5f + 0.5f * occlusion)); // the flats and chamfers, each lit by the way it faces

            // The nut's top face, turned on a lathe; the collar and the plunger shade it.
            float face = 0.34f + 0.52f * spunMetal(std::atan2(p.x, -p.y));
            face *= 1.0f + 0.08f * ringAt(rings, rho * unitPx);
            return steel.at(face * lit * (0.45f + 0.55f * occlusion));
        }

        return steel.at((n.z < 0.9f ? 0.7f * chrome(n) : 0.46f) * lit * (0.5f + 0.5f * occlusion)); // the washer: dull steel
    }
};

//==============================================================================
// The rubber push button (sizes in radii of its bezel)

struct PushButtonSolid
{
    static constexpr float base = 0.03f, bezelTop = 0.17f, bezelInner = 0.76f, capRadius = 0.7f, capEdge = 0.1f;

    float capTop = 0.38f;

    float top() const { return capTop; }
    float bound() const { return 1.0f; }
    int marchSteps() const { return 24; }
    int shadowSteps() const { return 14; }

    float section(float x, float y, float z, bool) const
    {
        const float rho = std::sqrt(x * x + y * y);

        if (z > capTop)
            return rho + 1.0f;

        const float cap = rho - (capRadius - capEdge * rounded((z - (capTop - capEdge)) / capEdge));

        if (z > bezelTop)
            return cap;

        if (z < base)
            return rho - 1.0f; // the floor of the well between the cap and its bezel

        // The bezel: a ring, rounded over on both sides.
        const float round = rounded((z - base) / (bezelTop - base));
        return std::min(cap, std::max(rho - (1.0f - 0.13f * round), (bezelInner + 0.06f * round) - rho));
    }

    Rgb shade(Vec p, Vec n, float light, float occlusion, int px, int py) const
    {
        const float rho = std::sqrt(p.x * p.x + p.y * p.y);

        if (p.z < base + 0.004f && rho < 0.9f)
            return { 0.012f, 0.012f, 0.016f };

        if (rho > capRadius + 0.02f && p.z <= bezelTop + 0.004f)
            return steel.at(chrome(n) * (0.6f + 0.4f * occlusion));

        // Matt black rubber, its top gently domed.
        const float safe = std::max(1.0e-4f, rho);
        const Vec domed = n.z > 0.98f ? normalised({ n.x + 0.3f * p.x / safe * rho, n.y + 0.3f * p.y / safe * rho, n.z }) : n;
        const float key = std::max(0.0f, dot(domed, keyLight)) * light;
        const float fill = std::max(0.0f, dot(domed, fillLight));
        const float sheen = square(square(square(std::max(0.0f, dot(domed, halfVector)))));
        return Rgb { 0.125f, 0.12f, 0.135f } * ((0.42f + 0.3f * fill) * occlusion + 1.25f * key) + (0.1f * sheen * light + 0.012f * grain(px, py));
    }
};

//==============================================================================
// The toggle switch (sizes in radii of its nut)

struct ToggleSolid
{
    static constexpr float washer = 0.045f, washerRadius = 1.28f, nutTop = 0.34f, flat = 0.8660254f;
    static constexpr float bushingTop = 0.56f, bushingRadius = 0.6f;
    static constexpr float pivot = 0.4f, leverLength = 2.0f, leverFoot = 0.17f, leverHead = 0.28f, ball = 0.33f;

    float tipY = 0.0f, tipZ = pivot + leverLength, squash = 1.0f;

    explicit ToggleSolid(int lean)
    {
        // From upright, towards us when positive. Down leans further than up: seen from a little above, a lever
        // leaning towards us at the same angle hardly moves on screen and reads as pointing at the eye.
        const float angle = lean > 0 ? 1.0f : (float) lean * 0.58f;
        tipY = std::sin(angle) * leverLength;
        tipZ = pivot + std::cos(angle) * leverLength;
        squash = std::cos(angle);
    }

    float top() const { return tipZ + ball; }
    float bound() const { return std::max(1.5f, tipY + ball + 0.05f); }
    int marchSteps() const { return 56; }
    int shadowSteps() const { return 40; }

    float lever(float x, float y, float z) const
    {
        float d = 10.0f;

        if (z >= pivot && z <= tipZ)
        {
            const float t = (z - pivot) / (tipZ - pivot);
            d = std::sqrt(x * x + square((y - t * tipY) * squash)) - (leverFoot + (leverHead - leverFoot) * t);
        }

        if (std::abs(z - tipZ) < ball)
            d = std::min(d, std::sqrt(x * x + square(y - tipY)) - std::sqrt(ball * ball - square(z - tipZ)));

        return d;
    }

    float section(float x, float y, float z, bool detail) const
    {
        const float rho = std::sqrt(x * x + y * y);

        if (z > bushingTop)
            return lever(x, y, z);

        float body;

        if (z > nutTop)
            body = rho - (bushingRadius - 0.03f * rounded((z - (bushingTop - 0.03f)) / 0.03f) - (detail ? 0.012f * (0.5f + 0.5f * std::cos(z * 140.0f)) : 0.0f));
        else if (z > washer)
            body = std::max(hexDistance(y, x) - flat, rho - (0.985f - 0.07f * saturate((z - (nutTop - 0.06f)) / 0.06f)));
        else
            body = rho - (washerRadius - (detail && rho > 1.0f ? 0.035f * (1.0f + std::cos(24.0f * std::atan2(x, -y))) : 0.0f)); // a serrated lock washer

        return z >= pivot ? std::min(body, lever(x, y, z)) : body;
    }

    Rgb shade(Vec p, Vec n, float light, float occlusion, int, int) const
    {
        const float rho = std::sqrt(p.x * p.x + p.y * p.y);
        const float lit = 0.42f + 0.58f * light;

        if (p.z > bushingTop + 0.004f || (p.z >= pivot && lever(p.x, p.y, p.z) < 0.02f))
            return steel.at(0.6f * chrome(n) + 0.75f * std::exp(-square((n.x + 0.38f) / 0.24f)) + 0.22f * std::exp(-square((n.x - 0.6f) / 0.16f))); // the lever: a streak of light along it

        if (p.z > nutTop + 0.004f)
        {
            if (rho < 0.3f)
                return { 0.02f, 0.02f, 0.025f }; // the hole the lever comes out of

            return steel.at(chrome(n) * 0.8f * (0.5f + 0.5f * occlusion) * (0.6f + 0.4f * lit));
        }

        if (p.z > washer + 0.004f)
            return steel.at((n.z < 0.97f ? chrome(n) : 0.34f + 0.5f * spunMetal(std::atan2(p.x, -p.y))) * lit * (0.45f + 0.55f * occlusion));

        return steel.at((n.z < 0.9f ? 0.6f * chrome(n) : 0.4f) * lit * (0.5f + 0.5f * occlusion));
    }
};

//==============================================================================
// The cache

using CacheKey = std::array<juce::uint32, 8>;

class PartCache
{
public:
    template <typename Make>
    const Rendered& get(const CacheKey& key, Make&& make)
    {
        if (const auto it = parts.find(key); it != parts.end())
            return it->second;

        // A resized window asks for every part again at a new size: start over rather than grow for ever.
        if (bytes > 64u * 1024u * 1024u)
        {
            parts.clear();
            bytes = 0;
        }

        auto& part = parts[key];
        part = make();
        bytes += (size_t) part.image.getWidth() * (size_t) part.image.getHeight() * 4u;
        return part;
    }

private:
    std::map<CacheKey, Rendered> parts;
    size_t bytes = 0;
};

PartCache& cache()
{
    static PartCache parts;
    return parts;
}

enum PartKind : juce::uint32
{
    knobPart = 1,
    footswitchPart,
    pushButtonPart,
    togglePart
};

/** A part's unit in device pixels, to a quarter of a pixel (the cache key), never tiny or huge. */
float snappedUnit(float radius, float scale)
{
    return juce::jlimit(2.0f, 420.0f, std::round(radius * scale * 4.0f) * 0.25f);
}

/** Draws a part so that `unitPx` of its image covers `radius`, standing on `centre`. */
void drawPart(juce::Graphics& g, const Rendered& part, juce::Point<float> centre, float radius, float unitPx)
{
    const float k = radius / unitPx;
    g.setOpacity(1.0f);
    g.drawImage(part.image,
                { centre.x - part.originX * k, centre.y - part.originY * k, (float) part.image.getWidth() * k, (float) part.image.getHeight() * k },
                juce::RectanglePlacement::stretchToFit);
}

constexpr int flutePhases = 6;
constexpr float partShadow = 0.86f;
} // namespace

//==============================================================================
float pixelScale(juce::Graphics& g)
{
    return juce::jlimit(0.25f, 8.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
}

KnobShape knobShape()
{
    return { viewSlope * KnobSolid::height, viewSlope * (KnobSolid::height + KnobSolid::capHeight), KnobSolid::capFace, KnobSolid::gap,
             KnobSolid::wallHead - KnobSolid::shoulder - KnobSolid::fluteDepth };
}

void drawKnobBody(juce::Graphics& g, juce::Point<float> centre, float skirtRadius, float pointerAngle, const Theme& theme)
{
    const float unitPx = snappedUnit(skirtRadius, pixelScale(g));

    // Fewer, broader flutes on small knobs, as on real ones (and so they stay readable).
    const int flutes = skirtRadius < 13.0f ? 24 : skirtRadius < 22.0f ? 32 : 44;
    const float pitch = twoPi / (float) flutes;
    const float turns = pointerAngle / pitch;
    const int phase = juce::jlimit(0, flutePhases - 1, (int) ((turns - std::floor(turns)) * (float) flutePhases));

    const CacheKey key { knobPart, (juce::uint32) juce::roundToInt(unitPx * 4.0f), (juce::uint32) (flutes * 16 + phase), theme.knobBodyTop.getARGB(),
                         theme.knobBodyBottom.getARGB(), theme.metalLight.getARGB(), theme.metalDark.getARGB(), 0 };

    const auto& part = cache().get(key, [&]
    {
        const bool dark = theme.name == "Dark";
        const Rgb metalLight = rgbOf(theme.metalLight), metalDark = rgbOf(theme.metalDark);
        KnobSolid knob;
        knob.flutes = flutes;
        knob.turn = pitch * (float) phase / (float) flutePhases;
        knob.body = mix(rgbOf(theme.knobBodyTop), rgbOf(theme.knobBodyBottom), dark ? 0.3f : 0.25f);
        knob.metal = { metalDark * 0.5f, mix(metalDark, metalLight, 0.55f), mix(metalLight, Rgb { 1.0f, 1.0f, 1.0f }, 0.75f) };
        knob.dark = dark;
        knob.rings = turnedRings(KnobSolid::capFace * unitPx, 7717);
        knob.unitPx = unitPx;
        return render(knob, unitPx, dark ? partShadow : 0.5f);
    });

    drawPart(g, part, centre, skirtRadius, unitPx);
}

void drawRenderedFootswitch(juce::Graphics& g, juce::Point<float> centre, float radius, bool pressed)
{
    const float unitPx = snappedUnit(radius, pixelScale(g));
    const CacheKey key { footswitchPart, (juce::uint32) juce::roundToInt(unitPx * 4.0f), pressed ? 1u : 0u, 0, 0, 0, 0, 0 };

    const auto& part = cache().get(key, [&]
    {
        FootswitchSolid footswitch;
        footswitch.plungerTop = pressed ? 0.74f : 0.94f;
        footswitch.knurls = juce::jlimit(18, 48, 2 * juce::roundToInt(twoPi * FootswitchSolid::collarRadius * unitPx / 7.0f));
        footswitch.ridges = smooth(2.2f, 3.4f, twoPi * FootswitchSolid::collarRadius * unitPx / (float) footswitch.knurls);
        footswitch.rings = turnedRings(unitPx, 9311);
        footswitch.unitPx = unitPx;
        return render(footswitch, unitPx, partShadow);
    });

    drawPart(g, part, centre, radius, unitPx);
}

void drawRenderedPushButton(juce::Graphics& g, juce::Point<float> centre, float radius, bool pressed)
{
    const float unitPx = snappedUnit(radius, pixelScale(g));
    const CacheKey key { pushButtonPart, (juce::uint32) juce::roundToInt(unitPx * 4.0f), pressed ? 1u : 0u, 0, 0, 0, 0, 0 };

    const auto& part = cache().get(key, [&]
    {
        PushButtonSolid button;
        button.capTop = pressed ? 0.24f : 0.38f;
        return render(button, unitPx, partShadow);
    });

    drawPart(g, part, centre, radius, unitPx);
}

void drawRenderedToggle(juce::Graphics& g, juce::Point<float> centre, float size, int lean)
{
    lean = juce::jlimit(-1, 1, lean);
    const float unitPx = snappedUnit(size, pixelScale(g));
    const CacheKey key { togglePart, (juce::uint32) juce::roundToInt(unitPx * 4.0f), (juce::uint32) (lean + 1), 0, 0, 0, 0, 0 };
    drawPart(g, cache().get(key, [&] { return render(ToggleSolid(lean), unitPx, partShadow); }), centre, size, unitPx);
}

} // namespace dsg::ui
