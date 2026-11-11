#include "plugin/TunerViews.h"

#include "plugin/Parameters.h"
#include "plugin/PluginProcessor.h"
#include "ui/AmpArt.h"
#include "ui/Fonts.h"
#include "ui/PedalArt.h"
#include "ui/Theme.h"

#include <algorithm>

namespace dsg
{

namespace
{
constexpr int refreshHz = 30;
const juce::Colour pink(0xffff2e93);

/** The tuner is hardware: the same dark look in both themes. */
const ui::Theme& rack()
{
    static const auto theme = ui::Theme::dark();
    return theme;
}

/** Green in tune (within 2 cents), amber close (within 10), pink further off. */
juce::Colour colourFor(float cents)
{
    const float off = std::abs(cents);
    return off < 2.0f ? rack().good : off < 10.0f ? rack().warning : pink;
}

/** Black glass with a bevel and a faint reflection: the screens. */
void drawGlass(juce::Graphics& g, juce::Rectangle<float> area, float corner)
{
    g.setColour(juce::Colours::white.withAlpha(0.07f));
    g.fillRoundedRectangle(area.expanded(1.5f), corner + 1.5f);
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff050507), area.getX(), area.getY(), juce::Colour(0xff0d0c11), area.getX(), area.getBottom(), false));
    g.fillRoundedRectangle(area, corner);
    g.setColour(juce::Colours::black);
    g.drawRoundedRectangle(area.reduced(0.5f), corner, 1.0f);

    juce::Path reflection;
    reflection.addRoundedRectangle(area.reduced(2.0f).withHeight(area.getHeight() * 0.42f), corner);
    g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(0.06f), area.getX(), area.getY(), juce::Colours::white.withAlpha(0.0f), area.getX(),
                                           area.getY() + area.getHeight() * 0.42f, false));
    g.fillPath(reflection);
}

/** A row of LED segments for -50..+50 cents; the lit one shows how far off the note is. */
void drawSegments(juce::Graphics& g, juce::Rectangle<float> area, int count, std::optional<float> cents, float corner)
{
    const int centre = count / 2;
    const float step = area.getWidth() / (float) count;
    const float centsPerSegment = 100.0f / (float) (count - 1);
    const int lit = cents.has_value() ? juce::jlimit(0, count - 1, centre + juce::roundToInt(*cents / centsPerSegment)) : -1;

    for (int i = 0; i < count; ++i)
    {
        // Taller towards the middle, the centre one tallest.
        const float distance = (float) std::abs(i - centre) / (float) centre;
        const float h = area.getHeight() * (i == centre ? 1.0f : 0.85f - 0.3f * distance);
        const auto segment = juce::Rectangle<float>(area.getX() + step * (float) i + step * 0.18f, area.getCentreY() - h * 0.5f, step * 0.64f, h);
        const auto colour = i == centre ? rack().good : (float) std::abs(i - centre) * centsPerSegment < 10.0f ? rack().warning : pink;

        if (i == lit)
        {
            const auto litColour = colourFor(*cents); // the same colour as the note
            g.setColour(litColour.withAlpha(0.35f));
            g.fillRoundedRectangle(segment.expanded(step * 0.25f, step * 0.25f), corner * 2.0f);
            g.setColour(litColour);
        }
        else
        {
            g.setColour(colour.withAlpha(i == centre ? 0.22f : 0.1f));
        }

        g.fillRoundedRectangle(segment, corner);
    }
}

/** Screws at the corners of a panel. */
void drawScrews(juce::Graphics& g, juce::Rectangle<float> area, float inset)
{
    for (const float x : { area.getX() + inset, area.getRight() - inset })
        for (const float y : { area.getY() + inset, area.getBottom() - inset })
        {
            g.setGradientFill(juce::ColourGradient(juce::Colour(0xffd8d8de), x - 2.0f, y - 2.0f, juce::Colour(0xff3c3c44), x + 3.0f, y + 3.0f, true));
            g.fillEllipse(x - 5.0f, y - 5.0f, 10.0f, 10.0f);
            g.setColour(juce::Colour(0xff1a1a1e));
            g.drawLine(x - 3.2f, y - 1.8f, x + 3.2f, y + 1.8f, 1.4f);
        }
}

/** A triangle pointing left or right, lit when the note is on that side. */
void drawArrow(juce::Graphics& g, juce::Point<float> centre, float size, bool pointsRight, bool lit)
{
    juce::Path arrow;
    const float d = pointsRight ? 1.0f : -1.0f;
    arrow.addTriangle(centre.x - d * size * 0.5f, centre.y - size * 0.6f, centre.x - d * size * 0.5f, centre.y + size * 0.6f, centre.x + d * size * 0.5f, centre.y);

    if (lit)
    {
        g.setColour(pink.withAlpha(0.3f));
        g.strokePath(arrow, juce::PathStrokeType(size * 0.3f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    g.setColour(lit ? pink : juce::Colours::white.withAlpha(0.08f));
    g.fillPath(arrow);
}
} // namespace

//==============================================================================
TunerReader::TunerReader(PluginProcessor& processorToUse)
    : processor(processorToUse)
{
}

void TunerReader::update(float referenceA4)
{
    auto& input = processor.getEngine().getTunerInput();
    const double rate = input.getDecimatedRate();

    if (std::abs(rate - detectorRate) > 0.5)
    {
        detector.prepare(rate);
        detectorRate = rate;
        window.assign((size_t) detector.getRequiredSamples(), 0.0f);
    }

    if (input.readLatest(window.data(), (int) window.size()))
    {
        const auto result = detector.detect(window.data());

        if (result.valid && result.clarity > 0.8f)
        {
            recent.push_back(result.frequency);

            while (recent.size() > 5)
                recent.pop_front();

            auto sorted = std::vector<float>(recent.begin(), recent.end());
            std::sort(sorted.begin(), sorted.end());
            frequency = sorted[sorted.size() / 2];
            reading = TunerReading::fromFrequency(frequency, referenceA4);
            framesWithoutPitch = 0;
            return;
        }
    }

    // Hold the last note for half a second after the string fades.
    if (++framesWithoutPitch > refreshHz / 2)
    {
        reading.reset();
        recent.clear();
    }
}

//==============================================================================
MiniTuner::MiniTuner(const TunerReader& readerToUse)
    : reader(readerToUse)
{
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
    setTooltip("The note you are playing. Click to open the tuner");
}

void MiniTuner::refresh()
{
    const auto note = reader.hasReading() ? reader.getReading().noteName + juce::String(reader.getReading().octave) : juce::String();
    const int segment = reader.hasReading() ? juce::roundToInt(reader.getReading().cents / 10.0f) : -100;

    if (note != shownNote || segment != shownSegment)
    {
        shownNote = note;
        shownSegment = segment;
        repaint();
    }
}

void MiniTuner::paint(juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat().reduced(2.0f);
    drawGlass(g, area, 6.0f);

    if (isMouseOver())
    {
        g.setColour(pink.withAlpha(0.8f));
        g.drawRoundedRectangle(area.expanded(1.0f), 7.0f, 1.2f);
    }

    auto inner = area.reduced(7.0f, 4.0f);
    const auto bar = inner.removeFromBottom(8.0f);

    if (! reader.hasReading())
    {
        g.setColour(juce::Colours::white.withAlpha(0.22f));
        g.setFont(ui::font(19.0f, ui::Weight::bold));
        g.drawText(juce::String::fromUTF8("\xe2\x80\x93 \xe2\x80\x93"), inner, juce::Justification::centred);
        drawSegments(g, bar, 11, std::nullopt, 1.0f);
        return;
    }

    const auto& r = reader.getReading();
    const auto colour = colourFor(r.cents);
    const auto noteFont = ui::font(25.0f, ui::Weight::bold);
    const auto octaveFont = ui::font(11.0f, ui::Weight::semibold);
    const float noteWidth = juce::GlyphArrangement::getStringWidth(noteFont, r.noteName);
    const float octaveWidth = juce::GlyphArrangement::getStringWidth(octaveFont, juce::String(r.octave));
    const float x = inner.getCentreX() - (noteWidth + octaveWidth + 2.0f) * 0.5f;

    g.setColour(colour);
    g.setFont(noteFont);
    g.drawText(r.noteName, juce::Rectangle<float>(x, inner.getY(), noteWidth + 2.0f, inner.getHeight()), juce::Justification::centredLeft);
    g.setColour(colour.withAlpha(0.75f));
    g.setFont(octaveFont);
    g.drawText(juce::String(r.octave), juce::Rectangle<float>(x + noteWidth + 2.0f, inner.getCentreY(), octaveWidth + 4.0f, inner.getHeight() * 0.5f),
               juce::Justification::topLeft);

    drawSegments(g, bar, 11, r.cents, 1.0f);
}

void MiniTuner::mouseUp(const juce::MouseEvent& e)
{
    if (e.mouseWasClicked() && getLocalBounds().contains(e.getPosition()) && onClick)
        onClick();
}

//==============================================================================
TunerDisplay::TunerDisplay(const TunerReader& readerToUse, PluginProcessor& processorToUse)
    : reader(readerToUse),
      processor(processorToUse)
{
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
}

juce::Rectangle<float> TunerDisplay::panelArea() const
{
    const auto area = getLocalBounds().toFloat();
    return juce::Rectangle<float>(std::min(900.0f, area.getWidth() - 80.0f), std::min(500.0f, area.getHeight() - 80.0f)).withCentre(area.getCentre());
}

void TunerDisplay::paint(juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat();

    // The pages behind, dimmed, with a pink haze around the tuner.
    g.setColour(juce::Colours::black.withAlpha(0.78f));
    g.fillRect(area);
    g.setGradientFill(juce::ColourGradient(pink.withAlpha(0.12f), area.getCentreX(), area.getCentreY(), pink.withAlpha(0.0f), area.getCentreX(),
                                           area.getY() - 40.0f, true));
    g.fillRect(area);

    // The panel: dark brushed metal, screwed, with a lit top edge.
    const auto panel = panelArea();
    {
        juce::Path shape;
        shape.addRoundedRectangle(panel, 16.0f);
        juce::DropShadow(juce::Colours::black, 40, { 0, 14 }).drawForPath(g, shape);
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff25242a), panel.getX(), panel.getY(), juce::Colour(0xff0e0d11), panel.getX(), panel.getBottom(), false));
        g.fillPath(shape);

        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(shape);
        juce::Random random(73);

        for (float y = panel.getY(); y < panel.getBottom(); y += 2.0f)
        {
            g.setColour(juce::Colours::white.withAlpha(0.006f + 0.014f * random.nextFloat()));
            g.fillRect(panel.getX(), y, panel.getWidth(), 1.0f);
        }

        ui::drawSigil(g, { panel.getRight() - 90.0f, panel.getY() + 80.0f }, 120.0f, pink.withAlpha(0.05f));
    }

    g.setColour(juce::Colours::white.withAlpha(0.12f));
    g.drawRoundedRectangle(panel.reduced(0.5f), 16.0f, 1.0f);
    {
        juce::ColourGradient edge(pink.withAlpha(0.0f), panel.getX() + 30.0f, 0.0f, pink.withAlpha(0.0f), panel.getRight() - 30.0f, 0.0f, false);
        edge.addColour(0.5, pink.withAlpha(0.9f));
        g.setGradientFill(edge);
        g.fillRect(panel.getX() + 30.0f, panel.getY(), panel.getWidth() - 60.0f, 2.0f);
    }
    drawScrews(g, panel, 14.0f);

    // Top row: the name, whether the output is muted, and the reference pitch.
    auto content = panel.reduced(44.0f, 26.0f);
    auto top = content.removeFromTop(30.0f);
    g.setColour(juce::Colours::white);
    g.setFont(ui::font(15.0f, ui::Weight::bold, 0.3f));
    g.drawText("TUNER", top, juce::Justification::centredLeft);

    const auto& params = processor.getParameters();
    const bool muted = params.getRawParameterValue(params::id::tunerMute)->load() > 0.5f;
    const float referenceA4 = params.getRawParameterValue(params::id::tunerReference)->load();
    g.setColour(rack().dimText);
    g.setFont(ui::font(13.0f, ui::Weight::medium, 0.12f));
    g.drawText("A4 = " + juce::String(referenceA4, 1) + " HZ", top, juce::Justification::centredRight);

    const auto status = juce::String(muted ? "OUTPUT MUTED" : "OUTPUT LIVE");
    const float statusWidth = juce::GlyphArrangement::getStringWidth(ui::font(13.0f, ui::Weight::medium, 0.12f), status);
    auto statusArea = top.withSizeKeepingCentre(statusWidth + 26.0f, top.getHeight());
    ui::drawJewelLed(g, { statusArea.getX() + 6.0f, statusArea.getCentreY() }, 5.0f, true, muted ? pink : rack().good);
    g.drawText(status, statusArea.withTrimmedLeft(20.0f), juce::Justification::centredLeft);

    // The screen.
    content.removeFromTop(14.0f);
    auto hint = content.removeFromBottom(26.0f);
    content.removeFromBottom(12.0f);
    drawGlass(g, content, 12.0f);
    auto screen = content.reduced(30.0f, 18.0f);

    auto bottomRow = screen.removeFromBottom(30.0f);
    screen.removeFromBottom(10.0f);
    auto bar = screen.removeFromBottom(54.0f);
    screen.removeFromBottom(8.0f);

    const bool reading = reader.hasReading();
    const auto cents = reading ? std::optional<float>(reader.getReading().cents) : std::nullopt;
    drawSegments(g, bar, 41, cents, 2.0f);

    // The centre mark above the strip.
    g.setColour(rack().good.withAlpha(reading && std::abs(*cents) < 2.0f ? 1.0f : 0.4f));
    juce::Path mark;
    mark.addTriangle(bar.getCentreX() - 7.0f, bar.getY() - 12.0f, bar.getCentreX() + 7.0f, bar.getY() - 12.0f, bar.getCentreX(), bar.getY() - 3.0f);
    g.fillPath(mark);

    // The note, huge, with flat and sharp arrows either side.
    const float arrowSize = 34.0f;
    drawArrow(g, { screen.getX() + 60.0f, screen.getCentreY() }, arrowSize, true, reading && *cents <= -2.0f);
    drawArrow(g, { screen.getRight() - 60.0f, screen.getCentreY() }, arrowSize, false, reading && *cents >= 2.0f);

    if (reading)
    {
        const auto& r = reader.getReading();
        const auto colour = colourFor(r.cents);
        const auto noteFont = ui::font(screen.getHeight() * 0.92f, ui::Weight::bold);
        const auto octaveFont = ui::font(screen.getHeight() * 0.3f, ui::Weight::semibold);
        const float noteWidth = juce::GlyphArrangement::getStringWidth(noteFont, r.noteName);
        const float octaveWidth = juce::GlyphArrangement::getStringWidth(octaveFont, juce::String(r.octave));
        const float x = screen.getCentreX() - (noteWidth + octaveWidth + 6.0f) * 0.5f;

        // A soft glow behind the note.
        g.setGradientFill(juce::ColourGradient(colour.withAlpha(0.18f), screen.getCentreX(), screen.getCentreY(), colour.withAlpha(0.0f), screen.getCentreX(),
                                               screen.getY() - 20.0f, true));
        g.fillRect(screen);

        g.setColour(colour);
        g.setFont(noteFont);
        g.drawText(r.noteName, juce::Rectangle<float>(x, screen.getY(), noteWidth + 6.0f, screen.getHeight()), juce::Justification::centredLeft);
        g.setColour(colour.withAlpha(0.75f));
        g.setFont(octaveFont);
        g.drawText(juce::String(r.octave), juce::Rectangle<float>(x + noteWidth + 6.0f, screen.getCentreY() + screen.getHeight() * 0.05f, octaveWidth + 8.0f,
                                                                  screen.getHeight() * 0.4f),
                   juce::Justification::topLeft);

        g.setColour(rack().dimText);
        g.setFont(ui::font(17.0f, ui::Weight::medium, 0.04f));
        g.drawText((r.cents >= 0.0f ? "+" : "") + juce::String(r.cents, 1) + " cents", bottomRow, juce::Justification::centredLeft);
        g.drawText(juce::String(reader.getFrequency(), 2) + " Hz", bottomRow, juce::Justification::centredRight);
        g.setColour(colour);
        g.setFont(ui::font(15.0f, ui::Weight::bold, 0.2f));
        g.drawText(std::abs(r.cents) < 2.0f ? "IN TUNE" : r.cents < 0.0f ? "FLAT" : "SHARP", bottomRow, juce::Justification::centred);
    }
    else
    {
        g.setColour(juce::Colours::white.withAlpha(0.12f));
        g.setFont(ui::font(screen.getHeight() * 0.7f, ui::Weight::bold));
        g.drawText(juce::String::fromUTF8("\xe2\x80\x93"), screen, juce::Justification::centred);
        g.setColour(rack().dimText);
        g.setFont(ui::font(16.0f, ui::Weight::medium));
        g.drawText("Play a single string", bottomRow, juce::Justification::centred);
    }

    g.setColour(juce::Colours::white.withAlpha(0.4f));
    g.setFont(ui::font(12.5f, ui::Weight::medium, 0.08f));
    g.drawText("Click anywhere to close", hint, juce::Justification::centredBottom);
}

void TunerDisplay::mouseUp(const juce::MouseEvent& e)
{
    if (e.mouseWasClicked() && onClose)
        onClose();
}

} // namespace dsg
