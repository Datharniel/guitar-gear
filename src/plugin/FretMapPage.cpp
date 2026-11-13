#include "plugin/FretMapPage.h"

#include "plugin/Parameters.h"
#include "plugin/PluginProcessor.h"
#include "plugin/RigPanels.h"
#include "plugin/TunerViews.h"
#include "ui/AmpArt.h"
#include "ui/Fonts.h"
#include "ui/FretMapArt.h"
#include "ui/Painters.h"
#include "ui/PedalArt.h"

namespace dsg
{

namespace
{
const juce::Colour pink(0xffff2e93), screenPink(0xffff4fa6), amber(0xffffc23d), engraving(0xff8e8a96);

// The page is laid out at 1248 x 608 (the editor's page area); everything is placed from these.
constexpr float bodyBottom = 410.0f;
constexpr int panelsTop = 422;
const juce::Rectangle<int> neckArea { 30, 162, 1188, 204 };

juce::String utf8(const char* text) { return juce::String::fromUTF8(text); }

const char* modeName(FretMapMode mode)
{
    switch (mode)
    {
        case FretMapMode::chords: return "Chords";
        case FretMapMode::scales: return "Scales";
        case FretMapMode::arpeggios: return "Arpeggios";
        case FretMapMode::nameChord: return "Name a chord";
        case FretMapMode::practice: return "Practice";
        case FretMapMode::tuner: return "Tuner";
    }

    return "";
}

bool usesScale(FretMapMode m) { return m == FretMapMode::scales || m == FretMapMode::practice; }
bool usesPositions(FretMapMode m) { return m == FretMapMode::scales || m == FretMapMode::arpeggios || m == FretMapMode::practice; }

juce::String capitalise(const juce::String& s) { return s.substring(0, 1).toUpperCase() + s.substring(1); }

/** Engraved text on the hardware: a dark shadow under light paint. */
void engrave(juce::Graphics& g, const juce::String& text, juce::Rectangle<float> area, juce::Justification justification, float size = 10.5f,
             juce::Colour colour = engraving)
{
    g.setFont(ui::font(size, ui::Weight::bold, 0.16f));
    g.setColour(juce::Colours::black.withAlpha(0.8f));
    g.drawText(text, area.translated(0.0f, 1.0f), justification);
    g.setColour(colour);
    g.drawText(text, area, justification);
}

/** A paragraph in the theme's text colour, wrapped to the width; returns its height. */
float paragraph(juce::Graphics& g, const juce::String& text, juce::Rectangle<float> area, float size, juce::Colour colour,
                ui::Weight weight = ui::Weight::regular)
{
    juce::AttributedString s;
    s.setWordWrap(juce::AttributedString::byWord);
    s.setLineSpacing(2.0f);
    s.append(text, ui::font(size, weight), colour);
    juce::TextLayout layout;
    layout.createLayout(s, area.getWidth());
    layout.draw(g, area.withHeight(layout.getHeight()));
    return layout.getHeight();
}

/** A small key drawn in a panel, in the theme's colours: lit (a pink jewel and outline), hovered, pressed. */
void drawPanelKey(juce::Graphics& g, juce::Rectangle<float> r, const juce::String& text, const juce::String& sub, bool lit, bool hovered, bool enabled = true)
{
    const auto& theme = ui::currentTheme();
    const bool dark = theme.name == "Dark";
    g.setColour(juce::Colours::black.withAlpha(dark ? 0.5f : 0.14f));
    g.fillRoundedRectangle(r.translated(0.0f, 1.5f), 6.0f);
    const auto top = lit ? (dark ? juce::Colour(0xff3a2030) : juce::Colour(0xffffe3ef)) : (dark ? juce::Colour(0xff2a282e) : juce::Colour(0xfffbf8fa));
    const auto bottom = lit ? (dark ? juce::Colour(0xff1d1018) : juce::Colour(0xfff6c8dc)) : (dark ? juce::Colour(0xff151418) : juce::Colour(0xffe9e4e8));
    g.setGradientFill(juce::ColourGradient(top.brighter(hovered && enabled ? 0.1f : 0.0f), r.getX(), r.getY(), bottom, r.getX(), r.getBottom(), false));
    g.fillRoundedRectangle(r, 6.0f);
    g.setColour(juce::Colours::white.withAlpha(dark ? 0.1f : 0.8f));
    g.drawLine(r.getX() + 6.0f, r.getY() + 1.0f, r.getRight() - 6.0f, r.getY() + 1.0f, 1.0f);
    g.setColour(lit ? pink.withAlpha(0.9f) : hovered && enabled ? pink.withAlpha(0.5f) : juce::Colours::black.withAlpha(dark ? 0.6f : 0.14f));
    g.drawRoundedRectangle(r, 6.0f, lit ? 1.3f : 1.0f);

    auto inner = r.reduced(std::min(8.0f, r.getWidth() * 0.12f), 2.0f);

    if (lit)
    {
        ui::drawJewelLed(g, { inner.getX() + 3.0f, r.getCentreY() }, 3.0f, true, pink);
        inner.removeFromLeft(10.0f);
    }

    const auto ink = enabled ? (lit ? (dark ? juce::Colours::white : theme.accentText) : theme.text.withAlpha(0.88f)) : theme.dimText.withAlpha(0.5f);

    if (sub.isEmpty())
    {
        g.setFont(ui::font(12.0f, ui::Weight::semibold, 0.02f));
        g.setColour(ink);
        g.drawText(text, inner, juce::Justification::centred);
        return;
    }

    g.setFont(ui::font(9.5f, ui::Weight::bold, 0.08f));
    g.setColour(lit ? ink.withAlpha(0.8f) : theme.dimText);
    g.drawText(sub, inner.removeFromTop(inner.getHeight() * 0.42f), juce::Justification::centredBottom);
    g.setFont(ui::font(12.5f, ui::Weight::bold));
    g.setColour(ink);
    g.drawText(text, inner, juce::Justification::centredTop);
}

/** The colour and label of a note, from the interval map (or silver, unnamed). */
struct NeckDot
{
    int string = 0, fret = 0;
    juce::Colour colour;
    juce::String label;
    bool dim = false, root = false;
};

/** "fret 5" or "open", as the shapes are named. */
juce::String fretLabel(int position) { return position == 0 ? juce::String("open") : "fret " + juce::String(position); }

/** The tuning's notes, "E A D G B E". */
juce::String tuningNotes(const fret::Tuning& tuning, fret::Accidentals accidentals, bool octaves = false)
{
    juce::StringArray names;

    for (const int n : tuning)
        names.add(octaves ? fret::midiName(n, accidentals) : fret::pitchClassName(n, accidentals));

    return names.joinIntoString(" ");
}

/** The flat list of chord or scale keys, in picker order. */
juce::StringArray typeKeys(bool scales)
{
    juce::StringArray keys;

    for (const auto& group : scales ? fret::scaleGroups() : fret::chordGroups())
        keys.addArray(group.keys);

    return keys;
}

juce::String groupOf(const juce::String& key, bool scales)
{
    for (const auto& group : scales ? fret::scaleGroups() : fret::chordGroups())
        if (group.keys.contains(key))
            return group.name;

    return {};
}

/** A factory tuning with exactly these notes, if there is one (an edited tuning can land on one). */
const fret::TuningPreset* presetWithNotes(const fret::Tuning& notes, const juce::String& instrument)
{
    const fret::TuningPreset* found = nullptr;

    for (const auto& p : fret::tuningPresets())
        if (p.notes == notes && (found == nullptr || p.instrument == instrument))
            found = &p;

    return found;
}
} // namespace

//==============================================================================
/** Everything the state leads to, worked out once per change. */
struct FretMapPage::Derived
{
    FretMapState s;
    std::vector<fret::Voicing> voicings;
    fret::Positions positions;
    std::vector<fret::WalkNote> walk;
    std::vector<fret::ChordMatch> matches;
    std::array<int, 12> map {};
    fret::Root root;
    const fret::ChordType* chord = nullptr;
    const fret::ScaleType* scale = nullptr;
    std::vector<int> intervals; // of what is shown
    std::vector<NeckDot> dots;
    std::vector<int> mutes;
    std::optional<fret::Fingering::Barre> barre;
    std::optional<juce::Range<int>> window;
    juce::String kicker, title, subtitle;

    juce::String labelFor(int interval) const
    {
        return s.intervalLabels ? fret::intervalLabel(interval) : fret::spellInterval(root, interval, s.accidentals);
    }

    void compute(const FretMapState& state, const juce::String& tuningName)
    {
        s = state;
        map.fill(-1);
        const auto& t = s.tuning;
        const int numStrings = (int) t.size();
        const auto acc = s.accidentals;
        root = s.root;

        const auto addDot = [&](int i, int f, bool dim, const juce::String& labelOverride = {})
        {
            const int pc = fret::mod12(t[(size_t) i] + f);
            const int interval = map[(size_t) pc];
            NeckDot d;
            d.string = i;
            d.fret = f;
            d.colour = ui::familyColour(interval >= 0 ? fret::familyOf(interval) : fret::Family::other);
            d.label = labelOverride.isNotEmpty() ? labelOverride : interval >= 0 ? labelFor(interval) : fret::pitchClassName(pc, acc);
            d.dim = dim;
            d.root = interval == 0;
            dots.push_back(d);
        };

        const auto rootName = fret::rootName(root, acc);

        switch (s.mode)
        {
            case FretMapMode::chords:
            {
                chord = &fret::chordType(s.chord);
                intervals = chord->intervals;
                map = fret::intervalMap(chord->intervals, root.pc);
                voicings = fret::findVoicings(t, s.frets, *chord, root.pc, { s.inversions, s.stretch });
                const auto* selected = s.voicing < (int) voicings.size() ? &voicings[(size_t) s.voicing] : nullptr;

                if (s.showAll)
                    for (int i = 0; i < numStrings; ++i)
                        for (int f = 0; f <= s.frets; ++f)
                            if (map[(size_t) fret::mod12(t[(size_t) i] + f)] >= 0 && ! (selected != nullptr && selected->frets[(size_t) i] == f))
                                addDot(i, f, true);

                if (selected != nullptr)
                {
                    const auto fingering = fret::fingeringFor(selected->frets);

                    for (int i = 0; i < numStrings; ++i)
                    {
                        const int f = selected->frets[(size_t) i];

                        if (f < 0)
                        {
                            if (! s.showAll || map[(size_t) fret::mod12(t[(size_t) i])] < 0)
                                mutes.push_back(i);

                            continue;
                        }

                        addDot(i, f, false, s.fingers ? (f == 0 ? juce::String("O") : juce::String(fingering.fingers[(size_t) i])) : juce::String());
                    }

                    if (s.fingers)
                        barre = fingering.barre;
                }

                kicker = "CHORD";
                title = rootName + chord->symbol;
                subtitle = rootName + " " + chord->name;
                break;
            }

            case FretMapMode::scales:
            case FretMapMode::arpeggios:
            case FretMapMode::practice:
            {
                const bool arpeggio = s.mode == FretMapMode::arpeggios;
                chord = arpeggio ? &fret::chordType(s.chord) : nullptr;
                scale = arpeggio ? nullptr : &fret::scaleType(s.scale);
                intervals = arpeggio ? chord->intervals : scale->intervals;
                map = fret::intervalMap(intervals, root.pc);

                fret::PositionRequest request;
                request.mode = s.positionMode;
                request.boxIndex = s.boxIndex;
                request.string = s.positionString;
                request.rangeLow = s.rangeLow;
                request.rangeHigh = s.rangeHigh;
                request.arpeggio = arpeggio;
                positions = fret::positionsFor(t, s.frets, intervals, root.pc, request, acc);

                for (const auto& d : fret::scaleDots(t, s.frets, intervals, root.pc, positions))
                    addDot(d.string, d.fret, d.dim);

                walk = fret::walkFor(t, s.frets, intervals, root.pc, positions);

                if (positions.box && positions.box->kind != fret::Box::Kind::string)
                    window = juce::Range<int>(positions.box->low, positions.box->high);
                else if (positions.mode == fret::PositionMode::range)
                    window = juce::Range<int>(positions.rangeLow, positions.rangeHigh);

                const auto where = positions.box ? ", " + positions.box->label
                                 : positions.mode == fret::PositionMode::range ? ", frets " + juce::String(positions.rangeLow) + utf8("\xe2\x80\x93") + juce::String(positions.rangeHigh)
                                                                               : juce::String();
                kicker = (s.mode == FretMapMode::practice ? "PRACTICE" : arpeggio ? "ARPEGGIO" : "SCALE") + where.toUpperCase();

                if (arpeggio)
                {
                    title = rootName + chord->symbol + " arpeggio";
                    subtitle = rootName + " " + chord->name + ", one note at a time";
                }
                else
                {
                    title = rootName + " " + scale->name;
                    subtitle = capitalise(scale->alt) + (scale->alt.contains("notes") ? juce::String() : ", " + juce::String((int) scale->intervals.size()) + " notes");
                }

                break;
            }

            case FretMapMode::nameChord:
            {
                matches = fret::nameChord(t, s.picked, acc);
                const auto* best = matches.empty() ? nullptr : &matches.front();

                if (best != nullptr)
                {
                    root = best->root;
                    chord = best->chord;
                    intervals = chord->intervals;
                    map = fret::intervalMap(chord->intervals, root.pc);
                }

                int held = 0;

                for (int i = 0; i < numStrings; ++i)
                {
                    if (s.picked[(size_t) i] < 0)
                        continue;

                    ++held;
                    addDot(i, s.picked[(size_t) i], false);
                }

                kicker = "NAME A CHORD";

                if (best != nullptr)
                {
                    title = fret::matchName(*best, acc);
                    subtitle = fret::rootName(best->root, acc) + " " + best->chord->name + (best->noFifth ? ", without the 5th" : "")
                             + (best->bassPc != best->root.pc ? ", with " + fret::pitchClassName(best->bassPc, acc) + " in the bass" : juce::String());
                }
                else
                {
                    title = held > 0 ? "Keep going" : "Click some notes";
                    subtitle = held < 2 ? "Place at least two notes on the neck to name a chord." : "These notes do not match a chord in the list.";
                }

                break;
            }

            case FretMapMode::tuner:
            {
                for (int i = 0; i < numStrings; ++i)
                {
                    NeckDot d;
                    d.string = i;
                    d.fret = 0;
                    d.colour = i == s.tunerTarget ? pink : ui::familyColour(fret::Family::other);
                    d.label = fret::pitchClassName(t[(size_t) i], acc);
                    d.root = i == s.tunerTarget;
                    dots.push_back(d);
                }

                kicker = "TUNER";
                title = "Tune to " + tuningName;
                subtitle = tuningNotes(t, acc, true);
                break;
            }
        }
    }
};

//==============================================================================
/** A glass screen that draws what it is given; click, scroll or Prev/Next step it. */
class FretMapPage::Screen final : public juce::Component, public juce::SettableTooltipClient
{
public:
    std::function<void(juce::Graphics&, juce::Rectangle<float>)> draw;
    std::function<void()> onClick;
    std::function<void(int)> onStep;

    void paint(juce::Graphics& g) override
    {
        const auto area = getLocalBounds().toFloat().reduced(2.0f);
        ui::drawGlassScreen(g, area, 6.0f);

        if (isMouseOver() && onClick)
        {
            g.setColour(pink.withAlpha(0.35f));
            g.drawRoundedRectangle(area.reduced(0.5f), 6.0f, 1.0f);
        }

        if (draw)
            draw(g, area.reduced(10.0f, 4.0f));
    }

    void mouseEnter(const juce::MouseEvent&) override { repaint(); }
    void mouseExit(const juce::MouseEvent&) override { repaint(); }

    void mouseDown(const juce::MouseEvent&) override
    {
        if (onClick)
            onClick();
    }

    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& wheel) override
    {
        if (! onStep)
            return;

        wheelSum += wheel.deltaY;

        if (std::abs(wheelSum) > 0.12f)
        {
            onStep(wheelSum > 0.0f ? -1 : 1);
            wheelSum = 0.0f;
        }
    }

private:
    float wheelSum = 0.0f;
};

//==============================================================================
/** The neck: the cached wood and metal, then the notes as LEDs, the box, the barre, hover and flashes. */
class FretMapPage::Neck final : public juce::Component
{
public:
    explicit Neck(FretMapPage& ownerToUse) : owner(ownerToUse) {}

    ui::NeckGeometry geometry() const
    {
        const auto& s = owner.derived->s;
        return { getLocalBounds().toFloat(), (int) s.tuning.size(), s.frets, s.leftHanded };
    }

    /** Lights a note for a moment, `delayMs` from now (it pops, then settles). */
    void flash(int string, int fret, float delayMs, float lengthMs)
    {
        const auto now = juce::Time::getMillisecondCounter();
        flashes.push_back({ string, fret, now + (juce::uint32) std::max(0.0f, delayMs), (juce::uint32) std::max(60.0f, lengthMs) });
    }

    void clearFlashes() { flashes.clear(); }

    /** Message thread, at the page's refresh: repaints while notes are lit. */
    void tick()
    {
        const auto now = juce::Time::getMillisecondCounter();
        const bool any = ! flashes.empty();
        flashes.erase(std::remove_if(flashes.begin(), flashes.end(), [now](const Flash& f) { return now > f.start + f.length; }), flashes.end());

        if (any)
            repaint();
    }

    void setHot(std::optional<fret::FretPosition> position)
    {
        if (position != hot)
        {
            hot = position;
            repaint();
        }
    }

    void paint(juce::Graphics& g) override
    {
        const auto& d = *owner.derived;
        const auto n = geometry();

        // The neck itself, drawn once per tuning, fret count and hand, at the pixel scale shown.
        const float scale = juce::jlimit(1.0f, 4.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
        const auto key = juce::String(getWidth()) + "|" + juce::String(scale) + "|" + juce::String(d.s.frets) + "|" + (d.s.leftHanded ? "L" : "R") + "|"
                       + tuningNotes(d.s.tuning, d.s.accidentals, true);

        if (key != cacheKey)
        {
            cacheKey = key;
            cache = juce::Image(juce::Image::ARGB, juce::jmax(1, juce::roundToInt((float) getWidth() * scale)), juce::jmax(1, juce::roundToInt((float) getHeight() * scale)), true);
            juce::Graphics cg(cache);
            cg.addTransform(juce::AffineTransform::scale(scale));
            ui::drawNeck(cg, n, d.s.tuning, d.s.accidentals);
        }

        g.setOpacity(1.0f);
        g.drawImage(cache, getLocalBounds().toFloat());

        // The box or fret range: a frame of light over the board.
        if (d.window)
        {
            const float a = d.window->getStart() == 0 ? n.mirror(n.labelRight + 2.0f) : n.wireX(d.window->getStart() - 1);
            const float b = n.wireX(std::min(n.frets, d.window->getEnd()));
            const auto frame = juce::Rectangle<float>(std::min(a, b) + 2.0f, n.boardTop - 5.0f, std::abs(b - a) - 4.0f, n.boardBottom - n.boardTop + 10.0f);
            g.setColour(juce::Colours::white.withAlpha(0.06f));
            g.fillRoundedRectangle(frame, 7.0f);
            g.setColour(pink.withAlpha(0.25f));
            g.drawRoundedRectangle(frame.expanded(1.5f), 8.0f, 3.0f);
            g.setColour(juce::Colour(0xffffb3d6).withAlpha(0.9f));
            g.drawRoundedRectangle(frame, 7.0f, 1.4f);
        }

        // Muted strings: a cross before the nut.
        for (const int s : d.mutes)
        {
            const auto c = n.noteCentre(s, 0);
            const float k = std::min(5.0f, n.gap * 0.22f);
            g.setColour(juce::Colour(0xffb4b0bc));
            g.drawLine(c.x - k, c.y - k, c.x + k, c.y + k, 2.0f);
            g.drawLine(c.x + k, c.y - k, c.x - k, c.y + k, 2.0f);
        }

        // The barre: a finger's width of light behind the notes it holds.
        if (d.barre)
        {
            const float x = n.noteCentre(0, d.barre->fret).x;
            const float y1 = n.stringY(d.barre->highString) - n.dotRadius(), y2 = n.stringY(d.barre->lowString) + n.dotRadius();
            const float w = n.dotRadius() * 1.5f;
            g.setColour(pink.withAlpha(0.3f));
            g.fillRoundedRectangle(x - w * 0.5f - 3.0f, y1 - 3.0f, w + 6.0f, y2 - y1 + 6.0f, w * 0.5f + 3.0f);
            g.setColour(juce::Colours::white.withAlpha(0.45f));
            g.fillRoundedRectangle(x - w * 0.5f, y1, w, y2 - y1, w * 0.5f);
        }

        // The notes: faded ones first, lit ones over them.
        const auto now = juce::Time::getMillisecondCounter();
        const float radius = n.dotRadius();

        for (const bool dimPass : { true, false })
        {
            for (const auto& dot : d.dots)
            {
                if (dot.dim != dimPass)
                    continue;

                float emphasis = 0.0f;

                for (const auto& f : flashes)
                {
                    if (f.string == dot.string && f.fret == dot.fret && now >= f.start)
                    {
                        const float t = (float) (now - f.start) / (float) f.length;
                        emphasis = std::max(emphasis, t < 0.15f ? t / 0.15f : 1.0f - (t - 0.15f) / 0.85f);
                    }
                }

                const bool isHot = hot && hot->string == dot.string && hot->fret == dot.fret;
                const bool hovered = hover && hover->string == dot.string && hover->fret == dot.fret;

                if (isHot) // the practice note: a pink ring of light round it
                {
                    const auto c = n.noteCentre(dot.string, dot.fret);
                    const float ring = radius * 1.75f;
                    g.setColour(pink.withAlpha(0.3f));
                    g.drawEllipse(c.x - ring, c.y - ring, 2.0f * ring, 2.0f * ring, 5.0f);
                    g.setColour(pink);
                    g.drawEllipse(c.x - ring, c.y - ring, 2.0f * ring, 2.0f * ring, 1.6f);
                }
                ui::drawNoteLed(g, n.noteCentre(dot.string, dot.fret), radius, dot.colour, dot.label, dot.dim && emphasis <= 0.0f && ! isHot,
                                dot.root, std::max({ emphasis, isHot ? 0.85f : 0.0f, hovered ? 0.25f : 0.0f }));
            }
        }

        // Hover: a ring where the note would be, and its name in a small tag above it.
        if (hover)
        {
            const auto c = n.noteCentre(hover->string, hover->fret);
            g.setColour(juce::Colours::white.withAlpha(0.6f));
            g.drawEllipse(c.x - radius - 2.0f, c.y - radius - 2.0f, 2.0f * radius + 4.0f, 2.0f * radius + 4.0f, 1.2f);

            const int midi = d.s.tuning[(size_t) hover->string] + hover->fret;
            const int interval = d.map[(size_t) fret::mod12(midi)];
            juce::String text = fret::midiName(midi, d.s.accidentals);

            if (interval >= 0)
                text << "  " << fret::intervalLabel(interval);

            text << "  " << utf8("\xc2\xb7") << "  string " << juce::String((int) d.s.tuning.size() - hover->string) << ", "
                 << (hover->fret == 0 ? juce::String("open") : "fret " + juce::String(hover->fret));
            g.setFont(ui::font(11.5f, ui::Weight::semibold));
            const float w = juce::GlyphArrangement::getStringWidth(g.getCurrentFont(), text) + 18.0f;
            const float above = c.y - radius - 26.0f;
            auto tag = juce::Rectangle<float>(c.x - w * 0.5f, above >= 0.0f ? above : c.y + radius + 6.0f, w, 20.0f);
            tag = tag.withX(juce::jlimit(0.0f, (float) getWidth() - w, tag.getX()));
            g.setColour(juce::Colours::black.withAlpha(0.5f));
            g.fillRoundedRectangle(tag.translated(0.0f, 2.0f), 6.0f);
            g.setColour(juce::Colour(0xf0141217));
            g.fillRoundedRectangle(tag, 6.0f);
            g.setColour(pink.withAlpha(0.7f));
            g.drawRoundedRectangle(tag, 6.0f, 1.0f);
            g.setColour(juce::Colours::white);
            g.drawText(text, tag, juce::Justification::centred);
        }
    }

    void mouseMove(const juce::MouseEvent& e) override
    {
        const auto h = geometry().hit(e.position);

        if (h != hover)
        {
            hover = h;
            setMouseCursor(h ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
            repaint();
        }
    }

    void mouseExit(const juce::MouseEvent&) override
    {
        hover.reset();
        repaint();
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        if (const auto h = geometry().hit(e.position))
            owner.neckClicked(h->string, h->fret);
    }

private:
    struct Flash
    {
        int string, fret;
        juce::uint32 start, length;
    };

    FretMapPage& owner;
    juce::Image cache;
    juce::String cacheKey;
    std::optional<fret::FretPosition> hover, hot;
    std::vector<Flash> flashes;
};

//==============================================================================
/** The chord shapes as small charts on cards, side by side; click one to see it on the neck and hear it. */
class FretMapPage::ShapeStrip final : public juce::Component
{
public:
    static constexpr int cardWidth = 74, cardHeight = 104, gap = 6;

    explicit ShapeStrip(FretMapPage& ownerToUse) : owner(ownerToUse) {}

    void refresh()
    {
        const int count = (int) owner.derived->voicings.size();
        setSize(std::max(1, count * (cardWidth + gap) - gap), cardHeight);
        repaint();
    }

    juce::Rectangle<int> card(int i) const { return { i * (cardWidth + gap), 0, cardWidth, cardHeight }; }

    void paint(juce::Graphics& g) override
    {
        const auto& d = *owner.derived;
        const auto& theme = ui::currentTheme();
        const bool dark = theme.name == "Dark";

        for (int i = 0; i < (int) d.voicings.size(); ++i)
        {
            const auto r = card(i).toFloat().reduced(1.0f, 2.0f);

            if (! g.clipRegionIntersects(r.toNearestInt()))
                continue;

            const auto& v = d.voicings[(size_t) i];
            const bool selected = i == d.s.voicing, hovered = i == hoverIndex;

            g.setColour(juce::Colours::black.withAlpha(dark ? 0.45f : 0.1f));
            g.fillRoundedRectangle(r.translated(0.0f, 1.5f), 7.0f);
            g.setColour(dark ? juce::Colour(0xff1d1c21).brighter(hovered ? 0.12f : 0.0f) : juce::Colour(0xfffdfbfc).darker(hovered ? 0.03f : 0.0f));
            g.fillRoundedRectangle(r, 7.0f);
            g.setColour(selected ? pink : hovered ? pink.withAlpha(0.45f) : juce::Colours::black.withAlpha(dark ? 0.7f : 0.15f));
            g.drawRoundedRectangle(r, 7.0f, selected ? 1.8f : 1.0f);

            if (selected)
            {
                g.setColour(pink.withAlpha(0.18f));
                g.drawRoundedRectangle(r.expanded(2.0f), 9.0f, 3.0f);
            }

            ui::drawChordChart(g, r.reduced(7.0f, 6.0f).withTrimmedBottom(20.0f), v.frets, d.s.tuning, d.map, fret::fingeringFor(v.frets), d.s.leftHanded,
                               theme.text);

            const int bassInterval = d.map[(size_t) v.bassPc];
            const auto inversion = v.bassPc != d.root.pc && bassInterval >= 0 ? "/" + fret::spellInterval(d.root, bassInterval, d.s.accidentals) : juce::String();
            g.setFont(ui::font(10.5f, selected ? ui::Weight::bold : ui::Weight::semibold));
            g.setColour(selected ? theme.accentText : theme.dimText);
            g.drawText(fretLabel(v.position) + (inversion.isNotEmpty() ? "  " + inversion : juce::String()), r.withTop(r.getBottom() - 20.0f),
                       juce::Justification::centred);
        }
    }

    void mouseMove(const juce::MouseEvent& e) override
    {
        const int i = indexAt(e.x);

        if (i != hoverIndex)
        {
            hoverIndex = i;
            setMouseCursor(i >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
            repaint();
        }
    }

    void mouseExit(const juce::MouseEvent&) override
    {
        hoverIndex = -1;
        repaint();
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        const int i = indexAt(e.x);

        if (i < 0)
            return;

        const auto frets = owner.derived->voicings[(size_t) i].frets;
        owner.change([i](FretMapState& s) { s.voicing = i; });
        owner.playShape(frets);
    }

private:
    int indexAt(int x) const
    {
        const int i = x / (cardWidth + gap);
        return i >= 0 && i < (int) owner.derived->voicings.size() && x - i * (cardWidth + gap) < cardWidth ? i : -1;
    }

    FretMapPage& owner;
    int hoverIndex = -1;
};

//==============================================================================
/** A panel under the hardware, in the theme's colours: the theory, and the controls of the mode. */
class FretMapPage::InfoPanel final : public juce::Component, public juce::SettableTooltipClient
{
public:
    enum class Side
    {
        left,
        right,
        editor
    };

    InfoPanel(FretMapPage& ownerToUse, Side sideToUse) : owner(ownerToUse), side(sideToUse) {}

    void paint(juce::Graphics& g) override
    {
        hots.clear();
        const auto& d = *owner.derived;
        const auto area = getLocalBounds().toFloat();
        const auto& theme = ui::currentTheme();
        content = area.reduced(20.0f, 0.0f).withTrimmedTop(50.0f).withTrimmedBottom(14.0f);
        text = theme.text;
        dim = theme.dimText;

        if (side == Side::editor)
        {
            ui::drawPanel(g, area, "Edit tuning");
            paintEditor(g);
            return;
        }

        const bool left = side == Side::left;

        switch (d.s.mode)
        {
            case FretMapMode::chords:
                if (left)
                    paintChordTheory(g, area, *d.chord, d.root);
                else
                    paintShapesFrame(g, area);
                break;

            case FretMapMode::scales:
                if (left)
                    paintScaleTheory(g, area);
                else
                    paintKeyChords(g, area);
                break;

            case FretMapMode::arpeggios:
                if (left)
                    paintChordTheory(g, area, *d.chord, d.root);
                else
                    paintArpeggioUse(g, area);
                break;

            case FretMapMode::nameChord:
                if (left)
                {
                    if (d.chord != nullptr)
                    {
                        paintChordTheory(g, area, *d.chord, d.root, false);
                    }
                    else
                    {
                        ui::drawPanel(g, area, "How naming works");
                        paragraph(g, "FretMap looks for a root so that every note you placed fits one chord formula. A chord can often be named "
                                     "more than one way; the most likely name is the one whose root is the lowest note.",
                                  content, 13.0f, text);
                    }
                }
                else
                {
                    paintNames(g, area);
                }
                break;

            case FretMapMode::practice:
                if (left)
                    paintBeat(g, area);
                else
                    paintTrainer(g, area);
                break;

            case FretMapMode::tuner:
                if (left)
                    paintTuner(g, area);
                else
                    paintTips(g, area);
                break;
        }
    }

    void mouseMove(const juce::MouseEvent& e) override
    {
        const int index = hotAt(e.position);

        if (index != hovered)
        {
            hovered = index;
            setMouseCursor(index >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
            setTooltip(index >= 0 ? hots[(size_t) index].tip : juce::String());
            repaint();
        }
    }

    void mouseExit(const juce::MouseEvent&) override
    {
        hovered = -1;
        repaint();
    }

    void mouseUp(const juce::MouseEvent& e) override
    {
        const int index = hotAt(e.position);

        if (index >= 0 && e.mouseWasClicked())
        {
            auto action = hots[(size_t) index].action; // the panel may repaint (and clear the list) while it runs
            action();
        }
    }

private:
    struct Hot
    {
        juce::Rectangle<float> area;
        std::function<void()> action;
        juce::String tip;
    };

    int hotAt(juce::Point<float> p) const
    {
        for (size_t i = 0; i < hots.size(); ++i)
            if (hots[i].area.contains(p))
                return (int) i;

        return -1;
    }

    /** A key in the panel; returns its right edge. */
    float key(juce::Graphics& g, juce::Rectangle<float> r, const juce::String& label, std::function<void()> action, bool lit = false,
              const juce::String& sub = {}, const juce::String& tip = {})
    {
        const bool isHovered = (int) hots.size() == hovered;
        drawPanelKey(g, r, label, sub, lit, isHovered, action != nullptr);

        if (action)
            hots.push_back({ r, std::move(action), tip });
        else
            hots.push_back({ {}, nullptr, {} }); // keeps the hover index in step

        return r.getRight();
    }

    /** Keys flowing left to right, onto a second row when needed; returns the height used. */
    struct Item
    {
        juce::String label, sub;
        std::function<void()> action;
        bool lit = false;
        juce::String tip;
    };

    float flow(juce::Graphics& g, juce::Rectangle<float> area, const std::vector<Item>& items, float height = 26.0f, float maxRows = 2.0f)
    {
        float x = area.getX(), y = area.getY();
        int row = 0;

        for (const auto& item : items)
        {
            const auto labelFont = ui::font(item.sub.isEmpty() ? 12.0f : 12.5f, item.sub.isEmpty() ? ui::Weight::semibold : ui::Weight::bold);
            const float w = std::max(juce::GlyphArrangement::getStringWidth(labelFont, item.label),
                                     juce::GlyphArrangement::getStringWidth(ui::font(9.5f, ui::Weight::bold, 0.08f), item.sub))
                          + (item.lit ? 34.0f : 24.0f) + 6.0f * (float) (item.label.length() - item.label.removeCharacters(fret::flatSign() + fret::sharpSign()).length());

            if (x + w > area.getRight() && x > area.getX())
            {
                if ((float) (row + 1) >= maxRows)
                    break;

                ++row;
                x = area.getX();
                y += height + 6.0f;
            }

            key(g, { x, y, w, height }, item.label, item.action, item.lit, item.sub, item.tip);
            x += w + 6.0f;
        }

        return y + height - area.getY();
    }

    void sectionLabel(juce::Graphics& g, const juce::String& label, float y, float x = -1.0f)
    {
        g.setFont(ui::font(10.0f, ui::Weight::bold, 0.14f));
        g.setColour(ui::currentTheme().accentText);
        const float left = x >= 0.0f ? x : content.getX();
        g.drawText(label.toUpperCase(), juce::Rectangle<float>(left, y, content.getRight() - left, 14.0f), juce::Justification::centredLeft);
    }

    /** One tile per interval: its colour, name, the note, how many frets up. */
    float tiles(juce::Graphics& g, juce::Rectangle<float> area, const std::vector<int>& intervalList, fret::Root root)
    {
        const auto& theme = ui::currentTheme();
        const bool dark = theme.name == "Dark";
        const auto acc = owner.derived->s.accidentals;
        const float gap = 5.0f;
        const float w = std::min(76.0f, (area.getWidth() - gap * (float) (intervalList.size() - 1)) / (float) intervalList.size());
        const float h = 52.0f;
        float x = area.getX();

        for (const int interval : intervalList)
        {
            const auto r = juce::Rectangle<float>(x, area.getY(), w, h);
            const auto colour = ui::familyColour(fret::familyOf(interval));
            ui::drawRecess(g, r, 6.0f);
            g.setColour(colour.withAlpha(dark ? 0.12f : 0.18f));
            g.fillRoundedRectangle(r.reduced(1.0f), 6.0f);
            g.setColour(colour);
            g.fillRoundedRectangle(r.getX() + 1.0f, r.getY() + 4.0f, 3.0f, h - 8.0f, 1.5f);

            auto inner = r.reduced(9.0f, 4.0f);
            auto top = inner.removeFromTop(18.0f);
            g.setFont(ui::font(14.0f, ui::Weight::bold));
            g.setColour(text);
            g.drawText(fret::intervalLabel(interval), top, juce::Justification::centredLeft);
            g.setFont(ui::font(13.0f, ui::Weight::bold));
            g.setColour(dark ? colour : colour.darker(0.5f));
            g.drawText(fret::spellInterval(root, interval, acc), top, juce::Justification::centredRight);
            g.setFont(ui::font(9.5f, ui::Weight::semibold));
            g.setColour(dim);
            g.drawFittedText(fret::intervals()[(size_t) interval].name, inner.removeFromTop(14.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);
            const int up = fret::fretsUp(interval);
            g.drawText(juce::String(up) + (up == 1 ? " fret up" : " frets up"), inner, juce::Justification::centredLeft);
            x += w + gap;
        }

        return h;
    }

    void paintChordTheory(juce::Graphics& g, juce::Rectangle<float> area, const fret::ChordType& chord, fret::Root root, bool withScales = true)
    {
        ui::drawPanel(g, area, "How it's built");
        auto c = content;
        c.removeFromTop(paragraph(g, chord.description, c, 13.0f, text) + 8.0f);
        c.removeFromTop(tiles(g, c, chord.intervals, root) + 8.0f);

        if (! withScales)
            return;

        sectionLabel(g, "Scales that fit over it", c.getY());
        c.removeFromTop(16.0f);
        std::vector<Item> items;

        for (const auto* scale : fret::scalesContaining(chord, root.pc))
            items.push_back({ capitalise(scale->name), {}, [this, key = scale->key]
            {
                owner.change([key](FretMapState& s)
                {
                    s.scale = key;
                    s.mode = FretMapMode::scales;
                    s.boxIndex = 0;
                });
            }, false, "Show " + fret::rootName(root, owner.derived->s.accidentals) + " " + scale->name });

        if (items.empty())
            paragraph(g, "None of the scales here contain every note of this chord.", c, 12.0f, dim);
        else
            flow(g, c, items, 22.0f, 1.0f);
    }

    void paintShapesFrame(juce::Graphics& g, juce::Rectangle<float> area)
    {
        const auto& d = *owner.derived;
        ui::drawPanel(g, area, "Ways to play it");
        const int count = (int) d.voicings.size();
        g.setFont(ui::font(11.5f, ui::Weight::semibold));
        g.setColour(dim);
        g.drawText(juce::String(count) + (count == 1 ? " shape in this tuning" : " shapes in this tuning"), juce::Rectangle<float>(160.0f, 14.0f, 220.0f, 18.0f),
                   juce::Justification::centredLeft);

        // The options, in the title row.
        auto row = juce::Rectangle<float>(area.getRight() - 20.0f - 230.0f, 12.0f, 230.0f, 22.0f);
        const auto toggle = [this](bool FretMapState::*flag) { return [this, flag] { owner.change([flag](FretMapState& s) { s.*flag = ! (s.*flag); s.voicing = 0; }); }; };
        key(g, row.removeFromLeft(100.0f), "Inversions", toggle(&FretMapState::inversions), d.s.inversions, {},
            "Shapes with another chord note in the bass, as well as the root");
        row.removeFromLeft(6.0f);
        key(g, row, "5-fret stretch", toggle(&FretMapState::stretch), d.s.stretch, {}, "Allow shapes that span 5 frets (else 4)");

        if (count == 0)
            paragraph(g, "No shape within " + juce::String(d.s.stretch ? 5 : 4) + " frets holds every note of " + d.title
                             + " in this tuning. Try inversions or the 5-fret stretch.",
                      content, 13.0f, text);

        g.setFont(ui::font(11.0f));
        g.setColour(dim);
        g.drawText("Click a shape to see it on the neck and hear it. Fingers: 1 index, 2 middle, 3 ring, 4 little; a pink bar is a barre.",
                   juce::Rectangle<float>(content.getX(), area.getBottom() - 24.0f, content.getWidth(), 14.0f), juce::Justification::centredLeft);
    }

    void paintScaleTheory(juce::Graphics& g, juce::Rectangle<float> area)
    {
        const auto& d = *owner.derived;
        ui::drawPanel(g, area, "How it's built");
        auto c = content;
        c.removeFromTop(paragraph(g, d.scale->description, c, 13.0f, text) + 6.0f);

        // The steps between notes: W whole, H half.
        auto steps = c.removeFromTop(18.0f);
        g.setFont(ui::font(10.5f, ui::Weight::bold, 0.1f));
        g.setColour(dim);
        g.drawText("STEPS", steps.removeFromLeft(44.0f), juce::Justification::centredLeft);

        for (const int step : fret::scaleSteps(*d.scale))
        {
            const auto name = fret::stepName(step);
            const float w = juce::GlyphArrangement::getStringWidth(ui::font(11.5f, ui::Weight::bold), name) + 12.0f;
            const auto r = steps.removeFromLeft(w);
            steps.removeFromLeft(4.0f);
            ui::drawRecess(g, r, 4.0f);
            g.setFont(ui::font(11.5f, ui::Weight::bold));
            g.setColour(text);
            g.drawText(name, r, juce::Justification::centred);
        }

        g.setFont(ui::font(10.5f));
        g.setColour(dim);
        g.drawText("W: whole step (2 frets)   H: half step (1 fret)", steps.withTrimmedLeft(8.0f), juce::Justification::centredLeft);
        c.removeFromTop(8.0f);
        tiles(g, c, d.scale->intervals, d.root);
    }

    void paintKeyChords(juce::Graphics& g, juce::Rectangle<float> area)
    {
        const auto& d = *owner.derived;
        const auto acc = d.s.accidentals;
        ui::drawPanel(g, area, "Chords in this key");

        auto row = juce::Rectangle<float>(area.getRight() - 20.0f - 176.0f, 12.0f, 176.0f, 22.0f);
        key(g, row.removeFromLeft(78.0f), "Triads", [this] { owner.change([](FretMapState& s) { s.sevenths = false; }); }, ! d.s.sevenths);
        row.removeFromLeft(6.0f);
        key(g, row, "7th chords", [this] { owner.change([](FretMapState& s) { s.sevenths = true; }); }, d.s.sevenths);

        auto c = content;
        const auto diatonic = fret::diatonicChords(*d.scale, d.root, d.s.sevenths);

        if (diatonic.empty())
        {
            c.removeFromTop(paragraph(g, "The chords of a key come from stacking every other note of a 7-note scale; this scale has "
                                             + juce::String((int) d.scale->intervals.size()) + " notes.",
                                         c, 12.5f, dim)
                            + 8.0f);
        }
        else
        {
            std::vector<Item> items;

            for (const auto& chord : diatonic)
            {
                Item item;
                item.sub = chord.numeral;
                item.label = fret::rootName(chord.root, acc) + (chord.chord != nullptr ? chord.chord->symbol : juce::String());

                if (chord.chord != nullptr)
                {
                    item.tip = "Show " + item.label + " (" + chord.chord->name + ")";
                    item.action = [this, root = chord.root, key = chord.chord->key]
                    {
                        owner.change([root, key](FretMapState& s)
                        {
                            s.root = root;
                            s.chord = key;
                            s.mode = FretMapMode::chords;
                            s.voicing = 0;
                        });
                    };
                }

                items.push_back(item);
            }

            c.removeFromTop(flow(g, c, items, 34.0f, 1.0f) + 6.0f);
            c.removeFromTop(paragraph(g, "Stack every other note of the scale on each degree and you get the chords of the key. Upper case: major; "
                                         "lower case: minor.",
                                      c, 11.5f, dim)
                            + 6.0f);
        }

        sectionLabel(g, "Chords on " + fret::rootName(d.root, acc) + " that fit this scale", c.getY());
        c.removeFromTop(16.0f);
        std::vector<Item> fit;

        for (const auto* chord : fret::chordsInScale(*d.scale, d.root.pc))
            fit.push_back({ fret::rootName(d.root, acc) + chord->symbol, {}, [this, key = chord->key]
            {
                owner.change([key](FretMapState& s)
                {
                    s.chord = key;
                    s.mode = FretMapMode::chords;
                    s.voicing = 0;
                });
            }, false, capitalise(chord->name) });

        flow(g, c, fit, 22.0f, 2.0f);
    }

    void paintArpeggioUse(juce::Graphics& g, juce::Rectangle<float> area)
    {
        const auto& d = *owner.derived;
        ui::drawPanel(g, area, "Using the arpeggio");
        auto c = content;
        const auto name = fret::rootName(d.root, d.s.accidentals) + d.chord->symbol;
        c.removeFromTop(paragraph(g, "An arpeggio is the chord played one note at a time. In a solo, landing on these notes always sounds right over " + name
                                         + ", because they are the chord.",
                                  c, 13.0f, text)
                        + 4.0f);
        c.removeFromTop(paragraph(g, "Work through it one CAGED box at a time, low string to high and back, then join neighbouring boxes together. "
                                     "Play runs it up and down the box.",
                                  c, 13.0f, text)
                        + 8.0f);
        flow(g, c, { { name + " chord shapes", {}, [this] { owner.change([](FretMapState& s) { s.mode = FretMapMode::chords; s.voicing = 0; }); }, false,
                       "See it as a chord" } },
             24.0f, 1.0f);
    }

    void paintNames(juce::Graphics& g, juce::Rectangle<float> area)
    {
        const auto& d = *owner.derived;
        const auto acc = d.s.accidentals;
        ui::drawPanel(g, area, "Possible names");
        auto c = content;

        if (d.matches.empty())
        {
            paragraph(g, "Nothing yet. Click the neck to place one note per string (beside the nut for an open string); click a note again to remove it.",
                      c, 13.0f, dim);
            return;
        }

        std::vector<Item> items;

        for (size_t i = 0; i < d.matches.size() && i < 12; ++i)
        {
            const auto& m = d.matches[i];
            items.push_back({ fret::matchName(m, acc), (m.chord->name + (m.noFifth ? ", no 5th" : "")).toUpperCase(), [this, root = m.root, key = m.chord->key]
            {
                owner.change([root, key](FretMapState& s)
                {
                    s.root = root;
                    s.chord = key;
                    s.mode = FretMapMode::chords;
                    s.voicing = 0;
                });
            }, i == 0, "See every way to play it" });
        }

        c.removeFromTop(flow(g, c, items, 36.0f, 2.0f) + 8.0f);
        g.setFont(ui::font(11.0f));
        g.setColour(dim);
        g.drawText("The first is the most likely: its root is the lowest note. Click a name to see all the ways to play it.", c.removeFromTop(14.0f),
                   juce::Justification::centredLeft);
    }

    void paintBeat(juce::Graphics& g, juce::Rectangle<float> area)
    {
        const auto& d = *owner.derived;
        auto& p = owner.processor;
        ui::drawPanel(g, area, "Beat");
        const bool click = p.getParameters().getRawParameterValue(params::id::metronomeOn)->load() > 0.5f;
        const bool drums = p.getParameters().getRawParameterValue(params::id::drumsOn)->load() > 0.5f;

        // The screen: tempo, where the beat comes from, the beats of the bar.
        const auto screen = juce::Rectangle<float>(content.getX(), content.getY(), 176.0f, 64.0f);
        ui::drawGlassScreen(g, screen, 6.0f);
        auto inner = screen.reduced(12.0f, 6.0f);
        g.setFont(ui::font(10.0f, ui::Weight::bold, 0.14f));
        const auto source = click ? juce::String("CLICK") : drums ? juce::String("DRUMS") : juce::String("STOPPED");
        ui::drawScreenText(g, source + (p.isTempoFromHost() ? "  " + utf8("\xc2\xb7") + "  HOST TEMPO" : juce::String()), inner.removeFromTop(14.0f),
                           juce::Justification::centredLeft, click || drums ? screenPink.withAlpha(0.8f) : amber, false);
        g.setFont(ui::font(28.0f, ui::Weight::bold));
        ui::drawScreenText(g, juce::String(juce::roundToInt(p.getEffectiveTempo())), inner.removeFromLeft(64.0f), juce::Justification::centredLeft, screenPink);
        g.setFont(ui::font(11.0f, ui::Weight::bold, 0.1f));
        ui::drawScreenText(g, "BPM", inner.removeFromLeft(34.0f).withTrimmedTop(10.0f), juce::Justification::centredLeft, screenPink.withAlpha(0.7f), false);

        const int steps = p.getFretMapAudio().getWalkSteps();
        const int perBeat = juce::jmax(1, d.s.notesPerBeat);

        for (int k = 0; k < 4; ++k)
        {
            const bool lit = (click || drums) && (steps / perBeat) % 4 == k && p.getFretMapAudio().getWalkPosition() >= 0;
            const auto colour = k == 0 ? amber : screenPink;
            g.setColour(lit ? colour : colour.withAlpha(0.18f));
            g.fillEllipse(inner.getX() + (float) k * 13.0f, inner.getCentreY() + 2.0f, 7.0f, 7.0f);
        }

        // The keys: the plugin's own click and drums (as in the header), and starting the run again.
        auto keys = juce::Rectangle<float>(screen.getRight() + 14.0f, content.getY(), content.getRight() - screen.getRight() - 14.0f, 26.0f);
        const float w = (keys.getWidth() - 12.0f) / 3.0f;
        key(g, keys.removeFromLeft(w), "Click", [this] { owner.toggleParameter(params::id::metronomeOn); }, click, {},
            "The metronome (the same as Click in the header)");
        keys.removeFromLeft(6.0f);
        key(g, keys.removeFromLeft(w), "Drums", [this] { owner.processor.toggleDrums(); }, drums, {}, "The drum machine (the pattern is on the Drums page)");
        keys.removeFromLeft(6.0f);
        key(g, keys, "Restart", [this] { owner.processor.getFretMapAudio().restartWalk(); }, false, {}, "From the first note again");

        sectionLabel(g, "Notes per beat", content.getY() + 33.0f, screen.getRight() + 14.0f);
        auto beats = juce::Rectangle<float>(screen.getRight() + 14.0f, content.getY() + 50.0f, content.getRight() - screen.getRight() - 14.0f, 26.0f);
        const char* const names[] { "1/4", "1/8", "Triplets", "1/16" };
        const float bw = (beats.getWidth() - 18.0f) / 4.0f;

        for (int k = 1; k <= 4; ++k)
        {
            key(g, beats.removeFromLeft(bw), names[k - 1], [this, k] { owner.change([k](FretMapState& s) { s.notesPerBeat = k; }); }, d.s.notesPerBeat == k);
            beats.removeFromLeft(6.0f);
        }

        auto toggles = juce::Rectangle<float>(content.getX(), screen.getBottom() + 10.0f, 176.0f, 26.0f);
        key(g, toggles.removeFromLeft(85.0f), "Light notes", [this] { owner.change([](FretMapState& s) { s.practiceLight = ! s.practiceLight; }); },
            d.s.practiceLight, {}, "Light up the scale on the neck, one note per beat");
        toggles.removeFromLeft(6.0f);
        key(g, toggles, "Play notes", [this] { owner.change([](FretMapState& s) { s.practicePlay = ! s.practicePlay; }); }, d.s.practicePlay, {},
            "Play the notes too");

        g.setFont(ui::font(11.0f));
        g.setColour(dim);
        g.drawFittedText(click || drums ? "The lit note runs up and back down the box chosen under the neck. Pick a CAGED or 3-per-string box to practise one position."
                                        : "Start the Click or the Drums: the lit note follows their beat, at the header's tempo.",
                         juce::Rectangle<float>(screen.getRight() + 14.0f, content.getY() + 84.0f, content.getRight() - screen.getRight() - 14.0f, 34.0f).toNearestInt(),
                         juce::Justification::topLeft, 3);
    }

    void stepper(juce::Graphics& g, juce::Rectangle<float> r, const juce::String& before, int value, const juce::String& after, int FretMapState::*field,
                 int step, int low, int high)
    {
        g.setFont(ui::font(12.0f, ui::Weight::semibold));
        g.setColour(text);
        const float bw = juce::GlyphArrangement::getStringWidth(g.getCurrentFont(), before) + 6.0f;
        g.drawText(before, r.removeFromLeft(bw), juce::Justification::centredLeft);
        const auto bump = [this, field, step, low, high](int sign)
        {
            return [this, field, step, low, high, sign] { owner.change([=](FretMapState& s) { s.*field = juce::jlimit(low, high, s.*field + sign * step); }); };
        };
        key(g, r.removeFromLeft(22.0f), "-", bump(-1));
        const auto screen = r.removeFromLeft(44.0f).reduced(3.0f, 0.0f);
        ui::drawGlassScreen(g, screen, 4.0f, false);
        g.setFont(ui::font(13.0f, ui::Weight::bold));
        ui::drawScreenText(g, juce::String(value), screen, juce::Justification::centred, screenPink);
        key(g, r.removeFromLeft(22.0f), "+", bump(1));
        g.setFont(ui::font(12.0f, ui::Weight::semibold));
        g.setColour(text);
        g.drawText(after, r.withTrimmedLeft(6.0f), juce::Justification::centredLeft);
    }

    void paintTrainer(juce::Graphics& g, juce::Rectangle<float> area)
    {
        const auto& d = *owner.derived;
        ui::drawPanel(g, area, "Speed trainer");
        auto c = content;
        auto row = c.removeFromTop(26.0f);
        key(g, row.removeFromLeft(100.0f), d.s.trainerOn ? "On" : "Off", [this] { owner.change([](FretMapState& s) { s.trainerOn = ! s.trainerOn; }); },
            d.s.trainerOn, {}, "Raise the tempo step by step while you practise");
        row.removeFromLeft(16.0f);
        stepper(g, row.removeFromLeft(196.0f), "Add", d.s.trainerStep, "BPM", &FretMapState::trainerStep, 1, 1, 40);
        stepper(g, row, "every", d.s.trainerBars, d.s.trainerBars == 1 ? "bar" : "bars", &FretMapState::trainerBars, 1, 1, 32);
        c.removeFromTop(8.0f);
        auto row2 = c.removeFromTop(26.0f);
        stepper(g, row2.removeFromLeft(220.0f), "up to", d.s.trainerTop, "BPM", &FretMapState::trainerTop, 5, 40, 240);

        juce::String status;

        if (owner.processor.isTempoFromHost())
            status = "The tempo comes from the host now, so the trainer waits. Turn off Follow host tempo (Settings) to use it.";
        else if (! d.s.trainerOn)
            status = "Start slow and clean. With the trainer on, the tempo rises by the step after every few bars of the Click or the Drums, until the top speed.";
        else
            status = "Bars counted: " + juce::String(owner.trainerBeats / std::max(1, owner.beatsPerBar())) + " of " + juce::String(d.s.trainerBars)
                   + ". The header's tempo rises by " + juce::String(d.s.trainerStep) + " BPM each time, up to " + juce::String(d.s.trainerTop) + ".";

        c.removeFromTop(8.0f);
        paragraph(g, status, c, 12.5f, dim);
    }

    void paintTuner(juce::Graphics& g, juce::Rectangle<float> area)
    {
        const auto& d = *owner.derived;
        ui::drawPanel(g, area, "Tuner");
        const auto screen = content.withTrimmedBottom(2.0f);
        ui::drawGlassScreen(g, screen, 7.0f);
        auto inner = screen.reduced(16.0f, 8.0f);
        const auto& reader = owner.tuner;
        const auto& t = d.s.tuning;
        const auto acc = d.s.accidentals;

        if (! reader.hasReading())
        {
            g.setFont(ui::font(34.0f, ui::Weight::bold));
            ui::drawScreenText(g, utf8("\xe2\x80\x93"), inner.removeFromLeft(80.0f), juce::Justification::centredLeft, screenPink.withAlpha(0.3f), false);
            g.setFont(ui::font(12.5f, ui::Weight::semibold));
            ui::drawScreenText(g, "Play one string and let it ring.", inner, juce::Justification::centredLeft, screenPink.withAlpha(0.7f), false);
            return;
        }

        const float reference = owner.processor.getParameters().getRawParameterValue(params::id::tunerReference)->load();
        const double exact = 69.0 + 12.0 * std::log2((double) reader.getFrequency() / (double) reference);
        int target = juce::roundToInt(exact);
        juce::String where;

        if (d.s.tunerTarget >= 0 && d.s.tunerTarget < (int) t.size())
        {
            target = t[(size_t) d.s.tunerTarget];
            where = "Target " + fret::midiName(target, acc) + ". ";
        }
        else
        {
            int best = -1;
            double distance = 9.0;

            for (size_t i = 0; i < t.size(); ++i)
                if (std::abs((double) t[i] - exact) < distance)
                    distance = std::abs((double) t[i] - exact), best = (int) i;

            if (best >= 0 && distance <= 0.6)
            {
                target = t[(size_t) best];
                where = "String " + juce::String((int) t.size() - best) + ", " + fret::midiName(target, acc) + ". ";
            }
        }

        const double cents = (exact - (double) target) * 100.0;
        const bool inTune = std::abs(cents) <= 5.0;
        const int heard = juce::roundToInt(exact);
        const auto colour = inTune ? ui::currentTheme().good.withAlpha(1.0f) : std::abs(cents) < 15.0 ? amber : screenPink;

        auto noteArea = inner.removeFromLeft(96.0f);
        g.setFont(ui::font(46.0f, ui::Weight::bold));
        ui::drawScreenText(g, fret::pitchClassName(heard, acc), noteArea.withTrimmedRight(22.0f), juce::Justification::centredRight, colour);
        g.setFont(ui::font(14.0f, ui::Weight::bold));
        ui::drawScreenText(g, juce::String((int) std::floor(heard / 12.0) - 1), noteArea.removeFromRight(20.0f).withTrimmedTop(26.0f), juce::Justification::centredLeft,
                           colour.withAlpha(0.8f), false);

        // The meter: LED segments from -50 to +50 cents, the centre one green.
        auto meter = inner.removeFromTop(inner.getHeight() * 0.56f).reduced(8.0f, 6.0f);
        const int count = 21;
        const float step = meter.getWidth() / (float) count;
        const int lit = juce::jlimit(0, count - 1, count / 2 + juce::roundToInt(juce::jlimit(-50.0, 50.0, cents) / 5.0));

        for (int i = 0; i < count; ++i)
        {
            const bool centre = i == count / 2;
            const float h = meter.getHeight() * (centre ? 1.0f : 0.75f - 0.25f * (float) std::abs(i - count / 2) / (float) (count / 2));
            const auto seg = juce::Rectangle<float>(meter.getX() + step * (float) i + step * 0.2f, meter.getCentreY() - h * 0.5f, step * 0.6f, h);
            const auto base = centre ? ui::currentTheme().good : std::abs(i - count / 2) <= 2 ? amber : screenPink;

            if (i == lit)
            {
                g.setColour(colour.withAlpha(0.35f));
                g.fillRoundedRectangle(seg.expanded(3.0f), 3.0f);
                g.setColour(colour);
            }
            else
            {
                g.setColour(base.withAlpha(centre ? 0.25f : 0.1f));
            }

            g.fillRoundedRectangle(seg, 1.5f);
        }

        juce::String advice;

        if (std::abs(cents) >= 100.0)
        {
            const int semis = juce::roundToInt(std::abs(cents) / 100.0);
            advice = "Tune " + juce::String(cents < 0.0 ? "up" : "down") + " about " + juce::String(semis) + (semis > 1 ? " semitones." : " semitone.");
        }
        else
        {
            advice = inTune ? juce::String("In tune.")
                            : juce::String(juce::roundToInt(std::abs(cents))) + (cents < 0.0 ? " cents flat: tune up." : " cents sharp: tune down.");
        }

        g.setFont(ui::font(13.0f, ui::Weight::semibold));
        ui::drawScreenText(g, where + advice, inner.removeFromTop(20.0f).withTrimmedLeft(8.0f), juce::Justification::centredLeft, colour, false);
        g.setFont(ui::font(11.0f, ui::Weight::semibold, 0.06f));
        ui::drawScreenText(g, juce::String(reader.getFrequency(), 1) + " Hz   A4 = " + juce::String(reference, 0) + " Hz", inner.withTrimmedLeft(8.0f),
                           juce::Justification::centredLeft, screenPink.withAlpha(0.55f), false);
    }

    void paintTips(juce::Graphics& g, juce::Rectangle<float> area)
    {
        ui::drawPanel(g, area, "Tuning tips");
        auto c = content;

        for (const char* tip : { "Pluck one string at a time and let it ring; mute the others so the tuner hears one note.",
                                 "Tune up to the note. If a string is sharp, go a little below and come back up: it holds its pitch better.",
                                 "For drop and low tunings, choose the string above (or click its note on the neck) to lock the tuner to it: Auto "
                                 "follows the nearest string, which can jump when a string is far off.",
                                 "After a big change, go through the strings twice: the neck's tension shifts as you go." })
        {
            g.setColour(pink);
            g.fillEllipse(c.getX(), c.getY() + 6.0f, 5.0f, 5.0f);
            c.removeFromTop(paragraph(g, tip, c.withTrimmedLeft(14.0f), 12.5f, text) + 5.0f);
        }
    }

    void paintEditor(juce::Graphics& g)
    {
        auto& o = owner;
        const auto& d = *o.derived;
        const auto& t = d.s.tuning;
        const int n = (int) t.size();
        auto c = content;

        // The actions on the right.
        auto actions = c.removeFromRight(300.0f);
        const auto row = [&actions] { auto r = actions.removeFromTop(26.0f); actions.removeFromTop(6.0f); return r; };
        auto r1 = row();
        key(g, r1.removeFromLeft(146.0f), "Add low string", n < fret::maxStrings ? std::function<void()>([&o] { o.editTuning([](fret::Tuning& tt) { tt.insert(tt.begin(), tt.front() - 5); }); }) : nullptr);
        r1.removeFromLeft(8.0f);
        key(g, r1, "Add high string", n < fret::maxStrings ? std::function<void()>([&o] { o.editTuning([](fret::Tuning& tt) { tt.push_back(tt.back() + 5); }); }) : nullptr);
        auto r2 = row();
        key(g, r2.removeFromLeft(146.0f), "Remove lowest", n > fret::minStrings ? std::function<void()>([&o] { o.editTuning([](fret::Tuning& tt) { tt.erase(tt.begin()); }); }) : nullptr);
        r2.removeFromLeft(8.0f);
        key(g, r2, "Remove highest", n > fret::minStrings ? std::function<void()>([&o] { o.editTuning([](fret::Tuning& tt) { tt.pop_back(); }); }) : nullptr);
        auto r3 = row();
        const bool isSaved = d.s.tuningId.startsWith("s_");
        key(g, r3.removeFromLeft(96.0f), "Save as...", [&o] { o.saveTuning(); }, false, {}, "Save this tuning under a name (in FretMap.json)");
        r3.removeFromLeft(8.0f);
        key(g, r3.removeFromLeft(96.0f), "Delete", isSaved ? std::function<void()>([&o]
        {
            juce::String error;

            if (! o.processor.getFretMap().deleteSelectedTuning(error))
                o.message = error, o.messageUntil = juce::Time::getMillisecondCounter() + 4000;

            o.triggerAsyncUpdate();
        }) : nullptr, false, {}, "Delete this saved tuning");
        r3.removeFromLeft(8.0f);
        key(g, r3, "Done", [&o] { o.editing = false; o.triggerAsyncUpdate(); }, true);

        // A column per string, the lowest on the left: its note, a semitone up or down, and Hear.
        c.removeFromRight(16.0f);
        const float w = std::min(84.0f, (c.getWidth() - 6.0f * (float) (n - 1)) / (float) n);

        for (int i = 0; i < n; ++i)
        {
            auto col = juce::Rectangle<float>(c.getX() + (float) i * (w + 6.0f), c.getY(), w, c.getHeight());
            g.setFont(ui::font(10.0f, ui::Weight::bold, 0.1f));
            g.setColour(dim);
            g.drawText("STRING " + juce::String(n - i), col.removeFromTop(14.0f), juce::Justification::centred);
            const auto screen = col.removeFromTop(34.0f).reduced(2.0f, 2.0f);
            ui::drawGlassScreen(g, screen, 5.0f, false);
            g.setFont(ui::font(17.0f, ui::Weight::bold));
            ui::drawScreenText(g, fret::midiName(t[(size_t) i], d.s.accidentals), screen, juce::Justification::centred, screenPink);
            hots.push_back({ screen, [&o, i] { o.playNote(i, 0); }, "Hear this string" });
            col.removeFromTop(6.0f);
            auto keys = col.removeFromTop(24.0f);
            key(g, keys.removeFromLeft(keys.getWidth() * 0.5f - 2.0f), "-", [&o, i] { o.editTuning([i](fret::Tuning& tt) { tt[(size_t) i] -= 1; }); }, false, {},
                "A semitone down");
            keys.removeFromLeft(4.0f);
            key(g, keys, "+", [&o, i] { o.editTuning([i](fret::Tuning& tt) { tt[(size_t) i] += 1; }); }, false, {}, "A semitone up");
        }

        g.setFont(ui::font(11.0f));
        g.setColour(dim);
        g.drawText(o.message.isNotEmpty() && juce::Time::getMillisecondCounter() < o.messageUntil
                       ? o.message
                       : juce::String("Click a note to hear it. Changes apply at once; Save as keeps the tuning for later, in every instance."),
                   juce::Rectangle<float>(content.getX(), (float) getHeight() - 26.0f, content.getWidth(), 14.0f), juce::Justification::centredLeft);
    }

    FretMapPage& owner;
    Side side;
    std::vector<Hot> hots;
    int hovered = -1;
    juce::Rectangle<float> content;
    juce::Colour text, dim;
};

//==============================================================================
void FretKey::paintButton(juce::Graphics& g, bool highlighted, bool down)
{
    auto r = getLocalBounds().toFloat().reduced(0.5f, 1.0f);
    g.setColour(juce::Colours::black.withAlpha(0.6f));
    g.fillRoundedRectangle(r.translated(0.0f, 1.5f), 6.0f);

    if (down)
        r = r.translated(0.0f, 1.0f);

    if (lit)
    {
        g.setColour(pink.withAlpha(0.25f));
        g.fillRoundedRectangle(r.expanded(2.0f), 8.0f);
    }

    g.setGradientFill(juce::ColourGradient(juce::Colour(lit ? 0xff4a2238 : 0xff302e35).brighter(highlighted ? 0.1f : 0.0f), r.getX(), r.getY(),
                                           juce::Colour(lit ? 0xff220f1a : 0xff131216), r.getX(), r.getBottom(), false));
    g.fillRoundedRectangle(r, 6.0f);
    g.setColour(juce::Colours::white.withAlpha(down ? 0.05f : 0.14f));
    g.drawLine(r.getX() + 6.0f, r.getY() + 1.0f, r.getRight() - 6.0f, r.getY() + 1.0f, 1.0f);
    g.setColour(lit ? pink.withAlpha(0.95f) : juce::Colours::black.withAlpha(0.7f));
    g.drawRoundedRectangle(r, 6.0f, lit ? 1.4f : 1.0f);

    const auto text = getButtonText();
    const bool arrow = text == "Prev" || text == "Next";

    if (arrow)
    {
        // A small triangle, as on a hardware unit.
        juce::Path p;
        const auto c = r.getCentre();
        const float d = text == "Next" ? 1.0f : -1.0f;
        p.addTriangle(c.x - d * 3.5f, c.y - 5.0f, c.x - d * 3.5f, c.y + 5.0f, c.x + d * 4.5f, c.y);
        g.setColour(isEnabled() ? juce::Colour(0xffd9d6de) : juce::Colour(0xff5a5760));
        g.fillPath(p);
        return;
    }

    g.setFont(ui::font(12.5f, lit ? ui::Weight::bold : ui::Weight::semibold, 0.02f));
    g.setColour(juce::Colours::black.withAlpha(0.6f));
    g.drawText(text, r.translated(0.0f, 1.0f), juce::Justification::centred);
    g.setColour(lit ? juce::Colours::white : juce::Colour(0xffd9d6de));
    g.drawText(text, r, juce::Justification::centred);
}

//==============================================================================
FretMapPage::FretMapPage(PluginProcessor& processorToUse, const TunerReader& tunerToUse)
    : processor(processorToUse),
      tuner(tunerToUse),
      derived(std::make_unique<Derived>()),
      neck(std::make_unique<Neck>(*this)),
      titleScreen(std::make_unique<Screen>()),
      tuningScreen(std::make_unique<Screen>()),
      typeScreen(std::make_unique<Screen>()),
      fretsScreen(std::make_unique<Screen>()),
      boxScreen(std::make_unique<Screen>()),
      leftPanel(std::make_unique<InfoPanel>(*this, InfoPanel::Side::left)),
      rightPanel(std::make_unique<InfoPanel>(*this, InfoPanel::Side::right)),
      editorPanel(std::make_unique<InfoPanel>(*this, InfoPanel::Side::editor)),
      shapes(std::make_unique<ShapeStrip>(*this))
{
    derived->compute(processor.getFretMap().getState(), processor.getFretMap().tuningName());

    for (int m = 0; m <= (int) FretMapMode::tuner; ++m)
    {
        const auto mode = (FretMapMode) m;
        auto& k = addKey(modeKeys, modeName(mode), {}, [this, mode] { setMode(mode); });
        addAndMakeVisible(k);
    }

    modeKeys[0]->setTooltip("Every playable shape of a chord in this tuning, with fingers and barres");
    modeKeys[1]->setTooltip("17 scales: the whole neck, part of it, one string, CAGED boxes or 3 notes per string");
    modeKeys[2]->setTooltip("A chord's notes across the neck, and the scales that fit over it");
    modeKeys[3]->setTooltip("Click notes on the neck and FretMap names the chord");
    modeKeys[4]->setTooltip("Light up a scale one note per beat of the Click or the Drums, to play along");
    modeKeys[5]->setTooltip("The plugin's tuner, following the strings of this tuning");

    for (int pc = 0; pc < 12; ++pc)
    {
        auto k = std::make_unique<FretKey>(juce::String());
        k->setTooltip("The root note");
        k->onClick = [this, pc]
        {
            change([pc](FretMapState& s)
            {
                s.root = fret::rootFor(pc, s.accidentals);
                s.voicing = 0;
                s.boxIndex = 0;
            });
        };
        addAndMakeVisible(*k);
        rootKeys.push_back(std::move(k));
    }

    editKey.setTooltip("Edit the tuning: any string up or down, add or remove strings, save it");
    editKey.onClick = [this] { editing = ! editing; triggerAsyncUpdate(); };
    leftyKey.setTooltip("Left-handed: the neck mirrored, the nut on the right");
    leftyKey.onClick = [this] { change([](FretMapState& s) { s.leftHanded = ! s.leftHanded; }); };
    previous.setTooltip("Previous (or scroll over the screen)");
    previous.onClick = [this] { stepType(-1); };
    next.setTooltip("Next (or scroll over the screen)");
    next.onClick = [this] { stepType(1); };
    boxPrevious.onClick = [this] { stepBox(-1); };
    boxNext.onClick = [this] { stepBox(1); };
    notesKey.setTooltip("Name the notes on the neck");
    notesKey.onClick = [this] { change([](FretMapState& s) { s.intervalLabels = false; }); };
    intervalsKey.setTooltip("Show each note's interval from the root (1, b3, 5...)");
    intervalsKey.onClick = [this] { change([](FretMapState& s) { s.intervalLabels = true; }); };
    flatKey.setTooltip("Spell black keys with flats");
    flatKey.onClick = [this] { change([](FretMapState& s) { s.accidentals = fret::Accidentals::flats; s.root = fret::rootFor(s.root.pc, s.accidentals); }); };
    sharpKey.setTooltip("Spell black keys with sharps");
    sharpKey.onClick = [this] { change([](FretMapState& s) { s.accidentals = fret::Accidentals::sharps; s.root = fret::rootFor(s.root.pc, s.accidentals); }); };

    // The screens.
    titleScreen->draw = [this](juce::Graphics& g, juce::Rectangle<float> r)
    {
        const auto& d = *derived;
        g.setFont(ui::font(10.0f, ui::Weight::bold, 0.14f));
        ui::drawScreenText(g, d.kicker, r.removeFromTop(16.0f), juce::Justification::centredLeft, screenPink.withAlpha(0.65f), false);
        auto titleRow = r.removeFromTop(30.0f);
        g.setFont(ui::font(d.title.length() > 22 ? 21.0f : 26.0f, ui::Weight::bold, 0.01f));
        const float tw = std::min(titleRow.getWidth(), juce::GlyphArrangement::getStringWidth(g.getCurrentFont(), d.title) + 4.0f);
        ui::drawScreenText(g, d.title, titleRow.removeFromLeft(tw), juce::Justification::centredLeft, screenPink);
        g.setFont(ui::font(11.5f, ui::Weight::semibold));
        ui::drawScreenText(g, d.subtitle, titleRow.withTrimmedLeft(12.0f).withTrimmedTop(6.0f), juce::Justification::centredLeft, screenPink.withAlpha(0.6f), false);

        // The notes, each with its colour and interval.
        float x = r.getX();

        if (d.s.mode == FretMapMode::tuner || d.intervals.empty())
            return;

        for (const int interval : d.intervals)
        {
            const auto colour = ui::familyColour(fret::familyOf(interval));
            const auto note = fret::spellInterval(d.root, interval, d.s.accidentals);
            const auto label = fret::intervalLabel(interval);
            g.setFont(ui::font(12.5f, ui::Weight::bold));
            const float nw = juce::GlyphArrangement::getStringWidth(g.getCurrentFont(), note);
            const float lw = juce::GlyphArrangement::getStringWidth(ui::font(10.0f, ui::Weight::semibold), label);

            if (x + 14.0f + nw + lw + 8.0f > r.getRight())
                break;

            g.setColour(colour.withAlpha(0.35f));
            g.fillEllipse(x - 2.0f, r.getCentreY() - 6.0f, 12.0f, 12.0f);
            g.setColour(colour);
            g.fillEllipse(x + 1.0f, r.getCentreY() - 3.0f, 6.0f, 6.0f);
            ui::drawScreenText(g, note, juce::Rectangle<float>(x + 12.0f, r.getY(), nw + 2.0f, r.getHeight()), juce::Justification::centredLeft, colour, false);
            g.setFont(ui::font(10.0f, ui::Weight::semibold));
            ui::drawScreenText(g, label, juce::Rectangle<float>(x + 14.0f + nw, r.getY() + 1.0f, lw + 2.0f, r.getHeight()), juce::Justification::centredLeft,
                               colour.withAlpha(0.6f), false);
            x += 14.0f + nw + lw + 12.0f;
        }
    };

    tuningScreen->setMouseCursor(juce::MouseCursor::PointingHandCursor);
    tuningScreen->setTooltip("Click for the instrument and tuning. Scroll: the next tuning.");
    tuningScreen->onClick = [this] { showTuningMenu(); };
    tuningScreen->onStep = [this](int delta)
    {
        const auto& s = processor.getFretMap().getState();
        std::vector<juce::String> ids;

        for (const auto& p : fret::tuningPresets())
            if (p.instrument == s.instrument)
                ids.push_back(p.id);

        const auto at = std::find(ids.begin(), ids.end(), s.tuningId);
        const int index = at == ids.end() ? 0 : (int) (at - ids.begin()) + delta;

        if (! ids.empty())
            processor.getFretMap().selectTuning(ids[(size_t) ((index + (int) ids.size()) % (int) ids.size())]);

        triggerAsyncUpdate();
    };
    tuningScreen->draw = [this](juce::Graphics& g, juce::Rectangle<float> r)
    {
        const auto& s = derived->s;
        g.setFont(ui::font(10.0f, ui::Weight::bold, 0.14f));
        ui::drawScreenText(g, s.instrument.toUpperCase() + "  " + utf8("\xe2\x96\xbe"), r.removeFromTop(16.0f), juce::Justification::centredLeft,
                           screenPink.withAlpha(0.65f), false);
        g.setFont(ui::font(18.0f, ui::Weight::bold));
        ui::drawScreenText(g, processor.getFretMap().tuningName(), r.removeFromTop(28.0f), juce::Justification::centredLeft, screenPink);
        g.setFont(ui::font(12.0f, ui::Weight::semibold, 0.06f));
        ui::drawScreenText(g, tuningNotes(s.tuning, s.accidentals), r, juce::Justification::centredLeft, screenPink.withAlpha(0.75f), false);
    };

    typeScreen->setMouseCursor(juce::MouseCursor::PointingHandCursor);
    typeScreen->onClick = [this] { showTypeMenu(); };
    typeScreen->onStep = [this](int delta) { stepType(delta); };
    typeScreen->draw = [this](juce::Graphics& g, juce::Rectangle<float> r)
    {
        const auto& s = derived->s;
        const bool scales = usesScale(s.mode);
        const auto key = scales ? s.scale : s.chord;
        const auto name = scales ? capitalise(fret::scaleType(key).name) : capitalise(fret::chordType(key).name) + "  (" + fret::rootName(s.root, s.accidentals) + fret::chordType(key).symbol + ")";
        g.setFont(ui::font(14.0f, ui::Weight::bold));
        const float nameWidth = juce::GlyphArrangement::getStringWidth(g.getCurrentFont(), name) + 16.0f; // a little extra: the sharp and flat signs come from another font
        ui::drawScreenText(g, name, r.removeFromLeft(std::min(r.getWidth(), nameWidth)), juce::Justification::centredLeft, screenPink);
        g.setFont(ui::font(8.5f, ui::Weight::bold, 0.06f));
        const auto group = groupOf(key, scales).toUpperCase();

        if (juce::GlyphArrangement::getStringWidth(g.getCurrentFont(), group) + 4.0f < r.getWidth())
            ui::drawScreenText(g, group, r, juce::Justification::centredRight, screenPink.withAlpha(0.5f), false);
    };

    fretsScreen->setMouseCursor(juce::MouseCursor::PointingHandCursor);
    fretsScreen->setTooltip("How many frets the neck has. Click for the list, or scroll.");
    fretsScreen->onClick = [this] { showFretsMenu(); };
    fretsScreen->onStep = [this](int delta) { change([delta](FretMapState& s) { s.frets += delta; }); };
    fretsScreen->draw = [this](juce::Graphics& g, juce::Rectangle<float> r)
    {
        g.setFont(ui::font(15.0f, ui::Weight::bold));
        ui::drawScreenText(g, juce::String(derived->s.frets), r.removeFromLeft(22.0f).expanded(4.0f, 0.0f), juce::Justification::centredLeft, screenPink);
        g.setFont(ui::font(8.5f, ui::Weight::bold, 0.06f));
        ui::drawScreenText(g, "FRETS", r.expanded(6.0f, 0.0f), juce::Justification::centredRight, screenPink.withAlpha(0.6f), false);
    };

    boxScreen->setMouseCursor(juce::MouseCursor::PointingHandCursor);
    boxScreen->onClick = [this] { showBoxMenu(); };
    boxScreen->onStep = [this](int delta) { stepBox(delta); };
    boxScreen->draw = [this](juce::Graphics& g, juce::Rectangle<float> r)
    {
        const auto& p = derived->positions;
        juce::String text, right;

        if (p.mode == fret::PositionMode::range)
        {
            text = "Frets " + juce::String(p.rangeLow) + utf8(" \xe2\x80\x93 ") + juce::String(p.rangeHigh);
            right = "WIDTH " + juce::String(p.rangeHigh - p.rangeLow + 1);
        }
        else if (p.box)
        {
            text = capitalise(p.box->label);
            right = p.box->kind == fret::Box::Kind::string ? juce::String() : juce::String(p.index + 1) + "/" + juce::String((int) p.boxes.size());
        }

        g.setFont(ui::font(9.5f, ui::Weight::bold, 0.1f));
        ui::drawScreenText(g, right, r.removeFromRight(46.0f), juce::Justification::centredRight, screenPink.withAlpha(0.5f), false);
        g.setFont(ui::font(12.5f, ui::Weight::bold));
        ui::drawScreenText(g, text, r, juce::Justification::centredLeft, screenPink);
    };

    level.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    level.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    level.setRange(-40.0, 0.0, 0.5);
    level.setDoubleClickReturnValue(true, -6.0);
    level.setValue(processor.getFretMap().getState().levelDb, juce::dontSendNotification);
    level.setTooltip("The level of the notes FretMap plays (double-click: -6 dB)");
    level.onValueChange = [this]
    {
        const auto db = (float) level.getValue();
        processor.getFretMapAudio().setLevelDb(db);
        change([db](FretMapState& s) { s.levelDb = db; });
    };

    shapeViewport.setViewedComponent(shapes.get(), false);
    shapeViewport.setScrollBarsShown(false, true);
    shapeViewport.setScrollBarThickness(8);

    for (juce::Component* c : std::initializer_list<juce::Component*> { neck.get(), titleScreen.get(), tuningScreen.get(), typeScreen.get(), fretsScreen.get(),
                                                                        boxScreen.get(), &editKey, &leftyKey, &previous, &next, &boxPrevious, &boxNext, &notesKey,
                                                                        &intervalsKey, &flatKey, &sharpKey, &level, leftPanel.get(), rightPanel.get() })
        addAndMakeVisible(c);

    addChildComponent(editorPanel.get());
    rightPanel->addChildComponent(shapeViewport);

    for (auto* c : std::initializer_list<juce::Component*> { neck.get(), titleScreen.get(), tuningScreen.get(), typeScreen.get(), fretsScreen.get(), boxScreen.get(),
                                                             &editKey, &leftyKey, &previous, &next, &boxPrevious, &boxNext, &notesKey, &intervalsKey, &flatKey,
                                                             &sharpKey, &level })
        c->setLookAndFeel(&rackLook);

    for (auto& k : modeKeys)
        k->setLookAndFeel(&rackLook);

    rebuild();
}

FretMapPage::~FretMapPage()
{
    // Nothing plays or walks once the page is gone (the editor closed).
    processor.getFretMapAudio().setPractice(false, false, 1);
    processor.getFretMapAudio().stop();
    processor.getFretMap().writeDefaultsIfChanged();
    shapeViewport.setViewedComponent(nullptr, false);

    for (auto* c : getChildren())
        c->setLookAndFeel(nullptr);
}

HardwareKey& FretMapPage::addKey(std::vector<std::unique_ptr<HardwareKey>>& group, const juce::String& text, const juce::String& tooltip,
                                 std::function<void()> onClick, bool lit)
{
    auto k = std::make_unique<HardwareKey>(text);
    k->setTooltip(tooltip);
    k->onClick = std::move(onClick);
    k->lit = lit;
    k->setLookAndFeel(&rackLook);
    group.push_back(std::move(k));
    return *group.back();
}

int FretMapPage::beatsPerBar() const
{
    const bool click = processor.getParameters().getRawParameterValue(params::id::metronomeOn)->load() > 0.5f;

    if (click)
    {
        const int accent = juce::roundToInt(processor.getParameters().getRawParameterValue(params::id::metronomeAccent)->load());
        return accent == 0 ? 4 : accent + 1;
    }

    return juce::jmax(1, processor.getDrums().getCurrent().pattern.beatsPerBar);
}

void FretMapPage::change(std::function<void(FretMapState&)> edit)
{
    processor.getFretMap().change(std::move(edit));
    triggerAsyncUpdate(); // after the click that called us has finished (it may rebuild that very key)
}

void FretMapPage::handleAsyncUpdate()
{
    if (processor.getFretMap().getVersion() != builtVersion || editorPanel->isVisible() != editing)
        rebuild();
}

void FretMapPage::setMode(FretMapMode mode)
{
    neck->clearFlashes();
    processor.getFretMapAudio().stop();
    change([mode](FretMapState& s)
    {
        s.mode = mode;
        s.boxIndex = 0;
    });
}

void FretMapPage::rebuild()
{
    auto& session = processor.getFretMap();
    builtVersion = session.getVersion();
    derived = std::make_unique<Derived>();
    derived->compute(session.getState(), session.tuningName());
    const auto& s = derived->s;

    if (s.mode == FretMapMode::chords && s.voicing >= (int) derived->voicings.size() && s.voicing > 0)
    {
        session.change([](FretMapState& st) { st.voicing = 0; }, false);
        builtVersion = session.getVersion();
        derived->compute(session.getState(), session.tuningName());
    }

    for (int m = 0; m < (int) modeKeys.size(); ++m)
        modeKeys[(size_t) m]->lit = (int) s.mode == m;

    for (int pc = 0; pc < 12; ++pc)
    {
        auto& k = *rootKeys[(size_t) pc];
        k.setButtonText(fret::rootName(fret::rootFor(pc, s.accidentals), s.accidentals));
        k.lit = s.root.pc == pc;
    }

    leftyKey.lit = s.leftHanded;
    editKey.lit = editing;
    notesKey.lit = ! s.intervalLabels;
    intervalsKey.lit = s.intervalLabels;
    flatKey.lit = s.accidentals == fret::Accidentals::flats;
    sharpKey.lit = s.accidentals == fret::Accidentals::sharps;
    typeScreen->setTooltip(usesScale(s.mode) ? "The scale: click for the list (by family), scroll or Prev/Next to step"
                                             : "The chord: click for the list (by family), scroll or Prev/Next to step");
    level.setValue(s.levelDb, juce::dontSendNotification);

    rebuildKeys();
    shapes->refresh();
    sendPractice();

    if (s.mode == FretMapMode::chords)
    {
        // Keep the chosen shape in view.
        const auto card = shapes->card(s.voicing);
        const int viewX = shapeViewport.getViewPositionX();

        if (card.getX() < viewX || card.getRight() > viewX + shapeViewport.getWidth())
            shapeViewport.setViewPosition(std::max(0, card.getX() - (ShapeStrip::cardWidth + ShapeStrip::gap)), 0);
    }

    editorPanel->setVisible(editing);
    leftPanel->setVisible(! editing);
    rightPanel->setVisible(! editing);
    resized();

    for (auto* c : getChildren())
        c->repaint();

    repaint();
}

void FretMapPage::rebuildKeys()
{
    const auto& s = derived->s;
    rowBKeys.clear();
    rowDKeys.clear();

    const bool roots = s.mode != FretMapMode::nameChord && s.mode != FretMapMode::tuner;

    for (auto& k : rootKeys)
        k->setVisible(roots);

    for (juce::Component* c : std::initializer_list<juce::Component*> { &previous, &next, typeScreen.get() })
        c->setVisible(roots);

    if (s.mode == FretMapMode::nameChord)
    {
        addKey(rowBKeys, "Clear", "Take every note off the neck", [this] { change([](FretMapState& st) { std::fill(st.picked.begin(), st.picked.end(), -1); }); });
        addKey(rowBKeys, "Play", "Strum the notes placed", [this] { playShape(derived->s.picked); });
    }
    else if (s.mode == FretMapMode::tuner)
    {
        addKey(rowBKeys, "Auto", "Follow the nearest string", [this] { change([](FretMapState& st) { st.tunerTarget = -1; }); }, s.tunerTarget < 0);

        for (int i = 0; i < (int) s.tuning.size(); ++i)
            addKey(rowBKeys, fret::midiName(s.tuning[(size_t) i], s.accidentals), "Tune string " + juce::String((int) s.tuning.size() - i) + " (and hear it)", [this, i]
            {
                change([i](FretMapState& st) { st.tunerTarget = i; });
                playNote(i, 0);
            }, s.tunerTarget == i);

        addKey(rowBKeys, "Play all", "Every open string, low to high", [this]
        {
            for (int i = 0; i < (int) derived->s.tuning.size(); ++i)
                playNote(i, 0, (float) i * 450.0f);
        });
    }

    if (s.mode == FretMapMode::chords)
    {
        const auto toggle = [this](bool FretMapState::*flag) { return [this, flag] { change([flag](FretMapState& st) { st.*flag = ! (st.*flag); }); }; };
        addKey(rowDKeys, "Strum", "Hear the shape on the neck", [this]
        {
            if (derived->s.voicing < (int) derived->voicings.size())
                playShape(derived->voicings[(size_t) derived->s.voicing].frets);
        });
        addKey(rowDKeys, "Fingers", "Finger numbers on the neck instead of note names (1 index ... 4 little, O open)", toggle(&FretMapState::fingers), s.fingers);
        addKey(rowDKeys, "All notes", "Show every place the chord's notes live, faded", toggle(&FretMapState::showAll), s.showAll);
    }
    else if (usesPositions(s.mode))
    {
        const auto& p = derived->positions;
        const auto mode = [this](fret::PositionMode m) { return [this, m] { change([m](FretMapState& st) { st.positionMode = m; st.boxIndex = 0; }); }; };
        addKey(rowDKeys, "Whole neck", "Every place the notes live", mode(fret::PositionMode::neck), p.mode == fret::PositionMode::neck);
        addKey(rowDKeys, "Part", "A fret range: focus on one area of the neck", mode(fret::PositionMode::range), p.mode == fret::PositionMode::range);
        addKey(rowDKeys, "One string", "Along a single string: the scale's shape as distances", mode(fret::PositionMode::string), p.mode == fret::PositionMode::string);
        auto& caged = addKey(rowDKeys, "CAGED", p.cagedAvailable ? "Five overlapping boxes, built round the open shapes C, A, G, E and D"
                                                                  : "CAGED needs standard intervals (E, Eb, D or C standard, or 7-, 8- and 9-string standard)",
                             mode(fret::PositionMode::caged), p.mode == fret::PositionMode::caged);
        caged.setEnabled(p.cagedAvailable);

        if (s.mode != FretMapMode::arpeggios)
        {
            auto& nps = addKey(rowDKeys, "3 per string", p.threeNotesAvailable ? "Three notes on every string: one picking pattern everywhere"
                                                                                  : "Needs a scale with 6 or more notes (pentatonics sit 2 per string in CAGED)",
                               mode(fret::PositionMode::threeNotesPerString), p.mode == fret::PositionMode::threeNotesPerString);
            nps.setEnabled(p.threeNotesAvailable);
        }

        addKey(rowDKeys, "Play", "Up and back down what is shown, as the neck lights it", [this] { playWalk(0.2f); });
    }

    for (auto* group : { &rowBKeys, &rowDKeys })
        for (auto& k : *group)
            addAndMakeVisible(*k);

    const bool boxes = usesPositions(s.mode) && derived->positions.mode != fret::PositionMode::neck;
    boxScreen->setVisible(boxes);
    boxPrevious.setVisible(boxes);
    boxNext.setVisible(boxes);
    boxScreen->setTooltip(derived->positions.mode == fret::PositionMode::range ? "The fret range: Prev/Next or scroll to move it; click to set where it starts and how wide"
                                                                               : "Click for the list, or scroll or Prev/Next to step");
}

void FretMapPage::update()
{
    auto& session = processor.getFretMap();

    if (session.getVersion() != builtVersion || editorPanel->isVisible() != editing)
        rebuild();

    neck->tick();

    // Practice: the note the audio thread lit.
    auto& audio = processor.getFretMapAudio();
    const auto& d = *derived;

    if (d.s.mode == FretMapMode::practice && d.s.practiceLight && audio.getWalkId() == sentWalkId && audio.getWalkPosition() >= 0
        && audio.getWalkPosition() < (int) d.walk.size())
    {
        const auto& n = d.walk[(size_t) audio.getWalkPosition()];
        neck->setHot(fret::FretPosition { n.string, n.fret });
    }
    else
    {
        neck->setHot(std::nullopt);
    }

    if (d.s.mode == FretMapMode::practice)
    {
        updateTrainer();
        leftPanel->repaint();
        rightPanel->repaint();
    }
    else if (d.s.mode == FretMapMode::tuner)
    {
        leftPanel->repaint();
    }
    else if (editing && messageUntil != 0)
    {
        editorPanel->repaint();
    }

    // The page's choices become the default for new instances, a moment after they settle.
    const auto now = juce::Time::getMillisecondCounter();

    if (now - lastDefaultsWrite > 2000)
    {
        lastDefaultsWrite = now;
        session.writeDefaultsIfChanged();
    }
}

void FretMapPage::visibilityChanged()
{
    sendPractice();

    if (! isVisible())
        processor.getFretMapAudio().stop();
}

void FretMapPage::sendPractice()
{
    auto& audio = processor.getFretMapAudio();
    const auto& s = derived->s;
    const bool active = s.mode == FretMapMode::practice && isVisible();

    if (active)
    {
        juce::String key;

        for (const auto& n : derived->walk)
            key << n.string << ":" << n.fret << " ";

        if (key != sentWalkKey)
        {
            sentWalkKey = key;
            sentWalkId = audio.setWalk(derived->walk);
        }
    }
    else if (sentWalkKey.isNotEmpty())
    {
        sentWalkKey = {};
        sentWalkId = audio.setWalk({});
    }

    audio.setPractice(active, s.practicePlay, s.notesPerBeat);
}

void FretMapPage::updateTrainer()
{
    const auto& s = derived->s;
    const bool click = processor.getParameters().getRawParameterValue(params::id::metronomeOn)->load() > 0.5f;
    const bool drums = processor.getParameters().getRawParameterValue(params::id::drumsOn)->load() > 0.5f;

    // Count beats of whichever plays (the Click first), as the practice walk does.
    int beats = 0;

    if (click)
    {
        const int count = processor.getMetronomeBeats();
        beats = lastMetronomeBeats >= 0 ? count - lastMetronomeBeats : 0;
        lastMetronomeBeats = count;
        lastDrumBeat = -1;
    }
    else if (drums)
    {
        const int step = processor.getDrumMachine().getStep();
        const int beat = step < 0 ? -1 : step / juce::jmax(1, processor.getDrums().getCurrent().pattern.stepsPerBeat);
        beats = beat >= 0 && beat != lastDrumBeat && lastDrumBeat >= -1 ? (lastDrumBeat < 0 ? 0 : 1) : 0;
        lastDrumBeat = beat;
        lastMetronomeBeats = -1;
    }
    else
    {
        lastMetronomeBeats = lastDrumBeat = -1;
        trainerBeats = 0;
        return;
    }

    if (! s.trainerOn || processor.isTempoFromHost())
    {
        trainerBeats = 0;
        return;
    }

    trainerBeats += std::max(0, beats);
    const int perStep = s.trainerBars * beatsPerBar();

    if (trainerBeats >= perStep)
    {
        trainerBeats = 0;
        const double tempo = processor.getEffectiveTempo();

        if (tempo < (double) s.trainerTop)
            setTempo(std::min((double) s.trainerTop, tempo + (double) s.trainerStep));
    }
}

void FretMapPage::setTempo(double bpm)
{
    auto* parameter = processor.getParameters().getParameter(params::id::tempo);
    parameter->beginChangeGesture();
    parameter->setValueNotifyingHost(parameter->convertTo0to1((float) juce::jlimit(40.0, 240.0, bpm)));
    parameter->endChangeGesture();
}

void FretMapPage::toggleParameter(const char* id)
{
    auto* parameter = processor.getParameters().getParameter(id);
    parameter->beginChangeGesture();
    parameter->setValueNotifyingHost(parameter->getValue() > 0.5f ? 0.0f : 1.0f);
    parameter->endChangeGesture();
}

//==============================================================================
void FretMapPage::neckClicked(int string, int fret)
{
    const auto& s = derived->s;

    if (s.mode == FretMapMode::nameChord)
    {
        const bool removing = s.picked[(size_t) string] == fret;
        change([string, fret, removing](FretMapState& st) { st.picked[(size_t) string] = removing ? -1 : fret; });

        if (! removing)
        {
            playNote(string, fret);
            neck->flash(string, fret, 20.0f, 450.0f);
        }

        return;
    }

    if (s.mode == FretMapMode::tuner && fret == 0)
    {
        change([string](FretMapState& st) { st.tunerTarget = string; });
        playNote(string, 0);
        return;
    }

    playNote(string, fret);
    neck->flash(string, fret, 20.0f, 450.0f);
}

void FretMapPage::playNote(int string, int fret, float delayMs)
{
    const auto& t = derived->s.tuning;

    if (string >= 0 && string < (int) t.size())
        processor.getFretMapAudio().pluck(t[(size_t) string] + fret, string, delayMs, 0.8f);
}

void FretMapPage::playShape(const std::vector<int>& frets)
{
    // A down-strum: low string to high, 40 ms apart; each note lights as it sounds.
    const auto& t = derived->s.tuning;
    std::vector<std::pair<int, int>> notes; // midi, string

    for (size_t i = 0; i < frets.size() && i < t.size(); ++i)
        if (frets[i] >= 0)
            notes.emplace_back(t[i] + frets[i], (int) i);

    std::stable_sort(notes.begin(), notes.end());
    processor.getFretMapAudio().stop();
    neck->clearFlashes();

    for (size_t k = 0; k < notes.size(); ++k)
    {
        const int string = notes[k].second;
        processor.getFretMapAudio().pluck(notes[k].first, string, 40.0f * (float) k, 0.7f);
        neck->flash(string, frets[(size_t) string], 40.0f * (float) k + 30.0f, 1300.0f - 40.0f * (float) k);
    }
}

void FretMapPage::playWalk(float stepSeconds)
{
    processor.getFretMapAudio().stop();
    neck->clearFlashes();
    const auto& walk = derived->walk;

    for (size_t k = 0; k < walk.size() && k < 160; ++k)
    {
        const float at = (float) k * stepSeconds * 1000.0f;
        processor.getFretMapAudio().pluck(walk[k].midi, walk[k].string, at, 0.75f);
        neck->flash(walk[k].string, walk[k].fret, at + 30.0f, stepSeconds * 1000.0f - 15.0f);
    }
}

void FretMapPage::stepType(int delta)
{
    const bool scales = usesScale(derived->s.mode);
    const auto keys = typeKeys(scales);
    const auto current = scales ? derived->s.scale : derived->s.chord;
    const int index = (keys.indexOf(current) + delta + keys.size()) % keys.size();
    const auto key = keys[index];
    change([scales, key](FretMapState& s)
    {
        (scales ? s.scale : s.chord) = key;
        s.voicing = 0;
        s.boxIndex = 0;
    });
}

void FretMapPage::stepBox(int delta)
{
    const auto& p = derived->positions;

    change([&p, delta](FretMapState& s)
    {
        if (p.mode == fret::PositionMode::range)
        {
            const int width = s.rangeHigh - s.rangeLow;
            s.rangeLow = juce::jlimit(0, s.frets - width, s.rangeLow + delta);
            s.rangeHigh = s.rangeLow + width;
        }
        else if (p.mode == fret::PositionMode::string)
        {
            s.positionString = juce::jlimit(0, (int) s.tuning.size() - 1, s.positionString - delta); // Next: the string above (higher)
        }
        else if (! p.boxes.empty())
        {
            s.boxIndex = (p.index + delta + (int) p.boxes.size()) % (int) p.boxes.size();
        }
    });
}

void FretMapPage::showBoxMenu()
{
    const auto& p = derived->positions;
    const auto& s = derived->s;
    juce::PopupMenu menu;

    if (p.mode == fret::PositionMode::range)
    {
        juce::PopupMenu start, width;

        for (int f = 0; f <= s.frets; ++f)
            start.addItem(f == 0 ? juce::String("Open strings") : "Fret " + juce::String(f), true, f == p.rangeLow, [this, f]
            {
                change([f](FretMapState& st)
                {
                    const int w = st.rangeHigh - st.rangeLow;
                    st.rangeLow = f;
                    st.rangeHigh = std::min(st.frets, f + w);
                });
            });

        for (int w = 3; w <= 8; ++w)
            width.addItem(juce::String(w) + " frets", true, p.rangeHigh - p.rangeLow + 1 == w, [this, w]
            {
                change([w](FretMapState& st)
                {
                    st.rangeHigh = std::min(st.frets, st.rangeLow + w - 1);
                    st.rangeLow = std::max(0, st.rangeHigh - w + 1);
                });
            });

        menu.addSubMenu("Starts at", start);
        menu.addSubMenu("Width", width);
    }
    else if (p.mode == fret::PositionMode::string)
    {
        menu.addSectionHeader("String");

        for (int i = (int) s.tuning.size() - 1; i >= 0; --i)
            menu.addItem("String " + juce::String((int) s.tuning.size() - i) + " (" + fret::midiName(s.tuning[(size_t) i], s.accidentals) + ")", true,
                         p.box && p.box->string == i, [this, i] { change([i](FretMapState& st) { st.positionString = i; }); });
    }
    else
    {
        menu.addSectionHeader(p.mode == fret::PositionMode::caged ? "CAGED boxes" : "3 notes per string");

        for (int i = 0; i < (int) p.boxes.size(); ++i)
            menu.addItem(capitalise(p.boxes[(size_t) i].label) + "   (frets " + juce::String(p.boxes[(size_t) i].low) + utf8("\xe2\x80\x93")
                             + juce::String(p.boxes[(size_t) i].high) + ")",
                         true, i == p.index, [this, i] { change([i](FretMapState& st) { st.boxIndex = i; }); });
    }

    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(boxScreen.get()));
}

void FretMapPage::showTypeMenu()
{
    const bool scales = usesScale(derived->s.mode);
    const auto& s = derived->s;
    const auto current = scales ? s.scale : s.chord;
    juce::PopupMenu menu;

    for (const auto& group : scales ? fret::scaleGroups() : fret::chordGroups())
    {
        menu.addSectionHeader(group.name);

        for (const auto& key : group.keys)
        {
            const auto name = scales ? capitalise(fret::scaleType(key).name)
                                     : capitalise(fret::chordType(key).name) + "   " + fret::rootName(s.root, s.accidentals) + fret::chordType(key).symbol;
            menu.addItem(name, true, key == current, [this, scales, key]
            {
                change([scales, key](FretMapState& st)
                {
                    (scales ? st.scale : st.chord) = key;
                    st.voicing = 0;
                    st.boxIndex = 0;
                });
            });
        }
    }

    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(typeScreen.get()));
}

void FretMapPage::showTuningMenu()
{
    auto& session = processor.getFretMap();
    session.reload();
    const auto& s = session.getState();
    juce::PopupMenu menu;

    for (const auto& instrument : fret::instruments())
    {
        juce::PopupMenu tunings;
        bool ticked = false;

        for (const auto& p : fret::tuningPresets())
        {
            if (p.instrument != instrument)
                continue;

            const bool current = p.id == s.tuningId;
            ticked = ticked || current;
            tunings.addItem(p.name + "   " + tuningNotes(p.notes, s.accidentals), true, current, [this, id = p.id]
            {
                processor.getFretMap().selectTuning(id);
                triggerAsyncUpdate();
            });
        }

        bool savedHeader = false;
        const int strings = instrument.getIntValue();

        for (const auto& t : session.getSavedTunings())
        {
            if ((int) t.notes.size() != strings)
                continue;

            if (! savedHeader)
            {
                tunings.addSectionHeader("Yours");
                savedHeader = true;
            }

            const bool current = t.id == s.tuningId;
            ticked = ticked || current;
            tunings.addItem(t.name + "   " + tuningNotes(t.notes, s.accidentals), true, current, [this, id = t.id]
            {
                processor.getFretMap().selectTuning(id);
                triggerAsyncUpdate();
            });
        }

        menu.addSubMenu(capitalise(instrument), tunings, true, nullptr, ticked || (instrument == s.instrument && s.tuningId == "custom"));
    }

    menu.addSeparator();
    menu.addItem("Edit this tuning...", [this] { editing = true; triggerAsyncUpdate(); });
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(tuningScreen.get()));
}

void FretMapPage::showFretsMenu()
{
    juce::PopupMenu menu;
    menu.addSectionHeader("Frets on the neck");

    for (int f = fret::minFrets; f <= fret::maxFrets; ++f)
        menu.addItem(juce::String(f) + " frets", true, f == derived->s.frets, [this, f] { change([f](FretMapState& s) { s.frets = f; }); });

    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(fretsScreen.get()));
}

void FretMapPage::editTuning(std::function<void(fret::Tuning&)> edit)
{
    change([edit](FretMapState& s)
    {
        edit(s.tuning);

        for (auto& n : s.tuning)
            n = juce::jlimit(12, 96, n);

        const auto* preset = presetWithNotes(s.tuning, s.instrument);
        s.tuningId = preset != nullptr ? preset->id : juce::String("custom");

        if (preset != nullptr)
            s.instrument = preset->instrument;

        s.picked.assign(s.tuning.size(), -1);
        s.voicing = 0;
        s.boxIndex = 0;
        s.tunerTarget = -1;
    });
}

void FretMapPage::saveTuning()
{
    promptForText(prompt, "Save tuning", processor.getFretMap().tuningName() == "Custom" ? juce::String() : processor.getFretMap().tuningName() + " (mine)", "Save",
                  [this](const juce::String& name)
    {
        juce::String error;
        message = processor.getFretMap().saveTuning(name, error) ? "Saved as \"" + name.trim() + "\"" : error;
        messageUntil = juce::Time::getMillisecondCounter() + 4000;
        triggerAsyncUpdate();
    });
}

//==============================================================================
void FretMapPage::paintBody(juce::Graphics& g)
{
    const auto area = juce::Rectangle<float>(0.0f, 0.0f, (float) getWidth() - 3.0f, bodyBottom);
    constexpr float corner = 16.0f;

    // Dark anodised metal with fine brushing, as the drum machine (the same maker's gear).
    ui::drawCastShadow(g, area, corner, 6.0f, 1.0f);
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff2c2a30), 0.0f, area.getY(), juce::Colour(0xff121115), 0.0f, area.getBottom(), false));
    g.fillRoundedRectangle(area, corner);

    {
        juce::Graphics::ScopedSaveState state(g);
        juce::Path clip;
        clip.addRoundedRectangle(area, corner);
        g.reduceClipRegion(clip);
        juce::Random random(0xf2e7);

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

        juce::ColourGradient sheen(juce::Colours::transparentWhite, area.getX(), 0.0f, juce::Colours::transparentWhite, area.getRight(), 0.0f, false);
        sheen.addColour(0.26, juce::Colours::white.withAlpha(0.05f));
        sheen.addColour(0.55, juce::Colours::transparentWhite);
        sheen.addColour(0.88, juce::Colours::black.withAlpha(0.07f));
        g.setGradientFill(sheen);
        g.fillRect(area);

        // The leopard inlay along the top, under lacquer, with a chrome bead under it.
        const auto trim = juce::Rectangle<float>(area.getX(), area.getY() + 1.0f, area.getWidth(), 9.0f);
        {
            juce::Graphics::ScopedSaveState inlay(g);
            g.reduceClipRegion(trim.toNearestInt());
            ui::drawLeopard(g, trim, ui::LeopardVariant::classic, ui::Theme::dark(), 53, 0.34f);
        }

        g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(0.4f), 0.0f, trim.getY(), juce::Colours::white.withAlpha(0.0f), 0.0f, trim.getY() + 5.0f, false));
        g.fillRect(trim.withHeight(5.0f));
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

    for (const auto& screw : { juce::Point<float>(15.0f, 26.0f), juce::Point<float>(area.getRight() - 15.0f, 26.0f), juce::Point<float>(15.0f, area.getBottom() - 15.0f),
                               juce::Point<float>(area.getRight() - 15.0f, area.getBottom() - 15.0f) })
        ui::drawScrew(g, screw, 5.0f, (juce::uint32) (screw.x * 7.0f + screw.y));

    // The well the neck lies in, milled into the body.
    ui::drawRecess(g, neckArea.toFloat().expanded(8.0f, 6.0f), 10.0f, true);

    // The name plate: brushed rose gold with the FretMap symbol and the name in dark ink.
    const auto plate = juce::Rectangle<float>(30.0f, 30.0f, 168.0f, 70.0f);
    ui::drawRoseGoldPlate(g, plate, 37u);
    {
        const auto symbol = juce::Rectangle<float>(plate.getX() + 12.0f, plate.getCentreY() - 15.0f, 36.0f, 30.0f);
        g.setColour(ui::plateInk().withAlpha(0.25f)); // the symbol sits in a stamped pocket
        g.fillRoundedRectangle(symbol.expanded(3.0f), 6.0f);
        ui::drawFretMapSymbol(g, symbol, true);
    }
    const auto nameArea = plate.withTrimmedLeft(58.0f).withTrimmedRight(6.0f);
    g.setFont(ui::font(20.0f, ui::Weight::bold, 0.02f));
    g.setColour(juce::Colours::white.withAlpha(0.35f));
    g.drawText("FretMap", nameArea.withTrimmedBottom(31.0f).translated(0.0f, 1.0f), juce::Justification::bottomLeft);
    g.setColour(ui::plateInk());
    g.drawText("FretMap", nameArea.withTrimmedBottom(31.0f), juce::Justification::bottomLeft);
    g.setFont(ui::font(8.5f, ui::Weight::bold, 0.2f));
    g.setColour(ui::plateInk().withAlpha(0.8f));
    g.drawText("FRETBOARD STUDY", nameArea.withTrimmedTop(42.0f).withHeight(12.0f).translated(1.0f, 0.0f), juce::Justification::centredLeft);

    engrave(g, "MODE", { 210.0f, 18.0f, 120.0f, 14.0f }, juce::Justification::centredLeft);
}

void FretMapPage::paint(juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat();
    const float scale = juce::jlimit(1.0f, 4.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    const int width = juce::jmax(1, juce::roundToInt(area.getWidth() * scale)), height = juce::jmax(1, juce::roundToInt(bodyBottom * scale + 8.0f * scale));

    if (bodyCache.getWidth() != width || bodyCache.getHeight() != height || std::abs(scale - bodyScale) > 0.001f)
    {
        bodyCache = juce::Image(juce::Image::ARGB, width, height, true);
        bodyScale = scale;
        juce::Graphics cache(bodyCache);
        cache.addTransform(juce::AffineTransform::scale(scale));
        paintBody(cache);
    }

    g.setOpacity(1.0f);
    g.drawImage(bodyCache, juce::Rectangle<float>(0.0f, 0.0f, (float) width / scale, (float) height / scale));

    // Labels that change with the mode, engraved over their keys.
    const auto& s = derived->s;
    const auto above = [&g](juce::Component& c, const juce::String& text, float w = 160.0f)
    {
        if (c.isVisible())
            engrave(g, text, { (float) c.getX(), (float) c.getY() - 16.0f, w, 14.0f }, juce::Justification::centredLeft);
    };

    if (! rootKeys.empty())
        above(*rootKeys.front(), "ROOT");

    above(previous, usesScale(s.mode) ? "SCALE" : "CHORD");
    above(notesKey, "LABELS");
    above(flatKey, "SPELLING");
    above(*fretsScreen, "NECK");

    if (! rowBKeys.empty())
        above(*rowBKeys.front(), s.mode == FretMapMode::tuner ? "TUNE TO" : "NOTES", 300.0f);

    if (! rowDKeys.empty())
        above(*rowDKeys.front(), s.mode == FretMapMode::chords ? "SHAPE" : "WHERE ON THE NECK", 300.0f);

    if (s.mode == FretMapMode::nameChord)
        engrave(g, "Click the neck to place one note per string (beside the nut: an open string); click a note again to take it off.",
                { 30.0f, 378.0f, 800.0f, 14.0f }, juce::Justification::centredLeft, 11.0f, juce::Colour(0xffb9b5c1));
    else if (s.mode == FretMapMode::tuner)
        engrave(g, "Click a string's note on the neck, or its key above, to lock the tuner to it and hear it.", { 30.0f, 378.0f, 800.0f, 14.0f },
                juce::Justification::centredLeft, 11.0f, juce::Colour(0xffb9b5c1));

    // The legend: what each colour means, with a small LED each.
    if (s.mode != FretMapMode::tuner)
    {
        float x = 846.0f;
        const float y = 388.0f;

        for (const auto& [family, name] : { std::pair { fret::Family::root, "ROOT" }, std::pair { fret::Family::third, "3RD" }, std::pair { fret::Family::fifth, "5TH" },
                                            std::pair { fret::Family::seventh, "7TH" }, std::pair { fret::Family::other, "OTHER" } })
        {
            ui::drawJewelLed(g, { x + 4.0f, y }, 3.5f, true, ui::familyColour(family));
            engrave(g, name, { x + 12.0f, y - 7.0f, 46.0f, 14.0f }, juce::Justification::centredLeft, 9.5f);
            x += family == fret::Family::other ? 60.0f : 50.0f;
        }
    }

    engrave(g, "LEVEL", { 1112.0f, 381.0f, 50.0f, 14.0f }, juce::Justification::centredRight, 9.5f);
}

void FretMapPage::resized()
{
    const int keyH = 30;

    for (int m = 0; m < (int) modeKeys.size(); ++m)
        modeKeys[(size_t) m]->setBounds(210 + (m % 3) * 108, 36 + (m / 3) * 34, 104, keyH);

    titleScreen->setBounds(540, 24, 364, 80);
    tuningScreen->setBounds(914, 24, 200, 80);
    editKey.setBounds(1124, 36, 94, keyH);
    leftyKey.setBounds(1124, 70, 94, keyH);

    for (int pc = 0; pc < (int) rootKeys.size(); ++pc)
        rootKeys[(size_t) pc]->setBounds(30 + pc * 39, 124, 36, keyH);

    previous.setBounds(510, 124, 28, keyH);
    typeScreen->setBounds(540, 122, 266, 34);
    next.setBounds(808, 124, 28, keyH);
    notesKey.setBounds(852, 124, 62, keyH);
    intervalsKey.setBounds(917, 124, 78, keyH);
    flatKey.setBounds(1002, 124, 60, keyH);
    sharpKey.setBounds(1065, 124, 66, keyH);
    fretsScreen->setBounds(1138, 122, 80, 34);

    // Row B's own keys (Name a chord, Tuner) and row D's (shape options, where on the neck).
    int x = 30;

    for (auto& k : rowBKeys)
    {
        const int w = juce::jlimit(56, 110, juce::roundToInt(juce::GlyphArrangement::getStringWidth(ui::font(12.5f, ui::Weight::semibold, 0.08f), k->getButtonText())) + 40);
        k->setBounds(x, 124, w, keyH);
        x += w + 6;
    }

    x = 30;

    for (auto& k : rowDKeys)
    {
        const int w = juce::jlimit(56, 110, juce::roundToInt(juce::GlyphArrangement::getStringWidth(ui::font(12.5f, ui::Weight::semibold, 0.08f), k->getButtonText())) + 34);
        k->setBounds(x, 374, w, 28);
        x += w + 5;
    }

    x += 8;
    boxPrevious.setBounds(x, 374, 26, 28);
    boxScreen->setBounds(x + 28, 372, 214, 32);
    boxNext.setBounds(x + 244, 374, 26, 28);

    neck->setBounds(neckArea);
    level.setBounds(1166, 368, 44, 40);

    const int panelHeight = getHeight() - panelsTop;
    leftPanel->setBounds(0, panelsTop, 500, panelHeight);
    rightPanel->setBounds(512, panelsTop, getWidth() - 512, panelHeight);
    editorPanel->setBounds(0, panelsTop, getWidth(), panelHeight);
    shapeViewport.setBounds(20, 48, rightPanel->getWidth() - 40, ShapeStrip::cardHeight + 8);
    shapeViewport.setVisible(derived->s.mode == FretMapMode::chords && ! derived->voicings.empty());
}

} // namespace dsg
