#pragma once

#include "engine/Pedalboard.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <optional>

namespace dsg
{

class PluginProcessor;

/**
    The whole signal chain in one strip: IN, the pedals before the amp, AMP,
    CAB, the pedals after the cab, OUT.
    - Click a block to open its section below (Pre, Amp, Cab, Post).
    - Drag a pedal to reorder it or move it between zones; drop it on the bin
      to take it off the board.
    - "+" adds a pedal to that zone (up to maxPedalCopies of each).
*/
class ChainStrip final : public juce::Component,
                         public juce::DragAndDropContainer,
                         public juce::DragAndDropTarget
{
public:
    enum class Section
    {
        pre,
        amp,
        cab,
        post
    };

    explicit ChainStrip(PluginProcessor& processor);

    /** A block was clicked: the section, and the pedal when it was a pedal. */
    std::function<void(Section, std::optional<PedalUnit>)> onSelect;

    void setSelected(Section section);
    Section getSelected() const noexcept { return selected; }

    /** Message thread: picks up layout, on/off and slot changes. */
    void refresh();

    /** One line for the folded strip: the pedals that are on, the amp and cab slots ("Purr · Claw  >  Amp A  >  Cab A  >  Echo"). */
    juce::String summary() const;

    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;

    bool isInterestedInDragSource(const SourceDetails& details) override;
    void itemDragEnter(const SourceDetails& details) override;
    void itemDragMove(const SourceDetails& details) override;
    void itemDragExit(const SourceDetails& details) override;
    void itemDropped(const SourceDetails& details) override;
    void dragOperationEnded(const SourceDetails& details) override;

private:
    struct Item
    {
        enum class Kind
        {
            input,
            pedal,
            amp,
            cab,
            output,
            addPre,
            addPost
        };

        Kind kind;
        juce::Rectangle<float> bounds;
        PedalUnit pedal;
        PedalZone zone = PedalZone::pre;
    };

    std::vector<Item> layoutItems() const;
    const Item* itemAt(juce::Point<float> p) const;
    juce::Rectangle<float> binArea() const;
    std::pair<PedalZone, int> dropPosition(juce::Point<float> p, PedalUnit dragged) const;
    void showAddMenu(PedalZone zone, juce::Rectangle<float> near);
    juce::String slotText(bool amp) const;

    PluginProcessor& processor;
    Section selected = Section::amp;
    BoardLayout shownLayout;
    juce::uint32 shownState = 0;

    const Item* pressed = nullptr;
    std::vector<Item> pressedItems;
    std::optional<PedalUnit> pressedPedal;
    bool dragging = false;
    bool dropHover = false, binHover = false;
    juce::Point<float> dropAt;
};

} // namespace dsg
