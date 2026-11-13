#include "ui/AmpArt.h"

#include "ui/Fonts.h"
#include "ui/Painters.h"
#include "ui/PedalArt.h"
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
const juce::Colour pink(0xffff2e93);
const juce::Colour roseGold(0xffd9a99b);
const juce::Colour faceInk(0xff2a1c20);

juce::Rectangle<float> circle(juce::Point<float> c, float r)
{
    return { c.x - r, c.y - r, 2.0f * r, 2.0f * r };
}

/** Soft layered shadow under a box (as the pedals have). */
void castShadow(juce::Graphics& g, juce::Rectangle<float> box, float corner, juce::Point<float> offset, float spread)
{
    constexpr int layers = 24;
    const float strength = currentTheme().name == "Dark" ? 1.6f : 1.1f;

    for (int i = layers; i > 0; --i)
    {
        const float t = (float) i / (float) layers;
        g.setColour(juce::Colours::black.withAlpha(std::min(1.0f, strength * (1.0f - t) * (1.0f - t) * 0.17f)));
        g.fillRoundedRectangle(box.translated(offset.x * t, offset.y * t).expanded(spread * t), corner + spread * t);
    }
}

/** Chrome corner protector: a rounded L with two rivets. */
void chromeCorner(juce::Graphics& g, juce::Point<float> corner, float size, int quadrant)
{
    // quadrant: 0 top-left, 1 top-right, 2 bottom-right, 3 bottom-left
    const float sx = (quadrant == 0 || quadrant == 3) ? 1.0f : -1.0f;
    const float sy = (quadrant == 0 || quadrant == 1) ? 1.0f : -1.0f;
    juce::Path p;
    p.startNewSubPath(corner);
    p.lineTo(corner.x + sx * size, corner.y);
    p.quadraticTo(corner.x + sx * size * 0.62f, corner.y + sy * size * 0.38f, corner.x + sx * size * 0.42f, corner.y + sy * size * 0.42f);
    p.quadraticTo(corner.x + sx * size * 0.38f, corner.y + sy * size * 0.62f, corner.x, corner.y + sy * size);
    p.closeSubPath();

    // A pressed steel cap standing off the tolex: its shadow, its edge (the metal's thickness), then its
    // face, with light along the edges that face the lamp.
    juce::DropShadow(juce::Colours::black.withAlpha(0.65f), (int) (size * 0.25f), { (int) (size * 0.07f), (int) (size * 0.12f) }).drawForPath(g, p);
    g.setColour(juce::Colour(0xff26262b));
    g.fillPath(p, juce::AffineTransform::translation(size * 0.02f, size * 0.035f));
    juce::ColourGradient chrome(juce::Colour(0xfff6f6f8), corner.x, corner.y, juce::Colour(0xff4a4a52), corner.x + sx * size, corner.y + sy * size, false);
    chrome.addColour(0.45, juce::Colour(0xffa9a9b2));
    chrome.addColour(0.55, juce::Colour(0xff6c6c74));
    g.setGradientFill(chrome);
    g.fillPath(p);
    {
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(p);
        g.setColour(juce::Colours::white.withAlpha(0.55f));
        g.strokePath(p, juce::PathStrokeType(size * 0.04f), juce::AffineTransform::translation(size * 0.025f, size * 0.03f));
        g.setColour(juce::Colours::black.withAlpha(0.3f));
        g.strokePath(p, juce::PathStrokeType(size * 0.04f), juce::AffineTransform::translation(-size * 0.02f, -size * 0.025f));
    }
    g.setColour(juce::Colours::black.withAlpha(0.45f));
    g.strokePath(p, juce::PathStrokeType(size * 0.02f));

    for (const auto& rivet : { juce::Point<float>(corner.x + sx * size * 0.62f, corner.y + sy * size * 0.18f),
                               juce::Point<float>(corner.x + sx * size * 0.18f, corner.y + sy * size * 0.62f) })
    {
        g.setColour(juce::Colours::black.withAlpha(0.4f));
        g.fillEllipse(circle(rivet.translated(size * 0.015f, size * 0.025f), size * 0.07f));
        g.setGradientFill(juce::ColourGradient(juce::Colours::white, rivet.x - size * 0.04f, rivet.y - size * 0.04f, juce::Colour(0xff55555c),
                                               rivet.x + size * 0.06f, rivet.y + size * 0.06f, true));
        g.fillEllipse(circle(rivet, size * 0.065f));
    }
}

void screw(juce::Graphics& g, juce::Point<float> c, float r, float angle)
{
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xffeeeef2), c.x - r * 0.5f, c.y - r * 0.5f, juce::Colour(0xff55555c), c.x + r, c.y + r, true));
    g.fillEllipse(circle(c, r));
    g.setColour(juce::Colour(0xff2a2a2e));
    const juce::Point<float> d { std::cos(angle) * r * 0.75f, std::sin(angle) * r * 0.75f };
    g.drawLine({ c - d, c + d }, r * 0.28f);
}

/** A valve seen through the grille: glass, plates, getter and the glowing heater. */
void drawValve(juce::Graphics& g, juce::Rectangle<float> v, bool on)
{
    // A glass bottle on a black base: tip at the top, getter mirror under the dome, mica spacers holding a
    // dark plate structure, and (when on) the heater's orange glow showing through the plate's slots.
    const float w = v.getWidth();
    const auto base = v.withTop(v.getBottom() - v.getHeight() * 0.13f);
    const auto glass = v.withBottom(base.getY() + w * 0.08f).withTrimmedTop(w * 0.12f);
    juce::Path envelope;
    envelope.addRoundedRectangle(glass.getX(), glass.getY(), glass.getWidth(), glass.getHeight(), w * 0.5f, w * 0.5f, true, true, false, false);

    // Heater glow lights the chassis behind and around the valve.
    if (on)
    {
        const auto c = juce::Point<float>(v.getCentreX(), glass.getY() + glass.getHeight() * 0.6f);
        juce::ColourGradient glow(juce::Colour(0xffffa055).withAlpha(0.75f), c.x, c.y, juce::Colour(0xffff2e93).withAlpha(0.0f), c.x + w * 2.0f, c.y, true);
        glow.addColour(0.3, juce::Colour(0xffff6a3d).withAlpha(0.45f));
        glow.addColour(0.65, juce::Colour(0xffff2e93).withAlpha(0.14f));
        g.setGradientFill(glow);
        g.fillEllipse(circle(c, w * 2.0f));
    }

    // Inside the glass, clipped to it.
    {
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(envelope);

        // Smoky glass tint.
        g.setColour(juce::Colour(0xff1a1418).withAlpha(0.55f));
        g.fillPath(envelope);

        // The plate: a dark grey box with vertical seams, between two mica spacers.
        const auto plate = glass.reduced(w * 0.2f, 0.0f).withTrimmedTop(glass.getHeight() * 0.3f).withTrimmedBottom(glass.getHeight() * 0.16f);
        juce::ColourGradient plateMetal(juce::Colour(0xff6c6c74), plate.getX(), plate.getY(), juce::Colour(0xff1a1a1e), plate.getRight(), plate.getY(), false);
        plateMetal.addColour(0.35, juce::Colour(0xff45454c));
        g.setGradientFill(plateMetal);
        g.fillRect(plate);
        g.setColour(juce::Colours::black.withAlpha(0.55f));

        for (int i = 1; i < 3; ++i)
            g.fillRect(plate.getX() + plate.getWidth() * (float) i / 3.0f, plate.getY(), std::max(0.6f, w * 0.02f), plate.getHeight());

        // The heater shows through a slot in the middle of the plate.
        if (on)
        {
            const auto slot = plate.withSizeKeepingCentre(std::max(1.0f, plate.getWidth() * 0.16f), plate.getHeight() * 0.86f);
            g.setGradientFill(juce::ColourGradient(juce::Colour(0xffffd09a), slot.getCentreX(), slot.getCentreY(), juce::Colour(0xffff6a2a), slot.getCentreX(),
                                                   slot.getY(), false));
            g.fillRect(slot);
            g.setColour(juce::Colour(0xffffb070).withAlpha(0.35f));
            g.fillRect(slot.expanded(w * 0.06f, 0.0f));
        }

        // Mica spacers: thin pale discs above and below the plate.
        for (const float y : { plate.getY() - w * 0.05f, plate.getBottom() + w * 0.01f })
        {
            g.setColour(juce::Colour(0xffd8cfc2).withAlpha(0.75f));
            g.fillRect(glass.getX() + w * 0.1f, y, glass.getWidth() - w * 0.2f, std::max(1.0f, w * 0.05f));
        }

        // The getter: a silver mirror coating under the dome, and its ring.
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xffd4d4dc).withAlpha(0.95f), glass.getCentreX(), glass.getY(), juce::Colour(0xff6a6a74).withAlpha(0.0f),
                                               glass.getCentreX(), glass.getY() + glass.getHeight() * 0.24f, false));
        g.fillRect(glass.withHeight(glass.getHeight() * 0.24f));
        g.setColour(juce::Colour(0xff8c8c96));
        g.drawEllipse(juce::Rectangle<float>(w * 0.42f, w * 0.14f).withCentre({ glass.getCentreX(), glass.getY() + glass.getHeight() * 0.22f }),
                      std::max(0.6f, w * 0.03f));

        // Glass reflections: a strong band on the left, a soft one on the right.
        g.setColour(juce::Colours::white.withAlpha(0.42f));
        g.fillRoundedRectangle(glass.getX() + w * 0.12f, glass.getY() + w * 0.35f, w * 0.09f, glass.getHeight() * 0.62f, w * 0.045f);
        g.setColour(juce::Colours::white.withAlpha(0.14f));
        g.fillRoundedRectangle(glass.getRight() - w * 0.2f, glass.getY() + w * 0.45f, w * 0.05f, glass.getHeight() * 0.5f, w * 0.025f);
    }

    g.setColour(juce::Colours::white.withAlpha(0.22f));
    g.strokePath(envelope, juce::PathStrokeType(std::max(0.8f, w * 0.025f)));

    // The sealing tip on top.
    g.setColour(juce::Colour(0xff9a96a0).withAlpha(0.8f));
    g.fillEllipse(juce::Rectangle<float>(w * 0.16f, w * 0.18f).withCentre({ glass.getCentreX(), glass.getY() - w * 0.04f }));

    // Black bakelite base with a key ridge, sitting in a chrome socket ring.
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff34343a), base.getX(), base.getY(), juce::Colour(0xff08080a), base.getRight(), base.getY(), false));
    g.fillRoundedRectangle(base.reduced(w * 0.06f, 0.0f), w * 0.06f);
    g.setColour(juce::Colours::white.withAlpha(0.12f));
    g.fillRect(base.reduced(w * 0.06f, 0.0f).withHeight(std::max(0.8f, w * 0.03f)));
    const auto socket = base.withTop(base.getBottom() - std::max(1.5f, w * 0.08f)).expanded(w * 0.06f, 0.0f);
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xffd0d0d6), socket.getX(), socket.getY(), juce::Colour(0xff4c4c54), socket.getRight(), socket.getY(), false));
    g.fillRoundedRectangle(socket, socket.getHeight() * 0.4f);
}

/**
    A 12" speaker seen through the cloth, lit from the top left: the baffle's cut-out, the basket's
    rim, the rubber surround, a paper cone with ridges, and the domed dust cap.
*/
void drawSpeaker(juce::Graphics& g, juce::Point<float> c, float r)
{
    const auto light = juce::Point<float>(-0.5f, -0.6f); // where the light comes from

    // The hole in the baffle: a dark ring, deeper at the top.
    g.setGradientFill(juce::ColourGradient(juce::Colours::black, c.x, c.y - r, juce::Colour(0xff121014), c.x, c.y + r, false));
    g.fillEllipse(circle(c, r * 1.04f));

    // The basket's rim: a thin metal ring.
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff5a5862), c.x + light.x * r, c.y + light.y * r, juce::Colour(0xff17161a), c.x - light.x * r,
                                           c.y - light.y * r, false));
    g.fillEllipse(circle(c, r));

    // The surround: a rubber roll that catches the light along its top left.
    const float surround = r * 0.93f;
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff4a4650), c.x + light.x * surround, c.y + light.y * surround, juce::Colour(0xff0d0c0f),
                                           c.x - light.x * surround, c.y - light.y * surround, false));
    g.fillEllipse(circle(c, surround));

    // The cone: lighter towards the edge, dark near the middle; a few ridges.
    const float cone = r * 0.84f;
    juce::ColourGradient paper(juce::Colour(0xff0b0a0d), c.x, c.y, juce::Colour(0xff35313a), c.x + cone, c.y, true);
    paper.addColour(0.4, juce::Colour(0xff1b191e));
    g.setGradientFill(paper);
    g.fillEllipse(circle(c, cone));

    for (const float ridge : { 0.48f, 0.66f, 0.82f })
    {
        g.setColour(juce::Colours::white.withAlpha(0.05f));
        g.drawEllipse(circle(c.translated(light.x * 0.8f, light.y * 0.8f), cone * ridge), std::max(0.6f, r * 0.012f));
        g.setColour(juce::Colours::black.withAlpha(0.3f));
        g.drawEllipse(circle(c.translated(-light.x * 0.8f, -light.y * 0.8f), cone * ridge), std::max(0.6f, r * 0.012f));
    }

    // A soft sheen on the paper, top left.
    g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(0.08f), c.x + light.x * cone * 0.6f, c.y + light.y * cone * 0.6f,
                                           juce::Colours::transparentWhite, c.x, c.y, true));
    g.fillEllipse(circle(c, cone));

    // The dust cap: a dome with a highlight.
    const float cap = r * 0.26f;
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff4c4852), c.x + light.x * cap, c.y + light.y * cap, juce::Colour(0xff0a090c), c.x - light.x * cap,
                                           c.y - light.y * cap, false));
    g.fillEllipse(circle(c, cap));
    g.setColour(juce::Colours::white.withAlpha(0.14f));
    g.fillEllipse(circle(c.translated(light.x * cap * 0.4f, light.y * cap * 0.4f), cap * 0.35f));
}

/** A filter capacitor can: a silver cylinder seen from the front, with a ridge near the top. */
void drawCapacitor(juce::Graphics& g, juce::Rectangle<float> r)
{
    juce::ColourGradient can(juce::Colour(0xff55555c), r.getX(), r.getY(), juce::Colour(0xff1c1c20), r.getRight(), r.getY(), false);
    can.addColour(0.3, juce::Colour(0xffb8b8c0));
    can.addColour(0.45, juce::Colour(0xff7a7a82));
    g.setGradientFill(can);
    g.fillRoundedRectangle(r, r.getWidth() * 0.12f);
    g.setColour(juce::Colours::black.withAlpha(0.45f));
    g.fillRect(r.getX(), r.getY() + r.getHeight() * 0.12f, r.getWidth(), std::max(1.0f, r.getHeight() * 0.03f));
    g.setColour(juce::Colour(0xffff2e93).withAlpha(0.55f)); // the sleeve's printed band
    g.fillRect(r.getX(), r.getY() + r.getHeight() * 0.55f, r.getWidth(), std::max(1.0f, r.getHeight() * 0.06f));
}

/** The output transformer: a laminated core between two bell covers, four bolts. */
void drawTransformer(juce::Graphics& g, juce::Rectangle<float> r)
{
    const auto core = r.reduced(0.0f, r.getHeight() * 0.18f);
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff3e3e45), core.getX(), core.getY(), juce::Colour(0xff111114), core.getRight(), core.getBottom(), false));
    g.fillRect(core);
    g.setColour(juce::Colours::black.withAlpha(0.35f));

    for (float y = core.getY() + 2.0f; y < core.getBottom(); y += 2.0f) // laminations
        g.fillRect(core.getX(), y, core.getWidth(), 0.7f);

    for (const bool top : { true, false })
    {
        const auto bell = top ? r.withHeight(r.getHeight() * 0.22f) : r.withTop(r.getBottom() - r.getHeight() * 0.22f);
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff4a4a52), bell.getX(), bell.getY(), juce::Colour(0xff151518), bell.getX(), bell.getBottom(), false));
        g.fillRoundedRectangle(bell, bell.getHeight() * 0.3f);

        for (const float x : { 0.18f, 0.82f })
        {
            const auto bolt = juce::Point<float>(bell.getX() + bell.getWidth() * x, bell.getCentreY());
            g.setColour(juce::Colour(0xffa8a8b0));
            g.fillEllipse(circle(bolt, std::max(1.0f, bell.getHeight() * 0.18f)));
        }
    }
}

/** The grille window: the dark chassis with the valves, behind perforated metal. Cached. */
juce::Image grilleImage(int width, int height, bool on)
{
    static std::mutex mutex;
    static std::map<std::tuple<int, int, bool>, juce::Image> cache;
    const std::lock_guard<std::mutex> lock(mutex);
    const auto key = std::make_tuple(width, height, on);

    if (const auto it = cache.find(key); it != cache.end())
        return it->second;

    juce::Image image(juce::Image::ARGB, std::max(1, width), std::max(1, height), true);
    juce::Graphics g(image);
    const juce::Rectangle<float> r(0.0f, 0.0f, (float) width, (float) height);

    // Inside the chassis: dark at the back, the aluminium chassis floor catching some light at the bottom.
    const float h = r.getHeight();
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff0b0a0d), 0.0f, 0.0f, juce::Colour(0xff1d1418), 0.0f, h * 0.85f, false));
    g.fillRect(r);
    const auto floor = r.withTop(h * 0.9f);
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff4a4850), 0.0f, floor.getY(), juce::Colour(0xff1a191d), 0.0f, floor.getBottom(), false));
    g.fillRect(floor);

    // Filter capacitors between the preamp and the power valves, the output transformer at the right.
    for (const float x : { 0.445f, 0.49f })
        drawCapacitor(g, { r.getWidth() * x, h * 0.42f, r.getWidth() * 0.032f, h * 0.48f });

    drawTransformer(g, { r.getWidth() * 0.82f, h * 0.3f, r.getWidth() * 0.12f, h * 0.6f });

    // Valves: three small preamp ones, two big power ones.
    const struct { float x, w, hh; } valves[] { { 0.2f, 0.042f, 0.52f }, { 0.28f, 0.042f, 0.52f }, { 0.36f, 0.042f, 0.52f }, { 0.58f, 0.075f, 0.78f },
                                                { 0.7f, 0.075f, 0.78f } };

    for (const auto& v : valves)
    {
        const float vw = v.w * r.getWidth();
        drawValve(g, { v.x * r.getWidth(), h * 0.92f - v.hh * h, vw, v.hh * h }, on);
    }

    // Perforated metal plate over it: a hexagonal grid of round holes, open enough to see the valves.
    juce::Path plate;
    plate.addRectangle(r);
    const float hole = std::max(2.0f, h * 0.042f);
    const float pitch = hole * 2.45f;
    std::vector<juce::Point<float>> holes;

    for (float y = pitch * 0.5f, row = 0.0f; y < h; y += pitch * 0.866f, row += 1.0f)
        for (float x = (std::fmod(row, 2.0f) > 0.5f ? pitch * 0.5f : 0.0f) + pitch * 0.5f; x < r.getWidth(); x += pitch)
        {
            plate.addEllipse(circle({ x, y }, hole));
            holes.push_back({ x, y });
        }

    plate.setUsingNonZeroWinding(false);

    // What is behind the plate is set back: darker under the box's top, and the plate's own shadow falls on it.
    g.setGradientFill(juce::ColourGradient(juce::Colours::black.withAlpha(0.6f), 0.0f, 0.0f, juce::Colours::transparentBlack, 0.0f, h * 0.45f, false));
    g.fillRect(r);
    g.setColour(juce::Colours::black.withAlpha(0.42f));
    g.fillPath(plate, juce::AffineTransform::translation(hole * 0.55f, hole * 0.8f));

    juce::ColourGradient metal(juce::Colour(0xff4a4a52), 0.0f, 0.0f, juce::Colour(0xff17171b), 0.0f, h, false);
    metal.addColour(0.15, juce::Colour(0xff6a6a73));
    g.setGradientFill(metal);
    g.fillPath(plate);

    // Each hole: its lower edge catches the light, its upper edge is in shadow.
    for (const auto& c : holes)
    {
        juce::Path lip, shade;
        lip.addCentredArc(c.x, c.y, hole, hole, 0.0f, pi * 0.6f, pi * 1.4f, true);
        shade.addCentredArc(c.x, c.y, hole, hole, 0.0f, -pi * 0.4f, pi * 0.4f, true);
        g.setColour(juce::Colours::white.withAlpha(0.16f));
        g.strokePath(lip, juce::PathStrokeType(0.8f));
        g.setColour(juce::Colours::black.withAlpha(0.35f));
        g.strokePath(shade, juce::PathStrokeType(0.8f));
    }

    // The valves light the metal from behind: a warm wash on the plate around them.
    if (on)
    {
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(plate);

        for (const float x : { 0.28f, 0.62f })
        {
            const juce::Point<float> c { r.getWidth() * x, h * 0.6f };
            g.setGradientFill(juce::ColourGradient(juce::Colour(0xffff8a3d).withAlpha(0.22f), c.x, c.y, juce::Colour(0xffff2e93).withAlpha(0.0f),
                                                   c.x + r.getWidth() * 0.18f, c.y, true));
            g.fillRect(r);
        }
    }


    if (cache.size() > 16)
        cache.clear();

    cache[key] = image;
    return image;
}

/** Woven grille cloth with see-through gaps between the threads. Cached. */
juce::Image clothImage(int width, int height, float scale)
{
    static std::mutex mutex;
    static std::map<std::tuple<int, int>, juce::Image> cache;
    const std::lock_guard<std::mutex> lock(mutex);
    const auto key = std::make_tuple(width, height);

    if (const auto it = cache.find(key); it != cache.end())
        return it->second;

    juce::Image image(juce::Image::ARGB, std::max(1, width), std::max(1, height), true);
    juce::Image::BitmapData data(image, juce::Image::BitmapData::writeOnly);
    juce::Random random(17);
    const int cell = std::max(3, (int) std::round(2.5f * scale)); // one thread crossing

    for (int y = 0; y < height; ++y)
    {
        for (int x = 0; x < width; ++x)
        {
            const int cx = x / cell, cy = y / cell, px = x % cell, py = y % cell;
            const bool horizontal = ((cx + cy) % 2) == 0; // plain weave: each thread goes over one, under the next
            const int along = horizontal ? py : px;              // position across the thread

            if (along == cell - 1)
            {
                data.setPixelColour(x, y, juce::Colours::transparentBlack); // gap between threads
                continue;
            }

            const float across = (float) along / (float) (cell - 1);
            const float round = 1.0f - std::abs(across - 0.45f) * 1.6f; // the thread's rounded top catches the light
            // Salt and pepper: black threads of slightly different shades, and loose silver flecks (no regular lines).
            const float threadShade = (float) (((juce::uint32) (horizontal ? cy : cx) * 2654435761u) >> 28) / 15.0f; // the same along one thread
            const bool fleck = random.nextFloat() < 0.045f;
            const float base = fleck ? 130.0f : 18.0f + 16.0f * threadShade;
            const auto level = (juce::uint8) juce::jlimit(0, 255, (int) (base * (0.55f + 0.6f * round) + 6.0f * random.nextFloat()));
            data.setPixelColour(x, y, juce::Colour(level, level, (juce::uint8) std::min(255, level + 6), (juce::uint8) 228));
        }
    }

    if (cache.size() > 8)
        cache.clear();

    cache[key] = image;
    return image;
}

/** Brushed rose-gold metal. */
void brushedMetal(juce::Graphics& g, juce::Rectangle<float> r, juce::Colour base, juce::uint32 seed)
{
    g.setGradientFill(juce::ColourGradient(base.brighter(0.18f), r.getX(), r.getY(), base.darker(0.25f), r.getX(), r.getBottom(), false));
    g.fillRect(r);
    juce::Random random((juce::int64) seed);

    for (float y = r.getY(); y < r.getBottom(); y += 1.5f)
    {
        g.setColour((random.nextBool() ? juce::Colours::white : juce::Colours::black).withAlpha(0.025f + 0.04f * random.nextFloat()));
        g.fillRect(r.getX(), y, r.getWidth(), 1.0f);
    }

    // A soft horizontal sheen.
    juce::ColourGradient sheen(juce::Colours::white.withAlpha(0.0f), r.getX(), r.getY(), juce::Colours::white.withAlpha(0.0f), r.getRight(), r.getY(), false);
    sheen.addColour(0.35, juce::Colours::white.withAlpha(0.12f));
    sheen.addColour(0.5, juce::Colours::white.withAlpha(0.0f));
    g.setGradientFill(sheen);
    g.fillRect(r);
}

void tolexBox(juce::Graphics& g, juce::Rectangle<float> body, float corner, juce::uint32 seed)
{
    juce::Path box;
    box.addRoundedRectangle(body, corner);
    {
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(box);
        const auto scale = g.getInternalContext().getPhysicalPixelScaleFactor();
        g.setOpacity(1.0f);
        g.drawImage(tolexSurface((int) std::ceil(body.getWidth() * scale), (int) std::ceil(body.getHeight() * scale), seed), body,
                    juce::RectanglePlacement::stretchToFit);
        g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(0.08f), body.getX(), body.getY(), juce::Colours::black.withAlpha(0.25f),
                                               body.getX(), body.getBottom(), false));
        g.fillRect(body);
    }

    // Its outline on the sides and the bottom only: at the top, the front rolls over into the box's top (drawBoxTop).
    juce::Graphics::ScopedSaveState state(g);
    g.reduceClipRegion(body.withTrimmedTop(corner * 1.5f).expanded(2.0f, 2.0f).withTrimmedTop(2.0f).toNearestInt());
    g.setColour(juce::Colours::white.withAlpha(0.12f));
    g.drawRoundedRectangle(body.reduced(1.0f), corner, 1.2f);
    g.setColour(juce::Colours::black.withAlpha(0.7f));
    g.drawRoundedRectangle(body, corner, 1.0f);
}

void piping(juce::Graphics& g, juce::Rectangle<float> r, float corner, float width)
{
    g.setColour(juce::Colours::black.withAlpha(0.5f));
    g.drawRoundedRectangle(r.translated(0.0f, width * 0.5f), corner, width);
    g.setGradientFill(juce::ColourGradient(pink.brighter(0.35f), r.getX(), r.getY(), pink.darker(0.35f), r.getX(), r.getBottom(), false));
    g.drawRoundedRectangle(r, corner, width);
}
} // namespace

//==============================================================================
juce::Image tolexSurface(int width, int height, juce::uint32 seed)
{
    static std::mutex mutex;
    static std::map<std::tuple<int, int, juce::uint32>, juce::Image> cache;
    const std::lock_guard<std::mutex> lock(mutex);
    const auto key = std::make_tuple(width, height, seed);

    if (const auto it = cache.find(key); it != cache.end())
        return it->second;

    juce::Image image(juce::Image::ARGB, std::max(1, width), std::max(1, height), true);
    juce::Random random((juce::int64) seed * 13 + 5);
    juce::Image::BitmapData data(image, juce::Image::BitmapData::writeOnly);

    // Pebbled vinyl: dark base, tiny raised bumps that catch the light from the top left.
    for (int y = 0; y < height; ++y)
    {
        for (int x = 0; x < width; ++x)
        {
            // Pebbles: a warped cell pattern lit from the top left, plus grain and slow blotches.
            const float fx = (float) x + 1.3f * std::sin((float) y * 0.37f), fy = (float) y + 1.3f * std::sin((float) x * 0.41f);
            const float bump = std::sin(fx * 1.25f) * std::sin(fy * 1.25f);
            const float light = std::sin(fx * 1.25f - 0.8f) * std::sin(fy * 1.25f - 0.8f) - bump;
            const float blotch = 0.5f + 0.5f * std::sin((float) x * 0.013f + 1.7f) * std::sin((float) y * 0.019f + 0.3f);
            const float n = 0.45f * random.nextFloat() + 0.35f * (0.5f + 0.5f * light) + 0.2f * blotch;
            const auto level = (juce::uint8) juce::jlimit(0, 255, (int) (12.0f + 34.0f * n));
            data.setPixelColour(x, y, juce::Colour(level, (juce::uint8) (level - 2), (juce::uint8) (level + 1)));
        }
    }

    if (cache.size() > 16)
        cache.clear();

    cache[key] = image;
    return image;
}

namespace
{
/**
    The top of a box seen from the front and a little from above: one tolex surface that carries on from
    the front's rolled top edge and narrows a little towards the back. Draw it before the front: its front
    part sits behind the front, so the rounded corners of the front curve over onto it.
*/
void drawBoxTop(juce::Graphics& g, juce::Rectangle<float> body, float depth, float inset, float corner, juce::uint32 seed)
{
    const float back = body.getY() - depth, hidden = body.getY() + corner * 2.5f;
    juce::Path outline;
    outline.startNewSubPath(body.getX(), hidden);
    outline.lineTo(body.getX(), body.getY());
    outline.lineTo(body.getX() + inset, back);
    outline.lineTo(body.getRight() - inset, back);
    outline.lineTo(body.getRight(), body.getY());
    outline.lineTo(body.getRight(), hidden);
    outline.closeSubPath();
    const auto top = outline.createPathWithRoundedCorners(corner * 0.9f);

    {
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(top);
        const auto area = juce::Rectangle<float>(body.getX(), back, body.getWidth(), hidden - back);
        const auto scale = g.getInternalContext().getPhysicalPixelScaleFactor();
        g.setOpacity(1.0f);
        g.drawImage(tolexSurface((int) std::ceil(area.getWidth() * scale), (int) std::ceil(area.getHeight() * scale), seed), area,
                    juce::RectanglePlacement::stretchToFit);

        // It faces the lamp: lighter than the front, a little more on the left, and darker as it rolls away at the back.
        juce::ColourGradient light(juce::Colours::white.withAlpha(0.16f), area.getX(), 0.0f, juce::Colours::white.withAlpha(0.07f), area.getRight(), 0.0f, false);
        g.setGradientFill(light);
        g.fillRect(area);
        g.setGradientFill(juce::ColourGradient(juce::Colours::black.withAlpha(0.35f), 0.0f, back, juce::Colours::transparentBlack, 0.0f, back + depth * 0.35f, false));
        g.fillRect(area);

        // The rolled front edge catches the light where the top turns down into the front.
        juce::ColourGradient roll(juce::Colours::transparentWhite, 0.0f, body.getY() - corner * 1.1f, juce::Colours::white.withAlpha(0.2f), 0.0f, body.getY() + 1.0f, false);
        g.setGradientFill(roll);
        g.fillRect(area.withTop(body.getY() - corner * 1.1f));

        // The rolled back edge: a thin line of light, then the dark where it falls away.
        g.setColour(juce::Colours::white.withAlpha(0.2f));
        g.fillRect(body.getX() + inset + corner, back + 1.0f, body.getWidth() - (inset + corner) * 2.0f, 1.0f);
    }

    g.setColour(juce::Colours::black.withAlpha(0.7f));
    g.strokePath(top, juce::PathStrokeType(1.0f));
}

/**
    A strap handle on a box's top, seen from the front and a little from above: a leather strap lying
    across the top, rising a little in the middle, held at each end by a chrome bracket screwed to the
    tolex. `centre` is the middle of the top's visible depth, `depth` that depth.
*/
void drawStrapHandle(juce::Graphics& g, juce::Point<float> centre, float width, float depth)
{
    const float strapFace = depth * 0.3f;               // the strap's upper face, foreshortened
    const float thick = std::max(1.5f, depth * 0.1f);   // its front edge
    const float rise = depth * 0.28f;                   // how far its middle stands up
    const float capW = width * 0.12f, capH = depth * 0.46f;
    const float x0 = centre.x - width * 0.5f + capW * 0.5f, x1 = centre.x + width * 0.5f - capW * 0.5f;

    // An edge of the strap: a curve from one bracket to the other, `offset` below the centre line, rising by `lift` in the middle.
    const auto edge = [&](juce::Path& p, float offset, float lift, bool reverse, bool start)
    {
        const juce::Point<float> a { reverse ? x1 : x0, centre.y + offset }, b { reverse ? x0 : x1, centre.y + offset };
        if (start)
            p.startNewSubPath(a);
        else
            p.lineTo(a);
        p.quadraticTo({ centre.x, centre.y + offset - lift * 2.0f }, b);
    };

    const auto band = [&](float upper, float lower, float liftUpper, float liftLower)
    {
        juce::Path p;
        edge(p, upper, liftUpper, false, true);
        edge(p, lower, liftLower, true, false);
        p.closeSubPath();
        return p;
    };

    // Its shadow on the tolex: under the ends it touches, falling forward and to the right under the raised middle.
    {
        const auto shadow = band(-strapFace * 0.4f + thick, strapFace * 0.5f + thick * 2.0f, rise * 0.1f, -rise * 0.15f);
        g.setColour(juce::Colours::black.withAlpha(0.3f));
        g.fillPath(shadow, juce::AffineTransform::translation(thick * 1.2f, 0.0f));
        g.setColour(juce::Colours::black.withAlpha(0.35f));
        g.fillPath(shadow, juce::AffineTransform::translation(thick * 0.6f, -thick * 0.5f));
    }

    // The strap: its front edge (the leather's thickness), then its upper face, lit from above.
    const auto face = band(-strapFace * 0.5f, strapFace * 0.5f, rise, rise);
    g.setColour(juce::Colour(0xff070506));
    g.fillPath(band(strapFace * 0.2f, strapFace * 0.5f + thick, rise, rise));
    juce::ColourGradient leather(juce::Colour(0xff4a3c43), centre.x, centre.y - strapFace * 0.5f - rise, juce::Colour(0xff1a1418), centre.x, centre.y + strapFace * 0.5f - rise, false);
    g.setGradientFill(leather);
    g.fillPath(face);
    {
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(face);

        // Light along the strap where it bows up towards the lamp.
        g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(0.22f), centre.x - width * 0.12f, centre.y - rise, juce::Colours::transparentWhite,
                                               centre.x + width * 0.4f, centre.y, true));
        g.fillPath(face);
    }

    // Pink stitching down the middle of the strap.
    {
        juce::Path line, dashed;
        edge(line, 0.0f, rise, false, true);
        const float dashes[] { 3.0f, 2.5f };
        juce::PathStrokeType(std::max(0.8f, strapFace * 0.12f)).createDashedStroke(dashed, line, dashes, 2);
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(face);
        g.excludeClipRegion(juce::Rectangle<float>(x0 - capW, centre.y - depth, capW * 1.6f, depth * 2.0f).toNearestInt());
        g.excludeClipRegion(juce::Rectangle<float>(x1 - capW * 0.6f, centre.y - depth, capW * 1.6f, depth * 2.0f).toNearestInt());
        g.setColour(pink.withAlpha(0.6f));
        g.fillPath(dashed);
    }

    // The brackets: chrome plates lying on the top, the strap's ends tucked under them, a screw at the outer end.
    for (const float x : { x0, x1 })
    {
        const auto plate = juce::Rectangle<float>(capW, capH).withCentre({ x, centre.y });
        const float rounding = capH * 0.45f;
        const float edgeH = std::max(1.5f, capH * 0.28f);

        g.setColour(juce::Colours::black.withAlpha(0.55f));
        g.fillRoundedRectangle(plate.translated(thick * 0.8f, edgeH * 0.6f).expanded(1.0f), rounding);
        g.setColour(juce::Colour(0xff2c2c32)); // the plate's front edge
        g.fillRoundedRectangle(plate.translated(0.0f, edgeH), rounding);

        juce::ColourGradient chrome(juce::Colour(0xfff4f4f8), plate.getX(), plate.getY(), juce::Colour(0xff55555d), plate.getRight(), plate.getBottom(), false);
        chrome.addColour(0.4, juce::Colour(0xffb4b4bc));
        chrome.addColour(0.55, juce::Colour(0xff76767e));
        chrome.addColour(0.7, juce::Colour(0xffc8c8d0));
        g.setGradientFill(chrome);
        g.fillRoundedRectangle(plate, rounding);

        // The raised loop the strap goes through.
        const bool left = x < centre.x;
        const auto loop = plate.withWidth(capW * 0.42f).withX(left ? plate.getRight() - capW * 0.5f : plate.getX() + capW * 0.08f).reduced(0.0f, capH * 0.08f);
        g.setGradientFill(juce::ColourGradient(juce::Colours::white, loop.getX(), loop.getY(), juce::Colour(0xff4a4a52), loop.getX(), loop.getBottom(), false));
        g.fillRoundedRectangle(loop, loop.getHeight() * 0.4f);
        g.setColour(juce::Colours::black.withAlpha(0.45f));
        g.drawRoundedRectangle(loop, loop.getHeight() * 0.4f, 0.8f);

        g.setColour(juce::Colours::white.withAlpha(0.7f));
        g.fillRect(plate.getX() + rounding, plate.getY() + 0.8f, plate.getWidth() - rounding * 2.0f, 0.9f);
        g.setColour(juce::Colours::black.withAlpha(0.5f));
        g.drawRoundedRectangle(plate, rounding, 0.8f);

        screw(g, { left ? plate.getX() + capW * 0.28f : plate.getRight() - capW * 0.28f, plate.getCentreY() }, capH * 0.2f, left ? 0.5f : 2.1f);
    }
}

/** The front of a tolex box: its edges are rolled over, so they catch the light above and on the left and fall into shade below and on the right. */
void drawBoxFront(juce::Graphics& g, juce::Rectangle<float> body, float corner, juce::uint32 seed)
{
    tolexBox(g, body, corner, seed);

    juce::Path box;
    box.addRoundedRectangle(body, corner);
    juce::Graphics::ScopedSaveState state(g);
    g.reduceClipRegion(box);
    const float roll = corner * 0.9f;
    juce::ColourGradient edge(juce::Colours::white.withAlpha(0.2f), body.getX(), body.getY(), juce::Colours::black.withAlpha(0.55f), body.getX() + body.getHeight() * 0.5f,
                              body.getBottom(), false);
    edge.addColour(0.3, juce::Colours::white.withAlpha(0.03f));
    edge.addColour(0.7, juce::Colours::black.withAlpha(0.15f));
    g.setGradientFill(edge);
    g.drawRoundedRectangle(body.reduced(roll * 0.5f), corner * 0.7f, roll);
    g.setColour(juce::Colours::white.withAlpha(0.16f));
    g.fillRect(body.getX() + corner, body.getY() + 1.0f, body.getWidth() - corner * 2.0f, 1.2f);
}

/**
    An opening in a box's front, with what is inside set back by `wall`: the frame's inner walls show
    round `content` (the top and left ones in their own shade, the bottom and right ones lit).
    Draw the content after this, then shadeRecess over it.
*/
void drawOpening(juce::Graphics& g, juce::Rectangle<float> content, float wall)
{
    const auto outer = content.expanded(wall);
    const auto quad = [&](juce::Point<float> a, juce::Point<float> b, juce::Point<float> c, juce::Point<float> d, juce::Colour from, juce::Colour to)
    {
        juce::Path p;
        p.startNewSubPath(a);
        p.lineTo(b);
        p.lineTo(c);
        p.lineTo(d);
        p.closeSubPath();
        g.setGradientFill(juce::ColourGradient(from, (a + b) * 0.5f, to, (c + d) * 0.5f, false));
        g.fillPath(p);
    };

    quad(outer.getTopLeft(), outer.getTopRight(), content.getTopRight(), content.getTopLeft(), juce::Colour(0xff0c0b0e), juce::Colour(0xff020203));          // under the top: dark
    quad(outer.getBottomLeft(), outer.getTopLeft(), content.getTopLeft(), content.getBottomLeft(), juce::Colour(0xff151418), juce::Colour(0xff060507));     // left wall: in shade
    quad(outer.getTopRight(), outer.getBottomRight(), content.getBottomRight(), content.getTopRight(), juce::Colour(0xff3a383f), juce::Colour(0xff1d1c21));  // right wall: faces the lamp
    quad(outer.getBottomRight(), outer.getBottomLeft(), content.getBottomLeft(), content.getBottomRight(), juce::Colour(0xff55535c), juce::Colour(0xff2a292f)); // the sill: lit from above

    // The frame's front edge round the opening: light on the edges that face the lamp.
    g.setColour(juce::Colours::black.withAlpha(0.7f));
    g.drawRect(outer, 1.0f);
    g.setColour(juce::Colours::white.withAlpha(0.16f));
    g.fillRect(outer.getX(), outer.getBottom(), outer.getWidth(), 1.0f);
    g.fillRect(outer.getRight(), outer.getY(), 1.0f, outer.getHeight());
}

/** The frame's shadow on what is set back inside an opening: from its top and its left wall. */
void shadeRecess(juce::Graphics& g, juce::Rectangle<float> content, float depth, float strength = 1.0f)
{
    g.setGradientFill(juce::ColourGradient(juce::Colours::black.withAlpha(0.72f * strength), 0.0f, content.getY(), juce::Colours::transparentBlack, 0.0f, content.getY() + depth, false));
    g.fillRect(content.withHeight(depth));
    g.setGradientFill(juce::ColourGradient(juce::Colours::black.withAlpha(0.5f * strength), content.getX(), 0.0f, juce::Colours::transparentBlack, content.getX() + depth * 0.75f, 0.0f, false));
    g.fillRect(content.withWidth(depth * 0.75f));
    g.setColour(juce::Colours::black.withAlpha(0.8f));
    g.drawRect(content, 1.0f);
}

/** A rubber foot under a box, with the dark line where it meets the floor. */
void drawFoot(juce::Graphics& g, juce::Rectangle<float> foot)
{
    g.setColour(juce::Colours::black.withAlpha(0.55f));
    g.fillEllipse(foot.withY(foot.getBottom() - foot.getHeight() * 0.3f).withHeight(foot.getHeight() * 0.6f).expanded(foot.getWidth() * 0.25f, 0.0f));
    juce::ColourGradient rubber(juce::Colour(0xff0a0a0c), foot.getX(), 0.0f, juce::Colour(0xff050506), foot.getRight(), 0.0f, false);
    rubber.addColour(0.3, juce::Colour(0xff2e2e34));
    g.setGradientFill(rubber);
    g.fillRoundedRectangle(foot, foot.getHeight() * 0.3f);
}

/** A box's shadow where it stands: dark and tight under it, soft down and to the right. */
void drawFloorShadow(juce::Graphics& g, juce::Rectangle<float> body, float unit)
{
    const bool dark = currentTheme().name == "Dark";
    g.setGradientFill(juce::ColourGradient(juce::Colours::black.withAlpha(dark ? 0.75f : 0.3f), body.getCentreX(), body.getBottom() + unit * 0.03f, juce::Colours::transparentBlack,
                                           body.getCentreX(), body.getBottom() + unit * 0.11f, false));
    g.fillEllipse(juce::Rectangle<float>(body.getWidth() * 1.06f, unit * 0.14f).withCentre({ body.getCentreX() + unit * 0.02f, body.getBottom() + unit * 0.04f }));
}

/** Where the speakers of a baffle go: `count` of them in `cloth`. */
std::vector<std::pair<juce::Point<float>, float>> speakerPlaces(juce::Rectangle<float> cloth, int count, int inches)
{
    const float w = cloth.getWidth(), h = cloth.getHeight();
    const float size = inches <= 10 ? 0.9f : 1.0f; // tens leave more baffle round them
    std::vector<std::pair<juce::Point<float>, float>> places;

    if (count >= 4)
    {
        const float r = std::min(w, h) * 0.215f * size;

        for (int i = 0; i < 4; ++i)
            places.push_back({ { cloth.getCentreX() + (i % 2 == 0 ? -1.0f : 1.0f) * std::min(w * 0.235f, r * 1.12f), cloth.getCentreY() + (i < 2 ? -1.0f : 1.0f) * std::min(h * 0.24f, r * 1.12f) }, r });
    }
    else if (count >= 2)
    {
        const float r = std::min(w * 0.225f, h * 0.43f) * size;

        for (const float side : { -1.0f, 1.0f })
            places.push_back({ { cloth.getCentreX() + side * std::min(w * 0.25f, r * 1.14f), cloth.getCentreY() + h * 0.02f }, r });
    }
    else
    {
        places.push_back({ { cloth.getCentreX(), cloth.getCentreY() + h * 0.02f }, std::min(w, h) * 0.41f * size });
    }

    return places;
}

/**
    A baffle behind grille cloth, set back in its frame: the speakers show faintly through the weave,
    the frame shades the cloth along its top and left. `slanted`: the upper half leans back (a 4x12).
*/
void drawBaffle(juce::Graphics& g, juce::Rectangle<float> cloth, int count, int inches, bool slanted, float unit)
{
    juce::Graphics::ScopedSaveState state(g);
    g.reduceClipRegion(cloth.toNearestInt());
    g.setColour(juce::Colour(0xff070608));
    g.fillRect(cloth);

    for (const auto& [centre, radius] : speakerPlaces(cloth, count, inches))
        drawSpeaker(g, centre, radius);

    const auto scale = g.getInternalContext().getPhysicalPixelScaleFactor();
    g.setOpacity(1.0f);
    g.drawImage(clothImage((int) std::ceil(cloth.getWidth() * scale), (int) std::ceil(cloth.getHeight() * scale), (float) scale), cloth, juce::RectanglePlacement::stretchToFit);

    if (slanted)
    {
        // The upper half leans back and faces up a little: more light on it; a seam where the baffle bends.
        const float seam = cloth.getCentreY();
        const auto upper = cloth.withBottom(seam);
        g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(0.09f), upper.getX(), upper.getY(), juce::Colours::white.withAlpha(0.02f), upper.getX(), upper.getBottom(), false));
        g.fillRect(upper);
        const auto lower = cloth.withTop(seam);
        g.setGradientFill(juce::ColourGradient(juce::Colours::black.withAlpha(0.1f), lower.getX(), lower.getY(), juce::Colours::black.withAlpha(0.45f), lower.getX(), lower.getBottom(), false));
        g.fillRect(lower);
        g.setColour(juce::Colours::black.withAlpha(0.6f));
        g.fillRect(cloth.getX(), seam - 1.0f, cloth.getWidth(), 2.0f);
        g.setColour(juce::Colours::white.withAlpha(0.08f));
        g.fillRect(cloth.getX(), seam + 1.0f, cloth.getWidth(), 1.0f);
    }
    else
    {
        g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(0.05f), cloth.getX(), cloth.getY(), juce::Colours::black.withAlpha(0.35f), cloth.getX(), cloth.getBottom(), false));
        g.fillRect(cloth);
    }

    // A faint diagonal sheen across the stretched cloth.
    juce::ColourGradient sheen(juce::Colours::white.withAlpha(0.0f), cloth.getX(), cloth.getBottom(), juce::Colours::white.withAlpha(0.0f), cloth.getRight(), cloth.getY(), false);
    sheen.addColour(0.45, juce::Colours::white.withAlpha(0.0f));
    sheen.addColour(0.55, juce::Colours::white.withAlpha(0.045f));
    sheen.addColour(0.65, juce::Colours::white.withAlpha(0.0f));
    g.setGradientFill(sheen);
    g.fillRect(cloth);

    // The frame stands in front of the cloth: its shadow, deep along the top and the left, faint on the other sides.
    shadeRecess(g, cloth, unit * 0.07f);
    g.setGradientFill(juce::ColourGradient(juce::Colours::black.withAlpha(0.3f), 0.0f, cloth.getBottom(), juce::Colours::transparentBlack, 0.0f, cloth.getBottom() - unit * 0.025f, false));
    g.fillRect(cloth.withTop(cloth.getBottom() - unit * 0.025f));
    g.setGradientFill(juce::ColourGradient(juce::Colours::black.withAlpha(0.3f), cloth.getRight(), 0.0f, juce::Colours::transparentBlack, cloth.getRight() - unit * 0.025f, 0.0f, false));
    g.fillRect(cloth.withLeft(cloth.getRight() - unit * 0.025f));
}

/** Our badge: a chrome-rimmed black plate standing off what is behind it, the cat, "PROWLER" (lit pink when on) and a small note. */
void drawBadge(juce::Graphics& g, juce::Rectangle<float> badge, bool on, const juce::String& note)
{
    juce::Path plate;
    plate.addRoundedRectangle(badge, badge.getHeight() * 0.22f);
    const float h = badge.getHeight();

    // It stands off the cloth on two posts: a soft shadow further away, a darker one close under it.
    juce::DropShadow(juce::Colours::black.withAlpha(0.6f), std::max(2, (int) (h * 0.35f)), { (int) (h * 0.16f), (int) (h * 0.3f) }).drawForPath(g, plate);
    g.setColour(juce::Colours::black.withAlpha(0.55f));
    g.fillRoundedRectangle(badge.translated(h * 0.04f, h * 0.09f), h * 0.22f);

    juce::ColourGradient chrome(juce::Colour(0xfff6f6fa), badge.getX(), badge.getY(), juce::Colour(0xff4a4a52), badge.getX(), badge.getBottom(), false);
    chrome.addColour(0.48, juce::Colour(0xffbdbdc5));
    chrome.addColour(0.5, juce::Colour(0xff76767e));
    g.setGradientFill(chrome);
    g.fillPath(plate);
    const auto face = badge.reduced(h * 0.1f);
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff1c181e), face.getX(), face.getY(), juce::Colour(0xff09080a), face.getX(), face.getBottom(), false));
    g.fillRoundedRectangle(face, h * 0.16f);
    g.setColour(juce::Colours::black.withAlpha(0.6f)); // the rim's shadow on the face
    g.drawLine(face.getX() + h * 0.16f, face.getY() + 1.0f, face.getRight() - h * 0.16f, face.getY() + 1.0f, 1.5f);
    g.setColour(juce::Colours::white.withAlpha(0.7f));
    g.drawLine(badge.getX() + h * 0.22f, badge.getY() + 0.8f, badge.getRight() - h * 0.22f, badge.getY() + 0.8f, 1.0f);

    const auto ink = on ? pink : juce::Colour(0xff6c6c74);
    auto inner = face.reduced(face.getHeight() * 0.14f);

    if (note.isEmpty())
        inner = inner.withSizeKeepingCentre(std::min(inner.getWidth(), inner.getHeight() * 5.2f), inner.getHeight());

    drawPedalIcon(g, inner.removeFromLeft(inner.getHeight() * 1.15f), PedalIcon::catHead, ink, juce::Colour(0xff121014), 79);
    inner.removeFromLeft(inner.getHeight() * 0.15f);
    const auto small = note.isEmpty() ? juce::Rectangle<float>() : inner.removeFromRight(inner.getWidth() * 0.34f);
    g.setFont(font(inner.getHeight() * 0.72f, Weight::bold, 0.12f));

    if (on)
    {
        g.setColour(pink.withAlpha(0.25f)); // a little neon glow
        g.drawFittedText("PROWLER", inner.translated(0.0f, 0.5f).expanded(1.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.6f);
    }

    g.setColour(ink);
    g.drawFittedText("PROWLER", inner.toNearestInt(), juce::Justification::centredLeft, 1, 0.6f);

    if (note.isNotEmpty())
    {
        g.setColour(juce::Colour(0xffb9b6c0));
        g.setFont(font(small.getHeight() * 0.42f, Weight::bold, 0.14f));
        g.drawText(note, small, juce::Justification::centredRight);
    }
}
} // namespace

void drawSlotScreen(juce::Graphics& g, juce::Rectangle<float> area, const juce::String& letter, const juce::String& name, const juce::String& detail,
                    juce::Colour colour, juce::Colour detailColour, bool highlighted)
{
    const float h = area.getHeight();

    // The pocket the screen sits in: a dark rim milled into the panel, lit along its lower lip.
    g.setColour(juce::Colours::white.withAlpha(0.35f));
    g.fillRoundedRectangle(area.expanded(3.0f).translated(0.0f, 1.0f), h * 0.14f + 3.0f);
    g.setColour(juce::Colour(0xff060507));
    g.fillRoundedRectangle(area.expanded(3.0f), h * 0.14f + 3.0f);
    drawGlassScreen(g, area, h * 0.12f, h >= 30.0f);

    if (highlighted)
    {
        g.setColour(pink.withAlpha(0.8f));
        g.drawRoundedRectangle(area.expanded(1.0f), h * 0.12f + 1.0f, 1.4f);
    }

    // The slot's letter in its own cell, then the name over the detail.
    auto inner = area.reduced(h * 0.16f, h * 0.1f);
    const auto cell = inner.removeFromLeft(h * 0.62f);
    g.setColour(colour.withAlpha(0.14f));
    g.fillRoundedRectangle(cell.reduced(0.0f, h * 0.06f), h * 0.1f);
    g.setFont(font(h * 0.5f, Weight::bold));
    drawScreenText(g, letter, cell, juce::Justification::centred, colour.withMultipliedAlpha(0.95f));
    inner.removeFromLeft(h * 0.14f);

    const bool twoLines = detail.isNotEmpty() && h >= 24.0f;
    const auto top = twoLines ? inner.removeFromTop(inner.getHeight() * 0.58f) : inner;
    auto nameFont = font(std::min(top.getHeight() * 0.82f, 17.0f), Weight::bold, 0.02f);
    const float width = juce::GlyphArrangement::getStringWidth(nameFont, name);

    if (width > top.getWidth())
        nameFont = nameFont.withHeight(std::max(nameFont.getHeight() * 0.7f, nameFont.getHeight() * top.getWidth() / width));

    g.setFont(nameFont);
    drawScreenText(g, name, top, juce::Justification::centredLeft, colour);

    if (twoLines)
    {
        g.setFont(font(std::min(inner.getHeight() * 0.8f, 11.5f), Weight::medium));
        drawScreenText(g, detail, inner, juce::Justification::centredLeft, detailColour, false);
    }
}

float ampAspect(int speakers, int inches)
{
    if (speakers <= 0)
        return 2.4f; // a head

    if (speakers >= 4)
        return inches <= 10 ? 1.05f : 1.1f;

    return speakers >= 2 ? 1.46f : 1.2f;
}

AmpHeadParts ampHeadParts(juce::Rectangle<float> b, size_t knobCount, int speakers)
{
    AmpHeadParts parts;
    const float W = b.getWidth(), H = b.getHeight();

    if (speakers <= 0)
    {
        parts.body = b.withTrimmedTop(H * 0.07f).withTrimmedBottom(H * 0.08f).reduced(W * 0.01f, 0.0f);
        const auto front = parts.body.reduced(W * 0.026f, parts.body.getHeight() * 0.07f);
        parts.grille = front.withHeight(front.getHeight() * 0.5f);
        parts.faceplate = front.withTrimmedTop(front.getHeight() * 0.55f);
    }
    else
    {
        // A combo: the control panel across the top, the speakers behind cloth under it.
        parts.body = b.withTrimmedTop(W * 0.045f).withTrimmedBottom(W * 0.04f).reduced(W * 0.01f, 0.0f);
        const auto front = parts.body.reduced(W * 0.04f);
        parts.faceplate = front.withHeight(std::min(front.getWidth() * 0.165f, front.getHeight() * 0.34f));
        parts.cloth = front.withTop(parts.faceplate.getBottom() + W * 0.04f);
    }

    const auto fp = parts.faceplate;
    parts.knobRadius = std::min(fp.getHeight() * 0.2f, fp.getWidth() * 0.0345f);

    // Knobs across the middle of the faceplate.
    const float left = fp.getX() + fp.getWidth() * 0.37f, right = fp.getX() + fp.getWidth() * 0.765f;

    for (size_t i = 0; i < knobCount; ++i)
    {
        const float t = knobCount > 1 ? (float) i / (float) (knobCount - 1) : 0.5f;
        parts.knobs.push_back({ left + (right - left) * t, fp.getCentreY() + fp.getHeight() * 0.08f });
    }

    // Channel buttons A-D in a row, after the input jack.
    const float cw = fp.getHeight() * 0.2f;

    for (int i = 0; i < 4; ++i)
        parts.channels.push_back(juce::Rectangle<float>(cw, cw).withCentre({ fp.getX() + fp.getWidth() * (0.14f + 0.043f * (float) i),
                                                                               fp.getCentreY() + fp.getHeight() * 0.08f }));

    parts.screen = { fp.getX() + fp.getWidth() * 0.105f, fp.getY() + fp.getHeight() * 0.09f, fp.getWidth() * 0.21f, fp.getHeight() * 0.31f };
    parts.normalise = { fp.getX() + fp.getWidth() * 0.825f, fp.getCentreY() + fp.getHeight() * 0.08f };
    parts.power = { fp.getX() + fp.getWidth() * 0.885f, fp.getCentreY() + fp.getHeight() * 0.08f };
    parts.toggleSize = fp.getHeight() * 0.06f;
    return parts;
}

void drawAmpHead(juce::Graphics& g, juce::Rectangle<float> bounds, const AmpHeadLook& look)
{
    const bool combo = look.speakers > 0;
    const auto parts = ampHeadParts(bounds, look.knobs.size(), look.speakers);
    const auto body = parts.body;
    const float W = bounds.getWidth();
    const float unit = combo ? W : W * 0.62f; // sizes of the box's details
    const float corner = unit * (combo ? 0.024f : 0.03f);
    const float wall = unit * 0.011f;         // how far the grille, the panel and the cloth are set back

    // Its shadow on the floor, the feet, then the box: its top (with the handle) and its front.
    drawFloorShadow(g, body, unit);
    castShadow(g, body, corner, { unit * 0.035f, unit * 0.06f }, unit * 0.06f);

    for (const float x : { 0.1f, 0.9f })
        drawFoot(g, juce::Rectangle<float>(unit * 0.1f, unit * 0.035f).withCentre({ body.getX() + body.getWidth() * x, body.getBottom() + unit * 0.012f }));

    const float topDepth = unit * (combo ? 0.04f : 0.045f);
    drawBoxTop(g, body, topDepth, topDepth * 0.45f, corner, 33);
    drawStrapHandle(g, { body.getCentreX(), body.getY() - topDepth * 0.5f }, unit * (combo ? 0.3f : 0.34f), topDepth);
    drawBoxFront(g, body, corner, 9);

    // Pink piping around the front.
    piping(g, body.reduced(unit * 0.018f), corner * 0.7f, std::max(1.5f, unit * 0.0045f));

    if (! combo)
    {
        // The grille window, set back in the frame: the chassis and the valves behind perforated metal.
        const auto grille = parts.grille;
        drawOpening(g, grille, wall);
        const auto scale = g.getInternalContext().getPhysicalPixelScaleFactor();
        g.setOpacity(1.0f);
        g.drawImage(grilleImage((int) std::ceil(grille.getWidth() * scale), (int) std::ceil(grille.getHeight() * scale), look.on && look.power), grille,
                    juce::RectanglePlacement::stretchToFit);
        shadeRecess(g, grille, wall * 2.6f, 0.85f);

        drawBadge(g, juce::Rectangle<float>(grille.getHeight() * 1.0f, grille.getHeight() * 0.3f)
                         .withCentre({ grille.getRight() - grille.getHeight() * 0.8f, grille.getY() + grille.getHeight() * 0.26f }),
                  true, {});
    }
    else
    {
        // The speakers behind their cloth, set back in the frame, and the badge standing off it.
        const auto cloth = parts.cloth;
        drawOpening(g, cloth, wall);
        drawBaffle(g, cloth, look.speakers, look.speakerInches, false, unit);
        const float badgeW = std::min(cloth.getWidth() * 0.24f, unit * 0.24f); // in the corner away from the input cable
        drawBadge(g, juce::Rectangle<float>(badgeW, badgeW * 0.3f).withPosition(cloth.getRight() - badgeW - unit * 0.03f, cloth.getY() + unit * 0.03f), look.on && look.power, {});
    }

    // The control panel: brushed rose gold, set back in the frame and screwed on.
    const auto fp = parts.faceplate;
    drawOpening(g, fp, wall);
    {
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(fp.toNearestInt());
        brushedMetal(g, fp, roseGold, 31);
        shadeRecess(g, fp, wall * 2.2f, 0.6f);
    }

    g.setColour(juce::Colours::white.withAlpha(0.35f)); // light along the plate's lower edge
    g.fillRect(fp.getX() + 1.0f, fp.getBottom() - 1.5f, fp.getWidth() - 2.0f, 1.0f);
    const float screwR = fp.getHeight() * 0.035f;

    for (const auto& s : { fp.getTopLeft().translated(screwR * 2.4f, screwR * 2.4f), fp.getTopRight().translated(-screwR * 2.4f, screwR * 2.4f),
                           fp.getBottomLeft().translated(screwR * 2.4f, -screwR * 2.4f), fp.getBottomRight().translated(-screwR * 2.4f, -screwR * 2.4f) })
        screw(g, s, screwR, 0.6f + s.x * 0.01f);

    const float labelH = std::min(fp.getHeight() * 0.085f, fp.getWidth() * 0.0128f);
    const auto label = [&](const juce::String& text, juce::Point<float> above, float width)
    {
        g.setColour(faceInk);
        g.setFont(font(labelH, Weight::bold, 0.16f));
        g.drawText(text.toUpperCase(), juce::Rectangle<float>(width, labelH * 1.4f).withCentre(above), juce::Justification::centred);
    };

    // Input jack with its cable.
    const juce::Point<float> jack { fp.getX() + fp.getWidth() * 0.06f, fp.getCentreY() + fp.getHeight() * 0.08f };
    label("Input", jack.translated(0.0f, -parts.knobRadius * 1.75f), W * 0.08f);
    const float jr = parts.knobRadius * 0.55f;
    drawJackSocket(g, jack, jr * 0.92f);
    {
        juce::Path cable;
        cable.startNewSubPath(jack);

        if (look.cableEnd.has_value() || combo)
        {
            // Down from the jack to the floor in front of the amp, then along the floor and off the stage.
            const auto end = look.cableEnd.value_or(juce::Point<float> { bounds.getX() - W * 0.1f, bounds.getBottom() - W * 0.004f });
            const juce::Point<float> landing { jack.x - W * 0.03f, end.y };
            cable.cubicTo(jack.translated(0.0f, (end.y - jack.y) * 0.55f), landing.translated(W * 0.025f, -W * 0.004f), landing);
            cable.cubicTo(landing.translated(-W * 0.06f, W * 0.002f), end.translated(W * 0.08f, -W * 0.006f), end);
        }
        else
        {
            cable.cubicTo(jack.translated(0.0f, fp.getHeight() * 0.6f), jack.translated(-W * 0.02f, fp.getHeight() * 1.0f),
                          { bounds.getX() - W * 0.02f, bounds.getBottom() + W * 0.01f });
        }
        g.setColour(juce::Colours::black.withAlpha(0.45f));
        g.strokePath(cable, juce::PathStrokeType(jr * 0.95f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), juce::AffineTransform::translation(jr * 0.3f, jr * 0.5f));
        g.setColour(juce::Colour(0xff121214));
        g.strokePath(cable, juce::PathStrokeType(jr * 0.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour(juce::Colours::white.withAlpha(0.18f));
        g.strokePath(cable, juce::PathStrokeType(jr * 0.18f), juce::AffineTransform::translation(-jr * 0.18f, -jr * 0.1f));

        // The plug barrel in the jack.
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff3a3a40), jack.x - jr * 0.5f, jack.y, juce::Colour(0xff0a0a0c), jack.x + jr * 0.5f, jack.y, false));
        g.fillRoundedRectangle(juce::Rectangle<float>(jr * 0.95f, jr * 1.6f).withCentre(jack.translated(0.0f, jr * 0.5f)), jr * 0.3f);
    }

    // Channel buttons A-D, under the screen that names the channel's capture (the amp's owner draws it).
    for (int i = 0; i < 4; ++i)
    {
        const auto r = parts.channels[(size_t) i];
        const bool lit = i == look.channel;
        const bool loaded = i < (int) look.channelLoaded.size() && look.channelLoaded[(size_t) i];

        // Its light on the plate, then the key: a cap standing off the plate, pink when lit.
        if (lit)
        {
            g.setGradientFill(juce::ColourGradient(pink.withAlpha(0.45f), r.getCentreX(), r.getCentreY(), pink.withAlpha(0.0f), r.getCentreX() + r.getWidth() * 1.4f,
                                                   r.getCentreY(), true));
            g.fillEllipse(r.expanded(r.getWidth() * 0.9f));
        }

        KeycapLook key;
        key.colour = lit ? pink : juce::Colour(0xff1c1c20);
        key.corner = r.getHeight() * 0.18f;
        key.height = r.getHeight() * 0.13f;
        key.glow = lit ? pink : juce::Colour();
        const auto top = drawKeycap(g, r.expanded(0.5f).withRight(r.getRight() + 2.0f).withBottom(r.getBottom() + key.height), key);

        g.setColour(lit ? juce::Colours::black : (loaded ? juce::Colour(0xffe8e8ee) : juce::Colour(0xff6c6c74)));
        g.setFont(font(r.getHeight() * 0.55f, Weight::bold));
        g.drawText(juce::String::charToString((juce::juce_wchar) ('A' + i)), top, juce::Justification::centred);
    }

    // The knobs.
    for (size_t i = 0; i < parts.knobs.size(); ++i)
    {
        const auto c = parts.knobs[i];
        label(look.knobs[i].label, c.translated(0.0f, -parts.knobRadius * 1.75f), W * 0.09f);
        drawPedalKnob(g, c, parts.knobRadius, look.knobs[i].value);
    }

    // Normalise toggle.
    label("Norm", parts.normalise.translated(0.0f, -parts.knobRadius * 1.75f), W * 0.07f);
    drawToggleSwitch(g, parts.normalise, parts.toggleSize * 1.4f, look.normalise ? 0 : 1, 2);

    // The power switch, with the pilot lamp beside it; then the logo.
    label("Power", parts.power.translated(0.0f, -parts.knobRadius * 1.75f), W * 0.07f);
    drawToggleSwitch(g, parts.power, parts.toggleSize * 1.4f, look.power ? 0 : 1, 2);
    drawJewelLed(g, parts.power.translated(fp.getWidth() * 0.026f, parts.knobRadius * 0.15f), parts.knobRadius * 0.2f, look.on && look.power, pink);

    auto logo = juce::Rectangle<float>(fp.getWidth() * 0.075f, fp.getHeight() * 0.6f).withCentre({ fp.getX() + fp.getWidth() * 0.955f, fp.getCentreY() + fp.getHeight() * 0.04f });
    drawPedalIcon(g, logo.removeFromTop(logo.getHeight() * 0.6f), PedalIcon::catHead, faceInk, roseGold, 11);
    g.setColour(faceInk);
    g.setFont(font(logo.getHeight() * 0.62f, Weight::bold, 0.1f));
    g.drawText("DP", logo, juce::Justification::centredTop); // Dark Prowler
}

//==============================================================================
float cabAspect(int speakers, int inches)
{
    if (speakers >= 4)
        return inches <= 10 ? 1.0f : 1.04f;

    return speakers >= 2 ? 1.5f : 1.1f;
}

float cabScale(int speakers, int inches)
{
    // Heights next to a 4x12 (smaller cabs are drawn smaller, but not as small as they really are).
    if (speakers >= 4)
        return inches <= 10 ? 0.9f : 1.0f;

    if (speakers >= 2)
        return inches <= 10 ? 0.64f : 0.7f;

    return inches <= 10 ? 0.62f : 0.7f;
}

juce::Rectangle<float> cabBounds(juce::Rectangle<float> room, int speakers, int inches)
{
    const float full = std::min(room.getHeight(), room.getWidth() / 1.04f); // a 4x12's height here
    const float height = full * cabScale(speakers, inches);
    const float width = std::min(room.getWidth(), height * cabAspect(speakers, inches));
    return { room.getCentreX() - width * 0.5f, room.getBottom() - height, width, height };
}

void drawSpeakerCab(juce::Graphics& g, juce::Rectangle<float> bounds, const CabLook& look)
{
    // A cab seen from the front and a little from above: the top with its strap handle, a thick tolex
    // frame with rolled edges, the baffle and its cloth set back inside it, chrome corners, a kick plate
    // and our badge standing off the cloth.
    const float W = bounds.getWidth(), H = bounds.getHeight();
    const float unit = std::min(W, H * 1.04f); // sizes of the details: the same on a wide, low cab
    const bool big = look.speakers >= 4;
    const float topDepth = unit * 0.05f;
    const auto body = bounds.withTrimmedTop(unit * 0.085f).withTrimmedBottom(unit * 0.06f).reduced(unit * 0.01f, 0.0f);
    const float corner = unit * 0.02f;
    const float wall = unit * 0.012f;

    drawFloorShadow(g, body, unit);

    // Casters under a big cab, rubber feet under a small one.
    for (const float x : { 0.1f, 0.9f })
    {
        const juce::Point<float> at { body.getX() + body.getWidth() * x, body.getBottom() + unit * 0.025f };

        if (big)
        {
            const auto wheel = circle(at, unit * 0.028f);
            g.setColour(juce::Colours::black.withAlpha(0.5f));
            g.fillEllipse(wheel.withY(wheel.getBottom() - wheel.getHeight() * 0.18f).withHeight(wheel.getHeight() * 0.36f).expanded(wheel.getWidth() * 0.3f, 0.0f));
            g.setGradientFill(juce::ColourGradient(juce::Colour(0xff3a3a40), wheel.getX(), wheel.getY(), juce::Colour(0xff050506), wheel.getRight(), wheel.getBottom(), false));
            g.fillEllipse(wheel);
            g.setColour(juce::Colour(0xff8a8a92));
            g.fillEllipse(circle(wheel.getCentre(), wheel.getWidth() * 0.12f));
        }
        else
        {
            drawFoot(g, juce::Rectangle<float>(unit * 0.11f, unit * 0.04f).withCentre(at.translated(0.0f, -unit * 0.012f)));
        }
    }

    castShadow(g, body.withTrimmedTop(-topDepth), corner, { unit * 0.02f, unit * 0.035f }, unit * 0.04f);
    drawBoxTop(g, body, topDepth, topDepth * 0.45f, corner, 33);
    drawStrapHandle(g, { body.getCentreX(), body.getY() - topDepth * 0.5f }, unit * 0.3f, topDepth);
    drawBoxFront(g, body, corner, 21);

    // The baffle, set back in the frame behind its cloth (a 4x12's upper half leans back).
    const auto cloth = body.reduced(unit * 0.065f, unit * 0.065f).withTrimmedBottom(unit * 0.03f);
    piping(g, cloth.expanded(unit * 0.012f + wall), 4.0f, std::max(1.5f, unit * 0.004f));
    drawOpening(g, cloth, wall);
    drawBaffle(g, cloth, look.speakers, look.inches, big && look.inches > 10, unit);

    // Kick plate along the bottom of the frame: dark brushed metal, four screws.
    {
        const auto kick = juce::Rectangle<float>(cloth.getX() - unit * 0.02f, cloth.getBottom() + unit * 0.037f, cloth.getWidth() + unit * 0.04f, unit * 0.033f);
        g.setColour(juce::Colours::black.withAlpha(0.5f));
        g.fillRoundedRectangle(kick.translated(1.0f, 2.0f), kick.getHeight() * 0.2f);
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff4c4c54), kick.getX(), kick.getY(), juce::Colour(0xff17171b), kick.getX(), kick.getBottom(), false));
        g.fillRoundedRectangle(kick, kick.getHeight() * 0.2f);
        juce::Random random(5);

        for (float y = kick.getY() + 1.0f; y < kick.getBottom() - 1.0f; y += 1.5f)
        {
            g.setColour(juce::Colours::white.withAlpha(0.03f + 0.04f * random.nextFloat()));
            g.fillRect(kick.getX() + 2.0f, y, kick.getWidth() - 4.0f, 0.7f);
        }

        g.setColour(juce::Colours::white.withAlpha(0.3f));
        g.fillRect(kick.getX() + 3.0f, kick.getY() + 0.5f, kick.getWidth() - 6.0f, 0.8f);

        for (int k = 0; k < 4; ++k)
            drawScrew(g, { kick.getX() + kick.getWidth() * (0.06f + 0.293f * (float) k), kick.getCentreY() }, std::max(1.6f, kick.getHeight() * 0.18f),
                      (juce::uint32) (31 + k * 53));
    }

    // The badge: centred at the top of the cloth (between the speakers), or in its corner over a single speaker.
    const float badgeW = std::min(unit * 0.4f, cloth.getWidth() * 0.42f);
    const auto badge = look.speakers == 1 ? juce::Rectangle<float>(badgeW * 0.9f, badgeW * 0.9f * 0.2375f).withPosition(cloth.getX() + unit * 0.03f, cloth.getY() + unit * 0.03f)
                                          : juce::Rectangle<float>(badgeW, badgeW * 0.2375f).withCentre({ cloth.getCentreX(), cloth.getY() + unit * 0.075f });
    drawBadge(g, badge, look.on, juce::String(look.speakers) + "x" + juce::String(look.inches));

    for (int q = 0; q < 4; ++q)
        chromeCorner(g, q == 0 ? body.getTopLeft() : q == 1 ? body.getTopRight() : q == 2 ? body.getBottomRight() : body.getBottomLeft(), unit * 0.1f, q);

    // Light from a spot above the stage: brighter near the top, falling off towards the floor.
    g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(0.06f), body.getCentreX(), body.getY(), juce::Colours::transparentWhite, body.getCentreX(),
                                           body.getY() + body.getHeight() * 0.7f, true));
    g.fillRoundedRectangle(body, corner);
}

//==============================================================================
void drawPedalboard(juce::Graphics& g, juce::Rectangle<float> r)
{
    // A touring board: black anodised aluminium side rails with end caps and screws, slats with gaps
    // (brushed, a little light along their front edges), rubber feet, and a pink LED strip under the
    // front edge lighting the floor and the gaps.
    const float corner = 10.0f;

    // Underglow on the floor, then the board's shadow.
    g.setGradientFill(juce::ColourGradient(pink.withAlpha(0.22f), r.getCentreX(), r.getBottom(), pink.withAlpha(0.0f), r.getCentreX(),
                                           r.getBottom() + 46.0f, false));
    g.fillRect(r.getX() + 20.0f, r.getBottom() - 4.0f, r.getWidth() - 40.0f, 50.0f);
    castShadow(g, r, corner, { 0.0f, 10.0f }, 18.0f);

    // Rubber feet at the corners.
    for (const float x : { r.getX() + 24.0f, r.getRight() - 24.0f })
    {
        g.setColour(juce::Colour(0xff050506));
        g.fillRoundedRectangle(x - 14.0f, r.getBottom() - 3.0f, 28.0f, 8.0f, 3.0f);
    }

    // Frame: anodised black, with a satin sheen from the top.
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff2c2b31), r.getX(), r.getY(), juce::Colour(0xff0e0d10), r.getX(), r.getBottom(), false));
    g.fillRoundedRectangle(r, corner);

    // Slats with gaps (the deck pedals sit on). The gaps glow faintly pink from the strip below.
    const auto deck = r.reduced(22.0f, 14.0f);
    const int slats = 8;
    const float gap = 6.0f;
    const float slatH = (deck.getHeight() - gap * (float) (slats - 1)) / (float) slats;

    for (int i = 0; i < slats; ++i)
    {
        const auto slat = juce::Rectangle<float>(deck.getX(), deck.getY() + (float) i * (slatH + gap), deck.getWidth(), slatH);

        if (i < slats - 1)
        {
            const auto gapArea = slat.withY(slat.getBottom()).withHeight(gap);
            g.setColour(juce::Colour(0xff060507));
            g.fillRect(gapArea);
            g.setGradientFill(juce::ColourGradient(pink.withAlpha(0.05f + 0.035f * (float) i), gapArea.getCentreX(), gapArea.getCentreY(),
                                                   pink.withAlpha(0.0f), gapArea.getX(), gapArea.getCentreY(), true));
            g.fillRect(gapArea);
        }

        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(slat.toNearestInt());
        brushedMetal(g, slat, juce::Colour(0xff3e3e46), 100 + (juce::uint32) i);

        // Each slat's rounded front edge: bright at the top, a dark lip at the bottom.
        g.setColour(juce::Colours::white.withAlpha(0.22f));
        g.fillRect(slat.withHeight(1.0f));
        g.setColour(juce::Colours::white.withAlpha(0.06f));
        g.fillRect(slat.withHeight(3.0f).translated(0.0f, 1.0f));
        g.setColour(juce::Colours::black.withAlpha(0.45f));
        g.fillRect(slat.withTop(slat.getBottom() - 2.0f));
    }

    // Side rails: anodised black bars over the slat ends, with end caps.
    for (const bool left : { true, false })
    {
        const auto rail = left ? r.withWidth(18.0f) : r.withLeft(r.getRight() - 18.0f);
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff36353c), rail.getX(), rail.getY(), juce::Colour(0xff0c0b0e), rail.getRight(), rail.getY(), false));
        g.fillRoundedRectangle(rail, corner);
        g.setColour(juce::Colours::white.withAlpha(0.1f));
        g.drawLine(rail.getX() + (left ? 2.0f : 1.0f), rail.getY() + corner, rail.getX() + (left ? 2.0f : 1.0f), rail.getBottom() - corner, 1.0f);

        for (const bool top : { true, false })
        {
            const auto cap = juce::Rectangle<float>(rail.getX() - 1.0f, top ? rail.getY() - 1.0f : rail.getBottom() - 15.0f, rail.getWidth() + 2.0f, 16.0f);
            g.setGradientFill(juce::ColourGradient(juce::Colour(0xff1c1b20), cap.getX(), cap.getY(), juce::Colour(0xff050506), cap.getX(), cap.getBottom(), false));
            g.fillRoundedRectangle(cap, 6.0f);
        }

        for (int i = 0; i < 3; ++i)
            drawScrew(g, { rail.getCentreX(), r.getY() + r.getHeight() * (0.22f + 0.28f * (float) i) }, 3.2f, (juce::uint32) (11 + i * 29 + (left ? 0 : 7)));
    }

    g.setColour(juce::Colours::white.withAlpha(0.08f));
    g.drawRoundedRectangle(r.reduced(0.5f), corner, 1.0f);

    // The LED strip's light along the front edge.
    g.setGradientFill(juce::ColourGradient(pink.withAlpha(0.55f), r.getCentreX(), r.getBottom(), pink.withAlpha(0.0f), r.getCentreX(), r.getBottom() - 10.0f, false));
    g.fillRect(r.getX() + 24.0f, r.getBottom() - 10.0f, r.getWidth() - 48.0f, 10.0f);
}

} // namespace dsg::ui

namespace dsg::ui
{

juce::Colour plateInk()
{
    return faceInk;
}

void drawPlateLabel(juce::Graphics& g, const juce::String& text, juce::Point<float> centre, float height)
{
    g.setColour(faceInk);
    g.setFont(font(height, Weight::bold, 0.16f));
    const float width = juce::GlyphArrangement::getStringWidth(font(height, Weight::bold, 0.16f), text.toUpperCase()) + height;
    g.drawText(text.toUpperCase(), juce::Rectangle<float>(width, height * 1.4f).withCentre(centre), juce::Justification::centred);
}

void drawRoseGoldPlate(juce::Graphics& g, juce::Rectangle<float> fp, juce::uint32 seed)
{
    juce::Path plate;
    plate.addRoundedRectangle(fp, 5.0f);
    juce::DropShadow(juce::Colours::black.withAlpha(0.7f), 14, { 0, 5 }).drawForPath(g, plate);
    {
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(plate);
        brushedMetal(g, fp, roseGold, seed);
    }

    g.setColour(juce::Colours::white.withAlpha(0.5f));
    g.drawLine(fp.getX() + 5.0f, fp.getY() + 1.0f, fp.getRight() - 5.0f, fp.getY() + 1.0f, 1.0f);
    g.setColour(juce::Colours::black.withAlpha(0.45f));
    g.drawRoundedRectangle(fp, 5.0f, 1.0f);
    const float screwR = juce::jlimit(2.5f, 5.0f, std::min(fp.getWidth(), fp.getHeight()) * 0.03f);

    for (const auto& s : { fp.getTopLeft().translated(screwR * 2.4f, screwR * 2.4f), fp.getTopRight().translated(-screwR * 2.4f, screwR * 2.4f),
                           fp.getBottomLeft().translated(screwR * 2.4f, -screwR * 2.4f), fp.getBottomRight().translated(-screwR * 2.4f, -screwR * 2.4f) })
        screw(g, s, screwR, 0.6f + s.x * 0.01f);
}

void drawSigil(juce::Graphics& g, juce::Point<float> c, float r, juce::Colour colour)
{
    g.setColour(colour);
    const float line = std::max(1.0f, r * 0.006f);

    g.drawEllipse(circle(c, r), line);
    g.drawEllipse(circle(c, r * 0.94f), line * 0.6f);
    g.drawEllipse(circle(c, r * 0.42f), line);

    // A tall diamond through the rings, and a smaller one turned on its side.
    juce::Path diamond;
    diamond.startNewSubPath(c.x, c.y - r * 1.12f);
    diamond.lineTo(c.x + r * 0.5f, c.y);
    diamond.lineTo(c.x, c.y + r * 1.12f);
    diamond.lineTo(c.x - r * 0.5f, c.y);
    diamond.closeSubPath();
    diamond.startNewSubPath(c.x - r * 0.72f, c.y);
    diamond.lineTo(c.x, c.y - r * 0.28f);
    diamond.lineTo(c.x + r * 0.72f, c.y);
    diamond.lineTo(c.x, c.y + r * 0.28f);
    diamond.closeSubPath();
    g.strokePath(diamond, juce::PathStrokeType(line));

    // Crossing lines and a crescent at the top.
    g.drawLine(c.x - r, c.y, c.x + r, c.y, line * 0.6f);
    g.drawLine(c.x, c.y - r * 1.25f, c.x, c.y + r * 1.25f, line * 0.6f);
    juce::Path crescent;
    crescent.addCentredArc(c.x, c.y - r * 0.66f, r * 0.14f, r * 0.14f, 0.0f, pi * 0.65f, pi * 1.35f, true);
    g.strokePath(crescent, juce::PathStrokeType(line * 1.4f));

    // Dots on the outer ring.
    for (int i = 0; i < 12; ++i)
    {
        const float a = (float) i / 12.0f * 2.0f * pi + pi / 12.0f;
        const float d = i % 3 == 0 ? r * 0.035f : r * 0.018f;
        g.fillEllipse(circle({ c.x + std::cos(a) * r * 1.06f, c.y + std::sin(a) * r * 1.06f }, d));
    }
}

void drawStage(juce::Graphics& g, juce::Rectangle<float> b, float floorY, juce::uint32 seed)
{
    const bool dark = currentTheme().name == "Dark";
    juce::Graphics::ScopedSaveState state(g);
    g.reduceClipRegion(b.toNearestInt());

    // The back wall.
    g.setGradientFill(juce::ColourGradient(dark ? juce::Colour(0xff141217) : juce::Colour(0xffe9e4e7), b.getX(), b.getY(),
                                           dark ? juce::Colour(0xff09080a) : juce::Colour(0xffd9d2d6), b.getX(), floorY, false));
    g.fillRect(b.withBottom(floorY));

    // A stage curtain on the back wall: soft vertical folds, lit and in shade.
    {
        const float fold = std::max(28.0f, b.getWidth() / 26.0f);
        juce::Random folds((juce::int64) seed * 3 + 1);

        for (float x = b.getX() - fold * folds.nextFloat(); x < b.getRight(); x += fold)
        {
            const float w = fold * (0.8f + 0.4f * folds.nextFloat());
            juce::ColourGradient pleat(juce::Colours::black.withAlpha(dark ? 0.35f : 0.06f), x, 0.0f, juce::Colours::black.withAlpha(dark ? 0.35f : 0.06f), x + w,
                                       0.0f, false);
            pleat.addColour(0.45, juce::Colours::white.withAlpha(dark ? 0.035f : 0.12f));
            g.setGradientFill(pleat);
            g.fillRect(juce::Rectangle<float>(x, b.getY(), w, floorY - b.getY()));
        }
    }

    // The sigil, barely there, behind the gear.
    drawSigil(g, { b.getCentreX(), b.getY() + (floorY - b.getY()) * 0.5f }, (floorY - b.getY()) * 0.42f,
              (dark ? pink : juce::Colour(0xff8a2a5c)).withAlpha(dark ? 0.07f : 0.08f));

    // Two spotlights from above, crossing on the gear: cones of light in the haze.
    for (const float side : { -1.0f, 1.0f })
    {
        const juce::Point<float> lamp { b.getCentreX() + side * b.getWidth() * 0.42f, b.getY() - 10.0f };
        const juce::Point<float> target { b.getCentreX() - side * b.getWidth() * 0.08f, floorY };
        const float spread = b.getWidth() * 0.2f;
        juce::Path cone;
        cone.startNewSubPath(lamp.translated(-8.0f, 0.0f));
        cone.lineTo(lamp.translated(8.0f, 0.0f));
        cone.lineTo(target.translated(spread, 0.0f));
        cone.lineTo(target.translated(-spread, 0.0f));
        cone.closeSubPath();
        g.setGradientFill(juce::ColourGradient(pink.withAlpha(dark ? 0.1f : 0.06f), lamp.x, lamp.y, pink.withAlpha(0.0f), target.x, target.y, false));
        g.fillPath(cone);
    }

    // Haze from a light above.
    juce::ColourGradient haze(pink.withAlpha(dark ? 0.13f : 0.08f), b.getCentreX(), b.getY() - b.getHeight() * 0.1f, pink.withAlpha(0.0f), b.getCentreX(),
                              b.getY() + b.getHeight() * 0.75f, true);
    g.setGradientFill(haze);
    g.fillRect(b);

    // The floor: black stage boards in perspective, glossy, with a pool of light under the gear.
    const auto floor = b.withTop(floorY);
    g.setGradientFill(juce::ColourGradient(dark ? juce::Colour(0xff121014) : juce::Colour(0xffcfc7cc), b.getX(), floorY,
                                           dark ? juce::Colour(0xff040405) : juce::Colour(0xffbdb3b9), b.getX(), b.getBottom(), false));
    g.fillRect(floor);

    {
        juce::Graphics::ScopedSaveState floorState(g);
        g.reduceClipRegion(floor.toNearestInt());
        const juce::Point<float> vanish { b.getCentreX(), floorY - b.getHeight() * 1.2f }; // the boards run towards the back

        for (int i = -14; i <= 14; ++i)
        {
            const float x = b.getCentreX() + (float) i * b.getWidth() * 0.075f;
            const juce::Point<float> front { x, b.getBottom() + 20.0f };
            const float t = (floorY - vanish.y) / (front.y - vanish.y);
            const juce::Point<float> back { vanish.x + (front.x - vanish.x) * t, floorY };
            g.setColour(juce::Colours::black.withAlpha(dark ? 0.45f : 0.08f));
            g.drawLine(back.x, back.y, front.x, front.y, 1.2f);
            g.setColour(juce::Colours::white.withAlpha(dark ? 0.025f : 0.25f));
            g.drawLine(back.x + 1.5f, back.y, front.x + 2.0f, front.y, 0.8f);
        }

        g.setGradientFill(juce::ColourGradient(pink.withAlpha(dark ? 0.12f : 0.07f), b.getCentreX(), floorY + floor.getHeight() * 0.3f, pink.withAlpha(0.0f),
                                               b.getCentreX() + b.getWidth() * 0.4f, floorY + floor.getHeight() * 0.3f, true));
        g.fillRect(floor);
        g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(dark ? 0.05f : 0.2f), b.getCentreX(), floorY, juce::Colours::transparentWhite,
                                               b.getCentreX(), floorY + floor.getHeight() * 0.5f, false));
        g.fillRect(floor);
    }

    g.setColour(juce::Colours::black.withAlpha(dark ? 0.6f : 0.15f));
    g.fillRect(b.getX(), floorY, b.getWidth(), 1.5f);

    // Dust in the light.
    juce::Random random((juce::int64) seed);

    for (int i = 0; i < 60; ++i)
    {
        const juce::Point<float> p { b.getX() + random.nextFloat() * b.getWidth(), b.getY() + random.nextFloat() * (floorY - b.getY()) };
        const float fall = 1.0f - std::abs(p.x - b.getCentreX()) / (b.getWidth() * 0.5f);
        g.setColour((dark ? juce::Colours::white : pink).withAlpha(0.05f * fall * random.nextFloat()));
        g.fillEllipse(circle(p, 0.6f + random.nextFloat() * 1.2f));
    }
}

} // namespace dsg::ui
