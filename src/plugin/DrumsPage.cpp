#include "plugin/DrumsPage.h"

#include "engine/DrumKitLibrary.h"
#include "engine/DrumLibrary.h"
#include "plugin/Parameters.h"
#include "plugin/PluginProcessor.h"
#include "plugin/RigPanels.h"
#include "plugin/Platform.h"
#include "ui/LookAndFeel.h"
#include "ui/AmpArt.h"
#include "ui/Fonts.h"
#include "ui/Painters.h"
#include "ui/PedalArt.h"

#include <optional>

namespace dsg
{

namespace
{
const juce::Colour pink(0xffff2e93), screenPink(0xffff4fa6), amber(0xffffc23d), engraving(0xff8e8a96);

/** The lanes from top to bottom, as on a drum machine: cymbals up, kick at the bottom. */
constexpr std::array<DrumVoice, numDrumVoices> laneOrder { DrumVoice::crash,   DrumVoice::china,   DrumVoice::ride,     DrumVoice::openHat,
                                                           DrumVoice::closedHat, DrumVoice::highTom, DrumVoice::midTom, DrumVoice::floorTom,
                                                           DrumVoice::snare,   DrumVoice::kick };

juce::String gridName(int stepsPerBeat)
{
    switch (stepsPerBeat)
    {
        case 1: return "Quarters";
        case 2: return "8ths";
        case 3: return "Triplets";
        case 4: return "16ths";
        case 6: return "16th triplets";
        default: return juce::String(stepsPerBeat) + " per beat";
    }
}

bool swingApplies(const DrumPattern& p) { return p.stepsPerBeat == 2 || p.stepsPerBeat == 4; }

/** Every pattern in menu order: the factory ones by style, then the player's. */
std::vector<NamedDrumPattern> allPatterns(DrumSession& session)
{
    auto all = factoryDrumPatterns();
    session.getLibrary().reload();

    for (const auto& p : session.getLibrary().getUserPatterns())
        all.push_back(p);

    return all;
}

/** Engraved text on the panel: a dark shadow under light paint. */
void engrave(juce::Graphics& g, const juce::String& text, juce::Rectangle<float> area, juce::Justification justification, float size = 10.5f)
{
    g.setFont(ui::font(size, ui::Weight::bold, 0.16f));
    g.setColour(juce::Colours::black.withAlpha(0.8f));
    g.drawText(text, area.translated(0.0f, 1.0f), justification);
    g.setColour(engraving);
    g.drawText(text, area, justification);
}
} // namespace

//==============================================================================
/** The glass screen: pattern, style, time, the beat playing. Click for the pattern list. */
class DrumsPage::Screen final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Screen(DrumsPage& ownerToUse) : owner(ownerToUse)
    {
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
        setTooltip("Click to choose a pattern");
    }

    void mouseDown(const juce::MouseEvent&) override { owner.showPatternMenu(); }

    void paint(juce::Graphics& g) override
    {
        auto& session = owner.processor.getDrums();
        const auto& current = session.getCurrent();
        const auto& p = current.pattern;
        const auto& machine = owner.processor.getDrumMachine();
        const int playing = machine.getStep();

        const auto area = getLocalBounds().toFloat();
        ui::drawGlassScreen(g, area, 7.0f);
        auto inner = area.reduced(16.0f, 10.0f);

        // Top line: the style, and where this pattern sits in the list.
        auto top = inner.removeFromTop(16.0f);
        g.setFont(ui::font(11.0f, ui::Weight::bold, 0.16f));
        const auto separator = juce::String(juce::CharPointer_UTF8("  \xc2\xb7  "));
        ui::drawScreenText(g, current.style.toUpperCase() + (session.isModified() ? separator + "EDITED" : juce::String()), top, juce::Justification::centredLeft,
                           session.isModified() ? amber : screenPink.withAlpha(0.7f), false);
        ui::drawScreenText(g, playing >= 0 ? "PLAYING" : "STOPPED", top, juce::Justification::centredRight,
                           playing >= 0 ? screenPink : screenPink.withAlpha(0.45f), false);

        // The name, big.
        auto nameArea = inner.removeFromTop(inner.getHeight() * 0.58f);
        g.setFont(ui::font(30.0f, ui::Weight::bold, 0.01f));
        ui::drawScreenText(g, current.name, nameArea, juce::Justification::centredLeft, screenPink);

        // Bottom line: tempo, time, swing; the beats of the bar, the one playing lit; FILL.
        auto bottom = inner;
        const double tempo = owner.processor.getEffectiveTempo();
        juce::String info = juce::String(juce::roundToInt(tempo)) + " BPM   " + juce::String(p.beatsPerBar) + " BEATS   " + gridName(p.stepsPerBeat).toUpperCase();

        if (swingApplies(p) && p.swing > 0.001f)
            info << "   SWING " << juce::roundToInt(50.0f + 25.0f * p.swing) << "%";

        g.setFont(ui::font(11.5f, ui::Weight::semibold, 0.1f));
        ui::drawScreenText(g, info, bottom, juce::Justification::centredLeft, screenPink.withAlpha(0.8f), false);

        const bool fillComing = machine.isFillComing();
        auto right = bottom.removeFromRight(170.0f);
        g.setFont(ui::font(11.5f, ui::Weight::bold, 0.14f));
        ui::drawScreenText(g, "FILL", right.removeFromRight(36.0f), juce::Justification::centredRight,
                           fillComing ? amber : amber.withAlpha(0.15f), fillComing);

        const int beatsPerBar = juce::jmax(1, p.beatsPerBar);
        const int beat = playing >= 0 ? playing / juce::jmax(1, p.stepsPerBeat) : -1;
        const float dot = 7.0f, gap = 6.0f;
        float x = right.getRight() - 12.0f - (float) beatsPerBar * (dot + gap);

        for (int b = 0; b < beatsPerBar; ++b)
        {
            const bool lit = b == beat;
            const auto colour = b == 0 ? amber : screenPink;
            g.setColour(lit ? colour : colour.withAlpha(0.18f));
            g.fillEllipse(x, bottom.getCentreY() - dot * 0.5f, dot, dot);

            if (lit)
            {
                g.setColour(colour.withAlpha(0.3f));
                g.fillEllipse(x - 3.0f, bottom.getCentreY() - dot * 0.5f - 3.0f, dot + 6.0f, dot + 6.0f);
            }

            x += dot + gap;
        }

        // A message (saved, or why not), over the info line for a few seconds.
        if (owner.message.isNotEmpty() && juce::Time::getMillisecondCounter() < owner.messageUntil)
        {
            g.setColour(juce::Colour(0xff0b0a0d));
            g.fillRect(bottom.withTrimmedRight(-170.0f));
            g.setFont(ui::font(11.5f, ui::Weight::semibold, 0.06f));
            ui::drawScreenText(g, owner.message, bottom.withTrimmedRight(-170.0f), juce::Justification::centredLeft, amber, false);
        }
    }

private:
    DrumsPage& owner;
};

//==============================================================================
/** A strip of glass with the kit: its name and credits, or how far it has loaded. Click for the list. */
class DrumsPage::KitStrip final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit KitStrip(DrumsPage& ownerToUse) : owner(ownerToUse)
    {
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
        setTooltip("The drum kit: the synthesized one, or a recorded kit from the DrumKits folder. Click to choose.");
    }

    void mouseDown(const juce::MouseEvent&) override
    {
        // A failure shown once is cleared by opening the menu.
        const auto download = owner.processor.getDrumKitDownloader().getStatus();

        if (download.state == DrumKitDownloader::Status::State::failed)
            owner.shownDownloadFailure = download.error;

        owner.showKitMenu();
        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        const auto& status = owner.processor.getDrumKitStatus();
        const auto area = getLocalBounds().toFloat();
        ui::drawGlassScreen(g, area, 6.0f);
        auto inner = area.reduced(12.0f, 4.0f);

        g.setFont(ui::font(10.5f, ui::Weight::bold, 0.16f));
        ui::drawScreenText(g, "KIT", inner.removeFromLeft(30.0f), juce::Justification::centredLeft, screenPink.withAlpha(0.6f), false);

        juce::String main, credit;
        juce::Colour colour = screenPink;
        const auto download = owner.processor.getDrumKitDownloader().getStatus();
        using DownloadState = DrumKitDownloader::Status::State;

        if (download.busy())
        {
            // A kit coming in: its progress, while the current kit keeps playing.
            const auto gb = [](juce::int64 bytes) { return juce::String((double) bytes / 1.0e9, 1); };
            main = download.state == DownloadState::downloading
                       ? "Downloading " + download.title + "  "
                             + juce::String(download.total > 0 ? juce::roundToInt(100.0 * (double) download.done / (double) download.total) : 0) + "%"
                       : (download.state == DownloadState::checking ? "Checking " : "Unpacking ") + download.title + "...";
            credit = download.state == DownloadState::downloading
                         ? gb(download.done) + " of " + gb(download.total) + " GB. The current kit plays meanwhile; cancel from this menu."
                         : juce::String("Almost there: this takes a minute or two.");
            colour = amber;
        }
        else if (download.state == DownloadState::failed && owner.shownDownloadFailure != download.error)
        {
            main = download.title + ": download failed";
            credit = download.error + " (click to choose again)";
            colour = amber;
        }
        else if (status.folder.isEmpty())
        {
            main = "Purrcussion (synthesized)";
        }
        else if (status.loading)
        {
            const float progress = owner.processor.getDrumKitProgress();
            main = "Loading " + status.folder + (progress >= 0.0f ? "  " + juce::String(juce::roundToInt(progress * 100.0f)) + "%" : juce::String("..."));
            credit = "the synthesized kit plays until it is ready";
            colour = amber;
        }
        else if (status.kit == nullptr)
        {
            main = status.folder + ": " + (status.error.isNotEmpty() ? status.error : juce::String("not loaded"));
            colour = amber;
        }
        else
        {
            const auto& kit = *status.kit;
            main = kit.name;
            juce::StringArray parts;

            if (kit.author.isNotEmpty())
                parts.add("by " + kit.author);

            if (kit.licence.isNotEmpty())
                parts.add(kit.licence);

            if (kit.website.containsIgnoreCase("drumgizmo"))
                parts.add("samples from DrumGizmo.org");

            parts.add(juce::String((double) kit.memoryBytes() / (1024.0 * 1024.0), 0) + " MB");
            credit = parts.joinIntoString("   ");
        }

        g.setFont(ui::font(14.0f, ui::Weight::bold, 0.02f));
        const float mainWidth = std::min(inner.getWidth(), (float) juce::GlyphArrangement::getStringWidthInt(g.getCurrentFont(), main) + 16.0f);
        ui::drawScreenText(g, main, inner.removeFromLeft(mainWidth), juce::Justification::centredLeft, colour);
        g.setFont(ui::font(11.0f, ui::Weight::semibold, 0.04f));
        ui::drawScreenText(g, credit, inner, juce::Justification::centredLeft, colour.withAlpha(0.65f), false);
    }

private:
    DrumsPage& owner;
};

//==============================================================================
/** The lanes and pads. */
class DrumsPage::StepGrid final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit StepGrid(DrumsPage& ownerToUse) : owner(ownerToUse)
    {
        setTooltip("Click a pad: hit on or off (drag to paint). Shift-click: accent. Alt-click: ghost note. "
                   "Right-click: hit, accent, ghost. Click a name to hear it.");
    }

    static constexpr float labelWidth = 124.0f;
    static constexpr float ledRowHeight = 22.0f;

    /** Message thread: playhead and hit lights; repaints only what changed. */
    void update()
    {
        const auto& machine = owner.processor.getDrumMachine();
        const auto now = juce::Time::getMillisecondCounter();
        const int step = machine.getPart() == owner.shownPart ? machine.getStep() : -1;

        // The playhead: only the column it left and the one it reached.
        if (step != shownStep)
        {
            repaintStep(shownStep);
            shownStep = step;
            repaintStep(shownStep);
        }

        // The hit lights: only that lane's name.
        for (int row = 0; row < numDrumVoices; ++row)
        {
            const auto v = (size_t) laneOrder[(size_t) row];
            const int hits = machine.getHitCount((DrumVoice) v);
            bool changed = false;

            if (hits != lastHits[v])
            {
                lastHits[v] = hits;
                changed = flashUntil[v] == 0;
                flashUntil[v] = now + 90;
            }
            else if (flashUntil[v] != 0 && now > flashUntil[v])
            {
                flashUntil[v] = 0;
                changed = true;
            }

            if (changed)
                repaint(laneArea(row).withWidth(labelWidth).toNearestInt());
        }
    }

    void paint(juce::Graphics& g) override
    {
        const auto& p = owner.processor.getDrums().getCurrent().pattern;
        const int numSteps = p.numSteps();
        const auto area = getLocalBounds().toFloat();
        const auto shown = [&g](juce::Rectangle<float> r) { return g.clipRegionIntersects(r.expanded(5.0f).toNearestInt()); };

        // The well the pads sit in, milled into the body.
        ui::drawRecess(g, area, 10.0f, true);

        // Beat numbers and the step LEDs along the top.
        for (int s = 0; s < numSteps; ++s)
        {
            const auto column = padColumn(s, p);

            if (! shown(column.withHeight(ledRowHeight + 4.0f)))
                continue;

            const bool beatStart = s % p.stepsPerBeat == 0;
            const float ledY = area.getY() + ledRowHeight * 0.5f + 3.0f;

            if (beatStart)
            {
                g.setFont(ui::font(10.0f, ui::Weight::bold, 0.1f));
                g.setColour(engraving);
                g.drawText(juce::String(s / p.stepsPerBeat + 1), juce::Rectangle<float>(column.getX() - 2.0f, area.getY() + 2.0f, 16.0f, 12.0f),
                           juce::Justification::centredLeft);
            }

            const bool lit = s == shownStep;
            ui::drawJewelLed(g, { column.getCentreX(), ledY + 3.0f }, 3.2f, lit, beatStart ? amber : pink);
        }

        // The name plate down the left: dark brushed metal standing in the well, a groove between lanes.
        const auto plate = juce::Rectangle<float>(7.0f, laneArea(0).getY() + 1.0f, labelWidth - 17.0f, laneArea(numDrumVoices - 1).getBottom() - laneArea(0).getY() - 2.0f);

        if (shown(plate))
        {
            ui::drawCastShadow(g, plate, 5.0f, 3.0f, 0.9f);
            g.setGradientFill(juce::ColourGradient(juce::Colour(0xff2b292f), plate.getX(), plate.getY(), juce::Colour(0xff17161a), plate.getX(), plate.getBottom(), false));
            g.fillRoundedRectangle(plate, 5.0f);
            g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(0.05f), plate.getX(), 0.0f, juce::Colours::transparentWhite, plate.getRight(), 0.0f, false));
            g.fillRoundedRectangle(plate, 5.0f);
            g.setColour(juce::Colours::white.withAlpha(0.13f));
            g.drawLine(plate.getX() + 5.0f, plate.getY() + 1.0f, plate.getRight() - 5.0f, plate.getY() + 1.0f, 1.0f);
            g.setColour(juce::Colours::black.withAlpha(0.85f));
            g.drawRoundedRectangle(plate, 5.0f, 1.0f);
        }

        // Lanes.
        for (int row = 0; row < numDrumVoices; ++row)
        {
            const auto voice = laneOrder[(size_t) row];
            const auto rowArea = laneArea(row);

            // The name, with a light that flashes on every hit.
            if (shown(rowArea.withWidth(labelWidth)))
            {
                const auto label = rowArea.withWidth(labelWidth).reduced(8.0f, 3.0f);
                const bool flashing = flashUntil[(size_t) voice] != 0;

                if (row > 0)
                {
                    g.setColour(juce::Colours::black.withAlpha(0.55f));
                    g.fillRect(plate.getX() + 6.0f, rowArea.getY() - 0.5f, plate.getWidth() - 12.0f, 1.0f);
                    g.setColour(juce::Colours::white.withAlpha(0.06f));
                    g.fillRect(plate.getX() + 6.0f, rowArea.getY() + 0.5f, plate.getWidth() - 12.0f, 1.0f);
                }

                ui::drawJewelLed(g, { label.getX() + 10.0f, label.getCentreY() }, 3.5f, flashing, pink);
                g.setFont(ui::font(12.5f, ui::Weight::semibold, 0.06f));
                g.setColour(juce::Colours::black.withAlpha(0.7f));
                g.drawText(drumVoiceNames()[(int) voice], label.withTrimmedLeft(22.0f).translated(0.0f, 1.0f), juce::Justification::centredLeft);
                g.setColour(flashing ? juce::Colours::white : juce::Colour(0xffd9d6de));
                g.drawText(drumVoiceNames()[(int) voice], label.withTrimmedLeft(22.0f), juce::Justification::centredLeft);
            }

            for (int s = 0; s < numSteps; ++s)
                if (const auto pad = padArea(row, s, p); shown(pad))
                    drawPad(g, pad, p.at(owner.shownPart, voice, s), s % p.stepsPerBeat == 0, s == shownStep);
        }
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        const auto& p = owner.processor.getDrums().getCurrent().pattern;
        const int row = rowAt(e.position.y);

        if (row < 0)
            return;

        const auto voice = laneOrder[(size_t) row];

        // The name: hear the piece.
        if (e.position.x < labelWidth)
        {
            owner.processor.auditionDrum(voice, DrumHit::accent);
            return;
        }

        const int s = stepAt(e.position.x, p);

        if (s < 0)
            return;

        const auto hit = p.at(owner.shownPart, voice, s);

        if (e.mods.isPopupMenu())
            painting = hit == DrumHit::normal ? DrumHit::accent : hit == DrumHit::accent ? DrumHit::ghost : hit == DrumHit::ghost ? DrumHit::normal : DrumHit::accent;
        else if (e.mods.isShiftDown())
            painting = hit == DrumHit::accent ? DrumHit::off : DrumHit::accent;
        else if (e.mods.isAltDown())
            painting = hit == DrumHit::ghost ? DrumHit::off : DrumHit::ghost;
        else
            painting = hit == DrumHit::off ? DrumHit::normal : DrumHit::off;

        paintAt(row, s, true);
    }

    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (! painting || e.mods.isPopupMenu())
            return;

        const auto& p = owner.processor.getDrums().getCurrent().pattern;
        const int row = rowAt(e.position.y);
        const int s = stepAt(e.position.x, p);

        if (row >= 0 && s >= 0)
            paintAt(row, s, false);
    }

    void mouseUp(const juce::MouseEvent&) override { painting.reset(); }

private:
    void paintAt(int row, int s, bool first)
    {
        auto p = owner.processor.getDrums().getCurrent().pattern;
        const auto voice = laneOrder[(size_t) row];

        if (p.at(owner.shownPart, voice, s) == *painting)
            return;

        p.set(owner.shownPart, voice, s, *painting);
        owner.edit(p);

        // Hear what was added while stopped (only the pad clicked, not every pad painted).
        if (first && *painting != DrumHit::off && owner.processor.getDrumMachine().getStep() < 0)
            owner.processor.auditionDrum(voice, *painting);
    }

    float rowHeight() const { return ((float) getHeight() - ledRowHeight - 10.0f) / (float) numDrumVoices; }

    juce::Rectangle<float> laneArea(int row) const
    {
        return { 0.0f, ledRowHeight + 4.0f + (float) row * rowHeight(), (float) getWidth(), rowHeight() };
    }

    int rowAt(float y) const
    {
        const int row = (int) std::floor((y - ledRowHeight - 4.0f) / rowHeight());
        return row >= 0 && row < numDrumVoices ? row : -1;
    }

    /** The horizontal extent of a step's pads: beats are separated by a wider gap. */
    juce::Rectangle<float> padColumn(int s, const DrumPattern& p) const
    {
        constexpr float stepGap = 3.0f, beatGap = 10.0f;
        const int numSteps = p.numSteps();
        const float left = labelWidth, right = (float) getWidth() - 10.0f;
        const float gaps = (float) (numSteps - 1) * stepGap + (float) (p.beatsPerBar - 1) * (beatGap - stepGap);
        const float width = (right - left - gaps) / (float) numSteps;
        const float x = left + (float) s * (width + stepGap) + (float) (s / juce::jmax(1, p.stepsPerBeat)) * (beatGap - stepGap);
        return { x, 0.0f, width, (float) getHeight() };
    }

    juce::Rectangle<float> padArea(int row, int s, const DrumPattern& p) const
    {
        const auto lane = laneArea(row);
        const auto column = padColumn(s, p);
        return { column.getX(), lane.getY() + 2.0f, column.getWidth(), lane.getHeight() - 4.0f };
    }

    int stepAt(float x, const DrumPattern& p) const
    {
        for (int s = 0; s < p.numSteps(); ++s)
        {
            const auto column = padColumn(s, p);

            if (x >= column.getX() - 1.5f && x < column.getRight() + 1.5f)
                return s;
        }

        return -1;
    }

    /** Repaints the pads and the LED of one step (and the glow round them). */
    void repaintStep(int s)
    {
        const auto& p = owner.processor.getDrums().getCurrent().pattern;

        if (s >= 0 && s < p.numSteps())
            repaint(padColumn(s, p).expanded(5.0f, 0.0f).toNearestInt());
    }

    /**
        A silicone step pad standing out of its hole in the panel: the dark gap round it, its side wall
        under the top face, a matte top lit from above. The LED under it shines through the rubber, hot
        in the middle and deeper pink towards the thicker edges, brighter the harder the hit; its light
        leaks out of the gap. Empty pads are dark (lighter on the beat); the step playing glows faintly.
    */
    static void drawPad(juce::Graphics& g, juce::Rectangle<float> r, DrumHit hit, bool beatStart, bool playing)
    {
        const float corner = std::min(6.0f, r.getWidth() * 0.25f);
        const auto face = r.withTrimmedBottom(2.5f);

        if (hit == DrumHit::off)
        {
            if (playing)
            {
                g.setColour(pink.withAlpha(0.3f));
                g.fillRoundedRectangle(r.expanded(1.6f), corner + 1.6f);
            }

            g.setColour(juce::Colours::black);
            g.fillRoundedRectangle(r.expanded(0.6f), corner + 0.6f);

            auto top = beatStart ? juce::Colour(0xff3b3841) : juce::Colour(0xff2e2b34);
            auto bottom = beatStart ? juce::Colour(0xff25232a) : juce::Colour(0xff1c1a20);

            if (playing)
            {
                top = top.interpolatedWith(pink, 0.2f);
                bottom = bottom.interpolatedWith(pink, 0.12f);
            }

            g.setColour(bottom.darker(0.9f));
            g.fillRoundedRectangle(r, corner); // the wall
            g.setGradientFill(juce::ColourGradient(top, face.getX(), face.getY(), bottom, face.getX(), face.getBottom(), false));
            g.fillRoundedRectangle(face, corner);

            // Matte rubber: a soft light along the top edge, the face rolling off into shade at the bottom.
            g.setColour(juce::Colours::white.withAlpha(playing ? 0.2f : 0.11f));
            g.drawLine(face.getX() + corner, face.getY() + 1.0f, face.getRight() - corner, face.getY() + 1.0f, 1.0f);
            g.setGradientFill(juce::ColourGradient(juce::Colours::transparentBlack, face.getX(), face.getBottom() - face.getHeight() * 0.35f,
                                                   juce::Colours::black.withAlpha(0.3f), face.getX(), face.getBottom(), false));
            g.fillRoundedRectangle(face, corner);
            g.setColour(juce::Colours::black.withAlpha(0.55f));
            g.drawRoundedRectangle(face, corner, 0.8f);
            return;
        }

        const float strength = hit == DrumHit::accent ? 1.0f : hit == DrumHit::normal ? 0.7f : 0.3f;
        const float boost = playing ? 0.25f : 0.0f;

        // Light leaking out of the gap and onto the well round the pad.
        g.setColour(pink.withAlpha(juce::jlimit(0.0f, 1.0f, 0.16f * strength + boost * 0.5f)));
        g.fillRoundedRectangle(r.expanded(4.0f), corner + 4.0f);
        g.setColour(pink.withAlpha(juce::jlimit(0.0f, 1.0f, 0.45f * strength + boost)));
        g.fillRoundedRectangle(r.expanded(1.4f), corner + 1.4f);

        // The LED through the rubber: hot in the middle, deeper towards the edges.
        const auto hot = (hit == DrumHit::accent ? juce::Colour(0xffffd9ea) : hit == DrumHit::normal ? juce::Colour(0xffff86c2) : juce::Colour(0xffa83273))
                             .brighter(boost);
        const auto body = hit == DrumHit::accent ? juce::Colour(0xffff4fa6) : hit == DrumHit::normal ? pink : juce::Colour(0xff7a1f52);
        const auto edge = hit == DrumHit::accent ? juce::Colour(0xffc41a70) : hit == DrumHit::normal ? juce::Colour(0xffa3155c) : juce::Colour(0xff451230);

        g.setColour(edge.darker(0.8f));
        g.fillRoundedRectangle(r, corner); // the wall, lit from inside
        juce::ColourGradient glow(hot, face.getCentreX(), face.getCentreY(), edge, face.getCentreX() + std::max(face.getWidth(), face.getHeight()) * 0.62f,
                                  face.getCentreY(), true);
        glow.addColour(0.45, body);
        g.setGradientFill(glow);
        g.fillRoundedRectangle(face, corner);

        // The rubber's own surface: a soft light along the top edge, shade at the bottom.
        g.setColour(juce::Colours::white.withAlpha(0.32f));
        g.drawLine(face.getX() + corner, face.getY() + 1.0f, face.getRight() - corner, face.getY() + 1.0f, 1.0f);
        g.setGradientFill(juce::ColourGradient(juce::Colours::transparentBlack, face.getX(), face.getBottom() - face.getHeight() * 0.3f,
                                               juce::Colours::black.withAlpha(0.22f), face.getX(), face.getBottom(), false));
        g.fillRoundedRectangle(face, corner);
        g.setColour(edge.darker(1.2f).withAlpha(0.8f));
        g.drawRoundedRectangle(face, corner, 0.8f);

        // The marks moulded into the pad: a dot for a ghost note, a bar for an accent.
        if (hit == DrumHit::ghost)
        {
            g.setColour(juce::Colours::white.withAlpha(0.6f));
            g.fillEllipse(face.getCentreX() - 2.5f, face.getCentreY() - 2.5f, 5.0f, 5.0f);
        }
        else if (hit == DrumHit::accent)
        {
            const float w = std::min(14.0f, face.getWidth() * 0.5f);
            g.setColour(juce::Colour(0xff7a0f45).withAlpha(0.55f));
            g.fillRoundedRectangle(face.getCentreX() - w * 0.5f, face.getBottom() - 6.5f, w, 2.5f, 1.2f);
            g.setColour(juce::Colours::white.withAlpha(0.95f));
            g.fillRoundedRectangle(face.getCentreX() - w * 0.5f, face.getBottom() - 7.0f, w, 2.5f, 1.2f); // a bar: accent
        }
    }

    DrumsPage& owner;
    std::optional<DrumHit> painting;
    int shownStep = -1;
    std::array<int, numDrumVoices> lastHits {};
    std::array<juce::uint32, numDrumVoices> flashUntil {};
};

//==============================================================================
DrumsPage::DrumsPage(PluginProcessor& processorToUse)
    : processor(processorToUse),
      screen(std::make_unique<Screen>(*this)),
      grid(std::make_unique<StepGrid>(*this)),
      kitStrip(std::make_unique<KitStrip>(*this)),
      level(processorToUse, params::id::drumsLevel, "Level")
{
    level.setCompact(true);
    level.setTextColours(juce::Colour(0xffb9b9c2), juce::Colours::white);

    swing.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    swing.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    ui::letHardwareOverhang(swing);
    swing.setRange(0.0, 1.0, 0.01);
    swing.setDoubleClickReturnValue(true, 0.0);
    swing.setTooltip("Swing: every second 8th or 16th comes later (50 % straight, 67 % a triplet feel, 75 % dotted). Only on 8ths and 16ths.");
    swing.onValueChange = [this]
    {
        auto p = processor.getDrums().getCurrent().pattern;
        p.swing = (float) swing.getValue();
        edit(p);
    };

    start.setTooltip("Start or stop the drums (the same as Drums in the header). Right-click: MIDI Learn");
    start.onClick = [this] { processor.toggleDrums(); };
    start.onRightClick = [this]
    {
        MidiTarget target;
        target.kind = MidiTarget::Kind::drumsStartStop;
        showMidiLearnMenu(processor, target, &start);
    };

    fill.ledColour = amber;
    fill.setTooltip("Play the fill: from the next step to the end of the bar (the whole next bar in the last beat), then a crash. Right-click: MIDI Learn");
    fill.onClick = [this] { processor.drumsFill(); };
    fill.onRightClick = [this]
    {
        MidiTarget target;
        target.kind = MidiTarget::Kind::drumsFill;
        showMidiLearnMenu(processor, target, &fill);
    };

    previous.setTooltip("Previous pattern");
    previous.onClick = [this] { step(-1); };
    next.setTooltip("Next pattern");
    next.onClick = [this] { step(1); };

    beats.setTooltip("Beats in a bar");
    beats.onClick = [this] { showBeatsMenu(); };
    gridKey.setTooltip("Steps per beat: 8ths, triplets (shuffles, 12/8), 16ths or 16th-note triplets");
    gridKey.onClick = [this] { showGridMenu(); };

    grooveBar.setTooltip("Edit the groove: the bar that repeats");
    grooveBar.onClick = [this] { setShownPart(DrumPattern::groove); };
    fillBar.ledColour = amber;
    fillBar.setTooltip("Edit the fill: the bar Fill plays (from where it was pressed to the end of the bar)");
    fillBar.onClick = [this] { setShownPart(DrumPattern::fill); };

    saveKey.setTooltip("Save the changes to your pattern (factory patterns: Save as)");
    saveKey.onClick = [this] { save(); };
    saveAsKey.setTooltip("Save as one of your patterns, under a new name");
    saveAsKey.onClick = [this] { saveAs(); };
    more.setTooltip("Clear a bar, copy one bar to the other, delete your pattern");
    more.onClick = [this] { showMoreMenu(); };

    for (juce::Component* c : std::initializer_list<juce::Component*> { screen.get(), grid.get(), kitStrip.get(), &start, &fill, &previous, &next, &beats, &gridKey,
                                                                        &grooveBar, &fillBar, &saveKey, &saveAsKey, &more, &level, &swing })
        addAndMakeVisible(c);

    setLookAndFeel(&rackLook);
    refreshControls();
}

DrumsPage::~DrumsPage()
{
    setLookAndFeel(nullptr);
}

void DrumsPage::edit(const DrumPattern& pattern)
{
    processor.getDrums().edit(pattern);
    refreshControls();
    screen->repaint();
    grid->repaint();
}

void DrumsPage::setShownPart(int part)
{
    shownPart = part;
    refreshControls();
    grid->update();
    grid->repaint();
}

void DrumsPage::refreshControls()
{
    auto& session = processor.getDrums();
    const auto& p = session.getCurrent().pattern;
    lastVersion = session.getVersion();

    grooveBar.lit = shownPart == DrumPattern::groove;
    fillBar.lit = shownPart == DrumPattern::fill;
    saveKey.lit = session.isModified();
    swing.setValue(p.swing, juce::dontSendNotification);
    swing.setEnabled(swingApplies(p));

    for (auto* key : { &grooveBar, &fillBar, &saveKey })
        key->repaint();

    repaint();
}

void DrumsPage::update()
{
    auto& session = processor.getDrums();

    if (session.getVersion() != lastVersion)
    {
        refreshControls();
        grid->repaint();
    }

    const auto& machine = processor.getDrumMachine();
    const bool on = processor.getParameters().getRawParameterValue(params::id::drumsOn)->load() > 0.5f;

    if (start.lit != on || fill.lit != machine.isFillComing())
    {
        start.lit = on;
        fill.lit = machine.isFillComing();
        start.repaint();
        fill.repaint();
    }

    screen->repaint(); // the beat light, the tempo and the message
    grid->update();

    const auto download = processor.getDrumKitDownloader().getStatus();

    if (download.finishedCount != lastDownloadsFinished)
    {
        // A kit just arrived: play it (unless this is the page opening with an older download).
        if (lastDownloadsFinished >= 0)
            processor.setDrumKit(download.folderName);

        lastDownloadsFinished = download.finishedCount;
    }

    if (processor.getDrumKitStatus().loading || download.busy() || download.state != lastDownloadState
        || processor.getStatusVersion() != lastStatus)
    {
        lastStatus = processor.getStatusVersion();
        lastDownloadState = download.state;
        kitStrip->repaint();
    }
}

void DrumsPage::step(int delta)
{
    auto& session = processor.getDrums();
    const auto all = allPatterns(session);
    const auto& current = session.getCurrent();
    int index = -1;

    for (size_t i = 0; i < all.size(); ++i)
        if (all[i].name == current.name && all[i].style == current.style)
            index = (int) i;

    const int count = (int) all.size();
    const int target = index < 0 ? 0 : (index + delta + count) % count;
    session.select(all[(size_t) target]);
    refreshControls();
}

void DrumsPage::showPatternMenu()
{
    auto& session = processor.getDrums();
    const auto all = allPatterns(session);
    const auto& current = session.getCurrent();
    juce::PopupMenu menu;

    for (const auto& style : drumStyles())
    {
        bool header = false;

        for (const auto& p : all)
        {
            if (p.style != style)
                continue;

            if (! header)
            {
                menu.addSectionHeader(style == NamedDrumPattern::userStyle ? juce::String("Yours") : style);
                header = true;
            }

            menu.addItem(p.name, true, p.name == current.name && p.style == current.style, [this, p]
            {
                processor.getDrums().select(p);
                refreshControls();
            });
        }
    }

    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(screen.get()));
}

void DrumsPage::showBeatsMenu()
{
    const auto& p = processor.getDrums().getCurrent().pattern;
    juce::PopupMenu menu;
    menu.addSectionHeader("Beats in a bar");

    for (int b = 1; b <= DrumPattern::maxBeatsPerBar; ++b)
    {
        menu.addItem(juce::String(b) + (b == 1 ? " beat" : " beats"), true, b == p.beatsPerBar, [this, b]
        {
            auto copy = processor.getDrums().getCurrent().pattern;
            copy.resize(b, copy.stepsPerBeat);
            edit(copy);
        });
    }

    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&beats));
}

void DrumsPage::showGridMenu()
{
    const auto& p = processor.getDrums().getCurrent().pattern;
    juce::PopupMenu menu;
    menu.addSectionHeader("Steps per beat");

    for (const int perBeat : { 2, 3, 4, 6 })
    {
        menu.addItem(gridName(perBeat), true, perBeat == p.stepsPerBeat, [this, perBeat]
        {
            auto copy = processor.getDrums().getCurrent().pattern;
            copy.resize(copy.beatsPerBar, perBeat);
            edit(copy);
        });
    }

    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&gridKey));
}

void DrumsPage::showMoreMenu()
{
    auto& session = processor.getDrums();
    const bool fillShown = shownPart == DrumPattern::fill;
    juce::PopupMenu menu;

    menu.addItem(fillShown ? "Clear the fill bar" : "Clear the groove bar", [this]
    {
        auto p = processor.getDrums().getCurrent().pattern;
        p.parts[(size_t) shownPart] = {};
        edit(p);
    });
    menu.addItem("Copy the groove to the fill bar", [this]
    {
        auto p = processor.getDrums().getCurrent().pattern;
        p.parts[(size_t) DrumPattern::fill] = p.parts[(size_t) DrumPattern::groove];
        edit(p);
        setShownPart(DrumPattern::fill);
    });
    menu.addItem("Copy the fill to the groove bar", [this]
    {
        auto p = processor.getDrums().getCurrent().pattern;
        p.parts[(size_t) DrumPattern::groove] = p.parts[(size_t) DrumPattern::fill];
        edit(p);
        setShownPart(DrumPattern::groove);
    });
    menu.addSeparator();
    menu.addItem("Revert to the saved pattern", session.isModified(), false, [this]
    {
        auto& s = processor.getDrums();
        const auto current = s.getCurrent();

        for (const auto& p : allPatterns(s))
            if (p.name == current.name && p.style == current.style)
                s.select(p);

        refreshControls();
    });
    menu.addItem("Delete this pattern", session.getCurrent().isUser(), false, [this]
    {
        juce::String error;

        if (processor.getDrums().removeCurrent(error))
            message = "Deleted from your patterns (still playing until you choose another)";
        else
            message = error;

        messageUntil = juce::Time::getMillisecondCounter() + 4000;
        refreshControls();
    });

    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&more));
}

void DrumsPage::showKitMenu()
{
    const auto current = processor.getDrumKitStatus().folder;
    juce::PopupMenu menu;
    menu.addSectionHeader("Drum kit");
    menu.addItem("Purrcussion (synthesized)", true, current.isEmpty(), [this] { processor.setDrumKit({}); });

    const auto kits = scanDrumKits(drumKitsFolder());

    if (! kits.empty())
        menu.addSectionHeader("Recorded kits");

    for (const auto& kit : kits)
        menu.addItem(kit.title, true, kit.folderName == current, [this, folder = kit.folderName] { processor.setDrumKit(folder); });

    menu.addSeparator();
#if JUCE_MAC
    const char* showFolder = "Show the drum kits folder in Finder";
#elif JUCE_WINDOWS
    const char* showFolder = "Show the drum kits folder in Explorer";
#elif JUCE_IOS
    const char* showFolder = "Show the drum kits folder in Files";
#else
    const char* showFolder = "Show the drum kits folder";
#endif
#if JUCE_ANDROID
    juce::ignoreUnused(showFolder); // no app shows another's folder there
#else
    menu.addItem(showFolder, []
    {
        const auto folder = drumKitsFolder();
        folder.createDirectory();
#if JUCE_IOS
        platform::showFolder(folder);
#else
        folder.startAsProcess();
#endif
    });
#endif
    // Recorded kits to download from their official page (too large for the installers).
    auto& downloader = processor.getDrumKitDownloader();
    const auto download = downloader.getStatus();
    menu.addSectionHeader("Download a recorded kit (free, CC BY 4.0, from DrumGizmo.org)");

    for (const auto& kit : downloadableDrumKits())
    {
        const auto gb = [](juce::int64 bytes) { return juce::String((double) bytes / 1.0e9, 1) + " GB"; };

        if (download.busy() && download.folderName == kit.folderName)
            menu.addItem("Cancel the download of " + juce::String(kit.title), [&downloader] { downloader.cancel(); });
        else if (isDrumKitInstalled(kit, drumKitsFolder()))
            menu.addItem(juce::String(kit.title) + " (installed)", false, false, nullptr);
        else
            menu.addItem(juce::String(kit.title) + ": " + kit.description + " (" + gb(kit.downloadBytes) + " download, " + gb(kit.unpackedBytes)
                             + " on disk)",
                         ! download.busy(), false, [this, kit]
                         {
                             shownDownloadFailure.clear();
                             processor.getDrumKitDownloader().start(kit);
                             kitStrip->repaint();
                         });
    }

    menu.addItem("Other free kits (DrumGizmo.org)...", [] { juce::URL("https://drumgizmo.org/wiki/doku.php?id=kits").launchInDefaultBrowser(); });

    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(kitStrip.get()));
}

void DrumsPage::save()
{
    auto& session = processor.getDrums();

    if (! session.getCurrent().isUser())
    {
        saveAs();
        return;
    }

    juce::String error;
    message = session.save(error) ? juce::String("Saved") : error;
    messageUntil = juce::Time::getMillisecondCounter() + 3000;
    refreshControls();
}

void DrumsPage::saveAs()
{
    const auto& current = processor.getDrums().getCurrent();
    const auto suggestion = current.isUser() ? current.name : current.name + " (mine)";

    promptForText(prompt, "Save drum pattern", suggestion, "Save", [this](const juce::String& name)
    {
        juce::String error;
        message = processor.getDrums().saveAs(name, error) ? "Saved as \"" + name.trim() + "\"" : error;
        messageUntil = juce::Time::getMillisecondCounter() + 3000;
        refreshControls();
    });
}

//==============================================================================
void DrumsPage::paintBody(juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat().withTrimmedBottom(7.0f).withTrimmedRight(3.0f); // room for its shadow
    constexpr float corner = 16.0f;

    // The body stands on the chassis: dark anodised metal with fine brushing, its edge chamfered (lit
    // along the top and left, dark along the bottom and right).
    ui::drawCastShadow(g, area, corner, 6.0f, 1.0f);
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff2c2a30), 0.0f, area.getY(), juce::Colour(0xff121115), 0.0f, area.getBottom(), false));
    g.fillRoundedRectangle(area, corner);

    {
        juce::Graphics::ScopedSaveState state(g);
        juce::Path clip;
        clip.addRoundedRectangle(area, corner);
        g.reduceClipRegion(clip);
        juce::Random random(0x5eed);

        for (float y = area.getY() + 2.0f; y < area.getBottom(); y += 1.0f)
        {
            for (int streak = 0; streak < 2; ++streak)
            {
                const float length = area.getWidth() * (0.25f + 0.75f * random.nextFloat());
                const float x = area.getX() + random.nextFloat() * area.getWidth() - length * 0.3f;
                g.setColour(streak == 0 ? juce::Colours::white.withAlpha(0.006f + 0.016f * random.nextFloat())
                                        : juce::Colours::black.withAlpha(0.03f + 0.07f * random.nextFloat()));
                g.fillRect(x, y, length, 1.0f);
            }
        }

        // The sheen of brushed metal: the light stretched into a broad vertical band.
        juce::ColourGradient sheen(juce::Colours::transparentWhite, area.getX(), 0.0f, juce::Colours::transparentWhite, area.getRight(), 0.0f, false);
        sheen.addColour(0.26, juce::Colours::white.withAlpha(0.05f));
        sheen.addColour(0.55, juce::Colours::transparentWhite);
        sheen.addColour(0.88, juce::Colours::black.withAlpha(0.07f));
        g.setGradientFill(sheen);
        g.fillRect(area);

        // The leopard inlay along the top, under lacquer, with a chrome bead and its shadow under it.
        const auto trim = juce::Rectangle<float>(area.getX(), area.getY() + 1.0f, area.getWidth(), 9.0f);
        {
            juce::Graphics::ScopedSaveState inlay(g);
            g.reduceClipRegion(trim.toNearestInt());
            ui::drawLeopard(g, trim, ui::LeopardVariant::classic, ui::Theme::dark(), 41, 0.34f);
        }

        g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(0.4f), 0.0f, trim.getY(), juce::Colours::white.withAlpha(0.0f), 0.0f, trim.getY() + 5.0f, false));
        g.fillRect(trim.withHeight(5.0f));
        g.setGradientFill(juce::ColourGradient(juce::Colours::transparentBlack, 0.0f, trim.getCentreY(), juce::Colours::black.withAlpha(0.4f), 0.0f, trim.getBottom(), false));
        g.fillRect(trim.withTop(trim.getCentreY()));
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xfff4f4f8), 0.0f, trim.getBottom() - 0.5f, juce::Colour(0xff3c3c44), 0.0f, trim.getBottom() + 1.5f, false));
        g.fillRect(area.getX(), trim.getBottom() - 0.5f, area.getWidth(), 2.0f);
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff2a282e).withAlpha(0.0f), 0.0f, trim.getBottom() + 9.0f, juce::Colours::black.withAlpha(0.7f), 0.0f,
                                               trim.getBottom() + 1.5f, false));
        g.fillRect(area.getX(), trim.getBottom() + 1.5f, area.getWidth(), 7.5f);
    }

    {
        juce::ColourGradient chamfer(juce::Colours::white.withAlpha(0.22f), area.getX(), area.getY(), juce::Colours::black.withAlpha(0.6f),
                                     area.getX() + area.getHeight() * 0.35f, area.getBottom(), false);
        chamfer.addColour(0.1, juce::Colours::white.withAlpha(0.06f));
        chamfer.addColour(0.8, juce::Colours::black.withAlpha(0.25f));
        g.setGradientFill(chamfer);
        g.drawRoundedRectangle(area.reduced(1.25f), corner - 1.0f, 1.5f);
        g.setColour(juce::Colours::black);
        g.drawRoundedRectangle(area.reduced(0.5f), corner, 1.0f);
    }

    for (const auto& screw : { juce::Point<float>(15.0f, 26.0f), juce::Point<float>(area.getRight() - 15.0f, 26.0f),
                               juce::Point<float>(15.0f, area.getBottom() - 15.0f), juce::Point<float>(area.getRight() - 15.0f, area.getBottom() - 15.0f) })
        ui::drawScrew(g, screw, 5.0f, (juce::uint32) (screw.x * 7.0f + screw.y));

    // The name plate: brushed rose gold, like the amp's faceplate, with our sigil and the name in dark ink.
    const auto plate = juce::Rectangle<float>(34.0f, 38.0f, 192.0f, 70.0f);
    ui::drawRoseGoldPlate(g, plate, 29u);
    ui::drawSigil(g, { plate.getX() + 36.0f, plate.getCentreY() }, 21.0f, ui::plateInk().withAlpha(0.85f));
    const auto nameArea = plate.withTrimmedLeft(64.0f).withTrimmedRight(8.0f);
    g.setFont(ui::font(19.0f, ui::Weight::bold, 0.03f));
    g.setColour(juce::Colours::white.withAlpha(0.35f)); // stamped: light on the lower edge of the letters
    g.drawText("Purrcussion", nameArea.withTrimmedBottom(31.0f).translated(0.0f, 1.0f), juce::Justification::bottomLeft);
    g.setColour(ui::plateInk());
    g.drawText("Purrcussion", nameArea.withTrimmedBottom(31.0f), juce::Justification::bottomLeft);
    g.setFont(ui::font(9.0f, ui::Weight::bold, 0.2f));
    g.setColour(ui::plateInk().withAlpha(0.8f));
    g.drawText("DRUM MACHINE", nameArea.withTrimmedTop(42.0f).withHeight(12.0f).translated(1.0f, 0.0f), juce::Justification::centredLeft);

    // Engraved labels over the controls.
    const auto labelAbove = [&g](juce::Component& c, const juce::String& text, float width = 0.0f)
    {
        const auto b = c.getBounds().toFloat();
        engrave(g, text, { b.getX(), b.getY() - 17.0f, width > 0.0f ? width : b.getWidth(), 14.0f }, juce::Justification::centredLeft);
    };

    labelAbove(previous, "PATTERN", 120.0f);
    labelAbove(start, "DRUMS", 120.0f);
    labelAbove(beats, "TIME", 120.0f);
    labelAbove(grooveBar, "EDIT", 200.0f);
    labelAbove(saveKey, "STORE", 200.0f);

    const auto sw = swing.getBounds().toFloat();
    engrave(g, "SWING", sw.withY(sw.getY() - 17.0f).withHeight(14.0f), juce::Justification::centred);
}

void DrumsPage::paint(juce::Graphics& g)
{
    // The body is drawn once, at the pixel scale it is shown at, and kept.
    const auto area = getLocalBounds().toFloat();
    const float scale = juce::jlimit(1.0f, 4.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    const int width = juce::jmax(1, juce::roundToInt(area.getWidth() * scale)), height = juce::jmax(1, juce::roundToInt(area.getHeight() * scale));

    if (bodyCache.getWidth() != width || bodyCache.getHeight() != height || std::abs(scale - bodyScale) > 0.001f)
    {
        bodyCache = juce::Image(juce::Image::ARGB, width, height, true);
        bodyScale = scale;
        juce::Graphics cache(bodyCache);
        cache.addTransform(juce::AffineTransform::scale((float) width / area.getWidth(), (float) height / area.getHeight()));
        paintBody(cache);
    }

    g.setOpacity(1.0f); // images are drawn with the last colour's opacity
    g.drawImage(bodyCache, area);

    // The swing knob's value (the level knob draws its own).
    const auto sw = swing.getBounds().toFloat();
    const auto& p = processor.getDrums().getCurrent().pattern;
    g.setFont(ui::font(11.5f, ui::Weight::semibold));
    g.setColour(swingApplies(p) ? juce::Colours::white : juce::Colour(0xff6c6873));
    g.drawText(swingApplies(p) ? juce::String(juce::roundToInt(50.0f + 25.0f * p.swing)) + "%" : juce::String("-"),
               sw.withY(sw.getBottom() + 2.0f).withHeight(14.0f), juce::Justification::centred);
}

void DrumsPage::resized()
{
    auto area = getLocalBounds().reduced(24, 0);
    auto top = area.removeFromTop(132).withTrimmedTop(26);

    // Name plate | screen | pattern keys | transport | time | swing | level
    top.removeFromLeft(214);
    screen->setBounds(top.removeFromLeft(430).withTrimmedBottom(10));
    top.removeFromLeft(16);

    auto patternKeys = top.removeFromLeft(92).withHeight(72).translated(0, 10);
    previous.setBounds(patternKeys.removeFromTop(32));
    next.setBounds(patternKeys.removeFromBottom(32));
    top.removeFromLeft(16);

    auto transport = top.removeFromLeft(104).withHeight(72).translated(0, 10);
    start.setBounds(transport.removeFromTop(32));
    fill.setBounds(transport.removeFromBottom(32));
    top.removeFromLeft(16);

    auto time = top.removeFromLeft(92).withHeight(72).translated(0, 10);
    beats.setBounds(time.removeFromTop(32));
    gridKey.setBounds(time.removeFromBottom(32));
    top.removeFromLeft(14);

    swing.setBounds(top.removeFromLeft(76).withHeight(64).translated(0, 12).reduced(4));
    top.removeFromLeft(6);
    level.setBounds(top.removeFromLeft(86).withHeight(96).translated(0, -6));

    // Edit and store keys over the grid.
    auto keys = area.removeFromTop(52).withTrimmedTop(14).withTrimmedBottom(4);
    grooveBar.setBounds(keys.removeFromLeft(118));
    keys.removeFromLeft(8);
    fillBar.setBounds(keys.removeFromLeft(104));
    more.setBounds(keys.removeFromRight(86));
    keys.removeFromRight(8);
    saveAsKey.setBounds(keys.removeFromRight(96));
    keys.removeFromRight(8);
    saveKey.setBounds(keys.removeFromRight(86));
    keys.removeFromLeft(24);
    keys.removeFromRight(24);
    kitStrip->setBounds(keys);

    area.removeFromTop(8);
    grid->setBounds(area.withTrimmedBottom(22));
}

} // namespace dsg
