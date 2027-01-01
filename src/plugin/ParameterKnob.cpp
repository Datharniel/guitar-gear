#include "plugin/ParameterKnob.h"

#include "plugin/PluginProcessor.h"
#include "ui/Fonts.h"
#include "ui/LookAndFeel.h"
#include "ui/Theme.h"

namespace dsg
{

ParameterKnob::ParameterKnob(PluginProcessor& processor, const juce::String& parameterId, const juce::String& nameToShow)
    : parameter(processor.getParameters().getParameter(parameterId)),
      name(nameToShow),
      learnTrigger([&processor, this, parameterId] { showMidiLearnMenu(processor, { MidiTarget::Kind::parameter, 0, parameterId }, this); })
{
    slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
    ui::letHardwareOverhang(slider); // the knob's shadow falls past it
    slider.addMouseListener(&learnTrigger, true);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(processor.getParameters(), parameterId, slider);

    if (parameter != nullptr)
        slider.setDoubleClickReturnValue(true, parameter->convertFrom0to1(parameter->getDefaultValue()));

    slider.onValueChange = [this] { updateValueText(); };
    slider.setViewportIgnoreDragFlag(true); // by touch: turning it does not scroll the page
    addAndMakeVisible(slider);
    updateValueText();
}

ParameterKnob::~ParameterKnob()
{
    slider.removeMouseListener(&learnTrigger);
}

void ParameterKnob::setCompact(bool shouldBeCompact)
{
    compact = shouldBeCompact;
    resized();
    repaint();
}

void ParameterKnob::setTextColours(juce::Colour newName, juce::Colour newValue)
{
    nameColour = newName;
    valueColour = newValue;
    repaint();
}

void ParameterKnob::updateValueText()
{
    const auto text = parameter != nullptr ? parameter->getCurrentValueAsText() : juce::String(slider.getValue(), 1);

    if (text != valueText)
    {
        valueText = text;
        repaint();
    }
}

void ParameterKnob::resized()
{
    auto area = getLocalBounds();
    area.removeFromTop(compact ? 16 : 22);
    area.removeFromBottom(compact ? 16 : 22);
    slider.setBounds(area);
}

void ParameterKnob::paint(juce::Graphics& g)
{
    const auto& theme = ui::currentTheme();
    auto area = getLocalBounds().toFloat();
    g.setColour(nameColour.value_or(theme.dimText));
    g.setFont(ui::font(compact ? 11.0f : 13.0f, ui::Weight::semibold, 0.12f));
    g.drawText(name.toUpperCase(), area.removeFromTop(compact ? 16.0f : 22.0f), juce::Justification::centred);
}

void ParameterKnob::paintOverChildren(juce::Graphics& g)
{
    // The value, printed over the knob's shadow so it stays readable.
    const auto& theme = ui::currentTheme();
    g.setColour(valueColour.value_or(theme.text));
    g.setFont(ui::font(compact ? 12.0f : 14.0f, ui::Weight::medium));
    g.drawText(valueText, getLocalBounds().toFloat().removeFromBottom(compact ? 16.0f : 22.0f), juce::Justification::centred);
}

} // namespace dsg
