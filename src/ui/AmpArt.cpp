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

    juce::DropShadow(juce::Colours::black.withAlpha(0.6f), (int) (size * 0.25f), { (int) (size * 0.05f), (int) (size * 0.1f) }).drawForPath(g, p);
    juce::ColourGradient chrome(juce::Colour(0xfff6f6f8), corner.x, corner.y, juce::Colour(0xff4a4a52), corner.x + sx * size, corner.y + sy * size, false);
    chrome.addColour(0.45, juce::Colour(0xffa9a9b2));
    chrome.addColour(0.55, juce::Colour(0xff6c6c74));
    g.setGradientFill(chrome);
    g.fillPath(p);
    g.setColour(juce::Colours::black.withAlpha(0.45f));
    g.strokePath(p, juce::PathStrokeType(size * 0.03f));

    for (const auto& rivet : { juce::Point<float>(corner.x + sx * size * 0.62f, corner.y + sy * size * 0.18f),
                               juce::Point<float>(corner.x + sx * size * 0.18f, corner.y + sy * size * 0.62f) })
    {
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

    // Inner frame shadow.
    g.setColour(juce::Colours::black.withAlpha(0.6f));
    g.drawRect(r, 3.0f);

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

AmpHeadParts ampHeadParts(juce::Rectangle<float> b, size_t knobCount)
{
    AmpHeadParts parts;
    const float W = b.getWidth(), H = b.getHeight();
    parts.body = b.withTrimmedTop(H * 0.07f).withTrimmedBottom(H * 0.08f).reduced(W * 0.01f, 0.0f);
    const auto front = parts.body.reduced(W * 0.026f, parts.body.getHeight() * 0.07f);
    parts.grille = front.withHeight(front.getHeight() * 0.5f);
    parts.faceplate = front.withTrimmedTop(front.getHeight() * 0.55f);

    const auto fp = parts.faceplate;
    parts.knobRadius = std::min(fp.getHeight() * 0.2f, W * 0.032f);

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

    parts.normalise = { fp.getX() + fp.getWidth() * 0.825f, fp.getCentreY() + fp.getHeight() * 0.08f };
    parts.power = { fp.getX() + fp.getWidth() * 0.885f, fp.getCentreY() + fp.getHeight() * 0.08f };
    parts.toggleSize = fp.getHeight() * 0.06f;
    return parts;
}

void drawAmpHead(juce::Graphics& g, juce::Rectangle<float> bounds, const AmpHeadLook& look)
{
    const auto parts = ampHeadParts(bounds, look.knobs.size());
    const auto body = parts.body;
    const float W = bounds.getWidth();
    const float corner = W * 0.018f;

    // Feet, shadow, then the cabinet.
    for (const float x : { 0.12f, 0.88f })
    {
        const auto foot = juce::Rectangle<float>(W * 0.07f, bounds.getHeight() * 0.06f).withCentre({ body.getX() + body.getWidth() * x, body.getBottom() + bounds.getHeight() * 0.02f });
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff26262b), foot.getX(), foot.getY(), juce::Colour(0xff050506), foot.getX(), foot.getBottom(), false));
        g.fillRoundedRectangle(foot, foot.getHeight() * 0.35f);
    }

    castShadow(g, body, corner, { W * 0.02f, W * 0.035f }, W * 0.04f);
    tolexBox(g, body, corner, 9);

    // Leather handle on top, with chrome end caps.
    const auto handle = juce::Rectangle<float>(W * 0.2f, bounds.getHeight() * 0.06f).withCentre({ body.getCentreX(), body.getY() - bounds.getHeight() * 0.018f });

    for (const float x : { handle.getX(), handle.getRight() })
    {
        // Chrome brackets the strap goes through.
        const auto cap = juce::Rectangle<float>(handle.getHeight() * 1.5f, handle.getHeight() * 1.1f).withCentre({ x, body.getY() + handle.getHeight() * 0.1f });
        g.setColour(juce::Colours::black.withAlpha(0.5f));
        g.fillRoundedRectangle(cap.translated(1.0f, 2.0f), cap.getHeight() * 0.3f);
        juce::ColourGradient chrome(juce::Colour(0xfff4f4f8), cap.getX(), cap.getY(), juce::Colour(0xff3c3c44), cap.getX(), cap.getBottom(), false);
        chrome.addColour(0.5, juce::Colour(0xff9a9aa2));
        g.setGradientFill(chrome);
        g.fillRoundedRectangle(cap, cap.getHeight() * 0.3f);
        screw(g, cap.getCentre(), cap.getHeight() * 0.16f, 0.9f);
    }

    juce::Path strap;
    strap.addRoundedRectangle(handle.reduced(handle.getHeight() * 0.35f, 0.0f), handle.getHeight() * 0.45f);
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff3a3134), handle.getX(), handle.getY(), juce::Colour(0xff0b090a), handle.getX(), handle.getBottom(), false));
    g.fillPath(strap);
    g.setColour(pink.withAlpha(0.55f));
    const auto stitch = handle.reduced(handle.getHeight() * 0.7f, handle.getHeight() * 0.22f);
    const float dashes[] { 3.0f, 2.5f };
    juce::Path stitchPath;
    stitchPath.addRoundedRectangle(stitch, stitch.getHeight() * 0.45f);
    juce::Path dashed;
    juce::PathStrokeType(0.9f).createDashedStroke(dashed, stitchPath, dashes, 2);
    g.fillPath(dashed);
    g.setColour(juce::Colours::white.withAlpha(0.14f));
    g.drawLine(handle.getX() + handle.getHeight(), handle.getY() + 2.0f, handle.getRight() - handle.getHeight(), handle.getY() + 2.0f, 1.0f);

    // Pink piping around the front.
    piping(g, body.reduced(W * 0.012f), corner * 0.8f, std::max(1.5f, W * 0.003f));

    // Grille window with the valves.
    {
        const auto grille = parts.grille;
        const auto scale = g.getInternalContext().getPhysicalPixelScaleFactor();
        g.setOpacity(1.0f);
        g.drawImage(grilleImage((int) std::ceil(grille.getWidth() * scale), (int) std::ceil(grille.getHeight() * scale), look.on && look.power), grille,
                    juce::RectanglePlacement::stretchToFit);
        g.setColour(juce::Colours::black.withAlpha(0.7f));
        g.drawRect(grille.expanded(1.0f), 2.0f);

        // Brand badge on the grille: a chrome plate with the cat and the name.
        const auto badge = juce::Rectangle<float>(grille.getHeight() * 1.0f, grille.getHeight() * 0.3f)
                               .withCentre({ grille.getRight() - grille.getHeight() * 0.8f, grille.getY() + grille.getHeight() * 0.26f });
        juce::Path plate;
        plate.addRoundedRectangle(badge, badge.getHeight() * 0.2f);
        juce::DropShadow(juce::Colours::black.withAlpha(0.7f), (int) (badge.getHeight() * 0.2f), { 0, (int) (badge.getHeight() * 0.08f) }).drawForPath(g, plate);
        juce::ColourGradient chrome(juce::Colour(0xfff2f2f6), badge.getX(), badge.getY(), juce::Colour(0xff55555d), badge.getX(), badge.getBottom(), false);
        chrome.addColour(0.5, juce::Colour(0xffb2b2ba));
        chrome.addColour(0.52, juce::Colour(0xff7c7c84));
        g.setGradientFill(chrome);
        g.fillPath(plate);
        g.setColour(juce::Colour(0xff121014));
        g.fillRoundedRectangle(badge.reduced(badge.getHeight() * 0.1f), badge.getHeight() * 0.15f);
        auto inner = badge.reduced(badge.getHeight() * 0.2f);
        const float textW = inner.getHeight() * 1.5f, iconW = inner.getHeight() * 1.05f;
        auto row = inner.withSizeKeepingCentre(iconW + textW, inner.getHeight());
        drawPedalIcon(g, row.removeFromLeft(iconW), PedalIcon::catHead, pink, juce::Colour(0xff121014), 77);
        g.setColour(pink);
        g.setFont(font(inner.getHeight() * 0.7f, Weight::bold, 0.08f));
        g.drawText("D'S", row, juce::Justification::centred);
    }

    // The faceplate: brushed rose gold, bevelled, screwed on.
    const auto fp = parts.faceplate;
    {
        juce::Path plate;
        plate.addRoundedRectangle(fp, 4.0f);
        juce::DropShadow(juce::Colours::black.withAlpha(0.7f), 8, { 0, 3 }).drawForPath(g, plate);
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(plate);
        brushedMetal(g, fp, roseGold, 31);
    }

    g.setColour(juce::Colours::white.withAlpha(0.5f));
    g.drawLine(fp.getX() + 4.0f, fp.getY() + 1.0f, fp.getRight() - 4.0f, fp.getY() + 1.0f, 1.0f);
    g.setColour(juce::Colours::black.withAlpha(0.45f));
    g.drawRoundedRectangle(fp, 4.0f, 1.0f);
    const float screwR = fp.getHeight() * 0.035f;

    for (const auto& s : { fp.getTopLeft().translated(screwR * 2.4f, screwR * 2.4f), fp.getTopRight().translated(-screwR * 2.4f, screwR * 2.4f),
                           fp.getBottomLeft().translated(screwR * 2.4f, -screwR * 2.4f), fp.getBottomRight().translated(-screwR * 2.4f, -screwR * 2.4f) })
        screw(g, s, screwR, 0.6f + s.x * 0.01f);

    const float labelH = fp.getHeight() * 0.085f;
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
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xfff0f0f4), jack.x - jr, jack.y - jr, juce::Colour(0xff45454c), jack.x + jr, jack.y + jr, false));
    g.fillEllipse(circle(jack, jr));
    g.setColour(juce::Colour(0xff0a0a0c));
    g.fillEllipse(circle(jack, jr * 0.55f));
    {
        juce::Path cable;
        cable.startNewSubPath(jack);

        if (look.cableEnd.has_value())
        {
            // Down from the jack to the floor in front of the amp, then along the floor and off the stage.
            const auto end = *look.cableEnd;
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

    // Channel buttons A-D.
    label("Channel", { (parts.channels.front().getCentreX() + parts.channels.back().getCentreX()) * 0.5f,
                       parts.channels.front().getY() - labelH * 1.2f }, W * 0.16f);

    for (int i = 0; i < 4; ++i)
    {
        const auto r = parts.channels[(size_t) i];
        const bool lit = i == look.channel;
        const bool loaded = i < (int) look.channelLoaded.size() && look.channelLoaded[(size_t) i];
        g.setColour(juce::Colours::black.withAlpha(0.45f));
        g.fillRoundedRectangle(r.translated(0.0f, 1.5f), r.getHeight() * 0.18f);
        g.setGradientFill(juce::ColourGradient(lit ? pink.brighter(0.3f) : juce::Colour(0xff2a2a2f), r.getX(), r.getY(), lit ? pink.darker(0.3f) : juce::Colour(0xff0f0f12),
                                               r.getX(), r.getBottom(), false));
        g.fillRoundedRectangle(r, r.getHeight() * 0.18f);

        if (lit)
        {
            g.setGradientFill(juce::ColourGradient(pink.withAlpha(0.45f), r.getCentreX(), r.getCentreY(), pink.withAlpha(0.0f), r.getCentreX() + r.getWidth() * 1.4f,
                                                   r.getCentreY(), true));
            g.fillEllipse(r.expanded(r.getWidth() * 0.9f));
        }

        g.setColour(lit ? juce::Colours::black : (loaded ? juce::Colour(0xffe8e8ee) : juce::Colour(0xff6c6c74)));
        g.setFont(font(r.getHeight() * 0.55f, Weight::bold));
        g.drawText(juce::String::charToString((juce::juce_wchar) ('A' + i)), r, juce::Justification::centred);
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
    g.drawText("D'S", logo, juce::Justification::centredTop);
}

//==============================================================================
void drawSpeakerCab(juce::Graphics& g, juce::Rectangle<float> bounds, const CabLook& look)
{
    // A 4x12 seen from the front and a little from above: the top with its strap handle, a thick tolex
    // frame, salt-and-pepper cloth over an angled upper baffle, a big chrome logo, a kick plate, casters.
    const float W = bounds.getWidth(), H = bounds.getHeight();
    const float topDepth = H * 0.05f;
    const auto body = bounds.withTrimmedTop(H * 0.085f).withTrimmedBottom(H * 0.06f).reduced(W * 0.01f, 0.0f);
    const float corner = W * 0.02f;

    // Casters
    for (const float x : { 0.1f, 0.9f })
    {
        const auto wheel = circle({ body.getX() + body.getWidth() * x, body.getBottom() + H * 0.025f }, H * 0.028f);
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff3a3a40), wheel.getX(), wheel.getY(), juce::Colour(0xff050506), wheel.getRight(), wheel.getBottom(), false));
        g.fillEllipse(wheel);
        g.setColour(juce::Colour(0xff8a8a92));
        g.fillEllipse(circle(wheel.getCentre(), wheel.getWidth() * 0.12f));
    }

    castShadow(g, body.withTrimmedTop(-topDepth), corner, { W * 0.02f, W * 0.035f }, W * 0.04f);

    // The top, seen a little from above: a lighter band of tolex narrowing towards the back.
    {
        juce::Path top;
        top.startNewSubPath(body.getX() + corner, body.getY());
        top.lineTo(body.getRight() - corner, body.getY());
        top.lineTo(body.getRight() - W * 0.04f, body.getY() - topDepth);
        top.lineTo(body.getX() + W * 0.04f, body.getY() - topDepth);
        top.closeSubPath();
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(top);
        g.setOpacity(1.0f);
        g.drawImage(tolexSurface((int) body.getWidth(), (int) topDepth + 2, 33), body.withY(body.getY() - topDepth).withHeight(topDepth + 1.0f));
        g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(0.16f), 0.0f, body.getY() - topDepth, juce::Colours::white.withAlpha(0.04f), 0.0f,
                                               body.getY(), false));
        g.fillPath(top);
    }

    // The strap handle on top: leather between two chrome end caps.
    {
        const float hw = W * 0.26f, hy = body.getY() - topDepth * 0.55f;
        const auto strap = juce::Rectangle<float>(hw, topDepth * 0.5f).withCentre({ body.getCentreX(), hy - topDepth * 0.15f });
        g.setColour(juce::Colours::black.withAlpha(0.5f));
        g.fillRoundedRectangle(strap.translated(0.0f, topDepth * 0.2f), strap.getHeight() * 0.5f);
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff3a2a30), strap.getX(), strap.getY(), juce::Colour(0xff120c0f), strap.getX(), strap.getBottom(), false));
        g.fillRoundedRectangle(strap, strap.getHeight() * 0.5f);
        g.setColour(juce::Colours::white.withAlpha(0.1f));
        g.drawLine(strap.getX() + 6.0f, strap.getY() + 1.0f, strap.getRight() - 6.0f, strap.getY() + 1.0f, 1.0f);

        for (const float x : { strap.getX() - W * 0.015f, strap.getRight() - W * 0.015f })
        {
            const auto cap = juce::Rectangle<float>(x, strap.getY() - topDepth * 0.05f, W * 0.03f, topDepth * 0.6f);
            g.setGradientFill(juce::ColourGradient(juce::Colour(0xfff0f0f4), cap.getX(), cap.getY(), juce::Colour(0xff55555d), cap.getX(), cap.getBottom(), false));
            g.fillRoundedRectangle(cap, cap.getWidth() * 0.25f);
        }
    }

    tolexBox(g, body, corner, 21);

    // The frame's rounded edge: lit along the top and the left, darker along the bottom and the right.
    g.setColour(juce::Colours::white.withAlpha(0.1f));
    g.drawLine(body.getX() + corner, body.getY() + 1.5f, body.getRight() - corner, body.getY() + 1.5f, 2.0f);
    g.drawLine(body.getX() + 1.5f, body.getY() + corner, body.getX() + 1.5f, body.getBottom() - corner, 1.5f);
    g.setColour(juce::Colours::black.withAlpha(0.45f));
    g.drawLine(body.getX() + corner, body.getBottom() - 1.5f, body.getRight() - corner, body.getBottom() - 1.5f, 2.0f);

    // Grille cloth over the baffle; the upper half is angled (it catches more light), with a seam between.
    const auto cloth = body.reduced(W * 0.065f, W * 0.065f).withTrimmedBottom(W * 0.03f);
    const float seam = cloth.getY() + cloth.getHeight() * 0.5f;
    {
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(cloth.toNearestInt());
        g.setColour(juce::Colour(0xff070608));
        g.fillRect(cloth);

        for (int i = 0; i < 4; ++i)
        {
            const auto c = juce::Point<float>(cloth.getX() + cloth.getWidth() * (i % 2 == 0 ? 0.27f : 0.73f), cloth.getY() + cloth.getHeight() * (i < 2 ? 0.27f : 0.74f));
            drawSpeaker(g, c, std::min(cloth.getWidth(), cloth.getHeight()) * 0.205f);
        }

        const auto scale = g.getInternalContext().getPhysicalPixelScaleFactor();
        g.setOpacity(1.0f);
        g.drawImage(clothImage((int) std::ceil(cloth.getWidth() * scale), (int) std::ceil(cloth.getHeight() * scale), (float) scale), cloth,
                    juce::RectanglePlacement::stretchToFit);

        // The angled half faces up a little: more light on it.
        const auto upper = cloth.withBottom(seam);
        g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(0.09f), upper.getX(), upper.getY(), juce::Colours::white.withAlpha(0.02f), upper.getX(),
                                               upper.getBottom(), false));
        g.fillRect(upper);
        const auto lower = cloth.withTop(seam);
        g.setGradientFill(juce::ColourGradient(juce::Colours::black.withAlpha(0.1f), lower.getX(), lower.getY(), juce::Colours::black.withAlpha(0.45f), lower.getX(),
                                               lower.getBottom(), false));
        g.fillRect(lower);

        // The seam where the baffle bends.
        g.setColour(juce::Colours::black.withAlpha(0.6f));
        g.fillRect(cloth.getX(), seam - 1.0f, cloth.getWidth(), 2.0f);
        g.setColour(juce::Colours::white.withAlpha(0.08f));
        g.fillRect(cloth.getX(), seam + 1.0f, cloth.getWidth(), 1.0f);

        // A faint diagonal sheen across the stretched cloth.
        juce::ColourGradient sheen(juce::Colours::white.withAlpha(0.0f), cloth.getX(), cloth.getBottom(), juce::Colours::white.withAlpha(0.0f), cloth.getRight(),
                                   cloth.getY(), false);
        sheen.addColour(0.45, juce::Colours::white.withAlpha(0.0f));
        sheen.addColour(0.55, juce::Colours::white.withAlpha(0.045f));
        sheen.addColour(0.65, juce::Colours::white.withAlpha(0.0f));
        g.setGradientFill(sheen);
        g.fillRect(cloth);

        // Shadow along the edges: the frame stands in front of the cloth.
        const float edge = W * 0.035f;

        for (int side = 0; side < 4; ++side)
        {
            const auto band = side == 0 ? cloth.withHeight(edge) : side == 1 ? cloth.withTop(cloth.getBottom() - edge)
                            : side == 2 ? cloth.withWidth(edge) : cloth.withLeft(cloth.getRight() - edge);
            const auto from = side == 0 ? band.getTopLeft() : side == 1 ? band.getBottomLeft() : side == 2 ? band.getTopLeft() : band.getTopRight();
            const auto to = side == 0 ? band.getBottomLeft() : side == 1 ? band.getTopLeft() : side == 2 ? band.getTopRight() : band.getTopLeft();
            g.setGradientFill(juce::ColourGradient(juce::Colours::black.withAlpha(0.55f), from, juce::Colours::transparentBlack, to, false));
            g.fillRect(band);
        }
    }

    g.setColour(juce::Colours::black.withAlpha(0.7f));
    g.drawRect(cloth, 2.0f);
    piping(g, cloth.expanded(W * 0.012f), 4.0f, std::max(1.5f, W * 0.004f));

    // Kick plate along the bottom of the frame: dark brushed metal, four screws.
    {
        const auto kick = juce::Rectangle<float>(cloth.getX() - W * 0.02f, cloth.getBottom() + W * 0.035f, cloth.getWidth() + W * 0.04f, W * 0.035f);
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff4c4c54), kick.getX(), kick.getY(), juce::Colour(0xff17171b), kick.getX(), kick.getBottom(), false));
        g.fillRoundedRectangle(kick, kick.getHeight() * 0.2f);
        juce::Random random(5);

        for (float y = kick.getY() + 1.0f; y < kick.getBottom() - 1.0f; y += 1.5f)
        {
            g.setColour(juce::Colours::white.withAlpha(0.03f + 0.04f * random.nextFloat()));
            g.fillRect(kick.getX() + 2.0f, y, kick.getWidth() - 4.0f, 0.7f);
        }

        for (int k = 0; k < 4; ++k)
            drawScrew(g, { kick.getX() + kick.getWidth() * (0.06f + 0.293f * (float) k), kick.getCentreY() }, std::max(1.6f, kick.getHeight() * 0.18f),
                      (juce::uint32) (31 + k * 53));
    }

    // The logo: a big chrome-rimmed plate, centred at the top of the cloth.
    const auto badge = juce::Rectangle<float>(W * 0.4f, W * 0.095f).withCentre({ cloth.getCentreX(), cloth.getY() + W * 0.075f });
    {
        juce::Path plate;
        plate.addRoundedRectangle(badge, badge.getHeight() * 0.22f);
        juce::DropShadow(juce::Colours::black.withAlpha(0.75f), (int) (badge.getHeight() * 0.3f), { 0, (int) (badge.getHeight() * 0.12f) }).drawForPath(g, plate);
        juce::ColourGradient chrome(juce::Colour(0xfff6f6fa), badge.getX(), badge.getY(), juce::Colour(0xff4a4a52), badge.getX(), badge.getBottom(), false);
        chrome.addColour(0.48, juce::Colour(0xffbdbdc5));
        chrome.addColour(0.5, juce::Colour(0xff76767e));
        g.setGradientFill(chrome);
        g.fillPath(plate);
        const auto face = badge.reduced(badge.getHeight() * 0.1f);
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff1c181e), face.getX(), face.getY(), juce::Colour(0xff09080a), face.getX(), face.getBottom(), false));
        g.fillRoundedRectangle(face, badge.getHeight() * 0.16f);
        g.setColour(juce::Colours::white.withAlpha(0.12f));
        g.drawLine(face.getX() + 6.0f, face.getY() + 1.5f, face.getRight() - 6.0f, face.getY() + 1.5f, 1.0f);

        const auto ink = look.on ? pink : juce::Colour(0xff6c6c74);
        auto inner = face.reduced(face.getHeight() * 0.14f);
        drawPedalIcon(g, inner.removeFromLeft(inner.getHeight() * 1.15f), PedalIcon::catHead, ink, juce::Colour(0xff121014), 79);
        inner.removeFromLeft(inner.getHeight() * 0.15f);
        const auto small = inner.removeFromRight(inner.getWidth() * 0.32f);
        g.setFont(font(inner.getHeight() * 0.86f, Weight::bold, 0.06f));

        if (look.on)
        {
            g.setColour(pink.withAlpha(0.25f)); // a little neon glow
            g.drawText("D'S", inner.translated(0.0f, 0.5f).expanded(1.0f), juce::Justification::centredLeft);
        }

        g.setColour(ink);
        g.drawText("D'S", inner, juce::Justification::centredLeft);
        g.setColour(juce::Colour(0xffb9b6c0));
        g.setFont(font(small.getHeight() * 0.42f, Weight::bold, 0.14f));
        g.drawText("4x12", small, juce::Justification::centredRight);
    }

    for (int q = 0; q < 4; ++q)
        chromeCorner(g, q == 0 ? body.getTopLeft() : q == 1 ? body.getTopRight() : q == 2 ? body.getBottomRight() : body.getBottomLeft(), W * 0.1f, q);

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
