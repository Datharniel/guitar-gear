#pragma once

#include "plugin/RigPanels.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

namespace dsg
{

class PluginProcessor;

/** A rotary knob with its name above and its value below, attached to a parameter. Right-click: MIDI. */
class Knob final : public juce::Component
{
public:
    Knob(PluginProcessor& processor, const char* parameterId, const juce::String& name);
    ~Knob() override;
    void resized() override;

private:
    juce::Slider slider;
    juce::Label label;
    juce::AudioProcessorValueTreeState::SliderAttachment attachment;
    PopupMenuTrigger learnTrigger;
};

/** A toggle attached to a bool parameter. Right-click: MIDI (without toggling). */
class Toggle final : public juce::Component
{
public:
    Toggle(PluginProcessor& processor, const char* parameterId, const juce::String& name);
    void resized() override { button.setBounds(getLocalBounds()); }

private:
    class Button final : public juce::ToggleButton
    {
    public:
        using juce::ToggleButton::ToggleButton;
        std::function<void()> onPopup;

        void mouseDown(const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu())
            {
                if (onPopup)
                    onPopup();
            }
            else
            {
                juce::ToggleButton::mouseDown(e);
            }
        }

        void mouseUp(const juce::MouseEvent& e) override
        {
            if (! e.mods.isPopupMenu())
                juce::ToggleButton::mouseUp(e);
        }
    };

    Button button;
    juce::AudioProcessorValueTreeState::ButtonAttachment attachment;
};

} // namespace dsg
