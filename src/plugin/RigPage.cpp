#include "plugin/RigPage.h"

#include "plugin/Parameters.h"
#include "plugin/PluginProcessor.h"
#include "plugin/Rig.h"
#include "ui/Fonts.h"
#include "ui/Painters.h"
#include "ui/Theme.h"

namespace dsg
{

namespace
{
/** The panel the amp and cab controls sit on: dark metal with a pink pinstripe and a leopard trim. */
void drawFaceplate(juce::Graphics& g, juce::Rectangle<float> area, juce::uint32 seed)
{
    const auto& theme = ui::currentTheme();
    juce::Path panel;
    panel.addRoundedRectangle(area, 14.0f);
    juce::DropShadow(juce::Colours::black.withAlpha(0.6f), 24, { 0, 10 }).drawForPath(g, panel);

    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff2a2930), area.getX(), area.getY(), juce::Colour(0xff121115), area.getX(), area.getBottom(), false));
    g.fillPath(panel);

    // Brushed metal: faint horizontal lines.
    {
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(panel);
        juce::Random random((juce::int64) seed);

        for (float y = area.getY(); y < area.getBottom(); y += 2.0f)
        {
            g.setColour(juce::Colours::white.withAlpha(0.012f + 0.02f * random.nextFloat()));
            g.fillRect(area.getX(), y, area.getWidth(), 1.0f);
        }

        // Leopard trim along the top.
        ui::drawLeopard(g, area.withHeight(16.0f), ui::LeopardVariant::classic, theme, seed, 0.45f);
        g.setColour(juce::Colours::black.withAlpha(0.35f));
        g.fillRect(area.getX(), area.getY() + 16.0f, area.getWidth(), 2.0f);
    }

    g.setColour(juce::Colour(0xffff2e93).withAlpha(0.8f));
    g.drawRoundedRectangle(area.reduced(9.0f).withTrimmedTop(14.0f), 8.0f, 1.2f);
    g.setColour(juce::Colours::white.withAlpha(0.08f));
    g.drawRoundedRectangle(area.reduced(0.5f), 14.0f, 1.0f);
}

void drawCard(juce::Graphics& g, juce::Rectangle<float> area, const juce::String& title)
{
    const auto& theme = ui::currentTheme();
    g.setColour(theme.surface);
    g.fillRoundedRectangle(area, 12.0f);
    g.setColour(theme.accentText);
    g.setFont(ui::font(13.0f, ui::Weight::bold, 0.14f));
    g.drawText(title.toUpperCase(), area.reduced(16.0f, 12.0f).removeFromTop(18.0f), juce::Justification::centredLeft);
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
        auto pedal = std::make_unique<PedalComponent>(processor, (PedalType) t);
        pedal->onPedalMenu = [this](PedalComponent& p)
        {
            juce::PopupMenu menu;
            const auto type = p.getType();
            menu.addSectionHeader(juce::String(describe(type).displayName) + "  (" + describe(type).typeName + ")");
            menu.addItem(1, zone == PedalZone::pre ? "Move after the cab" : "Move before the amp");
            menu.addItem(2, "Remove from the pedalboard");
            menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&p), [safe = juce::Component::SafePointer<PedalShelf>(this), type](int r)
            {
                if (safe == nullptr || r == 0)
                    return;

                auto layout = safe->processor.getRig().getBoardLayout();

                if (r == 1)
                    layout.place(type, safe->zone == PedalZone::pre ? PedalZone::post : PedalZone::pre, numPedalTypes);
                else
                    layout.remove(type);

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

void PedalShelf::refresh()
{
    if (! built || ! (processor.getRig().getBoardLayout() == shownLayout))
        rebuild();

    for (auto& pedal : pedals)
        pedal->refresh();
}

void PedalShelf::showPedal(PedalType type)
{
    for (auto& pedal : pedals)
        if (pedal->getType() == type)
            viewport.setViewPosition(std::max(0, pedal->getX() - 20), 0);
}

void PedalShelf::resized()
{
    viewport.setBounds(getLocalBounds());
    const float height = (float) getHeight() - 22.0f;
    float x = 20.0f;

    for (auto& pedal : pedals)
    {
        const float width = PedalComponent::widthFor(pedal->getType(), height);
        pedal->setBounds(juce::Rectangle<float>(x, 6.0f, width, height).toNearestInt());
        x += width - height * 0.035f; // the shadow room of one pedal is the gap to the next
    }

    row.setSize(std::max((int) x + 6, viewport.getWidth()), getHeight() - 12);
}

void PedalShelf::paint(juce::Graphics& g)
{
    const auto& theme = ui::currentTheme();
    const auto area = getLocalBounds().toFloat();
    g.setGradientFill(juce::ColourGradient(theme.floor.brighter(theme.name == "Dark" ? 0.06f : 0.0f), 0.0f, area.getY(), theme.floor.darker(0.08f), 0.0f,
                                           area.getBottom(), false));
    g.fillRoundedRectangle(area, 12.0f);

    if (pedals.empty())
    {
        g.setColour(theme.dimText);
        g.setFont(ui::font(16.0f, ui::Weight::medium));
        g.drawText(zone == PedalZone::pre ? "No pedals before the amp. Use + in the chain above to add one."
                                          : "No pedals after the cab. Use + in the chain above to add one.",
                   area, juce::Justification::centred);
    }
}

//==============================================================================
AmpSection::AmpSection(PluginProcessor& processorToUse)
    : processor(processorToUse),
      slots(processorToUse, SlotKind::amp, params::id::ampSlot),
      gain(processorToUse, params::id::ampGain, "Gain"),
      bass(processorToUse, params::id::ampBass, "Bass"),
      middle(processorToUse, params::id::ampMiddle, "Middle"),
      treble(processorToUse, params::id::ampTreble, "Treble"),
      level(processorToUse, params::id::ampLevel, "Level"),
      normaliseAttachment(processorToUse.getParameters(), params::id::ampNormalise, normalise)
{
    slots.onTone3000 = [this](SlotKind k, int s, int t)
    {
        if (onTone3000)
            onTone3000(k, s, t);
    };

    normalise.setColour(juce::ToggleButton::textColourId, juce::Colour(0xffe8e8ee));

    for (auto* knob : { &gain, &bass, &middle, &treble, &level })
        knob->setTextColours(juce::Colour(0xffb9b9c2), juce::Colours::white); // the faceplate is dark in both themes

    for (juce::Component* c : std::initializer_list<juce::Component*> { &slots, &gain, &bass, &middle, &treble, &level, &normalise })
        addAndMakeVisible(c);

    refresh();
}

void AmpSection::refresh()
{
    slots.refresh();
    juce::String name, credit;
    selectedSlotText(processor, SlotKind::amp, name, credit);

    if (name != captureName || credit != captureCredit)
    {
        captureName = name;
        captureCredit = credit;
        repaint();
    }
}

juce::Rectangle<int> AmpSection::faceplate() const
{
    return getLocalBounds().withTrimmedLeft(420);
}

void AmpSection::paint(juce::Graphics& g)
{
    drawCard(g, getLocalBounds().withWidth(404).toFloat(), "Amp slots  (NAM captures)");

    const auto plate = faceplate().toFloat();
    drawFaceplate(g, plate, 7);

    auto text = plate.reduced(34.0f, 0.0f).withTrimmedTop(38.0f).withHeight(56.0f);
    g.setColour(juce::Colour(0xffff2e93));
    g.setFont(ui::font(12.0f, ui::Weight::bold, 0.2f));
    g.drawText("AMP", text.removeFromTop(16.0f), juce::Justification::centredLeft);
    g.setColour(juce::Colours::white);
    g.setFont(ui::font(22.0f, ui::Weight::semibold));
    g.drawText(captureName, text.removeFromTop(26.0f), juce::Justification::centredLeft, true);
    g.setColour(juce::Colour(0xffb9b9c2));
    g.setFont(ui::font(12.5f));
    g.drawText(captureCredit, text, juce::Justification::centredLeft, true);
}

void AmpSection::resized()
{
    slots.setBounds(getLocalBounds().withWidth(404).reduced(14, 0).withTrimmedTop(40).withTrimmedBottom(14));

    auto plate = faceplate().reduced(30, 0).withTrimmedTop(110).withTrimmedBottom(24);
    auto knobs = plate.removeFromTop(std::min(plate.getHeight() - 50, 190));
    const int w = knobs.getWidth() / 5;

    for (auto* knob : { &gain, &bass, &middle, &treble, &level })
        knob->setBounds(knobs.removeFromLeft(w).reduced(4, 0));

    normalise.setBounds(plate.removeFromTop(40).withSizeKeepingCentre(220, 28));
}

//==============================================================================
CabSection::CabSection(PluginProcessor& processorToUse)
    : processor(processorToUse),
      slots(processorToUse, SlotKind::cab, params::id::cabSlot),
      highPass(processorToUse, params::id::cabHighPass, "High-Pass"),
      lowPass(processorToUse, params::id::cabLowPass, "Low-Pass"),
      level(processorToUse, params::id::cabLevel, "Level"),
      cabOnAttachment(processorToUse.getParameters(), params::id::cabOn, cabOn)
{
    slots.onTone3000 = [this](SlotKind k, int s, int t)
    {
        if (onTone3000)
            onTone3000(k, s, t);
    };

    cabOn.setColour(juce::ToggleButton::textColourId, juce::Colour(0xffe8e8ee));

    for (auto* knob : { &highPass, &lowPass, &level })
        knob->setTextColours(juce::Colour(0xffb9b9c2), juce::Colours::white);

    for (juce::Component* c : std::initializer_list<juce::Component*> { &slots, &highPass, &lowPass, &level, &cabOn })
        addAndMakeVisible(c);

    refresh();
}

void CabSection::refresh()
{
    slots.refresh();
    juce::String name, credit;
    selectedSlotText(processor, SlotKind::cab, name, credit);

    if (name != irName || credit != irCredit)
    {
        irName = name;
        irCredit = credit;
        repaint();
    }
}

juce::Rectangle<int> CabSection::faceplate() const
{
    return getLocalBounds().withTrimmedLeft(420);
}

void CabSection::paint(juce::Graphics& g)
{
    drawCard(g, getLocalBounds().withWidth(404).toFloat(), "Cab slots  (impulse responses)");

    const auto plate = faceplate().toFloat();
    drawFaceplate(g, plate, 11);

    // Grille cloth: a fine woven band under the nameplate.
    auto grille = plate.reduced(24.0f, 0.0f).withTrimmedTop(104.0f).withHeight(plate.getHeight() * 0.22f);
    {
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(grille.toNearestInt());
        g.setColour(juce::Colour(0xff0e0d11));
        g.fillRect(grille);

        for (float x = grille.getX() - grille.getHeight(); x < grille.getRight(); x += 4.0f)
        {
            g.setColour(juce::Colour(0xff3a3540).withAlpha(0.7f));
            g.drawLine(x, grille.getBottom(), x + grille.getHeight(), grille.getY(), 1.0f);
            g.setColour(juce::Colour(0xff26222a).withAlpha(0.7f));
            g.drawLine(x, grille.getY(), x + grille.getHeight(), grille.getBottom(), 1.0f);
        }
    }

    auto text = plate.reduced(34.0f, 0.0f).withTrimmedTop(38.0f).withHeight(56.0f);
    g.setColour(juce::Colour(0xffff2e93));
    g.setFont(ui::font(12.0f, ui::Weight::bold, 0.2f));
    g.drawText("CAB", text.removeFromTop(16.0f), juce::Justification::centredLeft);
    g.setColour(juce::Colours::white);
    g.setFont(ui::font(22.0f, ui::Weight::semibold));
    g.drawText(irName, text.removeFromTop(26.0f), juce::Justification::centredLeft, true);
    g.setColour(juce::Colour(0xffb9b9c2));
    g.setFont(ui::font(12.5f));
    g.drawText(irCredit, text, juce::Justification::centredLeft, true);
}

void CabSection::resized()
{
    slots.setBounds(getLocalBounds().withWidth(404).reduced(14, 0).withTrimmedTop(40).withTrimmedBottom(14));

    auto plate = faceplate().reduced(30, 0);
    plate.removeFromTop(104 + (int) ((float) getHeight() * 0.22f) + 16);
    plate.removeFromBottom(20);
    auto knobs = plate.removeFromTop(std::min(plate.getHeight() - 46, 170));
    const int w = std::min(170, knobs.getWidth() / 3);
    knobs = knobs.withSizeKeepingCentre(w * 3, knobs.getHeight());

    for (auto* knob : { &highPass, &lowPass, &level })
        knob->setBounds(knobs.removeFromLeft(w).reduced(4, 0));

    cabOn.setBounds(plate.removeFromTop(40).withSizeKeepingCentre(160, 28));
}

//==============================================================================
RigPage::RigPage(PluginProcessor& processorToUse)
    : chain(processorToUse),
      pre(processorToUse, PedalZone::pre),
      post(processorToUse, PedalZone::post),
      amp(processorToUse),
      cab(processorToUse)
{
    chain.onSelect = [this](ChainStrip::Section section, std::optional<PedalType> pedal) { show(section, pedal); };

    amp.onTone3000 = cab.onTone3000 = [this](SlotKind k, int s, int t)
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

void RigPage::show(ChainStrip::Section section, std::optional<PedalType> pedal)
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
