#include "plugin/PedalComponent.h"

#include "plugin/PluginProcessor.h"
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

    if (values != lastValues)
    {
        lastValues = values;
        repaint();
    }
}

juce::Rectangle<float> PedalComponent::pedalArea() const
{
    const auto b = getLocalBounds().toFloat();
    return b.withWidth(b.getWidth() / (1.0f + shadowRight)).withHeight(b.getHeight() / (1.0f + shadowBelow));
}

void PedalComponent::paint(juce::Graphics& g)
{
    ui::drawPedal(g, pedalArea(), currentLook());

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
    setMouseCursor(hit.part == Part::none ? juce::MouseCursor::NormalCursor
                   : hit.part == Part::knob || hit.part == Part::slider || hit.part == Part::treadle ? juce::MouseCursor::UpDownResizeCursor
                                                                                                       : juce::MouseCursor::PointingHandCursor);
}

void PedalComponent::mouseDown(const juce::MouseEvent& e)
{
    const auto hit = findPart(e.position);
    auto* parameter = parameterFor(hit);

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
