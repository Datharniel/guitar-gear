#pragma once

#include "plugin/ChainStrip.h"
#include "plugin/FoldBar.h"
#include "plugin/HardwareComponents.h"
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
    void showPedal(PedalUnit unit);
    void resized() override;
    void paint(juce::Graphics& g) override;

    /** The Copycat asks for a pedal capture on TONE3000 (kind, slot, tone to replace or 0). */
    std::function<void(SlotKind, int, int)> onTone3000;

private:
    void rebuild();
    void showCaptureMenu(PedalComponent& pedal);

    /** Puts the next free copy of the pedal's type right after it, with its settings (and file). */
    void duplicate(PedalUnit source);
    std::unique_ptr<juce::FileChooser> chooser;

    PluginProcessor& processor;
    PedalZone zone;
    /** The pedalboard under the pedals. */
    class BoardRow final : public juce::Component
    {
    public:
        explicit BoardRow(PedalShelf& owner) : shelf(owner) {}
        void paint(juce::Graphics& g) override;

    private:
        PedalShelf& shelf;
    };

    juce::Rectangle<float> faceOf(const PedalComponent& pedal) const;

    juce::Viewport viewport;
    BoardRow row { *this };
    std::vector<std::unique_ptr<PedalComponent>> pedals;
    BoardLayout shownLayout;
    bool built = false;
};

/**
    The slot list (A-D: file, status, Load, T3K, Clear, drop a file on a row) as a drawer at the left
    edge of the amp's or the cab's stage. Closed, only its handle shows: a pull tab with the four
    slots' lights (pink: the slot that plays; red: a missing or failed file; amber: loading). Click
    the tab to slide the drawer over the stage; click it again, or the stage, to close it. Open or
    closed is remembered per page for the session.
*/
class SlotDrawer final : public juce::Component,
                         public juce::SettableTooltipClient
{
public:
    SlotDrawer(PluginProcessor& processor, SlotKind kind, const char* slotParameterId, const juce::String& title);
    ~SlotDrawer() override;

    static constexpr int panelWidth = 404, handleWidth = 30;

    SlotList list;

    /** Puts the drawer where it belongs in its parent (call from the parent's resized). */
    void place();
    void setOpen(bool shouldBeOpen, bool animate);
    bool isOpen() const;
    void refresh();

    void paint(juce::Graphics& g) override;
    void resized() override;
    bool hitTest(int x, int y) override;
    void mouseDown(const juce::MouseEvent& e) override;

private:
    /** Closes the drawer when the stage beside it is clicked (listens to every click while the drawer is open). */
    struct Outside final : public juce::MouseListener
    {
        explicit Outside(SlotDrawer& d) : drawer(d) {}
        void mouseDown(const juce::MouseEvent& e) override;
        SlotDrawer& drawer;
    };

    juce::Rectangle<float> tab() const;
    juce::Rectangle<int> boundsFor(bool open) const;
    std::vector<int> slotStates() const;

    PluginProcessor& processor;
    SlotKind kind;
    juce::RangedAudioParameter* slotParameter = nullptr;
    juce::String title;
    Outside outside { *this };
    bool listening = false;
    std::vector<int> shownStates;
};

/** Whether the slot drawer of the amp's or the cab's page is open when its page is next built (this session; snapshots use it). */
void setSlotDrawerOpen(SlotKind kind, bool open);

/** The amp on its stage (knobs, the channel's screen, A-D channels, Normalise, Power), and its slots in a drawer. */
class AmpSection final : public juce::Component
{
public:
    explicit AmpSection(PluginProcessor& processor);

    std::function<void(SlotKind, int, int)> onTone3000;
    void refresh();
    void resized() override;
    void paint(juce::Graphics& g) override;

private:
    AmpHeadComponent head;
    SlotDrawer drawer;
};

/** The cab with its control box on its stage, and its slots in a drawer. */
class CabSection final : public juce::Component
{
public:
    explicit CabSection(PluginProcessor& processor);

    std::function<void(SlotKind, int, int)> onTone3000;
    void refresh();
    void resized() override;
    void paint(juce::Graphics& g) override;

private:
    CabComponent cabinet;
    SlotDrawer drawer;
};

/** The Rig page: the chain strip and the section in focus. */
class RigPage final : public juce::Component
{
public:
    explicit RigPage(PluginProcessor& processor);

    std::function<void(SlotKind, int, int)> onTone3000;

    /** The chain strip folded down to a thin strip (the section below gets its room); onChainFolded tells the editor. */
    void setChainFolded(bool folded);
    bool isChainFolded() const noexcept { return chainFolded; }
    std::function<void(bool)> onChainFolded;

    void refresh();
    void show(ChainStrip::Section section, std::optional<PedalUnit> pedal = std::nullopt);
    void resized() override;

private:
    ChainStrip chain;
    FoldedStrip chainStrip { "Chain" };
    FoldKey chainFold { "chain" };
    bool chainFolded = false;
    PedalShelf pre, post;
    AmpSection amp;
    CabSection cab;
};

} // namespace dsg
