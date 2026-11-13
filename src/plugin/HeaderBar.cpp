#include "plugin/HeaderBar.h"

#include "DsgIdentity.h"
#include "plugin/Parameters.h"
#include "plugin/PluginProcessor.h"
#include "ui/AmpArt.h"
#include "ui/PedalArt.h"
#include "ui/Fonts.h"
#include "ui/LookAndFeel.h"
#include "ui/Painters.h"
#include "ui/Theme.h"

#include <array>

namespace dsg
{

namespace
{
/** The level each LED of the meter lights above, bottom to top (finer near the top, where it matters). */
constexpr std::array<float, 12> meterSteps { -54.0f, -48.0f, -42.0f, -36.0f, -30.0f, -24.0f, -18.0f, -12.0f, -9.0f, -6.0f, -3.0f, -1.0f };

int segmentsAbove(float db)
{
    int count = 0;

    for (const float step : meterSteps)
        count += db > step ? 1 : 0;

    return count;
}
} // namespace

void VerticalMeter::push(float linearPeak)
{
    const int litBefore = segmentsAbove(shownDb), heldBefore = segmentsAbove(heldDb);
    const float db = juce::Decibels::gainToDecibels(linearPeak, -100.0f);
    shownDb = std::max(db, shownDb - 0.7f);

    if (db >= heldDb)
    {
        heldDb = db;
        holdFrames = 30;
    }
    else if (--holdFrames <= 0)
    {
        heldDb = shownDb;
    }

    // Only when an LED changes (the level itself moves all the time).
    if (segmentsAbove(shownDb) != litBefore || segmentsAbove(heldDb) != heldBefore)
        repaint();
}

void VerticalMeter::paint(juce::Graphics& g)
{
    // A ladder of LEDs in the slot the header mills for it: pink, amber from -12 dB, red for the last
    // decibel. Unlit LEDs stay visible, dark; the peak holds on its own LED.
    const auto area = getLocalBounds().toFloat();
    const float pitch = area.getHeight() / (float) meterSteps.size();
    const int lit = segmentsAbove(shownDb);
    const int held = heldDb > meterSteps.front() ? segmentsAbove(heldDb) - 1 : -1;

    for (int i = 0; i < (int) meterSteps.size(); ++i)
    {
        const auto led = juce::Rectangle<float>(area.getX() + 1.0f, area.getBottom() - (float) (i + 1) * pitch + 0.5f, area.getWidth() - 2.0f, pitch - 1.0f);
        const auto colour = meterSteps[(size_t) i] >= -1.0f ? juce::Colour(0xffff4d4d) : meterSteps[(size_t) i] >= -12.0f ? juce::Colour(0xffffc23d) : juce::Colour(0xffff2e93);

        if (i < lit || i == held)
        {
            g.setColour(colour.withAlpha(0.3f));
            g.fillRoundedRectangle(led.expanded(1.0f), 1.5f); // its light on the slot's walls
            g.setColour(colour);
            g.fillRoundedRectangle(led, 1.0f);
            g.setColour(juce::Colours::white.withAlpha(i == held ? 0.7f : 0.4f)); // the hot die in the middle
            g.fillRect(led.getX() + 1.0f, led.getCentreY() - 0.5f, led.getWidth() - 2.0f, 1.0f);
        }
        else
        {
            g.setColour(juce::Colour(0xff0e0b0d).interpolatedWith(colour, 0.16f));
            g.fillRoundedRectangle(led, 1.0f);
            g.setColour(juce::Colours::white.withAlpha(0.06f));
            g.fillRect(led.getX() + 1.0f, led.getY() + 0.3f, led.getWidth() - 2.0f, 0.6f);
        }
    }
}

//==============================================================================
//==============================================================================
void HardwareKey::mouseDown(const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
    {
        if (onRightClick)
            onRightClick();

        return;
    }

    juce::Button::mouseDown(e);
}

void HardwareKey::paintButton(juce::Graphics& g, bool highlighted, bool down)
{
    // A dark metal key standing off the panel, sinking when held; a jewel LED and its name on its top.
    const juce::Colour pink = ledColour;
    ui::KeycapLook look;
    look.colour = juce::Colour(lit ? 0xff2a1722 : 0xff222026);
    look.corner = 6.0f;
    look.height = 3.0f;
    look.pressed = down;
    look.hover = highlighted;
    look.rim = lit ? pink.withAlpha(0.9f) : juce::Colour();
    const auto r = ui::drawKeycap(g, getLocalBounds().toFloat(), look);

    ui::drawJewelLed(g, { r.getX() + 13.0f, r.getCentreY() }, 4.0f, lit, pink);

    // The name in the room right of the jewel, with the same gap on both sides; a long name gets a smaller
    // font (then tighter letters) rather than running into the jewel.
    const auto text = getButtonText();
    const auto room = r.withTrimmedLeft(22.0f).withTrimmedRight(6.0f);
    float size = 12.5f, tracking = 0.08f;
    auto f = ui::font(size, ui::Weight::semibold, tracking);

    while (juce::GlyphArrangement::getStringWidth(f, text) > room.getWidth() && size > 9.5f)
    {
        if (tracking > 0.0f)
            tracking = std::max(0.0f, tracking - 0.04f);
        else
            size -= 0.5f;

        f = ui::font(size, ui::Weight::semibold, tracking);
    }

    g.setFont(f);
    g.setColour(juce::Colours::black.withAlpha(0.6f));
    g.drawText(text, room.translated(0.0f, 1.0f), juce::Justification::centred, false);
    g.setColour(lit ? juce::Colours::white : juce::Colour(0xffd9d6de));
    g.drawText(text, room, juce::Justification::centred, false);
}

MetronomePanel::MetronomePanel(PluginProcessor& processorToUse)
    : processor(processorToUse)
{
    setTooltip("Metronome tempo: drag up or down (Shift: fine), scroll, or double-click to type. Right-click: level, accent, MIDI Learn.");

    click.setTooltip("Metronome on or off. Right-click: MIDI Learn");
    click.onClick = [this]
    {
        auto* parameter = processor.getParameters().getParameter(params::id::metronomeOn);
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost(parameter->getValue() > 0.5f ? 0.0f : 1.0f);
        parameter->endChangeGesture();
        update();
    };
    click.onRightClick = [this] { showMidiLearnMenu(processor, { MidiTarget::Kind::parameter, 0, params::id::metronomeOn }, &click); };

    tap.setTooltip("Tap tempo: tap on the beat. Sets the tempo, and the time of delays set to Free. Right-click: MIDI Learn");
    tap.onClick = [this] { processor.tapTempo(); };
    tap.onRightClick = [this]
    {
        MidiTarget target;
        target.kind = MidiTarget::Kind::tapTempo;
        showMidiLearnMenu(processor, target, &tap);
    };

    drums.setTooltip("Drum machine: start or stop (the pattern is on the Drums page). Right-click: MIDI Learn");
    drums.onClick = [this]
    {
        processor.toggleDrums();
        update();
    };
    drums.onRightClick = [this]
    {
        MidiTarget target;
        target.kind = MidiTarget::Kind::drumsStartStop;
        showMidiLearnMenu(processor, target, &drums);
    };

    fill.ledColour = juce::Colour(0xffffc23d);
    fill.setTooltip("Drum fill: from the next step to the end of the bar (the whole next bar in the last beat), then a crash. Right-click: MIDI Learn");
    fill.onClick = [this] { processor.drumsFill(); };
    fill.onRightClick = [this]
    {
        MidiTarget target;
        target.kind = MidiTarget::Kind::drumsFill;
        showMidiLearnMenu(processor, target, &fill);
    };

    // Double-click the screen to type a tempo.
    typing.setJustification(juce::Justification::centred);
    typing.setInputRestrictions(5, "0123456789.");
    typing.setFont(ui::font(22.0f, ui::Weight::bold));
    typing.setColour(juce::TextEditor::backgroundColourId, juce::Colour(0xff0b0a0d));
    typing.setColour(juce::TextEditor::textColourId, juce::Colour(0xffff4fa6));
    typing.setColour(juce::TextEditor::outlineColourId, juce::Colour(0xffff2e93));
    typing.onReturnKey = [this]
    {
        if (const auto value = typing.getText().getDoubleValue(); value > 0.0)
            setTempo(value);

        typing.setVisible(false);
    };
    typing.onEscapeKey = [this] { typing.setVisible(false); };
    typing.onFocusLost = [this] { typing.setVisible(false); };

    addAndMakeVisible(click);
    addAndMakeVisible(tap);
    addAndMakeVisible(drums);
    addAndMakeVisible(fill);
    addChildComponent(typing);
    setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
}

double MetronomePanel::tempoParameter() const
{
    return processor.getParameters().getRawParameterValue(params::id::tempo)->load();
}

void MetronomePanel::setTempo(double bpm)
{
    auto* parameter = processor.getParameters().getParameter(params::id::tempo);
    parameter->setValueNotifyingHost(parameter->convertTo0to1((float) juce::jlimit(40.0, 240.0, bpm)));
    update();
}

juce::Rectangle<float> MetronomePanel::screenArea() const
{
    return getLocalBounds().toFloat().withTrimmedRight(keysWidth + 8.0f).reduced(2.0f, 6.0f);
}

void MetronomePanel::resized()
{
    // Two columns of keys: the metronome's (Click, TAP) and the drums' (Drums, Fill).
    auto keys = getLocalBounds().removeFromRight((int) keysWidth).withSizeKeepingCentre((int) keysWidth, 66);
    auto metronomeKeys = keys.removeFromLeft(keys.getWidth() / 2 - 2);
    keys.removeFromLeft(4);
    click.setBounds(metronomeKeys.removeFromTop(31));
    tap.setBounds(metronomeKeys.removeFromBottom(31));
    drums.setBounds(keys.removeFromTop(31));
    fill.setBounds(keys.removeFromBottom(31));
    typing.setBounds(screenArea().reduced(10.0f, 12.0f).toNearestInt());
}

void MetronomePanel::update()
{
    const bool nowOn = processor.getParameters().getRawParameterValue(params::id::metronomeOn)->load() > 0.5f;
    const int accentChoice = juce::roundToInt(processor.getParameters().getRawParameterValue(params::id::metronomeAccent)->load());
    const int perBar = accentChoice == 0 ? 4 : accentChoice + 1;
    const double tempo = processor.getEffectiveTempo();
    const bool host = processor.isTempoFromHost();
    const int beat = processor.getMetronomeBeats();
    const auto now = juce::Time::getMillisecondCounter();
    bool changed = nowOn != on || perBar != beatsPerBar || std::abs(tempo - shownTempo) > 0.04 || host != fromHost;

    if (beat != lastBeat)
    {
        lastBeat = beat;
        accent = processor.lastMetronomeBeatWasAccent();
        beatInBar = processor.getMetronomeBeatInBar();
        litUntil = now + 120;
        changed = true;
    }
    else if (litUntil != 0 && now > litUntil)
    {
        litUntil = 0;
        changed = true;
    }

    on = nowOn;
    beatsPerBar = perBar;
    shownTempo = tempo;
    fromHost = host;
    click.lit = on;
    click.repaint();

    const auto& machine = processor.getDrumMachine();
    const bool drumsOn = processor.getParameters().getRawParameterValue(params::id::drumsOn)->load() > 0.5f;
    const bool fillComing = machine.isFillComing();

    if (drums.lit != drumsOn || fill.lit != fillComing)
    {
        drums.lit = drumsOn;
        fill.lit = fillComing;
        drums.repaint();
        fill.repaint();
    }

    if (changed)
        repaint();
}

void MetronomePanel::paint(juce::Graphics& g)
{
    const auto screen = screenArea();
    ui::drawGlassScreen(g, screen, 6.0f);
    const juce::Colour pink(0xffff4fa6), amber(0xffffc23d);
    auto inner = screen.reduced(12.0f, 6.0f);

    // The tempo, big; BPM (or HOST) beside it.
    auto top = inner.removeFromTop(inner.getHeight() * 0.68f);
    const auto unit = top.removeFromRight(42.0f);
    const auto tempoText = std::abs(shownTempo - std::round(shownTempo)) < 0.05 ? juce::String(juce::roundToInt(shownTempo)) : juce::String(shownTempo, 1);
    g.setFont(ui::font(top.getHeight() * 0.92f, ui::Weight::bold, 0.02f));
    ui::drawScreenText(g, tempoText, top, juce::Justification::centredRight, on ? pink : pink.withAlpha(0.55f));
    g.setFont(ui::font(10.5f, ui::Weight::bold, 0.12f));
    ui::drawScreenText(g, fromHost ? "HOST" : "BPM", unit.withTrimmedLeft(6.0f).withTrimmedBottom(top.getHeight() * 0.18f),
                       juce::Justification::bottomLeft, fromHost ? amber : pink.withAlpha(0.7f), false);

    // A dot for every beat of the bar; the one that just clicked lights (amber on the accent).
    const float dot = 5.0f, gap = 7.0f;
    const float width = (float) beatsPerBar * dot + (float) (beatsPerBar - 1) * gap;
    float x = inner.getCentreX() - width * 0.5f;

    for (int i = 0; i < beatsPerBar; ++i)
    {
        const bool lit = on && litUntil != 0 && i == beatInBar;
        const auto colour = i == 0 ? amber : pink;
        g.setColour(lit ? colour : colour.withAlpha(0.18f));
        g.fillEllipse(x, inner.getCentreY() - dot * 0.5f, dot, dot);

        if (lit)
        {
            g.setColour(colour.withAlpha(0.3f));
            g.fillEllipse(x - 3.0f, inner.getCentreY() - dot * 0.5f - 3.0f, dot + 6.0f, dot + 6.0f);
        }

        x += dot + gap;
    }
}

void MetronomePanel::mouseDown(const juce::MouseEvent& e)
{
    dragging = false;

    if (e.mods.isPopupMenu())
    {
        showMenu();
        return;
    }

    dragStartTempo = tempoParameter();
}

void MetronomePanel::mouseDrag(const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() || fromHost)
        return;

    dragging = true;
    const double perPixel = e.mods.isShiftDown() ? 0.05 : 0.5;
    setTempo(std::round((dragStartTempo - e.getDistanceFromDragStartY() * perPixel) * (e.mods.isShiftDown() ? 10.0 : 1.0))
             / (e.mods.isShiftDown() ? 10.0 : 1.0));
}

void MetronomePanel::mouseUp(const juce::MouseEvent&)
{
    dragging = false;
}

void MetronomePanel::mouseDoubleClick(const juce::MouseEvent& e)
{
    if (fromHost || ! screenArea().contains(e.position))
        return;

    typing.setText(juce::String(tempoParameter(), 1).trimCharactersAtEnd("0").trimCharactersAtEnd("."), false);
    typing.setVisible(true);
    typing.grabKeyboardFocus();
    typing.selectAll();
}

void MetronomePanel::mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    if (fromHost)
        return;

    const double step = wheel.deltaY > 0.0f ? 1.0 : wheel.deltaY < 0.0f ? -1.0 : 0.0;
    setTempo(std::round(tempoParameter()) + step);
}

void MetronomePanel::showMenu()
{
    auto& parameters = processor.getParameters();
    const auto set = [&parameters](const char* id, float plain)
    {
        auto* parameter = parameters.getParameter(id);
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost(parameter->convertTo0to1(plain));
        parameter->endChangeGesture();
    };

    juce::PopupMenu menu;
    menu.addSectionHeader("Metronome");

    const float level = parameters.getRawParameterValue(params::id::metronomeLevel)->load();
    juce::PopupMenu levels;

    for (const float db : { -30.0f, -24.0f, -18.0f, -12.0f, -6.0f, 0.0f })
        levels.addItem(juce::String((int) db) + " dB", true, std::abs(level - db) < 0.5f, [set, db] { set(params::id::metronomeLevel, db); });

    menu.addSubMenu("Level", levels);

    const int chosenAccent = juce::roundToInt(parameters.getRawParameterValue(params::id::metronomeAccent)->load());
    juce::PopupMenu accents;

    for (int i = 0; i < params::metronomeAccents.size(); ++i)
        accents.addItem(params::metronomeAccents[i], true, chosenAccent == i, [set, i] { set(params::id::metronomeAccent, (float) i); });

    menu.addSubMenu("Accent", accents);

    const bool follow = parameters.getRawParameterValue(params::id::tempoFollowsHost)->load() > 0.5f;
    menu.addItem("Follow host tempo", true, follow, [set, follow] { set(params::id::tempoFollowsHost, follow ? 0.0f : 1.0f); });
    menu.addSeparator();
    menu.addItem("MIDI Learn (metronome on/off)...", [this] { showMidiLearnMenu(processor, { MidiTarget::Kind::parameter, 0, params::id::metronomeOn }, this); });
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this));
}

//==============================================================================
HeaderBar::HeaderBar(PluginProcessor& processorToUse)
    : processor(processorToUse),
      input(processorToUse, params::id::inputGain, "Input"),
      gateThreshold(processorToUse, params::id::gateThreshold, "Threshold"),
      output(processorToUse, params::id::outputVolume, "Output"),
      gateAttachment(processorToUse.getParameters(), params::id::gateOn, gate),
      tunerAttachment(processorToUse.getParameters(), params::id::tunerOn, tuner),
      tunerReader(processorToUse)
{
    for (auto* knob : { &input, &gateThreshold, &output })
    {
        knob->setCompact(true);
        knob->setTextColours(juce::Colour(0xffb9b9c2), juce::Colours::white); // the rack panel is dark in both themes
    }

    gate.setColour(juce::ToggleButton::textColourId, juce::Colour(0xffe8e8ee));
    ui::letHardwareOverhang(gate);

    tuner.setClickingTogglesState(true);
    tuner.setTooltip("Tuner (mutes the output while on, unless set otherwise in Settings)");
    miniTuner.onClick = [this] { tuner.setToggleState(true, juce::sendNotification); }; // opens the big tuner

    for (juce::Component* c : std::initializer_list<juce::Component*> { &input, &inputMeter, &gate, &gateThreshold, &tuner, &metronome, &miniTuner,
                                                                        &output, &outputMeter })
        addAndMakeVisible(c);

    setLookAndFeel(&rackLook);
}

HeaderBar::~HeaderBar()
{
    setLookAndFeel(nullptr);
}

void HeaderBar::update()
{
    inputMeter.push(processor.takeInputPeak());
    outputMeter.push(processor.takeOutputPeak());
    tunerReader.update(processor.getParameters().getRawParameterValue(params::id::tunerReference)->load());
    miniTuner.refresh();
    metronome.update();

    if (processor.takeOutputFault())
        faultUntil = juce::Time::getMillisecondCounter() + 3000;

    const bool showFault = juce::Time::getMillisecondCounter() < faultUntil;
    const double rate = processor.getSampleRate();
    const auto text = "CPU " + juce::String(processor.getCpuLoad() * 100.0, 1) + "%\n"
                    + (rate > 0.0 ? juce::String(rate / 1000.0, 1) + " kHz\nlatency " + juce::String(processor.getLatencySamples()) : juce::String());

    if (text != status || showFault != fault)
    {
        status = text;
        fault = showFault;
        repaint(statusScreen().toNearestInt());
    }
}

juce::Rectangle<float> HeaderBar::statusScreen() const
{
    return { (float) getWidth() - 108.0f, 27.0f, 90.0f, 46.0f };
}

void HeaderBar::paintPanel(juce::Graphics& g) const
{
    const auto& theme = ui::currentTheme();
    const auto area = getLocalBounds().toFloat();
    const juce::Colour pink(0xffff2e93);
    constexpr float strip = 8.0f; // the leopard inlay along the top edge

    // A rack panel: dark anodised aluminium (in both themes), brushed along its length.
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff242328), 0.0f, area.getY(), juce::Colour(0xff0d0c0f), 0.0f, area.getBottom(), false));
    g.fillRect(area);
    juce::Random random(41);

    for (float y = strip; y < area.getBottom(); y += 1.0f)
    {
        for (int streak = 0; streak < 2; ++streak)
        {
            const float length = area.getWidth() * (0.25f + 0.75f * random.nextFloat());
            const float x = random.nextFloat() * area.getWidth() - length * 0.3f;
            g.setColour(streak == 0 ? juce::Colours::white.withAlpha(0.006f + 0.018f * random.nextFloat())
                                    : juce::Colours::black.withAlpha(0.04f + 0.08f * random.nextFloat()));
            g.fillRect(x, y, length, 1.0f);
        }
    }

    // The sheen of brushed metal: the light stretched into broad vertical bands.
    {
        juce::ColourGradient sheen(juce::Colours::transparentWhite, 0.0f, 0.0f, juce::Colours::transparentWhite, area.getRight(), 0.0f, false);
        sheen.addColour(0.2, juce::Colours::white.withAlpha(0.05f));
        sheen.addColour(0.45, juce::Colours::transparentWhite);
        sheen.addColour(0.7, juce::Colours::white.withAlpha(0.028f));
        sheen.addColour(0.9, juce::Colours::black.withAlpha(0.08f));
        g.setGradientFill(sheen);
        g.fillRect(area);
    }

    // The lower edge: a light chamfer, then the gap under the panel.
    g.setColour(juce::Colours::white.withAlpha(0.08f));
    g.fillRect(area.getX(), area.getBottom() - 3.0f, area.getWidth(), 1.0f);
    g.setColour(juce::Colours::black.withAlpha(0.9f));
    g.fillRect(area.getX(), area.getBottom() - 2.0f, area.getWidth(), 2.0f);

    // The leopard inlay (decoration only: never behind text or knobs), under lacquer: gloss along its top,
    // rolling off into shade, a chrome bead under it and the bead's shadow on the panel.
    {
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(area.withHeight(strip).toNearestInt());
        ui::drawLeopard(g, area.withHeight(strip), ui::LeopardVariant::classic, theme, 23, 0.35f);
    }

    g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(0.4f), 0.0f, 0.0f, juce::Colours::white.withAlpha(0.0f), 0.0f, strip * 0.55f, false));
    g.fillRect(area.withHeight(strip * 0.55f));
    g.setGradientFill(juce::ColourGradient(juce::Colours::transparentBlack, 0.0f, strip * 0.45f, juce::Colours::black.withAlpha(0.4f), 0.0f, strip, false));
    g.fillRect(area.withTop(strip * 0.45f).withHeight(strip * 0.55f));
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xfff4f4f8), 0.0f, strip - 0.5f, juce::Colour(0xff3c3c44), 0.0f, strip + 1.5f, false));
    g.fillRect(area.getX(), strip - 0.5f, area.getWidth(), 2.0f);
    g.setGradientFill(juce::ColourGradient(juce::Colours::black.withAlpha(0.6f), 0.0f, strip + 1.5f, juce::Colours::transparentBlack, 0.0f, strip + 9.0f, false));
    g.fillRect(area.getX(), strip + 1.5f, area.getWidth(), 7.5f);

    // The sigil, faint, behind the name.
    ui::drawSigil(g, { 118.0f, area.getCentreY() + 4.0f }, 34.0f, pink.withAlpha(0.09f));

    // Rack screws at the ends, each in a black cup washer.
    juce::uint32 seed = 11;

    for (const float x : { 8.0f, area.getRight() - 8.0f })
        for (const float y : { area.getY() + 24.0f, area.getBottom() - 16.0f })
        {
            g.setGradientFill(juce::ColourGradient(juce::Colour(0xff3a383f), x - 4.0f, y - 5.0f, juce::Colour(0xff09080a), x + 4.0f, y + 6.0f, false));
            g.fillEllipse(x - 6.5f, y - 6.5f, 13.0f, 13.0f);
            g.setColour(juce::Colours::black.withAlpha(0.8f));
            g.drawEllipse(x - 6.5f, y - 6.5f, 13.0f, 13.0f, 0.8f);
            ui::drawScrew(g, { x, y }, 4.2f, seed += 53u);
        }

    // The name: enamel pink, lighter at the top, with its shadow on the metal; the line under it engraved.
    auto logo = area.withTrimmedTop(strip).removeFromLeft(222.0f).reduced(18.0f, 0.0f);
    const auto nameArea = logo.withTrimmedBottom(18.0f);
    const auto name = juce::String::fromUTF8(identity::pluginName);
    g.setFont(ui::font(25.0f, ui::Weight::bold, 0.02f));
    g.setColour(juce::Colours::black.withAlpha(0.75f));
    g.drawText(name, nameArea.translated(0.8f, 1.6f), juce::Justification::bottomLeft);
    g.setColour(pink.withAlpha(0.1f));

    for (const auto offset : { juce::Point<float>(-1.5f, 0.0f), juce::Point<float>(1.5f, 0.0f), juce::Point<float>(0.0f, -1.5f) })
        g.drawText(name, nameArea.translated(offset.x, offset.y), juce::Justification::bottomLeft);

    g.setGradientFill(juce::ColourGradient(juce::Colour(0xffff7dbd), 0.0f, nameArea.getBottom() - 26.0f, pink, 0.0f, nameArea.getBottom() - 6.0f, false));
    g.drawText(name, nameArea, juce::Justification::bottomLeft);

    const auto tagline = juce::String::fromUTF8("AMPS \xc2\xb7 PEDALS \xc2\xb7 SCENES");
    const auto taglineArea = logo.withTrimmedTop(logo.getHeight() - 22.0f);
    g.setFont(ui::font(11.0f, ui::Weight::medium, 0.14f));
    g.setColour(juce::Colours::black.withAlpha(0.8f));
    g.drawText(tagline, taglineArea.translated(0.0f, -1.0f), juce::Justification::topLeft);
    g.setColour(juce::Colour(0xff9a97a3));
    g.drawText(tagline, taglineArea, juce::Justification::topLeft);

    // Grooves between the groups: dark inside, light on the far edge.
    for (const int x : { 222, 342, 530, 744, 1050, 1162 })
    {
        g.setColour(juce::Colours::black.withAlpha(0.65f));
        g.fillRect((float) x - 1.0f, area.getY() + 22.0f, 1.0f, area.getHeight() - 36.0f);
        g.setColour(juce::Colours::white.withAlpha(0.09f));
        g.fillRect((float) x, area.getY() + 22.0f, 1.0f, area.getHeight() - 36.0f);
    }

    // The slots the level meters sit in, and the status screen.
    for (const auto* meter : { &inputMeter, &outputMeter })
        ui::drawRecess(g, meter->getBounds().toFloat().expanded(2.5f, 3.0f), 3.0f, true);

    ui::drawGlassScreen(g, statusScreen(), 5.0f);
}

void HeaderBar::paint(juce::Graphics& g)
{
    const auto& theme = ui::currentTheme();
    const auto area = getLocalBounds().toFloat();

    // The panel is drawn once, at the pixel scale it is shown at, and kept: the meters repaint over it
    // many times a second, and the leopard and the brushing are not cheap.
    const float scale = juce::jlimit(1.0f, 4.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    const int width = juce::jmax(1, juce::roundToInt(area.getWidth() * scale)), height = juce::jmax(1, juce::roundToInt(area.getHeight() * scale));

    if (panel.getWidth() != width || panel.getHeight() != height || std::abs(scale - panelScale) > 0.001f || panelTheme != theme.name)
    {
        panel = juce::Image(juce::Image::RGB, width, height, true);
        panelScale = scale;
        panelTheme = theme.name;
        juce::Graphics cache(panel);
        cache.addTransform(juce::AffineTransform::scale((float) width / area.getWidth(), (float) height / area.getHeight()));
        paintPanel(cache);
    }

    g.setOpacity(1.0f);
    g.drawImage(panel, area);

    // The status screen: CPU, then the sample rate and the latency (or the fault, for a few seconds).
    const juce::Colour screenPink(0xffff4fa6), red(0xffff5a5a);
    const auto lines = juce::StringArray::fromLines(fault ? juce::String("INVALID AUDIO\nWAS SILENCED") : status.trim());
    constexpr float lineHeight = 12.5f;
    auto text = statusScreen().reduced(6.0f, 0.0f);
    text = text.withSizeKeepingCentre(text.getWidth(), lineHeight * (float) lines.size());

    for (int i = 0; i < lines.size(); ++i)
    {
        const bool main = i == 0 && ! fault;
        g.setFont(ui::font(fault ? 10.5f : main ? 11.5f : 10.0f, main || fault ? ui::Weight::bold : ui::Weight::semibold, fault ? 0.02f : 0.04f));
        ui::drawScreenText(g, lines[i], text.removeFromTop(lineHeight), juce::Justification::centred, fault ? red : main ? screenPink : screenPink.withAlpha(0.6f),
                           main || fault);
    }
}

void HeaderBar::resized()
{
    // Fixed columns (the separators in paint() sit between them).
    const auto column = [this](int x0, int x1) { return juce::Rectangle<int>(x0, 8, x1 - x0, getHeight() - 8); };

    auto in = column(232, 336);
    input.setBounds(in.removeFromLeft(80).reduced(0, 4));
    inputMeter.setBounds(in.removeFromLeft(8).reduced(0, 18).translated(6, 0));

    auto gateArea = column(350, 524);
    gate.setBounds(gateArea.removeFromLeft(90).withSizeKeepingCentre(84, 26));
    gateThreshold.setBounds(gateArea.removeFromLeft(84).reduced(0, 4));

    // The tuner: its switch and the note screen, now with room to breathe.
    auto tunerArea = column(540, 736);
    tuner.setBounds(tunerArea.removeFromLeft(80).withSizeKeepingCentre(76, 40));
    tunerArea.removeFromLeft(8);
    miniTuner.setBounds(tunerArea.withSizeKeepingCentre(tunerArea.getWidth(), 60));

    // The metronome and the drums: tempo screen, Click and TAP, Drums and Fill.
    metronome.setBounds(column(752, 1044).withSizeKeepingCentre(292, 80));

    auto out = column(1060, 1156);
    output.setBounds(out.removeFromLeft(80).reduced(0, 4));
    outputMeter.setBounds(out.removeFromLeft(8).reduced(0, 18).translated(6, 0));
}

} // namespace dsg
