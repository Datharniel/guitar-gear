#include "plugin/PedalboardView.h"

#include "plugin/Parameters.h"
#include "plugin/PluginProcessor.h"
#include "plugin/ProvisionalStyle.h"
#include "plugin/Rig.h"

namespace dsg
{

namespace
{
using namespace provisional;

constexpr int headerHeight = 30;
constexpr int switchHeight = 26;
constexpr int cellWidth = 80;
constexpr int cellHeight = 96;
constexpr int maxRows = 2;
constexpr int cardHeight = headerHeight + switchHeight + maxRows * cellHeight + 4;
constexpr int scrollBarHeight = 10;
constexpr int cardGap = 8;
constexpr int zoneLabelHeight = 22;

/** A choice parameter as a labelled combo box. */
class ChoiceControl final : public juce::Component
{
public:
    ChoiceControl(PluginProcessor& processor, const PedalParameterSpec& spec)
    {
        label.setText(spec.name, juce::dontSendNotification);
        label.setJustificationType(juce::Justification::centred);
        label.setFont(uiFont(13.0f));
        label.setColour(juce::Label::textColourId, colours::dimText());

        for (int i = 0; i < (int) spec.choices.size(); ++i)
            box.addItem(spec.choices[(size_t) i], i + 1);

        // Items first, then the attachment, so it selects the current value.
        attachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(processor.getParameters(), spec.id, box);
        addAndMakeVisible(label);
        addAndMakeVisible(box);
    }

    void resized() override
    {
        auto area = getLocalBounds();
        label.setBounds(area.removeFromTop(16));
        box.setBounds(area.removeFromTop(26).reduced(2, 0));
    }

private:
    juce::Label label;
    juce::ComboBox box;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attachment;
};

/** A toggle parameter with its name above, laid out like a knob cell. */
class SwitchControl final : public juce::Component
{
public:
    SwitchControl(PluginProcessor& processor, const PedalParameterSpec& spec)
        : toggle(processor, spec.id, spec.name)
    {
        addAndMakeVisible(toggle);
    }

    void resized() override { toggle.setBounds(getLocalBounds().withTrimmedTop(16).removeFromTop(26)); }

private:
    Toggle toggle;
};

float rawValue(PluginProcessor& processor, const char* id)
{
    if (auto* value = processor.getParameters().getRawParameterValue(id))
        return value->load();

    return 0.0f;
}
} // namespace

//==============================================================================
PedalCard::PedalCard(PluginProcessor& processorToUse, PedalType pedalType)
    : processor(processorToUse),
      type(pedalType),
      onSwitch(processorToUse, describe(pedalType).onId, "On")
{
    addAndMakeVisible(onSwitch);

    for (const auto& spec : describe(type).parameters)
    {
        std::unique_ptr<juce::Component> control;

        switch (spec.kind)
        {
            case PedalParameterSpec::Kind::number: control = std::make_unique<Knob>(processor, spec.id, spec.name); break;
            case PedalParameterSpec::Kind::choice: control = std::make_unique<ChoiceControl>(processor, spec); break;
            case PedalParameterSpec::Kind::toggle: control = std::make_unique<SwitchControl>(processor, spec); break;
        }

        addAndMakeVisible(*control);
        controls.push_back(std::move(control));
    }

    refresh();
}

PedalCard::~PedalCard() = default;

int PedalCard::columns() const
{
    return std::max(1, ((int) controls.size() + maxRows - 1) / maxRows);
}

int PedalCard::preferredWidth() const
{
    return std::max(140, 16 + columns() * cellWidth);
}

void PedalCard::refresh()
{
    const bool on = rawValue(processor, describe(type).onId) > 0.5f;

    if (on != isOn)
    {
        isOn = on;
        repaint();
    }
}

void PedalCard::paint(juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat().reduced(1.0f);
    g.setColour(colours::raised());
    g.fillRoundedRectangle(area, 8.0f);
    g.setColour(isOn ? colours::accent() : colours::surface().brighter(0.3f));
    g.drawRoundedRectangle(area, 8.0f, isOn ? 2.0f : 1.0f);

    // Name bar (the drag handle) with the LED.
    auto header = getLocalBounds().removeFromTop(headerHeight).reduced(10, 2);
    const auto led = header.removeFromRight(12).withSizeKeepingCentre(10, 10).toFloat();
    g.setColour(isOn ? colours::accent() : colours::background());
    g.fillEllipse(led);
    g.setColour(colours::dimText().withAlpha(0.6f));
    g.drawEllipse(led, 1.0f);

    const auto& d = describe(type);
    g.setColour(colours::text());
    g.setFont(uiFont(14.0f, juce::Font::bold));
    g.drawText(d.displayName, header.removeFromTop(15), juce::Justification::centredLeft);
    g.setColour(colours::dimText());
    g.setFont(uiFont(11.0f));
    g.drawText(d.typeName, header, juce::Justification::centredLeft);
}

void PedalCard::resized()
{
    auto area = getLocalBounds().reduced(8, 0);
    area.removeFromTop(headerHeight);
    onSwitch.setBounds(area.removeFromTop(switchHeight).withWidth(80));

    const int cols = columns();

    for (size_t i = 0; i < controls.size(); ++i)
    {
        const int col = (int) i % cols;
        const int row = (int) i / cols;
        controls[i]->setBounds(area.getX() + col * cellWidth, area.getY() + row * cellHeight, knobWidth, knobHeight);
    }
}

void PedalCard::mouseDown(const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
        showMenu();
}

void PedalCard::mouseDrag(const juce::MouseEvent& e)
{
    // Only the name bar drags the pedal; the knobs keep their own drags.
    if (e.mouseDownPosition.y > headerHeight || e.getDistanceFromDragStart() < 6)
        return;

    if (auto* container = juce::DragAndDropContainer::findParentDragContainerFor(this))
        if (! container->isDragAndDropActive())
            container->startDragging(juce::var((int) type), this);
}

void PedalCard::showMenu()
{
    auto& rig = processor.getRig();
    const auto layout = rig.getBoardLayout();
    const auto zone = layout.zoneOf(type);
    const auto& d = describe(type);

    juce::PopupMenu menu;
    menu.addSectionHeader(juce::String(d.displayName) + " (" + d.typeName + ")");
    menu.addItem(1, "Move before the amp", zone != PedalZone::pre);
    menu.addItem(2, "Move after the cab", zone != PedalZone::post);
    menu.addItem(3, "Remove from the pedalboard");
    menu.addSeparator();
    menu.addItem(4, "MIDI for on/off...");

    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this),
                       [safe = juce::Component::SafePointer<PedalCard>(this)](int result)
    {
        if (safe == nullptr || result == 0)
            return;

        auto& p = safe->processor;
        auto newLayout = p.getRig().getBoardLayout();

        switch (result)
        {
            case 1: newLayout.place(safe->type, PedalZone::pre, numPedalTypes); break;
            case 2: newLayout.place(safe->type, PedalZone::post, 0); break;
            case 3: newLayout.remove(safe->type); break;
            case 4: showMidiLearnMenu(p, { MidiTarget::Kind::parameter, 0, describe(safe->type).onId }, safe.getComponent()); return;
            default: return;
        }

        p.getRig().setBoardLayout(newLayout); // rebuilds the page on the next refresh
    });
}

//==============================================================================
/** One zone: a label and a horizontally scrolling row of pedals that accepts dropped pedals. */
class PedalboardView::Zone final : public juce::Component,
                                   public juce::DragAndDropTarget
{
public:
    Zone(PluginProcessor& processorToUse, PedalZone zoneToShow, juce::String titleText)
        : processor(processorToUse), zone(zoneToShow), title(std::move(titleText))
    {
        viewport.setViewedComponent(&content, false);
        viewport.setScrollBarsShown(false, true);
        viewport.setScrollBarThickness(scrollBarHeight);
        addAndMakeVisible(viewport);
    }

    void build(std::span<const std::int8_t> pedals)
    {
        cards.clear();

        for (auto t : pedals)
        {
            auto card = std::make_unique<PedalCard>(processor, (PedalType) t);
            content.addAndMakeVisible(*card);
            cards.push_back(std::move(card));
        }

        layoutCards();
    }

    void refreshCards()
    {
        for (auto& card : cards)
            card->refresh();
    }

    void paint(juce::Graphics& g) override
    {
        g.setColour(colours::surface());
        g.fillRoundedRectangle(getLocalBounds().toFloat(), 8.0f);

        if (dropIndicator >= 0)
        {
            g.setColour(colours::accent());
            g.fillRect(dropIndicator - viewport.getViewPositionX() - 2, zoneLabelHeight, 4, cardHeight);
        }

        g.setColour(colours::accent());
        g.setFont(uiFont(14.0f, juce::Font::bold));
        g.drawText(title, getLocalBounds().reduced(12, 0).removeFromTop(zoneLabelHeight), juce::Justification::centredLeft);

        if (cards.empty())
        {
            g.setColour(colours::dimText());
            g.setFont(uiFont(13.0f));
            g.drawText("No pedals here. Drag one in, or use Add pedal.", getLocalBounds().withTrimmedTop(zoneLabelHeight),
                       juce::Justification::centred);
        }
    }

    void resized() override
    {
        viewport.setBounds(getLocalBounds().withTrimmedTop(zoneLabelHeight).reduced(6, 0).withHeight(cardHeight + scrollBarHeight));
        layoutCards();
    }

    bool isInterestedInDragSource(const SourceDetails& details) override { return details.description.isInt(); }

    void itemDragMove(const SourceDetails& details) override
    {
        dropIndicator = insertionX(insertionIndex(details));
        repaint();
    }

    void itemDragExit(const SourceDetails&) override
    {
        dropIndicator = -1;
        repaint();
    }

    void itemDropped(const SourceDetails& details) override
    {
        dropIndicator = -1;
        repaint();
        auto layout = processor.getRig().getBoardLayout();
        layout.place((PedalType) (int) details.description, zone, insertionIndex(details));
        processor.getRig().setBoardLayout(layout);
    }

private:
    void layoutCards()
    {
        int x = 0;

        for (auto& card : cards)
        {
            card->setBounds(x, 0, card->preferredWidth(), cardHeight);
            x += card->preferredWidth() + cardGap;
        }

        content.setSize(std::max(x, viewport.getWidth()), cardHeight);
    }

    /** Position in this zone's list (without the dragged pedal) for the mouse position. */
    int insertionIndex(const SourceDetails& details) const
    {
        const int x = details.localPosition.x - viewport.getX() + viewport.getViewPositionX();
        const auto dragged = (PedalType) (int) details.description;
        int index = 0;

        for (const auto& card : cards)
        {
            if (card->getType() == dragged)
                continue;

            if (card->getBounds().getCentreX() < x)
                ++index;
        }

        return index;
    }

    int insertionX(int index) const
    {
        int seen = 0;

        for (const auto& card : cards)
        {
            if (seen == index)
                return card->getX() + viewport.getX() - cardGap / 2;

            ++seen;
        }

        return cards.empty() ? viewport.getX() : cards.back()->getRight() + viewport.getX() + cardGap / 2;
    }

    PluginProcessor& processor;
    PedalZone zone;
    juce::String title;
    juce::Viewport viewport;
    juce::Component content;
    std::vector<std::unique_ptr<PedalCard>> cards;
    int dropIndicator = -1;
};

//==============================================================================
/** Drop a pedal here to take it off the board. Lights up while a pedal is dragged. */
class PedalboardView::RemoveTarget final : public juce::Component,
                                           public juce::DragAndDropTarget
{
public:
    explicit RemoveTarget(PluginProcessor& processorToUse) : processor(processorToUse) {}

    void setDragging(bool isDragging)
    {
        dragging = isDragging;
        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        const auto area = getLocalBounds().toFloat().reduced(1.0f);
        const auto colour = hovering ? colours::bad() : dragging ? colours::accent() : colours::dimText().withAlpha(0.5f);

        if (hovering)
        {
            g.setColour(colours::bad().withAlpha(0.2f));
            g.fillRoundedRectangle(area, 8.0f);
        }

        juce::Path outline;
        outline.addRoundedRectangle(area, 8.0f);
        juce::Path dashed;
        const float dashes[] { 6.0f, 4.0f };
        juce::PathStrokeType(1.5f).createDashedStroke(dashed, outline, dashes, 2);
        g.setColour(colour);
        g.fillPath(dashed);

        g.setFont(uiFont(13.0f, dragging ? juce::Font::bold : juce::Font::plain));
        g.drawText(hovering ? "Release to remove" : "Drag a pedal here to remove it", getLocalBounds(), juce::Justification::centred);
    }

    bool isInterestedInDragSource(const SourceDetails& details) override { return details.description.isInt(); }

    void itemDragEnter(const SourceDetails&) override
    {
        hovering = true;
        repaint();
    }

    void itemDragExit(const SourceDetails&) override
    {
        hovering = false;
        repaint();
    }

    void itemDropped(const SourceDetails& details) override
    {
        hovering = false;
        repaint();
        auto layout = processor.getRig().getBoardLayout();
        layout.remove((PedalType) (int) details.description);
        processor.getRig().setBoardLayout(layout);
    }

private:
    PluginProcessor& processor;
    bool dragging = false, hovering = false;
};

//==============================================================================
PedalboardView::PedalboardView(PluginProcessor& processorToUse)
    : processor(processorToUse),
      tempo(processorToUse, params::id::tempo, "Tempo"),
      followHost(processorToUse, params::id::tempoFollowsHost, "Follow host tempo")
{
    pre = std::make_unique<Zone>(processor, PedalZone::pre, "Before the amp (mono)");
    post = std::make_unique<Zone>(processor, PedalZone::post, "After the cab (stereo)");
    removeTarget = std::make_unique<RemoveTarget>(processor);

    tap.onClick = [this] { processor.tapTempo(); };
    tap.onPopup = [this] { showMidiLearnMenu(processor, { MidiTarget::Kind::tapTempo, 0, {} }, &tap); };
    addPedal.onClick = [this] { showAddMenu(); };
    hint.setFont(uiFont(12.5f));
    hint.setColour(juce::Label::textColourId, colours::dimText());

    for (juce::Component* c : std::initializer_list<juce::Component*> { &tempo, &followHost, &tap, &addPedal, &hint, pre.get(), post.get(), removeTarget.get() })
        addAndMakeVisible(c);

    refresh();
}

PedalboardView::~PedalboardView() = default;

void PedalboardView::dragOperationStarted(const juce::DragAndDropTarget::SourceDetails&)
{
    removeTarget->setDragging(true);
}

void PedalboardView::dragOperationEnded(const juce::DragAndDropTarget::SourceDetails&)
{
    removeTarget->setDragging(false);
}

void PedalboardView::rebuild()
{
    shownLayout = processor.getRig().getBoardLayout();
    pre->build(shownLayout.zone(PedalZone::pre));
    post->build(shownLayout.zone(PedalZone::post));
    addPedal.setEnabled(shownLayout.numPre + shownLayout.numPost < numPedalTypes);
    built = true;
}

void PedalboardView::refresh()
{
    if (! built || ! (processor.getRig().getBoardLayout() == shownLayout))
        rebuild();

    pre->refreshCards();
    post->refreshCards();

    const auto host = rawValue(processor, params::id::tempoFollowsHost) > 0.5f;
    const auto tempoNow = processor.getEffectiveTempo();
    const auto text = "Delays in sync follow " + juce::String(tempoNow, 1) + " BPM"
                    + (host && std::abs(tempoNow - rawValue(processor, params::id::tempo)) > 0.05 ? " (host)" : "")
                    + ". Drag a pedal by its name to move or remove it; right-click a pedal or Tap for more. Latency: "
                    + juce::String(processor.getLatencySamples()) + " samples.";

    if (hint.getText() != text)
        hint.setText(text, juce::dontSendNotification);
}

void PedalboardView::showAddMenu()
{
    const auto layout = processor.getRig().getBoardLayout();
    juce::PopupMenu menu;

    for (const auto& d : pedalCatalog())
        if (! layout.contains(d.type))
            menu.addItem((int) d.type + 1, juce::String(d.displayName) + " (" + d.typeName + ")");

    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&addPedal),
                       [safe = juce::Component::SafePointer<PedalboardView>(this)](int result)
    {
        if (safe == nullptr || result == 0)
            return;

        const auto type = (PedalType) (result - 1);
        auto newLayout = safe->processor.getRig().getBoardLayout();
        newLayout.place(type, describe(type).defaultZone, numPedalTypes);
        safe->processor.getRig().setBoardLayout(newLayout);
        safe->refresh();
    });
}

void PedalboardView::paint(juce::Graphics&)
{
}

void PedalboardView::resized()
{
    auto area = getLocalBounds();
    auto top = area.removeFromTop(knobHeight - 6);
    tempo.setBounds(top.removeFromLeft(knobWidth));
    top.removeFromLeft(10);
    auto buttons = top.removeFromLeft(170).withSizeKeepingCentre(170, 60);
    tap.setBounds(buttons.removeFromTop(28).withWidth(70));
    buttons.removeFromTop(6);
    followHost.setBounds(buttons.removeFromTop(26));
    addPedal.setBounds(top.removeFromRight(120).withSizeKeepingCentre(120, 28));
    top.removeFromRight(10);
    removeTarget->setBounds(top.removeFromRight(260).withSizeKeepingCentre(260, 54));
    hint.setBounds(top.reduced(10, 0));

    area.removeFromTop(4);
    const int zoneHeight = (area.getHeight() - 8) / 2;
    pre->setBounds(area.removeFromTop(zoneHeight));
    area.removeFromTop(8);
    post->setBounds(area.removeFromTop(zoneHeight));
}

} // namespace dsg
