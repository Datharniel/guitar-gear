#include "plugin/RigPage.h"

#include "plugin/Parameters.h"
#include "plugin/PluginProcessor.h"
#include "plugin/Rig.h"
#include "ui/AmpArt.h"
#include "ui/Fonts.h"
#include "ui/Painters.h"
#include "ui/Theme.h"

namespace dsg
{

namespace
{
void drawCard(juce::Graphics& g, juce::Rectangle<float> area, const juce::String& title)
{
    ui::drawPanel(g, area, title);
}

void selectedSlotText(PluginProcessor& p, SlotKind kind, juce::String& name, juce::String& credit)
{
    const int slot = juce::roundToInt(p.getParameters().getRawParameterValue(kind == SlotKind::amp ? params::id::ampSlot : params::id::cabSlot)->load());
    const auto status = p.getEngine().getSlotStatus(kind, slot);
    credit.clear();

    if (status.state != Engine::SlotStatus::State::loaded)
    {
        name = "Slot " + params::slotNames[slot] + " is empty";
        return;
    }

    name = status.file.getFileNameWithoutExtension();

    if (const auto entry = p.getRig().getTone3000Library().find(status.file))
    {
        name = entry->toneTitle;
        credit = "TONE3000  |  by " + entry->creator + "  |  " + t3k::licenseLabel(entry->license);
    }
    else
    {
        credit = status.detail;
    }
}
} // namespace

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
                                                                space ? "*.wav;*.aif;*.aiff;*.flac" : "*.nam");
            safe->chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                       [safe, kind, copy](const juce::FileChooser& picked)
            {
                if (safe != nullptr && picked.getResult().existsAsFile())
                    safe->processor.getRig().loadSlotFile(kind, copy, picked.getResult());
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
/** The capture's or IR's name and credit, centred under the gear. */
void drawNameplate(juce::Graphics& g, juce::Rectangle<float> area, const juce::String& kind, const juce::String& name, const juce::String& credit)
{
    const auto& theme = ui::currentTheme();
    const bool dark = theme.name == "Dark";
    g.setColour(theme.accentText);
    g.setFont(ui::font(11.0f, ui::Weight::bold, 0.3f));
    g.drawText(kind, area.removeFromTop(16.0f), juce::Justification::centred);
    g.setColour(dark ? juce::Colours::white : theme.text);
    g.setFont(ui::font(20.0f, ui::Weight::semibold, 0.02f));
    g.drawText(name, area.removeFromTop(26.0f), juce::Justification::centred, true);
    g.setColour(theme.dimText);
    g.setFont(ui::font(12.0f));
    g.drawText(credit, area.removeFromTop(18.0f), juce::Justification::centred, true);
}
} // namespace

AmpSection::AmpSection(PluginProcessor& processorToUse)
    : processor(processorToUse),
      slots(processorToUse, SlotKind::amp, params::id::ampSlot),
      head(processorToUse)
{
    slots.onTone3000 = [this](SlotKind k, int s, int t)
    {
        if (onTone3000)
            onTone3000(k, s, t);
    };

    addAndMakeVisible(slots);
    addAndMakeVisible(head);
    refresh();
}

void AmpSection::refresh()
{
    slots.refresh();
    head.refresh();
    juce::String name, credit;
    selectedSlotText(processor, SlotKind::amp, name, credit);

    if (name != captureName || credit != captureCredit)
    {
        captureName = name;
        captureCredit = credit;
        repaint();
    }
}

juce::Rectangle<int> AmpSection::stage() const
{
    return getLocalBounds().withTrimmedLeft(420);
}

void AmpSection::paint(juce::Graphics& g)
{
    drawCard(g, getLocalBounds().withWidth(404).toFloat(), "Amp slots  (NAM captures)");

    const auto area = stage().toFloat();
    {
        juce::Path clip;
        clip.addRoundedRectangle(area, 12.0f);
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(clip);
        ui::drawStage(g, area, (float) head.getBottom() - 30.0f, 3);
    }

    drawNameplate(g, area.withTop((float) head.getBottom() + 4.0f).reduced(24.0f, 0.0f), "AMP", captureName, captureCredit);
}

void AmpSection::resized()
{
    slots.setBounds(getLocalBounds().withWidth(404).reduced(14, 0).withTrimmedTop(40).withTrimmedBottom(14));
    head.setBounds(stage().withTrimmedTop(24).withTrimmedBottom(76)); // full width: the input cable runs off the stage's edge
}

//==============================================================================
CabSection::CabSection(PluginProcessor& processorToUse)
    : processor(processorToUse),
      slots(processorToUse, SlotKind::cab, params::id::cabSlot),
      cabinet(processorToUse)
{
    slots.onTone3000 = [this](SlotKind k, int s, int t)
    {
        if (onTone3000)
            onTone3000(k, s, t);
    };

    addAndMakeVisible(slots);
    addAndMakeVisible(cabinet);
    refresh();
}

void CabSection::refresh()
{
    slots.refresh();
    cabinet.refresh();
    juce::String name, credit;
    selectedSlotText(processor, SlotKind::cab, name, credit);

    if (name != irName || credit != irCredit)
    {
        irName = name;
        irCredit = credit;
        repaint();
    }
}

juce::Rectangle<int> CabSection::stage() const
{
    return getLocalBounds().withTrimmedLeft(420);
}

void CabSection::paint(juce::Graphics& g)
{
    drawCard(g, getLocalBounds().withWidth(404).toFloat(), "Cab slots  (impulse responses)");

    const auto area = stage().toFloat();
    {
        juce::Path clip;
        clip.addRoundedRectangle(area, 12.0f);
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(clip);
        ui::drawStage(g, area, (float) cabinet.getBottom() - 40.0f, 5);
    }

    // The IR's name above the control box.
    const auto plate = cabinet.plateArea().translated((float) cabinet.getX(), (float) cabinet.getY());
    drawNameplate(g, plate.withY(area.getY() + 40.0f).withHeight(64.0f).expanded(30.0f, 0.0f), "CAB", irName, irCredit);
}

void CabSection::resized()
{
    slots.setBounds(getLocalBounds().withWidth(404).reduced(14, 0).withTrimmedTop(40).withTrimmedBottom(14));
    cabinet.setBounds(stage().withTrimmedTop(20).withTrimmedBottom(10).reduced(8, 0));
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

void RigPage::refresh()
{
    chain.refresh();

    if (pre.isVisible()) pre.refresh();
    if (post.isVisible()) post.refresh();
    if (amp.isVisible()) amp.refresh();
    if (cab.isVisible()) cab.refresh();
}

void RigPage::resized()
{
    auto area = getLocalBounds();
    chain.setBounds(area.removeFromTop(84));
    area.removeFromTop(12);

    for (juce::Component* c : std::initializer_list<juce::Component*> { &pre, &post, &amp, &cab })
        c->setBounds(area);
}

} // namespace dsg
