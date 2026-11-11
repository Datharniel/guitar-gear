#pragma once

#include "plugin/ChainStrip.h"
#include "plugin/ParameterKnob.h"
#include "plugin/PedalComponent.h"
#include "plugin/RigWidgets.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace dsg
{

class PluginProcessor;

/** The pedals of one zone at full size, in a row that scrolls sideways. */
class PedalShelf final : public juce::Component
{
public:
    PedalShelf(PluginProcessor& processor, PedalZone zone);

    void refresh();
    void showPedal(PedalType type);
    void resized() override;
    void paint(juce::Graphics& g) override;

private:
    void rebuild();

    PluginProcessor& processor;
    PedalZone zone;
    juce::Viewport viewport;
    juce::Component row;
    std::vector<std::unique_ptr<PedalComponent>> pedals;
    BoardLayout shownLayout;
    bool built = false;
};

/** The amp: its four slots, and a faceplate with the big knobs. */
class AmpSection final : public juce::Component
{
public:
    explicit AmpSection(PluginProcessor& processor);

    std::function<void(SlotKind, int, int)> onTone3000;
    void refresh();
    void resized() override;
    void paint(juce::Graphics& g) override;

private:
    juce::Rectangle<int> faceplate() const;

    PluginProcessor& processor;
    SlotList slots;
    ParameterKnob gain, bass, middle, treble, level;
    juce::ToggleButton normalise { "Normalise volume" };
    juce::AudioProcessorValueTreeState::ButtonAttachment normaliseAttachment;
    juce::String captureName, captureCredit;
};

/** The cab: its four slots, the filters and the level. */
class CabSection final : public juce::Component
{
public:
    explicit CabSection(PluginProcessor& processor);

    std::function<void(SlotKind, int, int)> onTone3000;
    void refresh();
    void resized() override;
    void paint(juce::Graphics& g) override;

private:
    juce::Rectangle<int> faceplate() const;

    PluginProcessor& processor;
    SlotList slots;
    ParameterKnob highPass, lowPass, level;
    juce::ToggleButton cabOn { "Cab on" };
    juce::AudioProcessorValueTreeState::ButtonAttachment cabOnAttachment;
    juce::String irName, irCredit;
};

/** The Rig page: the chain strip and the section in focus. */
class RigPage final : public juce::Component
{
public:
    explicit RigPage(PluginProcessor& processor);

    std::function<void(SlotKind, int, int)> onTone3000;

    void refresh();
    void show(ChainStrip::Section section, std::optional<PedalType> pedal = std::nullopt);
    void resized() override;

private:
    ChainStrip chain;
    PedalShelf pre, post;
    AmpSection amp;
    CabSection cab;
};

} // namespace dsg
