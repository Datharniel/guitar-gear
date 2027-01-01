#include "plugin/Pages.h"

#include "DsgIdentity.h"
#include "plugin/Parameters.h"
#include "plugin/PluginProcessor.h"
#include "plugin/Rig.h"
#include "plugin/RigPanels.h"
#include "plugin/Platform.h"
#include "ui/Fonts.h"
#include "ui/InterfaceSettings.h"
#include "ui/LookAndFeel.h"
#include "ui/Painters.h"
#include "ui/PedalArt.h"
#include "ui/Theme.h"

#include <juce_audio_utils/juce_audio_utils.h>

namespace dsg
{

namespace
{
void drawCard(juce::Graphics& g, juce::Rectangle<int> area, const juce::String& title)
{
    ui::drawPanel(g, area.toFloat(), title);
}

void sectionLabel(juce::Graphics& g, juce::Rectangle<int> area, const juce::String& text)
{
    g.setColour(ui::currentTheme().dimText);
    g.setFont(ui::font(12.0f, ui::Weight::semibold, 0.1f));
    g.drawText(text.toUpperCase(), area, juce::Justification::centredLeft);
}

const float scales[] { 0.75f, 0.9f, 1.0f, 1.1f, 1.25f, 1.5f, 1.75f, 2.0f };

/** The About card's rows, shared by the Settings page's paint() and resized(). */
struct AboutRows
{
    juce::Rectangle<int> title, project, body, links;
};

AboutRows aboutRows(juce::Rectangle<int> card)
{
    auto r = card.reduced(18, 14).withTrimmedTop(32);
    AboutRows rows;
    rows.title = r.removeFromTop(22);
    rows.project = r.removeFromTop(22);
    rows.links = r.removeFromBottom(22);
    rows.body = r.withTrimmedTop(8);
    return rows;
}

juce::Font linkFont()
{
    auto f = ui::font(14.0f, ui::Weight::medium);
    f.setUnderline(true);
    return f;
}

/** Wrapped by word, never squeezed, at the top of `area`. Returns the height it took. */
int drawParagraph(juce::Graphics& g, juce::Rectangle<int> area, const juce::String& text, const juce::Font& font, juce::Colour colour)
{
    juce::AttributedString s;
    s.append(text, font, colour);
    s.setJustification(juce::Justification::topLeft);
    s.setWordWrap(juce::AttributedString::byWord);
    s.setLineSpacing(2.0f);

    juce::TextLayout layout;
    layout.createLayout(s, (float) area.getWidth());
    layout.draw(g, area.toFloat().withHeight(layout.getHeight()));
    return (int) std::ceil(layout.getHeight());
}
} // namespace

//==============================================================================
PresetsPage::PresetsPage(PluginProcessor& processorToUse)
    : processor(processorToUse), midi(processorToUse)
{
    list.setModel(this);
    list.setRowHeight(40);
    list.setViewportIgnoreDragFlag(true); // by touch: it scrolls itself, not the page
    list.setColour(juce::ListBox::backgroundColourId, juce::Colours::transparentBlack); // paint() mills a pocket for it
    load.onClick = [this] { loadSelected(); };
    saveAs.onClick = [this]
    {
        promptForText(prompt, "Save as new preset", processor.getRig().getPreset().name, "Save", [this](const juce::String& text)
        {
            juce::String error;

            if (! processor.getRig().saveAsNew(text, error))
                message = error;

            refresh();
        });
    };
#if JUCE_ANDROID
    folder.onClick = [this] { addPresetFile(); }; // no app shows another's folder there
#else
    folder.onClick = [this] { platform::showFolder(processor.getRig().getLibrary().getFolder()); };
#endif
    clearMonitor.onClick = [this] { monitor.clear(); };

    for (juce::Component* c : std::initializer_list<juce::Component*> { &list, &load, &saveAs, &folder, &midi, &monitor, &clearMonitor })
        addAndMakeVisible(c);

    refresh();
}

#if JUCE_ANDROID
void PresetsPage::addPresetFile()
{
    chooser = std::make_unique<juce::FileChooser>("Add a preset (.dsgpreset)", juce::File(), "*");
    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                         [safe = juce::Component::SafePointer<PresetsPage>(this)](const juce::FileChooser& picked)
    {
        const auto file = platform::pickedFile(picked);

        if (safe == nullptr || ! file.existsAsFile())
            return;

        auto& library = safe->processor.getRig().getLibrary();

        if (! library.load(file).preset)
            safe->message = file.getFileName() + " is not a Dark Prowler preset.";
        else
            safe->message = file.copyFileTo(library.getFolder().getNonexistentChildFile(file.getFileNameWithoutExtension(), ".dsgpreset"))
                                ? juce::String() : juce::String("Could not copy the preset.");

        safe->refresh();
    });
}
#endif

void PresetsPage::refresh()
{
    processor.getRig().getLibrary(); // rescans
    list.updateContent();
    const int current = processor.getRig().getLibrary().indexOfFile(processor.getRig().getPresetFile());

    if (current >= 0)
        list.selectRow(current, true, true);

    midi.refresh();
    repaint();
}

void PresetsPage::update()
{
    processor.getMidiMonitorQueue().popAll([this](const MidiEvent& event)
    {
        monitor.add(event, processor.getRig().getMidiSettings().programNumbersStartAtOne);
    });
    monitor.setDroppedCount(processor.getMidiMonitorQueue().getDroppedCount());
    monitor.tick();
}

int PresetsPage::getNumRows()
{
    return processor.getRig().getLibrary().size();
}

void PresetsPage::paintListBoxItem(int row, juce::Graphics& g, int width, int height, bool selected)
{
    auto& library = processor.getRig().getLibrary();

    if (row < 0 || row >= library.size())
        return;

    const auto& theme = ui::currentTheme();
    const bool current = library.fileAt(row) == processor.getRig().getPresetFile();
    const auto rowArea = juce::Rectangle<float>(4.0f, 3.0f, (float) width - 8.0f, (float) height - 6.0f);

    // The loaded preset: a lit row with a pink edge; the selected one: raised.
    if (current || selected)
    {
        g.setColour(current ? theme.accent.withAlpha(theme.name == "Dark" ? 0.12f : 0.09f) : theme.raised);
        g.fillRoundedRectangle(rowArea, 9.0f);
    }

    if (current)
    {
        g.setColour(theme.accent.withAlpha(0.55f));
        g.drawRoundedRectangle(rowArea.reduced(0.5f), 9.0f, 1.0f);
    }
    else if (row > 0)
    {
        g.setColour(theme.text.withAlpha(0.06f));
        g.fillRect(16.0f, 0.0f, (float) width - 32.0f, 1.0f);
    }

    // The program number on a small screen, as on a floor unit.
    const int number = library.numberAt(row);
    const bool oneBased = processor.getRig().getMidiSettings().programNumbersStartAtOne;
    const auto badge = juce::Rectangle<float>(14.0f, (float) height * 0.5f - 12.0f, 40.0f, 24.0f);
    ui::drawGlassScreen(g, badge, 5.0f, false);
    g.setFont(ui::font(14.0f, ui::Weight::bold, 0.06f));
    ui::drawScreenText(g, number >= 0 ? juce::String(number + (oneBased ? 1 : 0)).paddedLeft('0', 2) : juce::String("--"), badge,
                       juce::Justification::centred, juce::Colour(0xffff4fa6).withAlpha(current ? 1.0f : 0.6f), current);

    g.setColour(current ? theme.accentText : theme.text);
    g.setFont(ui::font(15.0f, current ? ui::Weight::semibold : ui::Weight::regular));
    g.drawText(library.nameAt(row), 68, 0, width - 110, height, juce::Justification::centredLeft, true);

    if (current)
        ui::drawJewelLed(g, { (float) width - 24.0f, (float) height * 0.5f }, 5.0f, true, theme.accent);
}

void PresetsPage::listBoxItemDoubleClicked(int, const juce::MouseEvent&)
{
    loadSelected();
}

void PresetsPage::loadSelected()
{
    const int row = list.getSelectedRow();
    auto& library = processor.getRig().getLibrary();

    if (row < 0 || row >= library.size())
        return;

    juce::String error;

    if (! processor.getRig().loadPresetFile(library.fileAt(row), error))
        message = error;
    else
        message = error; // warnings, if any

    refresh();
}

void PresetsPage::paint(juce::Graphics& g)
{
    auto area = getLocalBounds();
    drawCard(g, area.removeFromLeft(480), "Presets");
    area.removeFromLeft(16);
    drawCard(g, area, "MIDI");
    ui::drawRecess(g, list.getBounds().toFloat().expanded(1.0f), 8.0f); // the list sits in a pocket in the panel

    if (message.isNotEmpty())
    {
        g.setColour(ui::currentTheme().bad);
        g.setFont(ui::font(12.5f));
        g.drawFittedText(message, getLocalBounds().withWidth(480).reduced(18, 0).removeFromBottom(70).removeFromTop(24), juce::Justification::centredLeft,
                         2);
    }
}

void PresetsPage::resized()
{
    auto area = getLocalBounds();
    auto left = area.removeFromLeft(480).reduced(18, 14);
    left.removeFromTop(30);
    auto buttons = left.removeFromBottom(36);
    load.setBounds(buttons.removeFromLeft(100));
    buttons.removeFromLeft(8);
    saveAs.setBounds(buttons.removeFromLeft(150));
    buttons.removeFromLeft(8);
    folder.setBounds(buttons.removeFromLeft(150));
    left.removeFromBottom(36);
    list.setBounds(left);

    area.removeFromLeft(16);
    auto right = area.reduced(18, 14);
    right.removeFromTop(30);
    midi.setBounds(right.removeFromTop(right.getHeight() / 2));
    right.removeFromTop(14);
    auto top = right.removeFromTop(28);
    clearMonitor.setBounds(top.removeFromRight(70));
    right.removeFromTop(6);
    monitor.setBounds(right);
}

//==============================================================================
SettingsPage::SettingsPage(PluginProcessor& processorToUse, const juce::String& theme, float scale)
    : processor(processorToUse),
      inputChannelAttachment(processorToUse.getParameters(), params::id::inputChannel, inputChannel),
      calibrateAttachment(processorToUse.getParameters(), params::id::calibrationOn, calibrate),
      tunerMuteAttachment(processorToUse.getParameters(), params::id::tunerMute, tunerMute),
      followHostAttachment(processorToUse.getParameters(), params::id::tempoFollowsHost, followHost),
      interfaceLevel(processorToUse, params::id::calibrationInputDbu, "Interface level"),
      tunerReference(processorToUse, params::id::tunerReference, "A4"),
      tempo(processorToUse, params::id::tempo, "Tempo"),
      metronomeAttachment(processorToUse.getParameters(), params::id::metronomeOn, metronome),
      metronomeLevel(processorToUse, params::id::metronomeLevel, "Level"),
      metronomeAccentAttachment(processorToUse.getParameters(), params::id::metronomeAccent, metronomeAccent)
{
    // Theme: two buttons, the active one lit.
    for (auto* b : { &dark, &light })
    {
        b->setClickingTogglesState(false);
        b->setRadioGroupId(17);
        addAndMakeVisible(b);
    }

    dark.setToggleState(theme == "Dark", juce::dontSendNotification);
    light.setToggleState(theme == "Light", juce::dontSendNotification);
    dark.onClick = [this] { if (onThemeChange) onThemeChange("Dark"); };
    light.onClick = [this] { if (onThemeChange) onThemeChange("Light"); };

    for (int i = 0; i < (int) std::size(scales); ++i)
        size.addItem(juce::String(juce::roundToInt(scales[i] * 100.0f)) + "%", i + 1);

    int closest = 0;

    for (int i = 0; i < (int) std::size(scales); ++i)
        if (std::abs(scales[i] - scale) < std::abs(scales[closest] - scale))
            closest = i;

    size.setSelectedItemIndex(closest, juce::dontSendNotification);
    size.onChange = [this]
    {
        if (onScaleChange)
            onScaleChange(scales[(size_t) juce::jlimit(0, (int) std::size(scales) - 1, size.getSelectedItemIndex())]);
    };

    // The choice items must exist before the attachment shows the value.
    if (auto* choice = dynamic_cast<juce::AudioParameterChoice*>(processor.getParameters().getParameter(params::id::inputChannel)))
    {
        inputChannel.addItemList(choice->choices, 1);
        inputChannel.setSelectedItemIndex(choice->getIndex(), juce::dontSendNotification);
    }

    // The choice items must exist before the attachment shows the value.
    metronomeAccent.addItemList(params::metronomeAccents, 1);

    if (auto* choice = dynamic_cast<juce::AudioParameterChoice*>(processor.getParameters().getParameter(params::id::metronomeAccent)))
        metronomeAccent.setSelectedItemIndex(choice->getIndex(), juce::dontSendNotification);

    metronome.setTooltip("Clicks on the beat: the host's beat while it plays, otherwise the Tempo. Always off when the plugin opens. Right-click: MIDI Learn");
    metronomeAccent.setTooltip("A higher click on the first beat of every bar");

    for (juce::Component* lever : std::initializer_list<juce::Component*> { &calibrate, &tunerMute, &followHost, &metronome })
        ui::letHardwareOverhang(*lever);

    for (auto* knob : { &interfaceLevel, &tunerReference, &tempo, &metronomeLevel })
        knob->setCompact(true);

    tap.setTooltip("Tap tempo: click on the beat. Sets the tempo, and the time of delays set to Free. Right-click: MIDI Learn");
    tap.onClick = [this] { processor.tapTempo(); };

    bluetooth.onClick = [] { platform::pairBluetoothMidi(); };
    bluetooth.setVisible(processor.wrapperType == juce::AudioProcessor::wrapperType_Standalone && juce::BluetoothMidiDevicePairingDialogue::isAvailable());

    for (juce::Component* c : std::initializer_list<juce::Component*> { &size, &inputChannel, &calibrate, &tunerMute, &followHost, &interfaceLevel,
                                                                        &tunerReference, &tempo, &tap, &metronome,
                                                                        &metronomeLevel, &metronomeAccent, &beatLight })
        addAndMakeVisible(c);

    addChildComponent(bluetooth);

#if DSG_TOUCH_DEVICE
    size.setVisible(false); // the screen decides
#endif
    audioSettings.onClick = [this]
    {
        if (auto panel = platform::audioSettingsFactory()())
            juce::CallOutBox::launchAsynchronously(std::move(panel), audioSettings.getScreenBounds(), nullptr);
    };
    addChildComponent(audioSettings);
    audioSettings.setVisible(platform::audioSettingsFactory() != nullptr);

    // About: HyperlinkButton opens its URL in the system browser.
    for (auto* link : { &projectLink, &licenceLink, &thirdPartyLink, &tone3000Link })
    {
        link->setFont(linkFont(), false, juce::Justification::centredLeft);
        addAndMakeVisible(link);
    }

    projectLink.setTooltip("Home page and complete source code (opens in your browser)");
    licenceLink.setTooltip("The GNU Affero General Public License, version 3 (opens in your browser)");
    thirdPartyLink.setTooltip("Everything this plugin is built with, and their licences (opens in your browser)");
}

void SettingsPage::TapButton::mouseDown(const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
    {
        MidiTarget target;
        target.kind = MidiTarget::Kind::tapTempo;
        showMidiLearnMenu(processor, target, this);
        return;
    }

    juce::TextButton::mouseDown(e);
}

void SettingsPage::MetronomeSwitch::mouseDown(const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
    {
        showMidiLearnMenu(processor, { MidiTarget::Kind::parameter, 0, params::id::metronomeOn }, this);
        return;
    }

    juce::ToggleButton::mouseDown(e);
}

void SettingsPage::BeatLight::timerCallback()
{
    const int beat = processor.getMetronomeBeats();
    const double now = juce::Time::getMillisecondCounterHiRes();

    if (beat != lastBeat)
    {
        lastBeat = beat;
        accent = processor.lastMetronomeBeatWasAccent();
        litUntil = now + 110.0;
        repaint();
    }
    else if (litUntil > 0.0 && now > litUntil)
    {
        litUntil = 0.0;
        repaint();
    }
}

void SettingsPage::BeatLight::paint(juce::Graphics& g)
{
    const bool lit = litUntil > 0.0;
    const auto colour = accent ? juce::Colour(0xffffc23d) : juce::Colour(0xffff2e93);
    ui::drawJewelLed(g, getLocalBounds().toFloat().getCentre(), (float) getHeight() * 0.3f, lit, colour);
}

void SettingsPage::paint(juce::Graphics& g)
{
    auto area = getLocalBounds();
    auto left = area.removeFromLeft(area.getWidth() / 2 - 8);
    area.removeFromLeft(16);

    auto appearance = left.removeFromTop(150);
    drawCard(g, appearance, "Appearance");
    sectionLabel(g, appearance.reduced(18, 0).withTrimmedTop(48).withHeight(20), "Theme");

    if (size.isVisible() || audioSettings.isVisible())
        sectionLabel(g, appearance.reduced(18, 0).withTrimmedTop(48).withHeight(20).withTrimmedLeft(260), size.isVisible() ? "Window size" : "Audio");

    left.removeFromTop(16);
    auto input = left.removeFromTop(220);
    drawCard(g, input, "Input");
    sectionLabel(g, input.reduced(18, 0).withTrimmedTop(48).withHeight(20), "Guitar on");

    left.removeFromTop(16);
    drawCard(g, left, "Tuner and tempo");

    auto midi = area.removeFromTop(150);
    drawCard(g, midi, "MIDI devices");
    sectionLabel(g, midi.reduced(18, 0).withTrimmedTop(48).withHeight(40),
                 bluetooth.isVisible() ? "Bluetooth controllers" : "MIDI inputs are chosen by the host (REAPER: Settings > MIDI Devices)");

    area.removeFromTop(16);
    auto click = area.removeFromTop(170);
    drawCard(g, click, "Metronome");
    sectionLabel(g, click.reduced(18, 0).withTrimmedTop(48).withHeight(20).withTrimmedLeft(330), "Accent");

    area.removeFromTop(16);
    drawCard(g, area, "About");
    const auto& theme = ui::currentTheme();
    const auto rows = aboutRows(area);

    // The credit NOTICE.md asks every copy to keep (its URL is the link under it), and the version.
    g.setColour(theme.text);
    g.setFont(ui::font(16.0f, ui::Weight::semibold));
    g.drawText(credits::byLine(), rows.title, juce::Justification::centredLeft);
    g.setColour(theme.dimText);
    g.setFont(ui::font(13.0f, ui::Weight::medium));
    g.drawText("Version " + juce::String(identity::version), rows.title, juce::Justification::centredRight);

    // The AGPLv3's "Appropriate Legal Notices": copyright, no warranty, the licence (link below) and where the source is.
    auto body = rows.body;
    const int licenceHeight = drawParagraph(g, body,
                                            credits::copyright() + ". Free software under the GNU AGPLv3: you may use, share and change it, "
                                                "with no warranty. The complete source code is at the link above.",
                                            ui::font(14.0f), theme.text);
    body.removeFromTop(licenceHeight + 8);

    drawParagraph(g, body,
                  "Built with JUCE, NeuralAmpModelerCore (with Eigen, nlohmann/json and AudioDSPTools), Signalsmith Stretch and Linear, "
                  "and the Inter and Metal Mania fonts. Starter amps: NAM captures by Tim R, Phillipe P and Helga B (NAM_models); "
                  "starter cabs: IRs by Adventure Kid. FretMap's guitar: University of Iowa Electronic Music Studios, edited by Nicholaus P. Brosowsky (CC BY 3.0). Powered by TONE3000: each TONE3000 tone belongs to its creator, "
                  "and its licence is shown with it.",
                  ui::font(13.0f), theme.dimText);
}

void SettingsPage::resized()
{
    auto area = getLocalBounds();
    auto left = area.removeFromLeft(area.getWidth() / 2 - 8);
    area.removeFromLeft(16);

    auto appearance = left.removeFromTop(150).reduced(18, 0).withTrimmedTop(74);
    auto themeRow = appearance.removeFromTop(36);
    dark.setBounds(themeRow.removeFromLeft(110));
    themeRow.removeFromLeft(8);
    light.setBounds(themeRow.removeFromLeft(110));
    size.setBounds(themeRow.withTrimmedLeft(24).removeFromLeft(140));
    audioSettings.setBounds(themeRow.withTrimmedLeft(24).removeFromLeft(170));

    left.removeFromTop(16);
    auto input = left.removeFromTop(220).reduced(18, 0).withTrimmedTop(74);
    inputChannel.setBounds(input.removeFromTop(34).removeFromLeft(220));
    input.removeFromTop(12);
    auto calibrationRow = input.removeFromTop(110);
    calibrate.setBounds(calibrationRow.removeFromLeft(200).withSizeKeepingCentre(200, 28));
    interfaceLevel.setBounds(calibrationRow.removeFromLeft(110));

    left.removeFromTop(16);
    auto tunerArea = left.reduced(18, 0).withTrimmedTop(44);
    auto knobs = tunerArea.removeFromLeft(220).removeFromTop(110);
    tunerReference.setBounds(knobs.removeFromLeft(100));
    knobs.removeFromLeft(10);
    tempo.setBounds(knobs.removeFromLeft(100));
    tunerArea.removeFromLeft(16);
    tunerArea.removeFromTop(22);
    tunerMute.setBounds(tunerArea.removeFromTop(32).removeFromLeft(220));
    followHost.setBounds(tunerArea.removeFromTop(32).removeFromLeft(220));
    tunerArea.removeFromTop(6);
    tap.setBounds(tunerArea.removeFromTop(34).removeFromLeft(110));

    auto midi = area.removeFromTop(150).reduced(18, 0).withTrimmedTop(92);
    bluetooth.setBounds(midi.removeFromTop(34).removeFromLeft(210));

    area.removeFromTop(16);
    auto click = area.removeFromTop(170).reduced(18, 0).withTrimmedTop(44);
    auto clickRow = click.removeFromTop(110);
    beatLight.setBounds(clickRow.removeFromLeft(28).withSizeKeepingCentre(28, 28));
    clickRow.removeFromLeft(6);
    metronome.setBounds(clickRow.removeFromLeft(160).withSizeKeepingCentre(160, 28));
    metronomeLevel.setBounds(clickRow.removeFromLeft(100));
    clickRow.removeFromLeft(36);
    metronomeAccent.setBounds(clickRow.removeFromLeft(150).withTrimmedTop(32).removeFromTop(32));

    area.removeFromTop(16);
    const auto rows = aboutRows(area);
    // HyperlinkButton insets its text by 1 pixel: start 1 pixel early so it lines up with the painted text.
    projectLink.setBounds(rows.project.translated(-1, 0));
    projectLink.changeWidthToFitText();

    auto links = rows.links.translated(-1, 0);

    for (auto* link : { &licenceLink, &thirdPartyLink, &tone3000Link })
    {
        link->setBounds(links);
        link->changeWidthToFitText();
        links.removeFromLeft(link->getWidth() + 20);
    }
}

} // namespace dsg
