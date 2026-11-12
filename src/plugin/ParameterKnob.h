#pragma once

#include "plugin/RigPanels.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <optional>

namespace dsg
{

class PluginProcessor;

/**
    A knob attached to a parameter: its name above, its value below (live
    while you turn it). Drag up or down, Shift for fine steps, double-click
    for the default, right-click for MIDI Learn.
*/
class ParameterKnob final : public juce::Component
{
public:
    ParameterKnob(PluginProcessor& processor, const juce::String& parameterId, const juce::String& name);
    ~ParameterKnob() override;

    void resized() override;
    void paint(juce::Graphics& g) override;
    void paintOverChildren(juce::Graphics& g) override;

    /** Smaller text for small knobs (header, settings). */
    void setCompact(bool shouldBeCompact);

    /** Fixed text colours, for knobs on a panel that keeps its colour in both themes (the amp's faceplate). */
    void setTextColours(juce::Colour nameColour, juce::Colour valueColour);

private:
    class FineSlider final : public juce::Slider
    {
    public:
        void mouseDown(const juce::MouseEvent& e) override
        {
            setMouseDragSensitivity(e.mods.isShiftDown() ? 1400 : 250);
            juce::Slider::mouseDown(e);
        }

        void mouseDrag(const juce::MouseEvent& e) override
        {
            setMouseDragSensitivity(e.mods.isShiftDown() ? 1400 : 250);
            juce::Slider::mouseDrag(e);
        }
    };

    void updateValueText();

    juce::RangedAudioParameter* parameter = nullptr;
    FineSlider slider;
    juce::String name, valueText;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    PopupMenuTrigger learnTrigger;
    bool compact = false;
    std::optional<juce::Colour> nameColour, valueColour;
};

} // namespace dsg
