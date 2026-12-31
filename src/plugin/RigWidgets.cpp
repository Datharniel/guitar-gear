#include "plugin/RigWidgets.h"
#include "ui/LookAndFeel.h"
#include "ui/Fonts.h"
#include "ui/PedalArt.h"
#include "ui/Painters.h"

#include "plugin/RigPanels.h"

#include "plugin/Parameters.h"
#include "plugin/PluginProcessor.h"
#include "plugin/ProvisionalStyle.h"
#include "plugin/Rig.h"
#include "plugin/Platform.h"

namespace dsg
{

namespace
{
using namespace provisional;

constexpr int refreshRateHz = 30;

juce::Font monoFont(float height)
{
    return juce::Font(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), height, juce::Font::plain));
}

float gainToDb(float gain)
{
    return juce::Decibels::gainToDecibels(gain, -100.0f);
}

} // namespace

//==============================================================================
LevelMeter::LevelMeter(juce::String labelText)
    : label(std::move(labelText))
{
}

void LevelMeter::pushPeak(float linearPeak)
{
    const float peakDb = gainToDb(linearPeak);

    // Instant attack, about 20 dB per second release at 30 Hz.
    displayedDb = juce::jmax(peakDb, displayedDb - 0.7f);

    if (peakDb >= heldDb)
    {
        heldDb = peakDb;
        holdFrames = refreshRateHz; // hold the peak marker for one second
    }
    else if (--holdFrames <= 0)
    {
        heldDb = displayedDb;
    }

    repaint();
}

void LevelMeter::paint(juce::Graphics& g)
{
    constexpr float minDb = -60.0f;
    auto area = getLocalBounds().toFloat();

    g.setColour(colours::dimText());
    g.setFont(uiFont(13.0f));
    g.drawText(label, area.removeFromLeft(32.0f), juce::Justification::centredLeft);

    const auto valueText = displayedDb <= minDb ? juce::String("-inf") : juce::String(displayedDb, 1);
    g.drawText(valueText + " dB", area.removeFromRight(64.0f), juce::Justification::centredRight);

    auto bar = area.reduced(4.0f, 5.0f);
    g.setColour(colours::raised());
    g.fillRoundedRectangle(bar, 3.0f);

    const auto proportion = [](float db) { return juce::jlimit(0.0f, 1.0f, (db - minDb) / -minDb); };
    const auto colour = displayedDb > -1.0f ? colours::bad() : displayedDb > -12.0f ? colours::warning() : colours::good();

    g.setColour(colour);
    g.fillRoundedRectangle(bar.withWidth(bar.getWidth() * proportion(displayedDb)), 3.0f);

    if (heldDb > minDb)
    {
        g.setColour(colours::text());
        const float x = bar.getX() + bar.getWidth() * proportion(heldDb);
        g.fillRect(juce::Rectangle<float>(x - 1.0f, bar.getY(), 2.0f, bar.getHeight()));
    }
}

//==============================================================================
void MidiMonitorView::add(const MidiEvent& event, bool programNumbersStartAtOne)
{
    lines.push_front({ juce::Time::getCurrentTime().formatted("%H:%M:%S"), event.describe(programNumbersStartAtOne) });
    lastMessageAt = juce::Time::getMillisecondCounter();

    while (lines.size() > maxLines)
        lines.pop_back();

    repaint();
}

void MidiMonitorView::clear()
{
    lines.clear();
    repaint();
}

void MidiMonitorView::setDroppedCount(std::uint32_t count)
{
    if (count != dropped)
    {
        dropped = count;
        repaint();
    }
}

void MidiMonitorView::tick()
{
    const bool lit = ! lines.empty() && juce::Time::getMillisecondCounter() - lastMessageAt < 250;

    if (lit != ledShown)
        repaint();
}

void MidiMonitorView::paint(juce::Graphics& g)
{
    // A hardware screen (the same in both themes): glowing pink lines on black glass, newest at the top.
    const juce::Colour pink(0xffff4fa6), dim(0xffb05a85), amber(0xffffc23d);
    const auto area = getLocalBounds().toFloat().reduced(3.0f);
    ui::drawGlassScreen(g, area, 8.0f);
    auto content = area.reduced(14.0f, 10.0f);

    auto header = content.removeFromTop(18.0f);
    g.setFont(ui::font(11.0f, ui::Weight::bold, 0.22f));
    ui::drawScreenText(g, "MIDI MONITOR", header, juce::Justification::centredLeft, dim, false);

    // A small activity LED: lit for a moment after each message.
    const bool recent = ! lines.empty() && juce::Time::getMillisecondCounter() - lastMessageAt < 250;
    ledShown = recent;
    ui::drawJewelLed(g, { header.getRight() - 6.0f, header.getCentreY() }, 4.5f, recent, pink);
    content.removeFromTop(6.0f);

    if (lines.empty())
    {
        g.setFont(ui::font(14.0f, ui::Weight::semibold, 0.08f));
        ui::drawScreenText(g, "WAITING FOR MIDI", content.withTrimmedBottom(content.getHeight() * 0.5f - 6.0f), juce::Justification::centredBottom,
                           pink.withAlpha(0.55f));
        g.setFont(ui::font(12.0f, ui::Weight::medium));
        ui::drawScreenText(g, "Press a footswitch or move a controller", content.withTrimmedTop(content.getHeight() * 0.5f + 6.0f),
                           juce::Justification::centredTop, dim.withAlpha(0.8f), false);
        return;
    }

    const auto mono = monoFont(12.5f);
    g.setFont(mono);
    constexpr float lineHeight = 17.0f;
    constexpr float columnWidth = 300.0f;
    const int rowsPerColumn = juce::jmax(1, (int) (content.getHeight() / lineHeight));
    int row = 0;

    // Newest first, filling columns left to right; older lines fade.
    for (const auto& line : lines)
    {
        const int column = row / rowsPerColumn;
        const float y = content.getY() + (float) (row % rowsPerColumn) * lineHeight;
        const float x = content.getX() + (float) column * columnWidth;

        if (x + columnWidth > content.getRight() + 40.0f)
            break;

        const float age = juce::jlimit(0.35f, 1.0f, 1.0f - (float) row * 0.06f);
        g.setFont(mono);
        ui::drawScreenText(g, line.time, { x, y, 70.0f, lineHeight }, juce::Justification::centredLeft, dim.withAlpha(age), false);
        ui::drawScreenText(g, line.text, { x + 72.0f, y, columnWidth - 78.0f, lineHeight }, juce::Justification::centredLeft,
                           (row == 0 ? pink.brighter(0.4f) : pink).withAlpha(age), row == 0);
        ++row;
    }

    if (dropped > 0)
    {
        g.setFont(ui::font(12.0f, ui::Weight::medium));
        ui::drawScreenText(g, juce::String(dropped) + " messages dropped", area.reduced(14.0f, 8.0f), juce::Justification::bottomRight, amber, false);
    }
}

//==============================================================================
Knob::Knob(PluginProcessor& processor, const char* parameterId, const juce::String& name)
    : attachment(processor.getParameters(), parameterId, slider),
      learnTrigger([&processor, this, id = juce::String(parameterId)]
      {
          showMidiLearnMenu(processor, { MidiTarget::Kind::parameter, 0, id }, &slider);
      })
{
    auto& state = processor.getParameters();
    slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, knobWidth, 18);
    ui::letHardwareOverhang(slider);
    slider.setColour(juce::Slider::rotarySliderFillColourId, colours::accent());
    slider.setColour(juce::Slider::rotarySliderOutlineColourId, colours::raised());
    slider.setColour(juce::Slider::thumbColourId, colours::text());
    slider.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    slider.setColour(juce::Slider::textBoxTextColourId, colours::text());
    slider.addMouseListener(&learnTrigger, true);

    // Double-click returns to the parameter's default.
    if (auto* parameter = state.getParameter(parameterId))
        slider.setDoubleClickReturnValue(true, parameter->convertFrom0to1(parameter->getDefaultValue()));

    label.setText(name, juce::dontSendNotification);
    label.setJustificationType(juce::Justification::centred);
    label.setFont(uiFont(13.0f));
    label.setColour(juce::Label::textColourId, colours::dimText());

    addAndMakeVisible(slider);
    addAndMakeVisible(label);
}

Knob::~Knob()
{
    slider.removeMouseListener(&learnTrigger);
}

void Knob::resized()
{
    auto area = getLocalBounds();
    label.setBounds(area.removeFromTop(16));
    slider.setBounds(area);
}

Toggle::Toggle(PluginProcessor& processor, const char* parameterId, const juce::String& name)
    : button(name),
      attachment(processor.getParameters(), parameterId, button)
{
    button.setColour(juce::ToggleButton::textColourId, colours::text());
    ui::letHardwareOverhang(button);
    button.setColour(juce::ToggleButton::tickColourId, colours::accent());
    button.onPopup = [&processor, this, id = juce::String(parameterId)]
    {
        showMidiLearnMenu(processor, { MidiTarget::Kind::parameter, 0, id }, &button);
    };
    addAndMakeVisible(button);
}

//==============================================================================
SlotList::SlotList(PluginProcessor& processorToUse, SlotKind slotKind, const char* slotParameterId)
    : processor(processorToUse),
      kind(slotKind),
      slotParameter(processorToUse.getParameters().getParameter(slotParameterId))
{
    for (int i = 0; i < Engine::numSlots; ++i)
    {
        auto& row = rows[(size_t) i];
        row.select.setButtonText(params::slotNames[i]);
        row.select.setClickingTogglesState(false);
        row.select.setColour(juce::TextButton::buttonOnColourId, colours::accent());
        row.select.onClick = [this, i] { selectSlot(i); };
        row.load.onClick = [this, i] { choose(i); };
        row.clear.onClick = [this, i]
        {
            processor.getEngine().requestLoad(kind, i, {});
            refresh();
        };
        row.tone3000.setTooltip("Choose on TONE3000");
        row.tone3000.onClick = [this, i]
        {
            const auto recovery = processor.getRig().getRecovery(kind, i);

            if (onTone3000)
                onTone3000(kind, i, recovery.state == Rig::Recovery::State::needsReplacement ? recovery.toneId : 0);
        };

        row.name.setFont(uiFont(14.0f));
        row.name.setColour(juce::Label::textColourId, colours::text());
        row.detail.setFont(uiFont(11.5f));
        row.detail.setColour(juce::Label::textColourId, colours::dimText());
        row.name.setInterceptsMouseClicks(false, false);
        row.detail.setInterceptsMouseClicks(false, false);

        for (juce::Component* c : { (juce::Component*) &row.select, (juce::Component*) &row.load,
                                    (juce::Component*) &row.clear, (juce::Component*) &row.tone3000,
                                    (juce::Component*) &row.name, (juce::Component*) &row.detail })
            addAndMakeVisible(c);
    }

    refresh();
}

void SlotList::selectSlot(int slot)
{
    if (slotParameter == nullptr)
        return;

    slotParameter->beginChangeGesture();
    slotParameter->setValueNotifyingHost(slotParameter->convertTo0to1((float) slot));
    slotParameter->endChangeGesture();
    refresh();
}

bool SlotList::accepts(const juce::File& file) const
{
    return kind == SlotKind::amp ? file.hasFileExtension(".nam") : file.hasFileExtension(".wav;.aif;.aiff;.flac");
}

void SlotList::choose(int slot)
{
    static juce::File lastAmpFolder = juce::File::getSpecialLocation(juce::File::userHomeDirectory).getChildFile("Downloads");
    static juce::File lastCabFolder = lastAmpFolder;
    auto& folder = kind == SlotKind::amp ? lastAmpFolder : lastCabFolder;

    chooser = std::make_unique<juce::FileChooser>(
        kind == SlotKind::amp ? "Load an amp capture (.nam) into slot " + params::slotNames[slot]
                              : "Load a cab impulse response into slot " + params::slotNames[slot],
        folder, platform::pickerPattern(kind == SlotKind::amp ? "*.nam" : "*.wav;*.aif;*.aiff;*.flac"));

    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                         [this, slot, &folder](const juce::FileChooser& fc)
                         {
                             const auto file = platform::pickedFile(fc);

                             if (! file.existsAsFile())
                                 return;

                             folder = file.getParentDirectory();
                             processor.getRig().loadSlotFile(kind, slot, file);
                             refresh();
                         });
}

SlotDescription describeSlot(PluginProcessor& processor, SlotKind kind, int slot)
{
    using State = Engine::SlotStatus::State;
    using Tone = SlotDescription::Tone;
    const auto status = processor.getEngine().getSlotStatus(kind, slot);
    SlotDescription d;
    d.hasFile = status.state != State::empty;

    switch (status.state)
    {
        case State::empty:
            d.name = "EMPTY";
            d.tone = Tone::empty;
            break;
        case State::loading:
            d.name = "Loading " + status.pendingFile.getFileName() + "...";
            d.tone = Tone::busy;
            break;
        case State::loaded:
            d.name = status.file.getFileNameWithoutExtension();
            d.detail = status.detail;
            d.tone = Tone::loaded;
            break;
        case State::failed:
            d.name = "Could not load";
            d.tone = Tone::problem;
            break;
        case State::missing:
            d.name = "Missing: " + status.file.getFileName();
            d.tone = Tone::problem;
            break;
    }

    // A model from TONE3000: its title and creator (the API's design requirements).
    if (status.state == State::loaded)
    {
        if (const auto entry = processor.getRig().getTone3000Library().find(status.file))
        {
            d.name = entry->toneTitle + (entry->modelName.isNotEmpty() ? " - " + entry->modelName : juce::String());
            d.detail = "TONE3000  |  by " + entry->creator + "  |  " + t3k::licenseLabel(entry->license) + "  |  " + status.detail;
        }
    }

    const auto recovery = processor.getRig().getRecovery(kind, slot);
    d.needsReplacement = recovery.state == Rig::Recovery::State::needsReplacement;

    if (recovery.state == Rig::Recovery::State::downloading)
    {
        d.name = "Downloading from TONE3000...";
        d.tone = Tone::busy;
    }

    if (recovery.state == Rig::Recovery::State::failed || d.needsReplacement)
    {
        d.detail = recovery.message + (d.needsReplacement ? " Click Find for a replacement." : "");
        d.detailIsProblem = true;
    }
    else if (status.error.isNotEmpty())
    {
        d.detail = status.error;
        d.detailIsProblem = true;
    }

    return d;
}

juce::Colour slotToneColour(SlotDescription::Tone tone)
{
    // Pink when loaded, amber while busy, red for a problem, dim when empty.
    const juce::Colour screenPink(0xffff4fa6);

    switch (tone)
    {
        case SlotDescription::Tone::busy: return juce::Colour(0xffffc23d);
        case SlotDescription::Tone::problem: return juce::Colour(0xffff5a5a);
        case SlotDescription::Tone::empty: return screenPink.withAlpha(0.4f);
        case SlotDescription::Tone::loaded: break;
    }

    return screenPink;
}

void SlotList::refresh()
{
    const int selected = slotParameter != nullptr ? juce::roundToInt(slotParameter->convertFrom0to1(slotParameter->getValue())) : 0;

    for (int i = 0; i < Engine::numSlots; ++i)
    {
        auto& row = rows[(size_t) i];
        const auto d = describeSlot(processor, kind, i);

        row.tone3000.setButtonText(d.needsReplacement ? "Find" : "T3K");
        row.tone3000.setTooltip(d.needsReplacement ? "Find this tone (or a replacement) on TONE3000" : "Choose on TONE3000");
        row.detail.setColour(juce::Label::textColourId, d.detailIsProblem ? slotToneColour(SlotDescription::Tone::problem).withAlpha(0.8f)
                                                                           : slotToneColour(SlotDescription::Tone::loaded).withAlpha(0.55f));
        row.name.setText(d.name, juce::dontSendNotification);
        row.name.setColour(juce::Label::textColourId, slotToneColour(d.tone));
        row.detail.setText(d.detail, juce::dontSendNotification);
        row.detail.setTooltip(d.detail);
        row.select.setToggleState(i == selected, juce::dontSendNotification);
        row.clear.setEnabled(d.hasFile);
    }

    repaint();
}

void SlotList::resized()
{
    auto area = getLocalBounds();
    const int rowHeight = area.getHeight() / Engine::numSlots;
    size_t index = 0;

    for (auto& row : rows)
    {
        auto r = area.removeFromTop(rowHeight).reduced(0, 3);
        const int buttonHeight = std::min(30, r.getHeight());
        row.select.setBounds(r.removeFromLeft(36).withSizeKeepingCentre(36, std::min(r.getHeight(), 44)));
        r.removeFromLeft(10);
        row.clear.setBounds(r.removeFromRight(54).withSizeKeepingCentre(54, buttonHeight));
        r.removeFromRight(4);
        row.tone3000.setBounds(r.removeFromRight(44).withSizeKeepingCentre(44, buttonHeight));
        r.removeFromRight(4);
        row.load.setBounds(r.removeFromRight(64).withSizeKeepingCentre(64, buttonHeight));
        r.removeFromRight(6);
        r = r.withSizeKeepingCentre(r.getWidth(), std::min(r.getHeight(), 48));
        r.removeFromRight(6);
        screens[index++] = r.toFloat();
        r.reduce(8, 4);
        row.name.setBounds(r.removeFromTop(r.getHeight() / 2 + 2));
        row.detail.setBounds(r);
    }
}

void SlotList::paint(juce::Graphics& g)
{
    // Each slot's name on a small glass screen, like the hardware screens of the pedals.
    const int selected = slotParameter != nullptr ? juce::roundToInt(slotParameter->convertFrom0to1(slotParameter->getValue())) : -1;

    for (size_t i = 0; i < screens.size(); ++i)
    {
        if (screens[i].isEmpty())
            continue;

        ui::drawGlassScreen(g, screens[i], 5.0f, false);

        // The slot that plays: a pink rim and a soft glow around its screen.
        if ((int) i == selected)
        {
            g.setColour(juce::Colour(0xffff2e93).withAlpha(0.16f));
            g.drawRoundedRectangle(screens[i].expanded(2.5f), 7.5f, 4.0f);
            g.setColour(juce::Colour(0xffff2e93).withAlpha(0.8f));
            g.drawRoundedRectangle(screens[i].expanded(0.5f), 5.5f, 1.2f);
        }
    }

    if (dragRow < 0)
        return;

    const int rowHeight = getHeight() / Engine::numSlots;
    g.setColour(colours::accent().withAlpha(0.25f));
    g.fillRoundedRectangle(juce::Rectangle<int>(0, dragRow * rowHeight, getWidth(), rowHeight).toFloat(), 6.0f);
}

int SlotList::rowAt(int y) const
{
    return juce::jlimit(0, Engine::numSlots - 1, y / juce::jmax(1, getHeight() / Engine::numSlots));
}

bool SlotList::isInterestedInFileDrag(const juce::StringArray& files)
{
    return files.size() == 1 && accepts(juce::File(files[0]));
}

void SlotList::fileDragEnter(const juce::StringArray&, int, int y)
{
    dragRow = rowAt(y);
    repaint();
}

void SlotList::fileDragMove(const juce::StringArray&, int, int y)
{
    if (rowAt(y) != dragRow)
    {
        dragRow = rowAt(y);
        repaint();
    }
}

void SlotList::fileDragExit(const juce::StringArray&)
{
    dragRow = -1;
    repaint();
}

void SlotList::filesDropped(const juce::StringArray& files, int, int y)
{
    dragRow = -1;
    processor.getRig().loadSlotFile(kind, rowAt(y), juce::File(files[0]));
    refresh();
}

} // namespace dsg
