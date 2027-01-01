#include "plugin/RigPage.h"

#include "plugin/Parameters.h"
#include "plugin/PluginProcessor.h"
#include "plugin/Rig.h"
#include "plugin/Platform.h"
#include "ui/AmpArt.h"
#include "ui/Fonts.h"
#include "ui/Painters.h"
#include "ui/PedalArt.h"
#include "ui/Theme.h"

namespace dsg
{

//==============================================================================
PedalShelf::PedalShelf(PluginProcessor& processorToUse, PedalZone zoneToShow)
    : processor(processorToUse), zone(zoneToShow)
{
    viewport.setViewedComponent(&row, false);
    viewport.setScrollBarsShown(false, true);
    addAndMakeVisible(viewport);
}

void PedalShelf::rebuild()
{
    shownLayout = processor.getRig().getBoardLayout();
    pedals.clear();

    for (auto t : shownLayout.zone(zone))
    {
        auto pedal = std::make_unique<PedalComponent>(processor, PedalUnit::fromIndex(t));
        pedal->onCaptureMenu = [this](PedalComponent& p) { showCaptureMenu(p); };
        pedal->onPedalMenu = [this](PedalComponent& p)
        {
            juce::PopupMenu menu;
            const auto unit = p.getUnit();
            const auto& info = unitInfo(unit);
            const auto copy = processor.getRig().getBoardLayout().freeCopy(unit.type);
            menu.addSectionHeader(info.displayName + "  (" + describe(unit.type).typeName + ")");
            menu.addItem(1, zone == PedalZone::pre ? "Move after the cab" : "Move before the amp");
            menu.addItem(4, copy ? "Duplicate (same settings, as " + unitInfo(*copy).displayName + ")"
                                 : "Duplicate (" + juce::String(maxPedalCopies) + " is the most of one pedal)",
                         copy.has_value());
            menu.addItem(2, "Remove from the pedalboard");

            if (unit.type == PedalType::capture)
                menu.addItem(3, "Capture...");
            else if (unit.type == PedalType::space)
                menu.addItem(3, "Room...");

            menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&p), [safe = juce::Component::SafePointer<PedalShelf>(this), unit,
                                                                                    pedalSafe = juce::Component::SafePointer<PedalComponent>(&p)](int r)
            {
                if (safe == nullptr || r == 0)
                    return;

                if (r == 3)
                {
                    if (pedalSafe != nullptr)
                        safe->showCaptureMenu(*pedalSafe);

                    return;
                }

                if (r == 4)
                {
                    safe->duplicate(unit);
                    return;
                }

                auto layout = safe->processor.getRig().getBoardLayout();

                if (r == 1)
                    layout.place(unit, safe->zone == PedalZone::pre ? PedalZone::post : PedalZone::pre, numPedalUnits);
                else
                    layout.remove(unit);

                safe->processor.getRig().setBoardLayout(layout);
            });
        };
        row.addAndMakeVisible(*pedal);
        pedals.push_back(std::move(pedal));
    }

    built = true;
    resized();
    repaint();
}

void PedalShelf::duplicate(PedalUnit source)
{
    auto& rig = processor.getRig();
    auto layout = rig.getBoardLayout();
    const auto copy = layout.freeCopy(source.type);
    const auto zoneOfSource = layout.zoneOf(source);

    if (! copy || ! zoneOfSource)
        return;

    // The same settings as the original, in this scene (the other scenes keep the copy's own values).
    const auto& from = unitInfo(source);
    const auto& to = unitInfo(*copy);
    const auto copyValue = [this](const juce::String& fromId, const juce::String& toId)
    {
        auto* in = processor.getParameters().getParameter(fromId);
        auto* out = processor.getParameters().getParameter(toId);

        if (in == nullptr || out == nullptr)
            return;

        out->beginChangeGesture();
        out->setValueNotifyingHost(in->getValue());
        out->endChangeGesture();
    };

    copyValue(from.onId, to.onId);

    for (int k = 0; k < from.parameterIds.size(); ++k)
        copyValue(from.parameterIds[k], to.parameterIds[k]);

    // The Copycat's capture and the Alley's room come along.
    if (source.type == PedalType::capture || source.type == PedalType::space)
    {
        const auto kind = source.type == PedalType::capture ? SlotKind::pedal : SlotKind::space;
        const auto status = processor.getEngine().getSlotStatus(kind, source.copy);

        if (status.file.existsAsFile())
            processor.getEngine().requestLoad(kind, copy->copy, status.file);
    }

    // Right after the original.
    const auto list = layout.zone(*zoneOfSource);
    const auto at = std::find(list.begin(), list.end(), (std::int8_t) source.index());
    layout.place(*copy, *zoneOfSource, (int) std::distance(list.begin(), at) + 1);
    rig.setBoardLayout(layout);
}

void PedalShelf::showCaptureMenu(PedalComponent& pedal)
{
    const bool space = pedal.getType() == PedalType::space;
    const auto kind = space ? SlotKind::space : SlotKind::pedal;
    const int copy = pedal.getUnit().copy;
    const auto status = processor.getEngine().getSlotStatus(kind, copy);
    const auto recovery = processor.getRig().getRecovery(kind, copy);
    const bool hasFile = status.state != Engine::SlotStatus::State::empty;

    juce::PopupMenu menu;
    menu.addSectionHeader(unitInfo(pedal.getUnit()).displayName
                          + (space ? ": the room your guitar plays in (a room IR)" : ": NAM capture of a pedal"));
    menu.addItem(1, space ? "Load a room IR (.wav)..." : "Load a capture file (.nam)...");
    menu.addItem(2, space ? "Find a space on TONE3000..." : "Find a pedal capture on TONE3000...");

    if (recovery.state == Rig::Recovery::State::needsReplacement)
        menu.addItem(3, "Find a replacement on TONE3000...");

    menu.addItem(4, space ? "Clear the room" : "Clear the capture", hasFile);

    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&pedal), [safe = juce::Component::SafePointer<PedalShelf>(this), recovery, kind, space, copy](int r)
    {
        if (safe == nullptr || r == 0)
            return;

        auto& engine = safe->processor.getEngine();

        if (r == 1)
        {
            safe->chooser = std::make_unique<juce::FileChooser>(space ? "Load a room impulse response" : "Load a NAM capture of a pedal", juce::File(),
                                                                platform::pickerPattern(space ? "*.wav;*.aif;*.aiff;*.flac" : "*.nam"));
            safe->chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                       [safe, kind, copy](const juce::FileChooser& picked)
            {
                const auto file = platform::pickedFile(picked);

                if (safe != nullptr && file.existsAsFile())
                    safe->processor.getRig().loadSlotFile(kind, copy, file);
            });
        }
        else if ((r == 2 || r == 3) && safe->onTone3000)
        {
            safe->onTone3000(kind, copy, r == 3 ? recovery.toneId : 0);
        }
        else if (r == 4)
        {
            engine.requestLoad(kind, copy, {});
        }

        safe->refresh();
    });
}

void PedalShelf::refresh()
{
    if (! built || ! (processor.getRig().getBoardLayout() == shownLayout))
        rebuild();

    for (auto& pedal : pedals)
        pedal->refresh();
}

void PedalShelf::showPedal(PedalUnit unit)
{
    for (auto& pedal : pedals)
        if (pedal->getUnit() == unit)
            viewport.setViewPosition(std::max(0, pedal->getX() - 20), 0);
}

void PedalShelf::resized()
{
    viewport.setBounds(getLocalBounds());
    const float height = (float) getHeight() - 70.0f; // the pedals stand inside the board's frame
    float x = 30.0f;

    for (auto& pedal : pedals)
    {
        const float width = PedalComponent::widthFor(pedal->getType(), height);
        pedal->setBounds(juce::Rectangle<float>(x, 26.0f, width, height).toNearestInt());
        x += width - height * 0.035f; // the shadow room of one pedal is the gap to the next
    }

    row.setSize(std::max((int) x + 40, viewport.getWidth()), getHeight() - 12);
}

void PedalShelf::paint(juce::Graphics& g)
{
    const auto& theme = ui::currentTheme();
    const auto area = getLocalBounds().toFloat();
    {
        juce::Path clip;
        clip.addRoundedRectangle(area, 12.0f);
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(clip);
        ui::drawStage(g, area, area.getBottom(), zone == PedalZone::pre ? 7u : 9u);
    }

    if (pedals.empty())
    {
        ui::drawSigil(g, area.getCentre().translated(0.0f, -60.0f), 70.0f, juce::Colour(0xffff2e93).withAlpha(0.18f));
        g.setColour(theme.dimText);
        g.setFont(ui::font(16.0f, ui::Weight::medium));
        g.drawText(zone == PedalZone::pre ? "No pedals before the amp. Use + in the chain above to add one."
                                          : "No pedals after the cab. Use + in the chain above to add one.",
                   area.withTrimmedTop(area.getHeight() / 2.0f + 40.0f).withHeight(24.0f), juce::Justification::centred);
    }
}

juce::Rectangle<float> PedalShelf::faceOf(const PedalComponent& pedal) const
{
    const auto b = pedal.getBounds().toFloat();
    return ui::pedalFace(b.withWidth(b.getWidth() / (1.0f + PedalComponent::shadowRight)).withHeight(b.getHeight() / (1.0f + PedalComponent::shadowBelow)));
}

void PedalShelf::BoardRow::paint(juce::Graphics& g)
{
    if (shelf.pedals.empty())
        return;

    const float right = shelf.faceOf(*shelf.pedals.back()).getRight() + 34.0f;
    ui::drawPedalboard(g, juce::Rectangle<float>(10.0f, 8.0f, right - 10.0f, (float) getHeight() - 24.0f));
}

//==============================================================================
namespace
{
bool drawerStartsOpen[2] { false, false }; // amp, cab: for the session

bool& drawerState(SlotKind kind)
{
    return drawerStartsOpen[kind == SlotKind::amp ? 0 : 1];
}

void drawStageIn(juce::Graphics& g, juce::Rectangle<float> area, float floorY, juce::uint32 seed)
{
    juce::Path clip;
    clip.addRoundedRectangle(area, 12.0f);
    juce::Graphics::ScopedSaveState state(g);
    g.reduceClipRegion(clip);
    ui::drawStage(g, area, floorY, seed);
}
} // namespace

void setSlotDrawerOpen(SlotKind kind, bool open)
{
    drawerState(kind) = open;
}

SlotDrawer::SlotDrawer(PluginProcessor& processorToUse, SlotKind slotKind, const char* slotParameterId, const juce::String& titleToShow)
    : list(processorToUse, slotKind, slotParameterId),
      processor(processorToUse),
      kind(slotKind),
      slotParameter(processorToUse.getParameters().getParameter(slotParameterId)),
      title(titleToShow)
{
    setTooltip("The four slots: load, TONE3000, clear, or drop a file on a row. Click to open or close.");
    addAndMakeVisible(list);
    setOpen(drawerState(kind), false);
}

SlotDrawer::~SlotDrawer()
{
    if (listening)
        juce::Desktop::getInstance().removeGlobalMouseListener(&outside);
}

bool SlotDrawer::isOpen() const
{
    return drawerState(kind);
}

juce::Rectangle<int> SlotDrawer::boundsFor(bool open) const
{
    const int height = getParentComponent() != nullptr ? getParentHeight() : getHeight();
    return { open ? 0 : -panelWidth, 0, panelWidth + handleWidth, height };
}

void SlotDrawer::place()
{
    juce::Desktop::getInstance().getAnimator().cancelAnimation(this, false);
    setBounds(boundsFor(isOpen()));
}

void SlotDrawer::setOpen(bool shouldBeOpen, bool animate)
{
    drawerState(kind) = shouldBeOpen;

    if (shouldBeOpen != listening)
    {
        // While open, a click on the stage beside it closes it.
        if (shouldBeOpen)
            juce::Desktop::getInstance().addGlobalMouseListener(&outside);
        else
            juce::Desktop::getInstance().removeGlobalMouseListener(&outside);

        listening = shouldBeOpen;
    }

    if (shouldBeOpen)
        list.refresh();

    if (animate && isShowing())
        juce::Desktop::getInstance().getAnimator().animateComponent(this, boundsFor(shouldBeOpen), 1.0f, 170, false, 1.0, 0.0);
    else
        place();

    repaint();
}

void SlotDrawer::Outside::mouseDown(const juce::MouseEvent& e)
{
    auto* parent = drawer.getParentComponent();

    if (parent == nullptr || ! drawer.isOpen() || e.eventComponent == &drawer || drawer.isParentOf(e.eventComponent))
        return;

    if (e.eventComponent == parent || parent->isParentOf(e.eventComponent))
        drawer.setOpen(false, true);
}

std::vector<int> SlotDrawer::slotStates() const
{
    // Per slot: 0 empty, 1 has a file, 2 busy, 3 a problem; plus 10 for the slot that plays.
    const int selected = slotParameter != nullptr ? juce::roundToInt(slotParameter->convertFrom0to1(slotParameter->getValue())) : 0;
    std::vector<int> states;

    for (int i = 0; i < Engine::numSlots; ++i)
    {
        const auto d = describeSlot(processor, kind, i);
        const int state = d.tone == SlotDescription::Tone::problem || d.detailIsProblem ? 3 : d.tone == SlotDescription::Tone::busy ? 2 : d.hasFile ? 1 : 0;
        states.push_back(state + (i == selected ? 10 : 0));
    }

    return states;
}

void SlotDrawer::refresh()
{
    if (isOpen())
        list.refresh();

    if (auto states = slotStates(); states != shownStates)
    {
        shownStates = std::move(states);
        repaint();
    }
}

juce::Rectangle<float> SlotDrawer::tab() const
{
    const float height = std::min(204.0f, (float) getHeight() - 40.0f);
    return { (float) panelWidth - 3.0f, ((float) getHeight() - height) * 0.5f, (float) handleWidth + 1.0f, height };
}

bool SlotDrawer::hitTest(int x, int y)
{
    return (x < panelWidth && getX() > -panelWidth) || tab().contains((float) x, (float) y); // closed: only the handle
}

void SlotDrawer::mouseDown(const juce::MouseEvent& e)
{
    if (tab().contains(e.position))
        setOpen(! isOpen(), true);
}

void SlotDrawer::resized()
{
    list.setBounds(juce::Rectangle<int>(0, 0, panelWidth, getHeight()).reduced(14, 0).withTrimmedTop(40).withTrimmedBottom(14));
}

void SlotDrawer::paint(juce::Graphics& g)
{
    const juce::Colour pink(0xffff2e93);
    const auto pull = tab();

    // The pull tab: dark anodised metal standing off the stage, rounded at its free end, lit from the top left.
    {
        juce::Path shape;
        shape.addRoundedRectangle(pull.getX(), pull.getY(), pull.getWidth(), pull.getHeight(), 9.0f, 9.0f, false, true, false, true);
        juce::DropShadow(juce::Colours::black.withAlpha(0.6f), 8, { 3, 5 }).drawForPath(g, shape);
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff34323a), pull.getX(), pull.getY(), juce::Colour(0xff131216), pull.getRight(), pull.getBottom(), false));
        g.fillPath(shape);
        juce::ColourGradient bevel(juce::Colours::white.withAlpha(0.22f), pull.getX(), pull.getY(), juce::Colours::black.withAlpha(0.5f), pull.getRight(), pull.getBottom(), false);
        bevel.addColour(0.4, juce::Colours::white.withAlpha(0.04f));
        g.setGradientFill(bevel);
        g.strokePath(shape, juce::PathStrokeType(1.4f), juce::AffineTransform::translation(-0.6f, 0.0f));
        g.setColour(juce::Colours::black.withAlpha(0.8f));
        g.strokePath(shape, juce::PathStrokeType(1.0f));
    }

    const float cx = pull.getCentreX() + 1.0f;

    // A chevron (the way it moves), grip grooves, the engraved name, then a light and a letter per slot.
    {
        const float s = 4.0f, y = pull.getY() + 16.0f, dir = isOpen() ? -1.0f : 1.0f;
        juce::Path chevron;
        chevron.startNewSubPath(cx - dir * s * 0.5f, y - s);
        chevron.lineTo(cx + dir * s * 0.5f, y);
        chevron.lineTo(cx - dir * s * 0.5f, y + s);
        g.setColour(pink);
        g.strokePath(chevron, juce::PathStrokeType(1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    for (int i = 0; i < 3; ++i)
    {
        const float y = pull.getY() + 30.0f + (float) i * 4.0f;
        g.setColour(juce::Colours::black.withAlpha(0.7f));
        g.fillRect(pull.getX() + 8.0f, y, pull.getWidth() - 15.0f, 1.2f);
        g.setColour(juce::Colours::white.withAlpha(0.12f));
        g.fillRect(pull.getX() + 8.0f, y + 1.2f, pull.getWidth() - 15.0f, 0.8f);
    }

    {
        juce::Graphics::ScopedSaveState state(g);
        const juce::Point<float> at { cx, pull.getY() + 76.0f };
        g.addTransform(juce::AffineTransform::rotation(-juce::MathConstants<float>::halfPi, at.x, at.y));
        g.setFont(ui::font(10.5f, ui::Weight::bold, 0.3f));
        const auto text = juce::Rectangle<float>(70.0f, 14.0f).withCentre(at);
        g.setColour(juce::Colours::black.withAlpha(0.8f)); // engraved: its shade, then the paint in it
        g.drawText("SLOTS", text.translated(0.0f, -1.0f), juce::Justification::centred);
        g.setColour(juce::Colour(0xffc9c5d0));
        g.drawText("SLOTS", text, juce::Justification::centred);
    }

    const auto states = slotStates();

    for (int i = 0; i < (int) states.size(); ++i)
    {
        const int state = states[(size_t) i] % 10;
        const bool selected = states[(size_t) i] >= 10;
        const float y = pull.getY() + pull.getHeight() - 84.0f + (float) i * 20.0f;
        const auto colour = state == 3 ? juce::Colour(0xffff5a5a) : state == 2 ? juce::Colour(0xffffc23d) : pink;
        ui::drawJewelLed(g, { pull.getX() + 10.0f, y }, 3.6f, selected || state >= 2, colour);
        g.setFont(ui::font(11.0f, ui::Weight::bold));
        g.setColour(selected ? juce::Colours::white : state == 0 ? juce::Colour(0xff6c6c74) : juce::Colour(0xffc9c5d0));
        g.drawText(params::slotNames[i], juce::Rectangle<float>(12.0f, 14.0f).withCentre({ pull.getX() + 22.0f, y }), juce::Justification::centred);
    }

    // The drawer itself: the slots' card.
    if (getX() > -panelWidth)
        ui::drawPanel(g, juce::Rectangle<float>(0.0f, 0.0f, (float) panelWidth, (float) getHeight()), title);
}

//==============================================================================
AmpSection::AmpSection(PluginProcessor& processorToUse)
    : head(processorToUse),
      drawer(processorToUse, SlotKind::amp, params::id::ampSlot, "Amp slots  (NAM captures)")
{
    drawer.list.onTone3000 = head.onTone3000 = [this](SlotKind k, int s, int t)
    {
        if (onTone3000)
            onTone3000(k, s, t);
    };

    addAndMakeVisible(head);
    addAndMakeVisible(drawer);
    refresh();
}

void AmpSection::refresh()
{
    drawer.refresh();
    head.refresh();
}

void AmpSection::paint(juce::Graphics& g)
{
    drawStageIn(g, getLocalBounds().toFloat(), (float) head.getBottom() - 30.0f, 3);
}

void AmpSection::resized()
{
    head.setBounds(getLocalBounds().withTrimmedTop(24).withTrimmedBottom(40)); // full width: the input cable runs off the stage's edge
    drawer.place();
}

//==============================================================================
CabSection::CabSection(PluginProcessor& processorToUse)
    : cabinet(processorToUse),
      drawer(processorToUse, SlotKind::cab, params::id::cabSlot, "Cab slots  (impulse responses)")
{
    drawer.list.onTone3000 = cabinet.onTone3000 = [this](SlotKind k, int s, int t)
    {
        if (onTone3000)
            onTone3000(k, s, t);
    };

    addAndMakeVisible(cabinet);
    addAndMakeVisible(drawer);
    refresh();
}

void CabSection::refresh()
{
    drawer.refresh();
    cabinet.refresh();
}

void CabSection::paint(juce::Graphics& g)
{
    drawStageIn(g, getLocalBounds().toFloat(), (float) getHeight() - 50.0f, 5);
}

void CabSection::resized()
{
    const auto area = getLocalBounds().withTrimmedTop(20).withTrimmedBottom(10).reduced(8, 0);

    // The control box needs this much; on a lower stage (a phone) the cab and its box shrink together.
    constexpr int lowest = 350;
    const float scale = std::min(1.0f, (float) area.getHeight() / (float) lowest);
    cabinet.setTransform(juce::AffineTransform::scale(scale).translated((float) area.getX(), (float) area.getY()));
    cabinet.setBounds(0, 0, juce::roundToInt((float) area.getWidth() / scale), juce::roundToInt((float) area.getHeight() / scale));
    drawer.place();
}

//==============================================================================
RigPage::RigPage(PluginProcessor& processorToUse)
    : chain(processorToUse),
      pre(processorToUse, PedalZone::pre),
      post(processorToUse, PedalZone::post),
      amp(processorToUse),
      cab(processorToUse)
{
    chain.onSelect = [this](ChainStrip::Section section, std::optional<PedalUnit> pedal) { show(section, pedal); };

    amp.onTone3000 = cab.onTone3000 = pre.onTone3000 = post.onTone3000 = [this](SlotKind k, int s, int t)
    {
        if (onTone3000)
            onTone3000(k, s, t);
    };

    addAndMakeVisible(chain);
    addAndMakeVisible(chainFold);
    addChildComponent(chainStrip);
    chainFold.onClick = [this] { setChainFolded(true); };
    chainStrip.onClick = [this] { setChainFolded(false); };
    addChildComponent(pre);
    addChildComponent(post);
    addChildComponent(amp);
    addChildComponent(cab);
    show(ChainStrip::Section::amp);
}

void RigPage::show(ChainStrip::Section section, std::optional<PedalUnit> pedal)
{
    chain.setSelected(section);
    pre.setVisible(section == ChainStrip::Section::pre);
    post.setVisible(section == ChainStrip::Section::post);
    amp.setVisible(section == ChainStrip::Section::amp);
    cab.setVisible(section == ChainStrip::Section::cab);
    refresh();

    if (pedal)
        (section == ChainStrip::Section::pre ? pre : post).showPedal(*pedal);
}

void RigPage::setChainFolded(bool folded)
{
    if (folded == chainFolded)
        return;

    chainFolded = folded;
    chain.setVisible(! folded);
    chainFold.setVisible(! folded);
    chainStrip.setVisible(folded);
    resized();
    refresh();

    if (onChainFolded)
        onChainFolded(folded);
}

void RigPage::refresh()
{
    chain.refresh();

    if (chainFolded)
        chainStrip.setSummary(chain.summary());

    if (pre.isVisible()) pre.refresh();
    if (post.isVisible()) post.refresh();
    if (amp.isVisible()) amp.refresh();
    if (cab.isVisible()) cab.refresh();
}

void RigPage::resized()
{
    auto area = getLocalBounds();

    if (chainFolded)
    {
        chainStrip.setBounds(area.removeFromTop(FoldedStrip::height));
        area.removeFromTop(8);
    }
    else
    {
        auto top = area.removeFromTop(84);
        chainFold.setBounds(top.removeFromRight(FoldKey::width).withSizeKeepingCentre(FoldKey::width, 30));
        top.removeFromRight(6);
        chain.setBounds(top);
        area.removeFromTop(12);
    }

    for (juce::Component* c : std::initializer_list<juce::Component*> { &pre, &post, &amp, &cab })
        c->setBounds(area);
}

} // namespace dsg
