#include "plugin/PedalComponent.h"

#include "plugin/PluginProcessor.h"
#include "plugin/Rig.h"
#include "plugin/RigPanels.h"
#include "ui/Fonts.h"
#include "ui/Theme.h"

namespace dsg
{

PedalComponent::PedalComponent(PluginProcessor& processorToUse, PedalType pedalType)
    : processor(processorToUse), type(pedalType), controls(ui::controlsFor(pedalType))
{
    setRepaintsOnMouseActivity(false);
    refresh();
}

ui::PedalLook PedalComponent::currentLook() const
{
    const auto& descriptor = describe(type);
    std::vector<float> values;

    for (const auto& spec : descriptor.parameters)
    {
        const auto* value = processor.getParameters().getRawParameterValue(spec.id);
        values.push_back(value != nullptr ? value->load() : spec.defaultValue);
    }

    const auto* on = processor.getParameters().getRawParameterValue(descriptor.onId);
    return ui::lookFor(type, values.data(), on != nullptr && on->load() > 0.5f);
}

void PedalComponent::refresh()
{
    std::vector<float> values;
    const auto& descriptor = describe(type);

    for (const auto& spec : descriptor.parameters)
        if (const auto* value = processor.getParameters().getRawParameterValue(spec.id))
            values.push_back(value->load());

    if (const auto* on = processor.getParameters().getRawParameterValue(descriptor.onId))
        values.push_back(on->load());

    const auto screen = hasScreen() ? captureScreen() : Screen {};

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
    const auto status = processor.getEngine().getSlotStatus(kind, 0);
    const auto recovery = processor.getRig().getRecovery(kind, 0);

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

    // A bezel set into the enclosure, and the glass.
    g.setColour(juce::Colours::black.withAlpha(0.55f));
    g.fillRoundedRectangle(area.expanded(3.0f).translated(0.0f, 1.0f), corner + 3.0f);
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff3a3540), area.getX(), area.getY() - 3.0f, juce::Colour(0xff121014), area.getX(),
                                           area.getBottom() + 3.0f, false));
    g.fillRoundedRectangle(area.expanded(2.0f), corner + 2.0f);
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff0a0709), area.getX(), area.getY(), juce::Colour(0xff160d13), area.getX(), area.getBottom(), false));
    g.fillRoundedRectangle(area, corner);

    // Faint pixel rows, like an LCD.
    g.setColour(juce::Colours::white.withAlpha(0.025f));

    for (float y = area.getY() + 2.0f; y < area.getBottom() - 1.0f; y += 2.0f)
        g.fillRect(area.getX() + 2.0f, y, area.getWidth() - 4.0f, 0.6f);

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

    // The glass catches the light; a pink edge while a file is dragged over.
    g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(0.07f), area.getX(), area.getY(), juce::Colours::white.withAlpha(0.0f),
                                           area.getX(), area.getCentreY(), false));
    g.fillRoundedRectangle(area.withHeight(area.getHeight() * 0.5f), corner);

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
    processor.getEngine().requestLoad(fileKind(), 0, juce::File(files[0]));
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

    if (p.getDistanceFrom(parts.stomp) <= parts.stompRadius)
        return { Part::stomp, 0 };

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
        case Part::none: break;
    }

    return id.isEmpty() ? nullptr : processor.getParameters().getParameter(id);
}

void PedalComponent::mouseMove(const juce::MouseEvent& e)
{
    const auto hit = findPart(e.position);
    const bool onScreen = hasScreen() && hit.part == Part::none && screenArea().expanded(3.0f).contains(e.position);
    setMouseCursor(onScreen ? juce::MouseCursor::PointingHandCursor
                   : hit.part == Part::none ? juce::MouseCursor::NormalCursor
                   : hit.part == Part::knob || hit.part == Part::slider || hit.part == Part::treadle ? juce::MouseCursor::UpDownResizeCursor
                                                                                                       : juce::MouseCursor::PointingHandCursor);
}

void PedalComponent::mouseDown(const juce::MouseEvent& e)
{
    const auto hit = findPart(e.position);
    auto* parameter = parameterFor(hit);

    if (hasScreen() && hit.part == Part::none && screenArea().expanded(3.0f).contains(e.position))
    {
        if (onCaptureMenu)
            onCaptureMenu(*this);

        return;
    }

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

    if (hit.part == Part::stomp || hit.part == Part::toggle)
    {
        // A click: the switch flips, or the toggle goes to the next choice.
        const int steps = std::max(2, parameter->getNumSteps());
        const int current = juce::roundToInt(parameter->getValue() * (float) (steps - 1));
        const float next = (float) ((current + 1) % steps) / (float) (steps - 1);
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

void PedalComponent::mouseDrag(const juce::MouseEvent& e)
{
    auto* parameter = parameterFor(dragging);

    if (parameter == nullptr || dragging.part == Part::stomp || dragging.part == Part::toggle)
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
    if (auto* parameter = parameterFor(dragging); parameter != nullptr && dragging.part != Part::stomp && dragging.part != Part::toggle)
        parameter->endChangeGesture();

    dragging = {};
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
