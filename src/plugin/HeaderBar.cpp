#include "plugin/HeaderBar.h"

#include "DsgIdentity.h"
#include "plugin/Parameters.h"
#include "plugin/PluginProcessor.h"
#include "ui/AmpArt.h"
#include "ui/PedalArt.h"
#include "ui/Fonts.h"
#include "ui/Painters.h"
#include "ui/Theme.h"

namespace dsg
{

void VerticalMeter::push(float linearPeak)
{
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

    repaint();
}

void VerticalMeter::paint(juce::Graphics& g)
{
    const auto& theme = ui::currentTheme();
    const auto area = getLocalBounds().toFloat();
    g.setColour(juce::Colour(0xff050506));
    g.fillRoundedRectangle(area, 2.5f);
    g.setColour(juce::Colours::white.withAlpha(0.08f));
    g.drawRoundedRectangle(area.expanded(0.5f), 3.0f, 1.0f);

    const auto proportion = [](float db) { return juce::jlimit(0.0f, 1.0f, (db + 60.0f) / 60.0f); };
    const float h = area.getHeight() * proportion(shownDb);
    g.setColour(shownDb > -1.0f ? theme.bad : shownDb > -12.0f ? theme.warning : theme.accent);
    g.fillRoundedRectangle(area.withTop(area.getBottom() - h), 2.5f);

    if (heldDb > -60.0f)
    {
        g.setColour(juce::Colours::white);
        g.fillRect(area.getX(), area.getBottom() - area.getHeight() * proportion(heldDb), area.getWidth(), 1.5f);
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
    // A dark metal key: rounded, lit from above, pressed down a little when held; a jewel LED and its name.
    const juce::Colour pink = ledColour;
    auto r = getLocalBounds().toFloat().reduced(0.5f, 1.0f);
    g.setColour(juce::Colours::black.withAlpha(0.6f));
    g.fillRoundedRectangle(r.translated(0.0f, 1.5f), 6.0f);

    if (down)
        r = r.translated(0.0f, 1.0f);

    g.setGradientFill(juce::ColourGradient(juce::Colour(lit ? 0xff3a2030 : 0xff302e35).brighter(highlighted ? 0.1f : 0.0f), r.getX(), r.getY(),
                                           juce::Colour(lit ? 0xff1c0f17 : 0xff131216), r.getX(), r.getBottom(), false));
    g.fillRoundedRectangle(r, 6.0f);
    g.setColour(juce::Colours::white.withAlpha(down ? 0.05f : 0.14f));
    g.drawLine(r.getX() + 6.0f, r.getY() + 1.0f, r.getRight() - 6.0f, r.getY() + 1.0f, 1.0f);
    g.setColour(lit ? pink.withAlpha(0.9f) : juce::Colours::black.withAlpha(0.7f));
    g.drawRoundedRectangle(r, 6.0f, lit ? 1.4f : 1.0f);

    ui::drawJewelLed(g, { r.getX() + 13.0f, r.getCentreY() }, 4.0f, lit, pink);
    g.setFont(ui::font(12.5f, ui::Weight::semibold, 0.08f));
    g.setColour(juce::Colours::black.withAlpha(0.6f));
    g.drawText(getButtonText(), r.withTrimmedLeft(20.0f).translated(0.0f, 1.0f), juce::Justification::centred);
    g.setColour(lit ? juce::Colours::white : juce::Colour(0xffd9d6de));
    g.drawText(getButtonText(), r.withTrimmedLeft(20.0f), juce::Justification::centred);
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
                    + (rate > 0.0 ? juce::String(rate / 1000.0, 1) + " kHz  |  latency " + juce::String(processor.getLatencySamples()) : juce::String());

    if (text != status || showFault != fault)
    {
        status = text;
        fault = showFault;
        repaint();
    }
}

void HeaderBar::paint(juce::Graphics& g)
{
    const auto& theme = ui::currentTheme();
    const auto area = getLocalBounds().toFloat();

    // A rack panel: dark brushed metal (in both themes), a bevel and rack screws at the ends.
    {
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff1f1e23), 0.0f, area.getY(), juce::Colour(0xff0c0b0e), 0.0f, area.getBottom(), false));
        g.fillRect(area);
        juce::Random random(41);

        for (float y = area.getY() + 8.0f; y < area.getBottom(); y += 2.0f)
        {
            g.setColour(juce::Colours::white.withAlpha(0.008f + 0.016f * random.nextFloat()));
            g.fillRect(area.getX(), y, area.getWidth(), 1.0f);
        }

        g.setColour(juce::Colours::black.withAlpha(0.8f));
        g.fillRect(area.getX(), area.getBottom() - 2.0f, area.getWidth(), 2.0f);
        g.setColour(juce::Colours::white.withAlpha(0.06f));
        g.fillRect(area.getX(), area.getBottom() - 3.0f, area.getWidth(), 1.0f);

        // The sigil, faint, behind the name.
        ui::drawSigil(g, { 118.0f, area.getCentreY() + 4.0f }, 34.0f, juce::Colour(0xffff2e93).withAlpha(0.09f));

        for (const float x : { 8.0f, area.getRight() - 8.0f })
            for (const float y : { area.getY() + 22.0f, area.getBottom() - 16.0f })
            {
                g.setGradientFill(juce::ColourGradient(juce::Colour(0xffd8d8de), x - 2.0f, y - 2.0f, juce::Colour(0xff3c3c44), x + 3.0f, y + 3.0f, true));
                g.fillEllipse(x - 4.0f, y - 4.0f, 8.0f, 8.0f);
                g.setColour(juce::Colour(0xff1a1a1e));
                g.drawLine(x - 2.6f, y - 1.5f, x + 2.6f, y + 1.5f, 1.2f);
            }
    }

    // A leopard band along the top edge (decoration only: never behind text or knobs).
    {
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(area.withHeight(8.0f).toNearestInt());
        ui::drawLeopard(g, area.withHeight(8.0f), ui::LeopardVariant::classic, theme, 23, 0.35f);
    }

    auto logo = area.withTrimmedTop(8.0f).removeFromLeft(222.0f).reduced(18.0f, 0.0f);
    g.setColour(juce::Colour(0xffff2e93));
    g.setFont(ui::font(25.0f, ui::Weight::bold, 0.02f));
    g.drawText(juce::CharPointer_UTF8(identity::pluginName), logo.withTrimmedBottom(18.0f), juce::Justification::bottomLeft);
    g.setColour(juce::Colour(0xff9a97a3));
    g.setFont(ui::font(11.0f, ui::Weight::medium, 0.14f));
    g.drawText(juce::String::fromUTF8("AMPS \xc2\xb7 PEDALS \xc2\xb7 SCENES"), logo.withTrimmedTop(logo.getHeight() - 22.0f),
               juce::Justification::topLeft);

    auto right = area.withTrimmedTop(8.0f).removeFromRight(112.0f).reduced(8.0f, 14.0f);
    g.setColour(fault ? theme.bad : juce::Colour(0xff9a97a3));
    g.setFont(ui::font(11.5f, ui::Weight::medium));
    g.drawFittedText(fault ? "Invalid audio\nwas silenced" : status, right.toNearestInt(), juce::Justification::centredRight, 2);

    // Separators between the groups.
    g.setColour(juce::Colours::white.withAlpha(0.08f));

    for (const int x : { 222, 342, 530, 744, 1050, 1162 })
        g.fillRect((float) x, area.getY() + 22.0f, 1.0f, area.getHeight() - 36.0f);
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
