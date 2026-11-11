#include "plugin/RigWidgets.h"

#include "plugin/RigPanels.h"

#include "plugin/Parameters.h"
#include "plugin/PluginProcessor.h"
#include "plugin/ProvisionalStyle.h"
#include "plugin/Rig.h"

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

void MidiMonitorView::paint(juce::Graphics& g)
{
    g.setColour(colours::raised());
    g.fillRoundedRectangle(getLocalBounds().toFloat(), 6.0f);
    auto content = getLocalBounds().reduced(10, 6);

    if (lines.empty())
    {
        g.setColour(colours::dimText());
        g.setFont(uiFont(13.0f));
        g.drawFittedText("No MIDI received yet. Press a footswitch or move a controller.", content,
                         juce::Justification::centred, 2);
        return;
    }

    g.setFont(monoFont(12.5f));
    constexpr int lineHeight = 17;
    constexpr int columnWidth = 270;
    const int rowsPerColumn = juce::jmax(1, content.getHeight() / lineHeight);
    int row = 0;

    // Newest first, filling columns left to right.
    for (const auto& line : lines)
    {
        const int column = row / rowsPerColumn;
        const int y = content.getY() + (row % rowsPerColumn) * lineHeight;
        const int x = content.getX() + column * columnWidth;

        if (x + columnWidth > content.getRight() + 40)
            break;

        g.setColour(colours::dimText());
        g.drawText(line.time, x, y, 68, lineHeight, juce::Justification::centredLeft);
        g.setColour(colours::text());
        g.drawText(line.text, x + 70, y, columnWidth - 74, lineHeight, juce::Justification::centredLeft);
        ++row;
    }

    if (dropped > 0)
    {
        g.setColour(colours::warning());
        g.setFont(uiFont(12.0f));
        g.drawText(juce::String(dropped) + " messages dropped", getLocalBounds().reduced(10, 4),
                   juce::Justification::bottomRight);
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
        folder, kind == SlotKind::amp ? "*.nam" : "*.wav;*.aif;*.aiff;*.flac");

    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                         [this, slot, &folder](const juce::FileChooser& fc)
                         {
                             const auto file = fc.getResult();

                             if (! file.existsAsFile())
                                 return;

                             folder = file.getParentDirectory();
                             processor.getEngine().requestLoad(kind, slot, file);
                             refresh();
                         });
}

void SlotList::refresh()
{
    const int selected = slotParameter != nullptr ? juce::roundToInt(slotParameter->convertFrom0to1(slotParameter->getValue())) : 0;

    for (int i = 0; i < Engine::numSlots; ++i)
    {
        auto& row = rows[(size_t) i];
        const auto status = processor.getEngine().getSlotStatus(kind, i);
        juce::String name, detail;
        auto nameColour = colours::text();

        using State = Engine::SlotStatus::State;

        switch (status.state)
        {
            case State::empty:
                name = "Empty";
                nameColour = colours::dimText();
                break;
            case State::loading:
                name = "Loading " + status.pendingFile.getFileName() + "...";
                nameColour = colours::warning();
                break;
            case State::loaded:
                name = status.file.getFileNameWithoutExtension();
                detail = status.detail;
                break;
            case State::failed:
                name = "Could not load";
                nameColour = colours::bad();
                break;
            case State::missing:
                name = "Missing: " + status.file.getFileName();
                nameColour = colours::bad();
                break;
        }

        // A model from TONE3000: its title and creator (the API's design requirements).
        if (status.state == State::loaded)
        {
            if (const auto entry = processor.getRig().getTone3000Library().find(status.file))
            {
                name = entry->toneTitle + (entry->modelName.isNotEmpty() ? " - " + entry->modelName : juce::String());
                detail = "TONE3000  |  by " + entry->creator + "  |  " + t3k::licenseLabel(entry->license) + "  |  " + status.detail;
            }
        }

        const auto recovery = processor.getRig().getRecovery(kind, i);
        row.tone3000.setButtonText(recovery.state == Rig::Recovery::State::needsReplacement ? "Find" : "T3K");
        row.tone3000.setTooltip(recovery.state == Rig::Recovery::State::needsReplacement
                                    ? "Find this tone (or a replacement) on TONE3000"
                                    : "Choose on TONE3000");

        if (recovery.state == Rig::Recovery::State::downloading)
        {
            name = "Downloading from TONE3000...";
            nameColour = colours::warning();
        }

        if (recovery.state == Rig::Recovery::State::failed || recovery.state == Rig::Recovery::State::needsReplacement)
        {
            detail = recovery.message + (recovery.state == Rig::Recovery::State::needsReplacement ? " Click Find for a replacement." : "");
            row.detail.setColour(juce::Label::textColourId, colours::bad());
        }
        else if (status.error.isNotEmpty())
        {
            detail = status.error;
            row.detail.setColour(juce::Label::textColourId, colours::bad());
        }
        else
        {
            row.detail.setColour(juce::Label::textColourId, colours::dimText());
        }

        row.name.setText(name, juce::dontSendNotification);
        row.name.setColour(juce::Label::textColourId, nameColour);
        row.detail.setText(detail, juce::dontSendNotification);
        row.detail.setTooltip(detail);
        row.select.setToggleState(i == selected, juce::dontSendNotification);
        row.clear.setEnabled(status.state != State::empty);
    }

    repaint();
}

void SlotList::resized()
{
    auto area = getLocalBounds();
    const int rowHeight = area.getHeight() / Engine::numSlots;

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
        row.name.setBounds(r.removeFromTop(r.getHeight() / 2 + 2));
        row.detail.setBounds(r);
    }
}

void SlotList::paint(juce::Graphics& g)
{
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
    processor.getEngine().requestLoad(kind, rowAt(y), juce::File(files[0]));
    refresh();
}

//==============================================================================
TunerDisplay::TunerDisplay(PluginProcessor& processorToUse)
    : processor(processorToUse)
{
}

void TunerDisplay::update(bool tunerOn, float referenceA4)
{
    if (! tunerOn)
    {
        if (active)
        {
            active = false;
            hasReading = false;
            recent.clear();
            repaint();
        }

        return;
    }

    active = true;
    auto& input = processor.getEngine().getTunerInput();
    const double rate = input.getDecimatedRate();

    if (std::abs(rate - detectorRate) > 0.5)
    {
        detector.prepare(rate);
        detectorRate = rate;
        window.assign((size_t) detector.getRequiredSamples(), 0.0f);
    }

    bool found = false;

    if (input.readLatest(window.data(), (int) window.size()))
    {
        const auto result = detector.detect(window.data());

        if (result.valid && result.clarity > 0.8f)
        {
            recent.push_back(result.frequency);

            while (recent.size() > 5)
                recent.pop_front();

            auto sorted = std::vector<float>(recent.begin(), recent.end());
            std::sort(sorted.begin(), sorted.end());
            reading = TunerReading::fromFrequency(sorted[sorted.size() / 2], referenceA4);
            hasReading = true;
            framesWithoutPitch = 0;
            found = true;
        }
    }

    if (! found && ++framesWithoutPitch > refreshRateHz / 2)
    {
        hasReading = false;
        recent.clear();
    }

    repaint();
}

void TunerDisplay::paint(juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat();
    g.setColour(colours::raised());
    g.fillRoundedRectangle(area, 6.0f);

    if (! active)
    {
        g.setColour(colours::dimText());
        g.setFont(uiFont(15.0f));
        g.drawText("Tuner off", area, juce::Justification::centred);
        return;
    }

    if (! hasReading)
    {
        g.setColour(colours::dimText());
        g.setFont(uiFont(15.0f));
        g.drawText("Play a single string", area, juce::Justification::centred);
        return;
    }

    const float absCents = std::abs(reading.cents);
    const auto colour = absCents < 2.0f ? colours::good() : absCents < 10.0f ? colours::warning() : colours::bad();

    auto noteArea = area.removeFromLeft(140.0f);
    g.setColour(colour);
    g.setFont(uiFont(44.0f, juce::Font::bold));
    g.drawText(reading.noteName, noteArea.removeFromLeft(90.0f), juce::Justification::centredRight);
    g.setFont(uiFont(20.0f));
    g.drawText(juce::String(reading.octave), noteArea.reduced(4.0f, 0.0f), juce::Justification::centredLeft);

    auto centsArea = area.removeFromRight(120.0f);
    g.setFont(uiFont(18.0f));
    g.drawText((reading.cents >= 0.0f ? "+" : "") + juce::String(reading.cents, 1) + " cents", centsArea,
               juce::Justification::centred);

    // Needle on a -50..+50 cent scale.
    auto scale = area.reduced(16.0f, 22.0f);
    g.setColour(colours::surface());
    g.fillRoundedRectangle(scale, 4.0f);
    g.setColour(colours::dimText());
    g.fillRect(juce::Rectangle<float>(scale.getCentreX() - 1.0f, scale.getY() - 6.0f, 2.0f, scale.getHeight() + 12.0f));

    const float x = scale.getCentreX() + scale.getWidth() * 0.5f * juce::jlimit(-1.0f, 1.0f, reading.cents / 50.0f);
    g.setColour(colour);
    g.fillRoundedRectangle(juce::Rectangle<float>(x - 4.0f, scale.getY() - 8.0f, 8.0f, scale.getHeight() + 16.0f), 3.0f);
}

} // namespace dsg
