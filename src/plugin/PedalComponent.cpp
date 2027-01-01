#include "plugin/PedalComponent.h"

#include "plugin/PluginProcessor.h"
#include "plugin/Rig.h"
#include "plugin/RigPanels.h"
#include "ui/LongPress.h"
#include "ui/Fonts.h"
#include "ui/Painters.h"
#include "ui/Theme.h"

namespace dsg
{

PedalComponent::PedalComponent(PluginProcessor& processorToUse, PedalUnit pedalUnit)
    : processor(processorToUse), unit(pedalUnit), type(pedalUnit.type), controls(ui::controlsFor(pedalUnit))
{
    setRepaintsOnMouseActivity(false);
    refresh();
}

ui::PedalLook PedalComponent::currentLook() const
{
    const auto& descriptor = describe(type);
    const auto& info = unitInfo(unit);
    std::vector<float> values;

    for (size_t k = 0; k < descriptor.parameters.size(); ++k)
    {
        const auto* value = processor.getParameters().getRawParameterValue(info.parameterIds[(int) k]);
        values.push_back(value != nullptr ? value->load() : descriptor.parameters[k].defaultValue);
    }

    const auto* on = processor.getParameters().getRawParameterValue(info.onId);
    auto look = ui::lookFor(unit, values.data(), on != nullptr && on->load() > 0.5f);

    // The looper's LED: lit while the loop records or plays.
    if (isLooper())
    {
        const auto state = processor.getLooperStatus().state;
        look.on = state == LooperStatus::State::recording || state == LooperStatus::State::playing || state == LooperStatus::State::overdubbing;
    }

    // What the mouse holds down sinks: the footswitch (it springs back; the LED shows on and off), a
    // push button, a display's step button.
    look.stompDown = held.part == Part::stomp;
    look.pressedButton = held.part == Part::button ? held.index : -1;
    look.pressedStep = held.part == Part::displayStep ? held.index : -1;
    return look;
}

void PedalComponent::refresh()
{
    std::vector<float> values;
    const auto& info = unitInfo(unit);

    for (const auto& id : info.parameterIds)
        if (const auto* value = processor.getParameters().getRawParameterValue(id))
            values.push_back(value->load());

    if (const auto* on = processor.getParameters().getRawParameterValue(info.onId))
        values.push_back(on->load());

    const auto screen = isLooper() ? looperScreen() : hasScreen() ? captureScreen() : Screen {};

    if (values != lastValues || ! (screen == lastScreen))
    {
        lastValues = values;
        lastScreen = screen;
        repaint();
    }
}

//==============================================================================
PedalComponent::Screen PedalComponent::captureScreen() const
{
    using State = Engine::SlotStatus::State;
    const auto kind = fileKind();
    const auto status = processor.getEngine().getSlotStatus(kind, unit.copy);
    const auto recovery = processor.getRig().getRecovery(kind, unit.copy);

    // The model's name from the file: "382641 EVH 5153S Red.nam" -> "EVH 5153S Red" (TONE3000 files start with the model id).
    const auto nameOf = [](const juce::File& file)
    {
        auto name = file.getFileNameWithoutExtension();
        const auto first = name.upToFirstOccurrenceOf(" ", false, false);

        if (first.containsOnly("0123456789") && first.isNotEmpty() && name.length() > first.length() + 1)
            name = name.fromFirstOccurrenceOf(" ", false, false);

        return name;
    };

    if (recovery.state == Rig::Recovery::State::downloading)
        return { "DOWNLOADING", nameOf(status.file), 1 };

    switch (status.state)
    {
        case State::loading: return { "LOADING", nameOf(status.pendingFile), 1 };
        case State::loaded: return { nameOf(status.file), status.error.isNotEmpty() ? status.error : status.detail, 0 };
        case State::missing: return { "MISSING", nameOf(status.file), 2 };
        case State::failed: return { "CAN'T LOAD", status.error, 2 };
        case State::empty: break;
    }

    return kind == SlotKind::space ? Screen { "NO ROOM", "Click here or drop a room IR", 3 } : Screen { "NO CAPTURE", "Click here or drop a .nam", 3 };
}

PedalComponent::Screen PedalComponent::looperScreen() const
{
    using State = LooperStatus::State;
    const auto status = processor.getLooperStatus();
    const auto time = [](double seconds)
    {
        const int tenths = (int) (seconds * 10.0);
        return juce::String(tenths / 600) + ":" + juce::String(tenths / 10 % 60).paddedLeft('0', 2) + "." + juce::String(tenths % 10);
    };
    const auto where = time(status.positionSeconds) + " / " + time(status.lengthSeconds) + (status.undone ? "  (undone)" : "");

    switch (status.state)
    {
        case State::recording: return { "REC " + time(status.lengthSeconds), "tap: play   2 taps: stop", 2 };
        case State::playing: return { "PLAY  " + where, "tap: dub   2 taps: stop   hold: undo", 0 };
        case State::overdubbing: return { "DUB  " + where, "tap: play   2 taps: stop   hold: undo", 1 };
        case State::stopped: return { "STOPPED  " + time(status.lengthSeconds), "tap: play   hold: clear", 3 };
        case State::empty: break;
    }

    return { "READY", "tap: record (up to " + juce::String((int) status.maxSeconds) + " s)", 3 };
}

void PedalComponent::looperButton(Hit hit, bool learn)
{
    // The footswitch (pressed now, released in mouseUp: double taps and holds work with the mouse too),
    // and the three buttons, in LooperCommand order.
    const auto command = hit.part == Part::stomp ? LooperCommand::press : (LooperCommand) (hit.index + 1);

    if (learn)
    {
        MidiTarget target;
        target.kind = hit.part == Part::stomp ? MidiTarget::Kind::looperRecord
                                              : (MidiTarget::Kind) ((int) MidiTarget::Kind::looperRecord + (int) command);
        showMidiLearnMenu(processor, target, this);
        return;
    }

    processor.looperCommand(command);

    if (hit.part == Part::stomp)
        looperFootswitchDown = true;
}

juce::Rectangle<float> PedalComponent::screenArea() const
{
    // Under the two knobs, above the icon.
    const auto face = ui::pedalFace(pedalArea());
    return { face.getX() + face.getWidth() * 0.12f, face.getY() + face.getHeight() * 0.355f, face.getWidth() * 0.76f, face.getHeight() * 0.13f };
}

void PedalComponent::paintScreen(juce::Graphics& g)
{
    const auto area = screenArea();
    const float corner = area.getHeight() * 0.12f;

    ui::drawGlassScreen(g, area, corner);

    const auto screen = lastScreen;
    const juce::Colour pink(0xffff4fa6), amber(0xffffc23d), red(0xffff5a5a);
    const auto colour = screen.tone == 1 ? amber : screen.tone == 2 ? red : pink;
    auto inner = area.reduced(area.getHeight() * 0.18f, area.getHeight() * 0.1f);
    const auto top = inner.removeFromTop(inner.getHeight() * 0.62f);

    // The name, glowing.
    const auto nameFont = ui::font(top.getHeight() * 0.74f, ui::Weight::bold, 0.04f);
    g.setFont(nameFont);

    for (const float spread : { 1.6f, 0.8f })
    {
        g.setColour(colour.withAlpha(screen.tone == 3 ? 0.06f : 0.16f));
        g.drawFittedText(screen.text, top.translated(spread, 0.0f).toNearestInt(), juce::Justification::centred, 1, 0.7f);
        g.drawFittedText(screen.text, top.translated(-spread, 0.0f).toNearestInt(), juce::Justification::centred, 1, 0.7f);
    }

    g.setColour(screen.tone == 3 ? colour.withAlpha(0.45f) : colour);
    g.drawFittedText(screen.text, top.toNearestInt(), juce::Justification::centred, 1, 0.7f);

    g.setColour(colour.withAlpha(0.55f));
    g.setFont(ui::font(inner.getHeight() * 0.72f, ui::Weight::medium));
    g.drawFittedText(screen.detail, inner.toNearestInt(), juce::Justification::centred, 1, 0.7f);

    // A pink edge while a file is dragged over.
    if (dropHover)
    {
        g.setColour(pink);
        g.drawRoundedRectangle(area.expanded(2.0f), corner + 2.0f, 2.0f);
    }
}

bool PedalComponent::isInterestedInFileDrag(const juce::StringArray& files)
{
    if (! hasScreen() || files.size() != 1)
        return false;

    return type == PedalType::capture ? files[0].endsWithIgnoreCase(".nam")
                                      : juce::File(files[0]).hasFileExtension("wav;aif;aiff;flac");
}

void PedalComponent::fileDragEnter(const juce::StringArray&, int, int)
{
    dropHover = true;
    repaint();
}

void PedalComponent::fileDragExit(const juce::StringArray&)
{
    dropHover = false;
    repaint();
}

void PedalComponent::filesDropped(const juce::StringArray& files, int, int)
{
    dropHover = false;
    processor.getRig().loadSlotFile(fileKind(), unit.copy, juce::File(files[0]));
    refresh();
    repaint();
}

juce::Rectangle<float> PedalComponent::pedalArea() const
{
    const auto b = getLocalBounds().toFloat();
    return b.withWidth(b.getWidth() / (1.0f + shadowRight)).withHeight(b.getHeight() / (1.0f + shadowBelow));
}

void PedalComponent::paint(juce::Graphics& g)
{
    ui::drawPedal(g, pedalArea(), currentLook());

    if (hasScreen())
        paintScreen(g);

    if (bubble.isNotEmpty())
    {
        const auto& theme = ui::currentTheme();
        const auto font = ui::font(14.0f, ui::Weight::semibold);
        const float w = juce::GlyphArrangement::getStringWidth(font, bubble) + 18.0f;
        auto box = juce::Rectangle<float>(w, 26.0f).withCentre(bubbleAt);
        box = box.constrainedWithin(getLocalBounds().toFloat().reduced(2.0f));
        g.setColour(juce::Colours::black.withAlpha(0.35f));
        g.fillRoundedRectangle(box.translated(0.0f, 2.0f), 8.0f);
        g.setColour(theme.name == "Dark" ? theme.raised.brighter(0.1f) : juce::Colours::white);
        g.fillRoundedRectangle(box, 8.0f);
        g.setColour(theme.accent);
        g.drawRoundedRectangle(box, 8.0f, 1.2f);
        g.setColour(theme.text);
        g.setFont(font);
        g.drawText(bubble, box, juce::Justification::centred);
    }
}

PedalComponent::Hit PedalComponent::findPart(juce::Point<float> p) const
{
    const auto parts = ui::pedalParts(pedalArea(), currentLook());

    for (size_t i = 0; i < parts.knobs.size(); ++i)
        if (p.getDistanceFrom(parts.knobs[i].centre) <= parts.knobs[i].radius / 0.735f)
            return { Part::knob, (int) i };

    for (size_t i = 0; i < parts.toggles.size(); ++i)
        if (p.getDistanceFrom(parts.toggles[i]) <= parts.toggleSize * 2.2f)
            return { Part::toggle, (int) i };

    for (size_t i = 0; i < parts.sliders.size(); ++i)
        if (parts.sliders[i].expanded(parts.sliders[i].getWidth(), 6.0f).contains(p))
            return { Part::slider, (int) i };

    for (size_t i = 0; i < parts.displays.size(); ++i)
    {
        const auto& display = parts.displays[i];

        if (p.getDistanceFrom(display.previous) <= parts.displayButtonRadius * 1.4f)
            return { Part::displayStep, (int) i * 2 };

        if (p.getDistanceFrom(display.next) <= parts.displayButtonRadius * 1.4f)
            return { Part::displayStep, (int) i * 2 + 1 };

        if (display.screen.expanded(2.0f).contains(p))
            return { Part::display, (int) i };
    }

    if (p.getDistanceFrom(parts.stomp) <= parts.stompRadius)
        return { Part::stomp, 0 };

    for (size_t i = 0; i < parts.buttons.size(); ++i)
        if (p.getDistanceFrom(parts.buttons[i]) <= parts.buttonRadius * 1.3f)
            return { Part::button, (int) i };

    if (! parts.treadle.isEmpty() && parts.treadle.contains(p))
        return { Part::treadle, 0 };

    return {};
}

juce::RangedAudioParameter* PedalComponent::parameterFor(Hit hit) const
{
    juce::String id;

    switch (hit.part)
    {
        case Part::knob: id = controls.knobs[(size_t) hit.index]; break;
        case Part::toggle: id = controls.toggles[(size_t) hit.index]; break;
        case Part::slider: id = controls.sliders[(size_t) hit.index]; break;
        case Part::stomp: id = controls.on; break;
        case Part::treadle: id = controls.treadle; break;
        case Part::display: id = controls.displays[(size_t) hit.index]; break;
        case Part::displayStep: id = controls.displays[(size_t) hit.index / 2]; break;
        case Part::button:
        case Part::none: break;
    }

    return id.isEmpty() ? nullptr : processor.getParameters().getParameter(id);
}

void PedalComponent::mouseMove(const juce::MouseEvent& e)
{
    const auto hit = findPart(e.position);
    const bool onScreen = hasScreen() && ! isLooper() && hit.part == Part::none && screenArea().expanded(3.0f).contains(e.position);
    setMouseCursor(onScreen ? juce::MouseCursor::PointingHandCursor
                   : hit.part == Part::none ? juce::MouseCursor::NormalCursor
                   : hit.part == Part::knob || hit.part == Part::slider || hit.part == Part::treadle ? juce::MouseCursor::UpDownResizeCursor
                                                                                                       : juce::MouseCursor::PointingHandCursor);
}

void PedalComponent::mouseDown(const juce::MouseEvent& e)
{
    const auto hit = findPart(e.position);
    auto* parameter = parameterFor(hit);
    setViewportIgnoreDragFlag(hit.part != Part::none); // by touch, dragging a knob does not scroll the board; the pedal itself does

    if (! e.mods.isPopupMenu() && (hit.part == Part::stomp || hit.part == Part::button || hit.part == Part::displayStep))
    {
        held = hit;
        repaint();
    }

    // The looper's footswitch and buttons are commands, not parameters.
    if (isLooper() && (hit.part == Part::stomp || hit.part == Part::button))
    {
        looperButton(hit, e.mods.isPopupMenu());

        if (looperFootswitchDown)
            ui::LongPress::ignoreThisPress(); // holding it is undo or clear, not a menu

        refresh();
        return;
    }

    if (hasScreen() && ! isLooper() && hit.part == Part::none && screenArea().expanded(3.0f).contains(e.position))
    {
        if (onCaptureMenu)
            onCaptureMenu(*this);

        return;
    }

    if (ui::LongPress::isPressing() && flipped != nullptr && flipped == parameter)
    {
        flipped->beginChangeGesture();
        flipped->setValueNotifyingHost(valueBeforeFlip);
        flipped->endChangeGesture();
        refresh();
    }

    flipped = nullptr;

    if (e.mods.isPopupMenu())
    {
        if (parameter != nullptr)
            showMidiLearnMenu(processor, { MidiTarget::Kind::parameter, 0, parameter->getParameterID() }, this);
        else if (onPedalMenu)
            onPedalMenu(*this);

        return;
    }

    if (parameter == nullptr)
        return;

    if (hit.part == Part::display)
    {
        showChoices(*parameter, ui::pedalParts(pedalArea(), currentLook()).displays[(size_t) hit.index].screen);
        return;
    }

    if (hit.part == Part::stomp || hit.part == Part::toggle || hit.part == Part::displayStep)
    {
        // A click: the switch flips, or the display steps to the previous or next choice (round the end).
        const int steps = std::max(2, parameter->getNumSteps());
        const int current = juce::roundToInt(parameter->getValue() * (float) (steps - 1));
        const int step = hit.part == Part::displayStep && hit.index % 2 == 0 ? steps - 1 : 1;
        const float next = (float) ((current + step) % steps) / (float) (steps - 1);
        flipped = parameter;
        valueBeforeFlip = parameter->getValue();
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost(next);
        parameter->endChangeGesture();
        refresh();
        return;
    }

    dragging = hit;
    dragStartValue = parameter->getValue();
    parameter->beginChangeGesture();
    bubble = parameter->getCurrentValueAsText();
    bubbleAt = e.position.translated(0.0f, -34.0f);
    repaint();
}

void PedalComponent::showChoices(juce::RangedAudioParameter& parameter, juce::Rectangle<float> screen)
{
    const int steps = std::max(2, parameter.getNumSteps());
    const int current = juce::roundToInt(parameter.getValue() * (float) (steps - 1));
    const auto names = parameter.getAllValueStrings();
    juce::PopupMenu menu;

    for (int i = 0; i < steps && i < names.size(); ++i)
        menu.addItem(i + 1, names[i], true, i == current);

    const auto id = parameter.getParameterID();
    const juce::Component::SafePointer<PedalComponent> safe(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this).withTargetScreenArea(localAreaToGlobal(screen.toNearestInt())),
                       [safe, id, steps](int chosen)
                       {
                           if (safe == nullptr || chosen <= 0)
                               return;

                           if (auto* p = safe->processor.getParameters().getParameter(id))
                           {
                               p->beginChangeGesture();
                               p->setValueNotifyingHost((float) (chosen - 1) / (float) (steps - 1));
                               p->endChangeGesture();
                           }

                           safe->refresh();
                       });
}

void PedalComponent::mouseDrag(const juce::MouseEvent& e)
{
    auto* parameter = parameterFor(dragging);

    if (parameter == nullptr || (dragging.part != Part::knob && dragging.part != Part::slider && dragging.part != Part::treadle))
        return;

    // Up raises the value (for the treadle: up = toe down). Shift for fine steps.
    const float travel = dragging.part == Part::treadle ? (float) getHeight() * 0.7f : 180.0f;
    const float fine = e.mods.isShiftDown() ? 0.15f : 1.0f;
    const float value = juce::jlimit(0.0f, 1.0f, dragStartValue - (float) e.getDistanceFromDragStartY() / travel * fine);

    parameter->setValueNotifyingHost(value);
    bubble = parameter->getCurrentValueAsText();
    bubbleAt = e.position.translated(0.0f, -34.0f);
    refresh();
    repaint();
}

void PedalComponent::mouseUp(const juce::MouseEvent&)
{
    if (looperFootswitchDown)
    {
        looperFootswitchDown = false;
        processor.looperCommand(LooperCommand::release);
    }

    if (auto* parameter = parameterFor(dragging);
        parameter != nullptr && (dragging.part == Part::knob || dragging.part == Part::slider || dragging.part == Part::treadle))
        parameter->endChangeGesture();

    dragging = {};
    held = {};
    bubble.clear();
    repaint();
}

void PedalComponent::mouseDoubleClick(const juce::MouseEvent& e)
{
    const auto hit = findPart(e.position);

    if (hit.part == Part::knob || hit.part == Part::slider || hit.part == Part::treadle)
    {
        if (auto* parameter = parameterFor(hit))
        {
            parameter->beginChangeGesture();
            parameter->setValueNotifyingHost(parameter->getDefaultValue());
            parameter->endChangeGesture();
            refresh();
        }
    }
}

} // namespace dsg
