#include "plugin/PluginEditor.h"

#include "DsgIdentity.h"
#include "plugin/Parameters.h"
#include "plugin/PluginProcessor.h"
#include "plugin/ProvisionalStyle.h"
#include "plugin/Rig.h"

namespace dsg
{

namespace
{
using namespace provisional;

constexpr int editorWidth = 1180;
constexpr int editorHeight = 860;
constexpr int refreshRateHz = 30;

juce::Font monoFont(float height)
{
    return juce::Font(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), height, juce::Font::plain));
}

float gainToDb(float gain)
{
    return juce::Decibels::gainToDecibels(gain, -100.0f);
}

void drawPanel(juce::Graphics& g, juce::Rectangle<int> area, const juce::String& title)
{
    g.setColour(colours::surface());
    g.fillRoundedRectangle(area.toFloat(), 8.0f);
    g.setColour(colours::accent());
    g.setFont(uiFont(15.0f, juce::Font::bold));
    g.drawText(title, area.reduced(14, 8).removeFromTop(20), juce::Justification::centredLeft);
}

/** The editor's fixed layout, shared by paint() and resized(). */
struct Layout
{
    juce::Rectangle<int> header { 0, 0, editorWidth, 52 };
    juce::Rectangle<int> presets { 16, 52, editorWidth - 32, 42 };
    juce::Rectangle<int> scenes { 16, 100, editorWidth - 32, 40 };
    juce::Rectangle<int> tuner { 16, 148, editorWidth - 32, 88 };
    juce::Rectangle<int> input { 16, 244, 300, 400 };
    juce::Rectangle<int> amp { 326, 244, 440, 400 };
    juce::Rectangle<int> cab { 776, 244, 388, 400 };
    juce::Rectangle<int> output { 16, 652, 300, 196 };
    juce::Rectangle<int> midi { 326, 652, 838, 196 };
};

const Layout layout;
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
        row.select.setBounds(r.removeFromLeft(34));
        r.removeFromLeft(8);
        row.clear.setBounds(r.removeFromRight(50).reduced(0, 4));
        r.removeFromRight(4);
        row.tone3000.setBounds(r.removeFromRight(44).reduced(0, 4));
        r.removeFromRight(4);
        row.load.setBounds(r.removeFromRight(60).reduced(0, 4));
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

//==============================================================================
PluginEditor::PluginEditor(PluginProcessor& processorToUse)
    : AudioProcessorEditor(processorToUse),
      pluginProcessor(processorToUse),
      state(processorToUse.getParameters()),
      presetBar(processorToUse),
      sceneBar(processorToUse),
      inputChannelAttachment(state, params::id::inputChannel, inputChannelBox),
      inputGain(processorToUse, params::id::inputGain, "Input"),
      gateOn(processorToUse, params::id::gateOn, "Gate"),
      gateThreshold(processorToUse, params::id::gateThreshold, "Threshold"),
      gateRelease(processorToUse, params::id::gateRelease, "Release"),
      gateHysteresis(processorToUse, params::id::gateHysteresis, "Hysteresis"),
      ampSlots(processorToUse, SlotKind::amp, params::id::ampSlot),
      ampGain(processorToUse, params::id::ampGain, "Gain"),
      ampBass(processorToUse, params::id::ampBass, "Bass"),
      ampMiddle(processorToUse, params::id::ampMiddle, "Middle"),
      ampTreble(processorToUse, params::id::ampTreble, "Treble"),
      ampLevel(processorToUse, params::id::ampLevel, "Level"),
      ampNormalise(processorToUse, params::id::ampNormalise, "Normalise volume"),
      cabSlots(processorToUse, SlotKind::cab, params::id::cabSlot),
      cabOn(processorToUse, params::id::cabOn, "Cab on"),
      cabHighPass(processorToUse, params::id::cabHighPass, "High-pass"),
      cabLowPass(processorToUse, params::id::cabLowPass, "Low-pass"),
      cabLevel(processorToUse, params::id::cabLevel, "Level"),
      outputVolume(processorToUse, params::id::outputVolume, "Volume"),
      tunerOn(processorToUse, params::id::tunerOn, "Tuner"),
      tunerMute(processorToUse, params::id::tunerMute, "Mute while tuning"),
      tunerReference(processorToUse, params::id::tunerReference, "A4 (Hz)"),
      tunerDisplay(processorToUse),
      midiPanel(processorToUse),
      pedalboardView(processorToUse),
      tone3000Page(processorToUse)
{
    // The combo box items must exist before the attachment syncs, so set them and resync.
    if (auto* choice = dynamic_cast<juce::AudioParameterChoice*>(state.getParameter(params::id::inputChannel)))
    {
        inputChannelBox.addItemList(choice->choices, 1);
        inputChannelBox.setSelectedItemIndex(choice->getIndex(), juce::dontSendNotification);
    }

    for (juce::Component* c : std::initializer_list<juce::Component*> {
             &inputChannelBox, &inputGain, &gateOn, &gateThreshold, &gateRelease, &gateHysteresis, &inputMeter,
             &ampSlots, &ampGain, &ampBass, &ampMiddle, &ampTreble, &ampLevel, &ampNormalise,
             &cabSlots, &cabOn, &cabHighPass, &cabLowPass, &cabLevel,
             &outputVolume, &outputMeter,
             &tunerOn, &tunerMute, &tunerReference, &tunerDisplay,
             &presetBar, &sceneBar, &midiPanel, &clearMidiButton, &midiView })
        addAndMakeVisible(c);

    clearMidiButton.onClick = [this] { midiView.clear(); };

    // Page switch in the header.
    for (auto* button : { &rigPageButton, &pedalsPageButton, &tone3000PageButton })
    {
        button->setClickingTogglesState(false);
        button->setColour(juce::TextButton::buttonOnColourId, colours::accent());
        button->setColour(juce::TextButton::textColourOnId, juce::Colours::black);
        addAndMakeVisible(button);
    }

    rigPageButton.onClick = [this] { showPage(Page::rig); };
    pedalsPageButton.onClick = [this] { showPage(Page::pedals); };
    tone3000PageButton.onClick = [this] { showPage(Page::tone3000); };
    addChildComponent(pedalboardView);
    addChildComponent(tone3000Page);

    // A slot's TONE3000 button opens the TONE3000 page and the browser.
    for (auto* slots : { &ampSlots, &cabSlots })
    {
        slots->onTone3000 = [this](SlotKind kind, int slot, int replaceToneId)
        {
            showPage(Page::tone3000);

            if (replaceToneId > 0)
                tone3000Page.findReplacement(kind, slot, replaceToneId);
            else
                tone3000Page.browseFor(kind, slot);
        };
    }

    showPage(Page::rig);

    // While learning MIDI, a banner says what to do; clicking it cancels.
    learnBanner.setButtonText("Waiting for MIDI: press a footswitch or move a controller (click here to cancel)");
    learnBanner.setColour(juce::TextButton::buttonColourId, colours::accent());
    learnBanner.setColour(juce::TextButton::textColourOffId, juce::Colours::black);
    learnBanner.onClick = [this] { pluginProcessor.cancelMidiLearn(); learnBanner.setVisible(false); };
    addChildComponent(learnBanner);

    // First use: ask for the amps.
    auto& rig = pluginProcessor.getRig();

    if (rig.needsSetup() && ! rig.setupWizardDismissed)
    {
        wizard = std::make_unique<SetupWizard>(pluginProcessor, [this]
        {
            pluginProcessor.getRig().setupWizardDismissed = true;
            juce::MessageManager::callAsync([safe = juce::Component::SafePointer<PluginEditor>(this)]
            {
                if (safe != nullptr)
                    safe->wizard.reset();
            });
        });
        addAndMakeVisible(*wizard);
    }

    setSize(editorWidth, editorHeight);
    startTimerHz(refreshRateHz);
}

PluginEditor::~PluginEditor()
{
    stopTimer();
}

std::vector<juce::Component*> PluginEditor::rigPageComponents()
{
    return { &inputChannelBox, &inputGain, &gateOn, &gateThreshold, &gateRelease, &gateHysteresis, &inputMeter,
             &ampSlots, &ampGain, &ampBass, &ampMiddle, &ampTreble, &ampLevel, &ampNormalise,
             &cabSlots, &cabOn, &cabHighPass, &cabLowPass, &cabLevel,
             &outputVolume, &outputMeter,
             &tunerOn, &tunerMute, &tunerReference, &tunerDisplay,
             &midiPanel, &clearMidiButton, &midiView };
}

void PluginEditor::showPage(Page page)
{
    currentPage = page;

    for (auto* c : rigPageComponents())
        c->setVisible(page == Page::rig);

    pedalboardView.setVisible(page == Page::pedals);
    tone3000Page.setVisible(page == Page::tone3000);
    rigPageButton.setToggleState(page == Page::rig, juce::dontSendNotification);
    pedalsPageButton.setToggleState(page == Page::pedals, juce::dontSendNotification);
    tone3000PageButton.setToggleState(page == Page::tone3000, juce::dontSendNotification);

    if (page == Page::pedals)
        pedalboardView.refresh();

    if (page == Page::tone3000)
        tone3000Page.pageShown();

    repaint();
}

void PluginEditor::timerCallback()
{
    inputMeter.pushPeak(pluginProcessor.takeInputPeak());
    outputMeter.pushPeak(pluginProcessor.takeOutputPeak());

    pluginProcessor.getMidiMonitorQueue().popAll([this](const MidiEvent& event)
    {
        midiView.add(event, pluginProcessor.getRig().getMidiSettings().programNumbersStartAtOne);
    });
    midiView.setDroppedCount(pluginProcessor.getMidiMonitorQueue().getDroppedCount());

    const bool tuning = state.getRawParameterValue(params::id::tunerOn)->load() > 0.5f;
    tunerDisplay.update(tuning, state.getRawParameterValue(params::id::tunerReference)->load());

    // Slots, presets, scenes and mappings (which MIDI, automation or a scene may change).
    const int version = pluginProcessor.getStatusVersion();

    if (version != lastStatusVersion || juce::Time::getApproximateMillisecondCounter() % 500 < 40)
    {
        lastStatusVersion = version;
        ampSlots.refresh();
        cabSlots.refresh();
        presetBar.refresh();
        sceneBar.refresh();
        midiPanel.refresh();

        if (wizard != nullptr)
            wizard->refresh();
    }

    learnBanner.setVisible(pluginProcessor.isLearningMidi());

    if (currentPage == Page::pedals)
        pedalboardView.refresh();

    const auto newCpu = "CPU " + juce::String(pluginProcessor.getCpuLoad() * 100.0, 1) + "%";
    const float reduction = pluginProcessor.getLimiterReductionDb();
    const auto newLimiter = reduction < -0.1f ? "Limiter " + juce::String(reduction, 1) + " dB" : juce::String("Limiter idle");

    if (newCpu != cpuText || newLimiter != limiterText)
    {
        cpuText = newCpu;
        limiterText = newLimiter;
        repaint(layout.header);
    }

    if (pluginProcessor.takeOutputFault())
    {
        faultVisibleUntil = juce::Time::getMillisecondCounter() + 3000;
        repaint(layout.output);
    }
    else if (faultVisibleUntil != 0 && juce::Time::getMillisecondCounter() > faultVisibleUntil)
    {
        faultVisibleUntil = 0;
        repaint(layout.output);
    }
}

void PluginEditor::paint(juce::Graphics& g)
{
    g.fillAll(colours::background());

    auto header = layout.header.reduced(20, 0);
    g.setColour(colours::accent());
    g.setFont(uiFont(24.0f, juce::Font::bold));
    g.drawText(juce::CharPointer_UTF8(identity::pluginName), header, juce::Justification::centredLeft);

    g.setColour(colours::dimText());
    g.setFont(uiFont(13.0f));
    const auto rate = pluginProcessor.getSampleRate();
    g.drawText(cpuText + "   |   " + limiterText + "   |   "
                   + (rate > 0.0 ? juce::String(rate / 1000.0, 1) + " kHz, " + juce::String(pluginProcessor.getBlockSize()) + " samples, latency "
                                       + juce::String(pluginProcessor.getLatencySamples()) + "   |   "
                                 : juce::String())
                   + "v" + identity::version + " (milestone 5)",
               header, juce::Justification::centredRight);

    if (currentPage != Page::rig)
        return;

    drawPanel(g, layout.tuner, "Tuner");
    drawPanel(g, layout.input, "Input & gate");
    drawPanel(g, layout.amp, "Amp (NAM capture)");
    drawPanel(g, layout.cab, "Cab (impulse response)");
    drawPanel(g, layout.output, "Output");
    drawPanel(g, layout.midi, "");

    g.setColour(colours::dimText());
    g.setFont(uiFont(12.0f));
    g.drawText("Drop a .nam file on a slot, or use Load", layout.amp.reduced(14, 10).removeFromTop(20),
               juce::Justification::centredRight);
    g.drawText("Drop a .wav file on a slot, or use Load", layout.cab.reduced(14, 10).removeFromTop(20),
               juce::Justification::centredRight);

    if (faultVisibleUntil != 0)
    {
        auto banner = layout.output.reduced(12).removeFromBottom(28);
        g.setColour(colours::bad());
        g.fillRoundedRectangle(banner.toFloat(), 5.0f);
        g.setColour(colours::text());
        g.setFont(uiFont(12.5f, juce::Font::bold));
        g.drawText("Invalid audio was silenced", banner, juce::Justification::centred);
    }
}

void PluginEditor::resized()
{
    const auto placeKnobs = [](juce::Rectangle<int> row, std::initializer_list<juce::Component*> knobs)
    {
        for (auto* knob : knobs)
            knob->setBounds(row.removeFromLeft(knobWidth).withHeight(knobHeight));
    };

    presetBar.setBounds(layout.presets);
    sceneBar.setBounds(layout.scenes);
    pedalboardView.setBounds(16, layout.tuner.getY(), editorWidth - 32, editorHeight - layout.tuner.getY() - 12);
    tone3000Page.setBounds(pedalboardView.getBounds());
    rigPageButton.setBounds(250, 12, 80, 28);
    pedalsPageButton.setBounds(336, 12, 80, 28);
    tone3000PageButton.setBounds(422, 12, 96, 28);
    learnBanner.setBounds(layout.header.reduced(16, 8));

    if (wizard != nullptr)
        wizard->setBounds(getLocalBounds());

    // Tuner
    {
        auto area = layout.tuner.reduced(14, 8).withTrimmedTop(18);
        auto controls = area.removeFromLeft(330);
        auto toggles = controls.removeFromLeft(170);
        tunerOn.setBounds(toggles.removeFromTop(toggles.getHeight() / 2));
        tunerMute.setBounds(toggles);
        tunerReference.setBounds(controls.removeFromLeft(110).withY(layout.tuner.getY() + 2).withHeight(88));
        tunerDisplay.setBounds(area.withTrimmedLeft(10).withTrimmedTop(-14));
    }

    // Input & gate
    {
        auto area = layout.input.reduced(14, 10).withTrimmedTop(26);
        inputChannelBox.setBounds(area.removeFromTop(28).withWidth(150));
        area.removeFromTop(8);
        placeKnobs(area.removeFromTop(knobHeight), { &inputGain });
        inputMeter.setBounds(area.removeFromTop(28));
        area.removeFromTop(14);
        gateOn.setBounds(area.removeFromTop(26).withWidth(120));
        area.removeFromTop(6);
        placeKnobs(area.removeFromTop(knobHeight), { &gateThreshold, &gateRelease, &gateHysteresis });
    }

    // Amp
    {
        auto area = layout.amp.reduced(14, 10).withTrimmedTop(26);
        ampSlots.setBounds(area.removeFromTop(176));
        area.removeFromTop(14);
        placeKnobs(area.removeFromTop(knobHeight).withTrimmedLeft(12), { &ampGain, &ampBass, &ampMiddle, &ampTreble, &ampLevel });
        area.removeFromTop(10);
        ampNormalise.setBounds(area.removeFromTop(26).withWidth(200));
    }

    // Cab
    {
        auto area = layout.cab.reduced(14, 10).withTrimmedTop(26);
        cabSlots.setBounds(area.removeFromTop(176));
        area.removeFromTop(14);
        placeKnobs(area.removeFromTop(knobHeight).withTrimmedLeft(30), { &cabHighPass, &cabLowPass, &cabLevel });
        area.removeFromTop(10);
        cabOn.setBounds(area.removeFromTop(26).withWidth(120));
    }

    // Output
    {
        auto area = layout.output.reduced(14, 10).withTrimmedTop(18);
        outputVolume.setBounds(area.removeFromLeft(knobWidth).withHeight(knobHeight));
        area.removeFromLeft(8);
        outputMeter.setBounds(area.removeFromTop(28).withY(layout.output.getY() + 46));
    }

    // MIDI: controller settings and mappings on the left, monitor on the right
    {
        auto area = layout.midi.reduced(14, 10);
        midiPanel.setBounds(area.removeFromLeft(470));
        area.removeFromLeft(14);
        auto top = area.removeFromTop(24);
        clearMidiButton.setBounds(top.removeFromRight(64));
        area.removeFromTop(4);
        midiView.setBounds(area);
    }
}

} // namespace dsg
