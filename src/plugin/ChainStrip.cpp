#include "plugin/ChainStrip.h"

#include "plugin/Parameters.h"
#include "plugin/PluginProcessor.h"
#include "plugin/Rig.h"
#include "ui/AmpArt.h"
#include "ui/Fonts.h"
#include "ui/Painters.h"
#include "ui/PedalLooks.h"
#include "ui/Rendered.h"
#include "ui/Theme.h"

namespace dsg
{

namespace
{
constexpr float gap = 6.0f;
constexpr float blockWidth = 118.0f;
constexpr float endWidth = 40.0f;
constexpr float addWidth = 30.0f;

bool isOn(PluginProcessor& p, const juce::String& id)
{
    const auto* v = p.getParameters().getRawParameterValue(id);
    return v != nullptr && v->load() > 0.5f;
}
} // namespace

ChainStrip::ChainStrip(PluginProcessor& processorToUse)
    : processor(processorToUse)
{
    refresh();
}

void ChainStrip::setSelected(Section section)
{
    selected = section;
    repaint();
}

juce::String ChainStrip::summary() const
{
    const auto& layout = processor.getRig().getBoardLayout();
    const auto pedalsOn = [this, &layout](PedalZone zone)
    {
        juce::StringArray names;

        for (const auto index : layout.zone(zone))
            if (const auto info = unitInfo(PedalUnit::fromIndex(index)); isOn(processor, info.onId))
                names.add(info.displayName);

        return names.joinIntoString(juce::String::fromUTF8(" \xc2\xb7 "));
    };
    const auto slot = [this](const char* id, const char* name, const char* onId)
    {
        const int index = juce::roundToInt(processor.getParameters().getRawParameterValue(id)->load());
        return juce::String(name) + " " + juce::String::charToString((juce::juce_wchar) ('A' + juce::jlimit(0, 3, index)))
             + (isOn(processor, onId) ? "" : " (off)");
    };

    juce::StringArray parts;

    if (const auto pre = pedalsOn(PedalZone::pre); pre.isNotEmpty())
        parts.add(pre);

    parts.add(slot(params::id::ampSlot, "Amp", params::id::ampOn));
    parts.add(slot(params::id::cabSlot, "Cab", params::id::cabOn));

    if (const auto post = pedalsOn(PedalZone::post); post.isNotEmpty())
        parts.add(post);

    return parts.joinIntoString(juce::String::fromUTF8("  \xe2\x80\xba  "));
}

void ChainStrip::refresh()
{
    // A cheap fingerprint of what the strip shows: layout, switches, slots.
    juce::uint32 state = 0;

    for (int u = 0; u < numPedalUnits; ++u)
        state = state * 31u + (isOn(processor, unitInfo(PedalUnit::fromIndex(u)).onId) ? 1u : 0u);

    for (const auto* id : { params::id::ampSlot, params::id::cabSlot, params::id::cabOn, params::id::ampOn })
        state = state * 31u + (juce::uint32) juce::roundToInt(processor.getParameters().getRawParameterValue(id)->load() + 1.0f);

    const auto& layout = processor.getRig().getBoardLayout();

    if (! (layout == shownLayout) || state != shownState)
    {
        shownLayout = layout;
        shownState = state;
        repaint();
    }
}

juce::String ChainStrip::slotText(bool amp) const
{
    const auto kind = amp ? SlotKind::amp : SlotKind::cab;
    const int slot = juce::roundToInt(processor.getParameters().getRawParameterValue(amp ? params::id::ampSlot : params::id::cabSlot)->load());
    const auto status = processor.getEngine().getSlotStatus(kind, slot);
    auto name = status.state == Engine::SlotStatus::State::loaded ? status.file.getFileNameWithoutExtension() : juce::String("Empty");

    if (const auto entry = processor.getRig().getTone3000Library().find(status.file))
        name = entry->toneTitle;

    return params::slotNames[slot] + ": " + name;
}

std::vector<ChainStrip::Item> ChainStrip::layoutItems() const
{
    std::vector<Item> items;
    auto area = getLocalBounds().toFloat().reduced(10.0f, 10.0f);
    const auto pre = shownLayout.zone(PedalZone::pre);
    const auto post = shownLayout.zone(PedalZone::post);
    const int pedals = (int) pre.size() + (int) post.size();

    const float fixed = 2.0f * endWidth + 2.0f * blockWidth + 2.0f * addWidth + gap * (float) (pedals + 7) + 54.0f; // 54: bin room
    const float chip = juce::jlimit(30.0f, 64.0f, pedals > 0 ? (area.getWidth() - fixed) / (float) pedals : 64.0f);
    float x = area.getX();
    const auto add = [&](Item::Kind kind, float width, PedalUnit unit = {}, PedalZone zone = PedalZone::pre)
    {
        items.push_back({ kind, { x, area.getY(), width, area.getHeight() }, unit, zone });
        x += width + gap;
    };

    add(Item::Kind::input, endWidth);

    for (auto t : pre)
        add(Item::Kind::pedal, chip, PedalUnit::fromIndex(t), PedalZone::pre);

    add(Item::Kind::addPre, addWidth, {}, PedalZone::pre);
    add(Item::Kind::amp, blockWidth);
    add(Item::Kind::cab, blockWidth);

    for (auto t : post)
        add(Item::Kind::pedal, chip, PedalUnit::fromIndex(t), PedalZone::post);

    add(Item::Kind::addPost, addWidth, {}, PedalZone::post);
    add(Item::Kind::output, endWidth);
    return items;
}

juce::Rectangle<float> ChainStrip::binArea() const
{
    return getLocalBounds().toFloat().reduced(10.0f).removeFromRight(46.0f);
}

void ChainStrip::paint(juce::Graphics& g)
{
    // Like the header and the scene switches, the chain is hardware: dark in both themes.
    static const ui::Theme theme = ui::Theme::dark();
    const bool dark = true;
    const auto bounds = getLocalBounds().toFloat();

    // A dark brushed panel, bevelled, with a faint pink edge light.
    g.setColour(juce::Colours::black.withAlpha(0.45f));
    g.fillRoundedRectangle(bounds.translated(0.0f, 2.0f), 12.0f);
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff1e1d22), 0.0f, bounds.getY(), juce::Colour(0xff0c0b0e), 0.0f, bounds.getBottom(), false));
    g.fillRoundedRectangle(bounds, 12.0f);
    {
        juce::Path panel;
        panel.addRoundedRectangle(bounds, 12.0f);
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(panel);
        juce::Random random(53);

        for (float y = bounds.getY(); y < bounds.getBottom(); y += 2.0f)
        {
            g.setColour(juce::Colours::white.withAlpha(0.008f + 0.014f * random.nextFloat()));
            g.fillRect(bounds.getX(), y, bounds.getWidth(), 1.0f);
        }
    }

    g.setColour(juce::Colours::white.withAlpha(0.1f));
    g.drawLine(bounds.getX() + 12.0f, bounds.getY() + 1.0f, bounds.getRight() - 12.0f, bounds.getY() + 1.0f, 1.0f);
    g.setColour(juce::Colour(0xffff2e93).withAlpha(0.18f));
    g.drawRoundedRectangle(bounds.reduced(0.5f), 12.0f, 1.0f);

    const auto items = layoutItems();
    const float midY = items.front().bounds.getCentreY() - 6.0f; // the jacks' centre: the cable leaves and enters them

    // The cable running through the chain: black, with a highlight along it.
    const float x0 = items.front().bounds.getCentreX(), x1 = items.back().bounds.getCentreX();
    g.setColour(juce::Colours::black.withAlpha(0.6f));
    g.fillRoundedRectangle(x0, midY - 0.5f, x1 - x0, 5.5f, 2.5f);
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff34323a), 0.0f, midY - 2.5f, juce::Colour(0xff09080a), 0.0f, midY + 2.5f, false)); // round: lit on top
    g.fillRoundedRectangle(x0, midY - 2.5f, x1 - x0, 5.0f, 2.5f);
    g.setColour(juce::Colours::white.withAlpha(0.16f));
    g.fillRect(x0, midY - 1.6f, x1 - x0, 0.8f);

    for (const auto& item : items)
    {
        const auto r = item.bounds;

        switch (item.kind)
        {
            case Item::Kind::input:
            case Item::Kind::output:
            {
                // A jack socket (washer, hex nut, sleeve, bore), its label engraved under it.
                const auto c = r.getCentre().translated(0.0f, -6.0f);
                ui::drawJackSocket(g, c, 10.0f);
                g.setFont(ui::font(9.5f, ui::Weight::bold, 0.14f));
                g.setColour(juce::Colours::black.withAlpha(0.8f));
                g.drawText(item.kind == Item::Kind::input ? "IN" : "OUT", r.withTop(c.y + 11.0f).withHeight(14.0f), juce::Justification::centred);
                g.setColour(juce::Colour(0xff9a97a3));
                g.setFont(ui::font(9.5f, ui::Weight::bold, 0.14f));
                g.drawText(item.kind == Item::Kind::input ? "IN" : "OUT", r.withTop(c.y + 12.0f).withHeight(14.0f), juce::Justification::centred);
                break;
            }

            case Item::Kind::pedal:
            {
                // A tiny version of the pedal: its worn paint, a lit (or dark) LED, its icon and its name.
                const auto look = ui::lookFor(item.pedal, nullptr, isOn(processor, unitInfo(item.pedal).onId));
                const auto chip = r.reduced(0.0f, 3.0f);
                const auto& finish = look.finish;
                g.setColour(juce::Colours::black.withAlpha(0.45f));
                g.fillRoundedRectangle(chip.translated(1.5f, 3.0f), 6.0f);

                {
                    juce::Graphics::ScopedSaveState state(g);
                    juce::Path body;
                    body.addRoundedRectangle(chip, 6.0f);
                    g.reduceClipRegion(body);
                    g.setOpacity(1.0f); // images take the current colour's opacity (the shadow's)
                    const float scale = ui::pixelScale(g); // device pixels: sharp on Retina and at 200%
                    g.drawImage(ui::paintedSurface((int) std::ceil(chip.getWidth() * scale), (int) std::ceil(chip.getHeight() * scale), finish.paint, finish.wear,
                                                   finish.seed),
                                chip, juce::RectanglePlacement::stretchToFit);
                    g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(0.14f), chip.getX(), chip.getY(), juce::Colours::black.withAlpha(0.18f),
                                                           chip.getX(), chip.getBottom(), false));
                    g.fillRect(chip);
                }

                g.setColour(juce::Colours::black.withAlpha(0.5f));
                g.drawRoundedRectangle(chip.reduced(0.5f), 6.0f, 1.0f);
                g.setColour(juce::Colours::white.withAlpha(0.18f));
                g.drawLine(chip.getX() + 6.0f, chip.getY() + 1.0f, chip.getRight() - 6.0f, chip.getY() + 1.0f, 1.0f);

                ui::drawJewelLed(g, { chip.getCentreX(), chip.getY() + 9.0f }, 3.6f, look.on, juce::Colour(0xffff2e93));

                // The icon, when the chip is wide enough to read it.
                auto inner = chip.withTrimmedTop(16.0f).reduced(3.0f, 2.0f);
                auto nameArea = inner.removeFromBottom(chip.getWidth() < 46.0f ? 20.0f : 13.0f);

                if (chip.getWidth() >= 40.0f && inner.getHeight() > 12.0f)
                    ui::drawPedalIcon(g, inner.withSizeKeepingCentre(std::min(inner.getWidth(), inner.getHeight() * 1.2f), inner.getHeight()), look.icon,
                                      finish.ink.withAlpha(0.85f), finish.paint, finish.seed);

                g.setColour(finish.ink);
                g.setFont(ui::font(chip.getWidth() < 46.0f ? 8.0f : 9.0f, ui::Weight::bold, 0.06f));
                g.drawFittedText(look.name.toUpperCase(), nameArea.toNearestInt(), juce::Justification::centred, 2, 0.75f);
                break;
            }

            case Item::Kind::amp:
            case Item::Kind::cab:
            {
                const bool amp = item.kind == Item::Kind::amp;
                const bool isSelected = selected == (amp ? Section::amp : Section::cab);
                // A tiny amp head (tolex, glowing valves, a rose-gold faceplate with the slot) or a tiny cab (tolex, grille cloth).
                const auto block = r.reduced(0.0f, 2.0f);
                const bool off = ! isOn(processor, amp ? params::id::ampOn : params::id::cabOn);
                juce::ignoreUnused(dark);
                g.setColour(juce::Colours::black.withAlpha(0.5f));
                g.fillRoundedRectangle(block.translated(0.0f, 2.5f), 8.0f);

                {
                    juce::Graphics::ScopedSaveState state(g);
                    juce::Path body;
                    body.addRoundedRectangle(block, 8.0f);
                    g.reduceClipRegion(body);
                    g.setOpacity(1.0f);
                    const float scale = ui::pixelScale(g);
                    g.drawImage(ui::tolexSurface((int) std::ceil(block.getWidth() * scale), (int) std::ceil(block.getHeight() * scale), amp ? 5u : 21u), block,
                                juce::RectanglePlacement::stretchToFit);

                    if (amp)
                    {
                        const auto plate = block.withTrimmedTop(block.getHeight() * 0.56f).reduced(5.0f, 0.0f).withTrimmedBottom(5.0f);
                        ui::drawRoseGoldPlate(g, plate, 7u);
                        g.setColour(ui::plateInk());
                        g.setFont(ui::font(10.5f, ui::Weight::semibold));
                        g.drawFittedText(slotText(true), plate.reduced(6.0f, 0.0f).toNearestInt(), juce::Justification::centred, 1, 0.75f);

                        // Three valves glowing through the grille while the amp plays.
                        for (int v = 0; v < 3; ++v)
                        {
                            const juce::Point<float> valve { block.getX() + 14.0f + 9.0f * (float) v, block.getY() + block.getHeight() * 0.3f };
                            g.setColour(off ? juce::Colour(0xff3a2a26) : juce::Colour(0xffff8a3d).withAlpha(0.85f));
                            g.fillEllipse(valve.x - 2.5f, valve.y - 2.5f, 5.0f, 5.0f);

                            if (! off)
                            {
                                g.setColour(juce::Colour(0xffff8a3d).withAlpha(0.22f));
                                g.fillEllipse(valve.x - 6.0f, valve.y - 6.0f, 12.0f, 12.0f);
                            }
                        }
                    }
                    else
                    {
                        // Grille cloth: a fine weave over black.
                        const auto cloth = block.reduced(5.0f);
                        g.setColour(juce::Colour(0xff0a090c));
                        g.fillRoundedRectangle(cloth, 4.0f);

                        for (float x = cloth.getX(); x < cloth.getRight(); x += 3.0f)
                        {
                            g.setColour(juce::Colours::white.withAlpha(0.045f));
                            g.fillRect(x, cloth.getY(), 1.0f, cloth.getHeight());
                        }

                        for (float y = cloth.getY(); y < cloth.getBottom(); y += 3.0f)
                        {
                            g.setColour(juce::Colours::white.withAlpha(0.03f));
                            g.fillRect(cloth.getX(), y, cloth.getWidth(), 1.0f);
                        }
                    }
                }

                g.setColour(isSelected ? theme.accent : juce::Colours::black.withAlpha(0.6f));
                g.drawRoundedRectangle(block.reduced(0.75f), 8.0f, isSelected ? 2.0f : 1.0f);

                if (isSelected)
                {
                    g.setColour(theme.accent.withAlpha(0.18f));
                    g.drawRoundedRectangle(block.expanded(2.0f), 10.0f, 3.0f);
                }

                const auto titleArea = amp ? block.withHeight(block.getHeight() * 0.56f).withTrimmedLeft(38.0f) : block.withTrimmedBottom(block.getHeight() * 0.45f);
                g.setColour(off ? juce::Colour(0xff8a8a94) : juce::Colour(0xffff2e93));
                g.setFont(ui::font(amp ? 13.0f : 15.0f, ui::Weight::bold, 0.14f));
                g.drawText(amp ? (off ? "AMP OFF" : "AMP") : (off ? "CAB OFF" : "CAB"), titleArea, amp ? juce::Justification::centred : juce::Justification::centredBottom);

                if (! amp)
                {
                    g.setColour(juce::Colour(0xffd8d8de));
                    g.setFont(ui::font(11.0f, ui::Weight::medium));
                    g.drawFittedText(slotText(false), block.withTrimmedTop(block.getHeight() * 0.55f).reduced(8.0f, 0.0f).toNearestInt(),
                                     juce::Justification::centredTop, 1, 0.8f);
                }

                break;
            }

            case Item::Kind::addPre:
            case Item::Kind::addPost:
            {
                // A round rubber push button in a chrome bezel, a pink plus moulded into its cap.
                const auto centre = r.getCentre();
                ui::drawPushButton(g, centre, 13.0f);
                juce::Path plus;
                plus.addRoundedRectangle(centre.x - 5.0f, centre.y - 1.0f, 10.0f, 2.0f, 1.0f);
                plus.addRoundedRectangle(centre.x - 1.0f, centre.y - 5.0f, 2.0f, 10.0f, 1.0f);
                g.setColour(theme.accent.withAlpha(0.25f));
                g.strokePath(plus, juce::PathStrokeType(2.5f));
                g.setColour(theme.accentText);
                g.fillPath(plus);
                break;
            }
        }
    }

    // Selection of the pedal zones: a pink line under them.
    for (auto zone : { PedalZone::pre, PedalZone::post })
    {
        const bool isSelected = (zone == PedalZone::pre && selected == Section::pre) || (zone == PedalZone::post && selected == Section::post);
        juce::Rectangle<float> span;

        for (const auto& item : items)
            if ((item.kind == Item::Kind::pedal && item.zone == zone)
                || (item.kind == (zone == PedalZone::pre ? Item::Kind::addPre : Item::Kind::addPost)))
                span = span.isEmpty() ? item.bounds : span.getUnion(item.bounds);

        if (isSelected && ! span.isEmpty())
        {
            g.setColour(theme.accent);
            g.fillRoundedRectangle(span.getX(), bounds.getBottom() - 6.0f, span.getWidth(), 3.0f, 1.5f);
        }
    }

    if (dragging)
    {
        const auto bin = binArea();
        g.setColour(binHover ? theme.bad.withAlpha(0.25f) : theme.raised);
        g.fillRoundedRectangle(bin, 9.0f);
        g.setColour(binHover ? theme.bad : theme.dimText);
        g.setFont(ui::font(10.0f, ui::Weight::bold, 0.06f));
        g.drawFittedText("DROP TO REMOVE", bin.reduced(4.0f).toNearestInt(), juce::Justification::centred, 3);
    }

    if (dropHover && pressedPedal)
    {
        const auto [zone, index] = dropPosition(dropAt, *pressedPedal);
        juce::ignoreUnused(zone, index);
        g.setColour(theme.accent);
        g.fillRoundedRectangle(dropAt.x - 1.5f, bounds.getY() + 8.0f, 3.0f, bounds.getHeight() - 16.0f, 1.5f);
    }
}

const ChainStrip::Item* ChainStrip::itemAt(juce::Point<float> p) const
{
    for (const auto& item : pressedItems)
        if (item.bounds.contains(p))
            return &item;

    return nullptr;
}

void ChainStrip::mouseDown(const juce::MouseEvent& e)
{
    pressedItems = layoutItems();
    pressed = itemAt(e.position);
    pressedPedal.reset();

    if (pressed != nullptr && pressed->kind == Item::Kind::pedal)
        pressedPedal = pressed->pedal;
}

void ChainStrip::mouseDrag(const juce::MouseEvent& e)
{
    if (! pressedPedal || dragging || e.getDistanceFromDragStart() < 6)
        return;

    dragging = true;
    repaint();
    const auto chip = pressed->bounds.toNearestInt();
    auto image = createComponentSnapshot(chip, true, 1.0f);
    startDragging(juce::var(pressedPedal->index()), this, juce::ScaledImage(image), true);
}

void ChainStrip::mouseUp(const juce::MouseEvent& e)
{
    const bool wasDragging = dragging;
    dragging = false;
    binHover = dropHover = false;
    repaint();

    if (wasDragging || pressed == nullptr || ! pressed->bounds.contains(e.position))
        return;

    switch (pressed->kind)
    {
        case Item::Kind::pedal:
            if (onSelect)
                onSelect(pressed->zone == PedalZone::pre ? Section::pre : Section::post, pressed->pedal);
            break;
        case Item::Kind::amp:
            if (onSelect) onSelect(Section::amp, std::nullopt);
            break;
        case Item::Kind::cab:
            if (onSelect) onSelect(Section::cab, std::nullopt);
            break;
        case Item::Kind::addPre:
        case Item::Kind::addPost:
            showAddMenu(pressed->zone, pressed->bounds);
            break;
        case Item::Kind::input:
        case Item::Kind::output:
            break;
    }
}

void ChainStrip::showAddMenu(PedalZone zone, juce::Rectangle<float> near)
{
    const auto layout = processor.getRig().getBoardLayout();
    juce::PopupMenu menu;
    menu.addSectionHeader(zone == PedalZone::pre ? "Add before the amp" : "Add after the cab");
    bool any = false;

    // First the pedals not on the board yet; another copy of one already there goes in a submenu.
    juce::PopupMenu copies;

    for (const auto& d : pedalCatalog())
    {
        const auto copy = layout.freeCopy(d.type);

        if (! copy)
            continue;

        const auto label = unitInfo(*copy).displayName + "  (" + d.typeName + ")";

        if (layout.countOf(d.type) == 0)
            menu.addItem(copy->index() + 1, label);
        else
            copies.addItem(copy->index() + 1, label);

        any = true;
    }

    if (copies.getNumItems() > 0)
    {
        menu.addSeparator();
        menu.addSubMenu("Another copy of a pedal on the board", copies);
    }

    if (! any)
        menu.addItem(-1, "Every pedal is on the board " + juce::String(maxPedalCopies) + " times", false);

    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this).withTargetScreenArea(localAreaToGlobal(near.toNearestInt())),
                       [safe = juce::Component::SafePointer<ChainStrip>(this), zone](int result)
    {
        if (safe == nullptr || result <= 0)
            return;

        const auto type = PedalUnit::fromIndex(result - 1);
        auto updated = safe->processor.getRig().getBoardLayout();
        updated.place(type, zone, numPedalUnits);
        safe->processor.getRig().setBoardLayout(updated);
        safe->refresh();

        if (safe->onSelect)
            safe->onSelect(zone == PedalZone::pre ? Section::pre : Section::post, type);
    });
}

std::pair<PedalZone, int> ChainStrip::dropPosition(juce::Point<float> p, PedalUnit dragged) const
{
    const auto items = layoutItems();
    float ampX = 0.0f;

    for (const auto& item : items)
        if (item.kind == Item::Kind::amp)
            ampX = item.bounds.getX();

    const auto zone = p.x < ampX ? PedalZone::pre : PedalZone::post;
    int index = 0;

    for (const auto& item : items)
        if (item.kind == Item::Kind::pedal && item.zone == zone && item.pedal != dragged && item.bounds.getCentreX() < p.x)
            ++index;

    return { zone, index };
}

bool ChainStrip::isInterestedInDragSource(const SourceDetails& details)
{
    return details.description.isInt();
}

void ChainStrip::itemDragEnter(const SourceDetails& details)
{
    itemDragMove(details);
}

void ChainStrip::itemDragMove(const SourceDetails& details)
{
    dropAt = details.localPosition.toFloat();
    binHover = binArea().contains(dropAt);
    dropHover = ! binHover;
    pressedPedal = PedalUnit::fromIndex((int) details.description);
    dragging = true;
    repaint();
}

void ChainStrip::itemDragExit(const SourceDetails&)
{
    dropHover = binHover = false;
    repaint();
}

void ChainStrip::itemDropped(const SourceDetails& details)
{
    const auto type = PedalUnit::fromIndex((int) details.description);
    auto layout = processor.getRig().getBoardLayout();

    if (binArea().contains(details.localPosition.toFloat()))
    {
        layout.remove(type);
    }
    else
    {
        const auto [zone, index] = dropPosition(details.localPosition.toFloat(), type);
        layout.place(type, zone, index);
    }

    processor.getRig().setBoardLayout(layout);
    dragging = dropHover = binHover = false;
    refresh();
    repaint();
}

void ChainStrip::dragOperationEnded(const SourceDetails&)
{
    dragging = dropHover = binHover = false;
    repaint();
}

} // namespace dsg
