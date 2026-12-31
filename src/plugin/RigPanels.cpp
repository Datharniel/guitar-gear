#include "plugin/RigPanels.h"

#include "engine/PedalCatalog.h"

#include "plugin/Parameters.h"
#include "plugin/PluginProcessor.h"
#include "plugin/Rig.h"
#include "plugin/Platform.h"
#include "ui/Fonts.h"
#include "ui/Painters.h"
#include "ui/PedalArt.h"
#include "ui/Theme.h"

#include <juce_audio_utils/juce_audio_utils.h>

#include <algorithm>
#include <tuple>

namespace dsg
{

namespace
{
const ui::Theme& theme()
{
    return ui::currentTheme();
}

/** The preset bar sits on the header's rack panel, which is dark in both themes. */
const ui::Theme& rackTheme()
{
    static const ui::Theme dark = ui::Theme::dark();
    return dark;
}

juce::Font uiFont(float height, int style = juce::Font::plain)
{
    return ui::font(height, (style & juce::Font::bold) != 0 ? ui::Weight::semibold : ui::Weight::regular);
}

const char* modeName(SwitchMode mode)
{
    switch (mode)
    {
        case SwitchMode::anyMessage: return "Every message";
        case SwitchMode::onOff: return "Above 0 = on, 0 = off";
        case SwitchMode::toggleEvery: return "Toggle on every message";
        case SwitchMode::togglePress: return "Toggle on press (ignore release)";
    }

    return "";
}

juce::String targetName(PluginProcessor& processor, const MidiTarget& target)
{
    if (target.kind == MidiTarget::Kind::scene)
        return "Scene " + juce::String(target.index + 1) + " (" + processor.getRig().getPreset().scenes[(size_t) target.index].name + ")";

    if (target.kind == MidiTarget::Kind::parameter)
        if (auto* parameter = processor.getParameters().getParameter(target.parameterId))
            return parameter->getName(64);

    return target.describe();
}

/**
    Teaches the plugin an expression pedal's travel: heel down, then toe down, with the pedal's live value on a
    small screen. Pedals that never reach 0 or 127, or run backwards, then sweep the whole range.
*/
class PedalCalibration final : public juce::Component,
                               private juce::Timer
{
public:
    PedalCalibration(PluginProcessor& processorToUse, const MidiMapping& mappingToCalibrate)
        : processor(processorToUse), mapping(mappingToCalibrate)
    {
        action.onClick = [this] { next(); };
        reset.onClick = [this]
        {
            store(0, 127);
            step = 0;
            message = "Back to the full 0 to 127.";
            refresh();
        };
        reset.setTooltip("Forget the calibration: 0 to 127, heel to toe");

        addAndMakeVisible(action);
        addAndMakeVisible(reset);
        setSize(400, 236);
        refresh();
        startTimerHz(30);
    }

    void paint(juce::Graphics& g) override
    {
        const auto& t = theme();
        auto area = getLocalBounds().toFloat();
        ui::drawPanel(g, area, {}, 10.0f);
        area = area.reduced(20.0f, 16.0f);

        g.setColour(t.accentText);
        g.setFont(uiFont(17.0f, juce::Font::bold));
        g.drawText("Calibrate the expression pedal", area.removeFromTop(24.0f), juce::Justification::centredLeft);

        g.setColour(t.dimText);
        g.setFont(uiFont(13.0f));
        g.drawFittedText(instruction(), area.removeFromTop(40.0f).toNearestInt(), juce::Justification::topLeft, 2);

        // The pedal's live value, with the heel and toe marks once set.
        auto screen = area.removeFromTop(62.0f);
        ui::drawGlassScreen(g, screen, 6.0f);
        auto inside = screen.reduced(12.0f, 8.0f);
        const auto readout = inside.removeFromLeft(96.0f);
        ui::drawScreenText(g, "CC " + juce::String(mapping.source.number) + " = " + (value >= 0 ? juce::String(value) : juce::String("--")),
                           readout, juce::Justification::centredLeft, t.accentText);

        const auto bar = inside.withSizeKeepingCentre(inside.getWidth(), 8.0f);
        g.setColour(juce::Colours::white.withAlpha(0.12f));
        g.fillRoundedRectangle(bar, 4.0f);
        const auto at = [&bar](int v) { return bar.getX() + bar.getWidth() * (float) v / 127.0f; };

        if (value >= 0)
        {
            g.setColour(t.accent);
            g.fillRoundedRectangle(bar.withWidth(std::max(8.0f, at(value) - bar.getX())), 4.0f);
        }

        g.setFont(uiFont(11.0f));

        // Heel marked below the bar, toe above, so they never sit on each other.
        for (const auto& [mark, label, below] : { std::tuple { heel, "heel", true }, std::tuple { toe, "toe", false } })
        {
            if (mark < 0)
                continue;

            g.setColour(t.text);
            g.fillRect(at(mark) - 1.0f, below ? bar.getY() : bar.getY() - 5.0f, 2.0f, bar.getHeight() + 5.0f);
            g.drawText(label, juce::Rectangle<float>(40.0f, 12.0f).withCentre({ at(mark), below ? bar.getBottom() + 11.0f : bar.getY() - 11.0f }),
                       juce::Justification::centred);
        }

        if (message.isNotEmpty())
        {
            area.removeFromTop(8.0f);
            g.setColour(problem ? t.warning : t.dimText);
            g.setFont(uiFont(12.5f));
            g.drawFittedText(message, area.removeFromTop(32.0f).toNearestInt(), juce::Justification::topLeft, 2);
        }
    }

    void resized() override
    {
        auto row = getLocalBounds().reduced(20, 16).removeFromBottom(30);
        action.setBounds(row.removeFromRight(120));
        reset.setBounds(row.removeFromLeft(150));
    }

private:
    juce::String instruction() const
    {
        if (step == 0)
            return "1. Rock the pedal all the way back (heel down), then press Set heel.";

        if (step == 1)
            return "2. Now push it all the way forward (toe down), then press Set toe.";

        return "Done: the pedal's travel now moves the whole range. Learning the pedal again starts over.";
    }

    void next()
    {
        if (step == 2)
        {
            if (auto* box = findParentComponentOfClass<juce::CallOutBox>())
                box->dismiss();

            return;
        }

        problem = false;
        message.clear();

        if (value < 0)
        {
            problem = true;
            message = "Nothing received from " + mapping.source.describe(false) + " yet: move the pedal.";
        }
        else if (step == 0)
        {
            heel = value;
            toe = -1;
            step = 1;
        }
        else if (value == heel)
        {
            problem = true;
            message = "Heel and toe sent the same value (" + juce::String(value) + "): push the pedal all the way forward.";
        }
        else
        {
            toe = value;
            store(heel, toe);
            step = 2;
            message = "Heel sends " + juce::String(heel) + ", toe sends " + juce::String(toe) + ".";
        }

        refresh();
    }

    void store(int heelValue, int toeValue)
    {
        auto changed = mapping;
        changed.heelValue = (std::uint8_t) heelValue;
        changed.toeValue = (std::uint8_t) toeValue;
        changed.invert = false; // the calibration knows which way round it goes
        processor.getRig().updateMapping(mapping, changed);
        mapping = changed;

        if (! mapping.isCalibrated())
            heel = toe = -1;
    }

    void refresh()
    {
        action.setButtonText(step == 0 ? "Set heel" : step == 1 ? "Set toe" : "Close");
        reset.setEnabled(mapping.isCalibrated());
        repaint();
    }

    void timerCallback() override
    {
        if (const int now = processor.getLastControllerValue(mapping.source.number); now != value)
        {
            value = now;
            repaint();
        }
    }

    PluginProcessor& processor;
    MidiMapping mapping;
    juce::TextButton action, reset { "Reset to 0-127" };
    int step = 0, value = -1;
    int heel = mapping.isCalibrated() ? mapping.heelValue : -1, toe = mapping.isCalibrated() ? mapping.toeValue : -1;
    juce::String message;
    bool problem = false;
};

} // namespace

void promptForText(std::unique_ptr<juce::AlertWindow>& holder, const juce::String& title, const juce::String& initial,
                   const juce::String& okText, std::function<void(const juce::String&)> onOk)
{
    holder = std::make_unique<juce::AlertWindow>(title, juce::String(), juce::MessageBoxIconType::NoIcon);
    holder->addTextEditor("text", initial);
    holder->addButton(okText, 1, juce::KeyPress(juce::KeyPress::returnKey));
    holder->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));

    auto* window = holder.get();
    window->enterModalState(true, juce::ModalCallbackFunction::create([window, &holder, onOk](int result)
    {
        const auto text = window->getTextEditorContents("text");

        if (result == 1)
            onOk(text);

        // Delete the window after this callback has returned.
        juce::MessageManager::callAsync([&holder, window]
        {
            if (holder.get() == window)
                holder.reset();
        });
    }), false);
}

std::unique_ptr<juce::Component> createPedalCalibration(PluginProcessor& processor, const MidiMapping& mapping)
{
    return std::make_unique<PedalCalibration>(processor, mapping);
}

//==============================================================================
void showMidiLearnMenu(PluginProcessor& processor, const MidiTarget& target, juce::Component* anchor)
{
    auto& rig = processor.getRig();
    const auto mappings = rig.mappingsFor(target);
    const bool startAtOne = rig.getMidiSettings().programNumbersStartAtOne;

    juce::PopupMenu menu;
    menu.addSectionHeader("MIDI: " + targetName(processor, target));
    const bool pedal = target.kind == MidiTarget::Kind::expression;
    menu.addItem(pedal ? "Learn MIDI... (then rock the pedal from heel to toe)" : "Learn MIDI... (then press a footswitch or move a controller)",
                 [&processor, target]
    {
        processor.startMidiLearn(target);
        processor.bumpStatusVersion();
    });

    for (const auto& mapping : mappings)
    {
        menu.addSeparator();
        menu.addItem("Mapped to " + mapping.source.describe(startAtOne), false, false, nullptr);

        juce::PopupMenu modes;

        for (auto mode : { SwitchMode::anyMessage, SwitchMode::onOff, SwitchMode::toggleEvery, SwitchMode::togglePress })
        {
            modes.addItem(modeName(mode), true, mapping.mode == mode, [&processor, mapping, mode]
            {
                auto changed = mapping;
                changed.mode = mode;
                processor.getRig().updateMapping(mapping, changed);
            });
        }

        menu.addSubMenu("How the message is read", modes);

        if (target.kind == MidiTarget::Kind::parameter || target.kind == MidiTarget::Kind::expression)
        {
            menu.addItem("Invert", true, mapping.invert, [&processor, mapping]
            {
                auto changed = mapping;
                changed.invert = ! changed.invert;
                processor.getRig().updateMapping(mapping, changed);
            });
        }

        // Knobs and switches: this preset's own, or the same in every preset.
        if (target.kind == MidiTarget::Kind::parameter)
        {
            const bool inPreset = rig.isInPreset(mapping);
            menu.addItem("Only in this preset", true, inPreset,
                         [&processor, mapping, inPreset] { processor.getRig().setMappingInPreset(mapping, ! inPreset); });
        }

        // A pedal that does not reach 0 and 127, or runs backwards: teach the plugin its heel and toe.
        if (pedal && mapping.source.type == MidiSource::Type::controlChange)
        {
            const auto calibration = mapping.isCalibrated()
                                         ? " (heel " + juce::String(mapping.heelValue) + ", toe " + juce::String(mapping.toeValue) + ")"
                                         : juce::String();
            menu.addItem("Calibrate heel and toe..." + calibration,
                         [&processor, mapping, safeAnchor = juce::Component::SafePointer<juce::Component>(anchor)]
            {
                if (safeAnchor == nullptr)
                    return;

                auto* top = safeAnchor->getTopLevelComponent();
                auto& box = juce::CallOutBox::launchAsynchronously(createPedalCalibration(processor, mapping),
                                                                   top->getLocalArea(safeAnchor, safeAnchor->getLocalBounds()), top);
                box.setArrowSize(12.0f);
            });
        }

        menu.addItem("Remove MIDI mapping", [&processor, target] { processor.getRig().removeMappings(target); });
    }

    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(anchor));
}

//==============================================================================
PresetBar::PresetBar(PluginProcessor& processorToUse)
    : processor(processorToUse)
{
    previous.setTooltip("Previous preset");
    next.setTooltip("Next preset");
    name.setTooltip("Presets: load, save as new, open the preset folder");
    save.setTooltip("Save the active scene and the preset to its file");

    previous.onClick = [this] { processor.getRig().stepPreset(-1); };
    next.onClick = [this] { processor.getRig().stepPreset(1); };
    name.onClick = [this] { showPresetMenu(); };
    save.onClick = [this]
    {
        juce::String error;

        if (! processor.getRig().save(error) && error.isNotEmpty())
            juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, "Could not save", error);

        refresh();
    };

    for (juce::Component* c : std::initializer_list<juce::Component*> { &previous, &next, &name, &save })
        addAndMakeVisible(c);

    refresh();
}

void PresetDisplay::show(const juce::String& numberText, const juce::String& nameText, bool isModified)
{
    if (numberText == number && nameText == title && isModified == modified)
        return;

    number = numberText;
    title = nameText;
    modified = isModified;
    repaint();
}

void PresetDisplay::paintButton(juce::Graphics& g, bool highlighted, bool down)
{
    // The unit's display: the program number small on the left, the name glowing in the middle, and an
    // amber star after it while there are changes to save.
    const juce::Colour screenPink(0xffff4fa6), amber(0xffffc23d);
    const auto screen = getLocalBounds().toFloat().reduced(3.0f, 3.0f);
    ui::drawGlassScreen(g, screen, 5.0f, false);
    auto textArea = screen.reduced(9.0f, 0.0f);
    const float brightness = down ? 0.8f : highlighted ? 1.0f : 0.92f;

    if (number.isNotEmpty())
    {
        g.setFont(ui::font(11.0f, ui::Weight::bold, 0.1f));
        ui::drawScreenText(g, number.paddedLeft('0', 2), textArea.removeFromLeft(24.0f), juce::Justification::centredLeft, screenPink.withAlpha(0.55f), false);
    }

    textArea.removeFromRight(number.isNotEmpty() ? 24.0f : 0.0f); // keeps the name centred on the screen
    auto nameFont = ui::font(14.5f, ui::Weight::bold, 0.02f);
    const float starWidth = modified ? 14.0f : 0.0f;
    float width = juce::GlyphArrangement::getStringWidth(nameFont, title);

    if (width > textArea.getWidth() - starWidth)
    {
        nameFont = nameFont.withHeight(std::max(10.0f, nameFont.getHeight() * (textArea.getWidth() - starWidth) / width));
        width = std::min(textArea.getWidth() - starWidth, juce::GlyphArrangement::getStringWidth(nameFont, title));
    }

    const auto nameArea = textArea.withSizeKeepingCentre(width + 2.0f, textArea.getHeight()).translated(-starWidth * 0.5f, 0.0f);
    g.setFont(nameFont);
    ui::drawScreenText(g, title, nameArea, juce::Justification::centred, screenPink.withMultipliedBrightness(brightness));

    if (modified)
    {
        g.setFont(ui::font(15.0f, ui::Weight::bold));
        ui::drawScreenText(g, "*", { nameArea.getRight() + 2.0f, textArea.getY() + 2.0f, 12.0f, textArea.getHeight() }, juce::Justification::centred, amber);
    }
}

void PresetBar::refresh()
{
    auto& rig = processor.getRig();
    const bool modified = rig.isModified();
    const auto& preset = rig.getPreset();
    const auto number = preset.number >= 0 ? juce::String(preset.number + (rig.getMidiSettings().programNumbersStartAtOne ? 1 : 0)) : juce::String();

    name.show(number, preset.name, modified);
    name.setTooltip(modified ? "Unsaved changes: SAVE keeps them" : "Click for the preset list");
    save.setButtonText(modified ? "SAVE" : "Saved");
    save.setColour(juce::TextButton::buttonColourId, modified ? rackTheme().accent : rackTheme().raised);
    save.setColour(juce::TextButton::textColourOffId, modified ? juce::Colours::black : rackTheme().dimText);
    save.setEnabled(modified || rig.getPresetFile() == juce::File());
    repaint();
}

void PresetBar::showPresetMenu()
{
    auto& rig = processor.getRig();
    auto& library = rig.getLibrary();
    const bool startAtOne = rig.getMidiSettings().programNumbersStartAtOne;

    juce::PopupMenu menu;

    for (int i = 0; i < library.size(); ++i)
    {
        const auto file = library.fileAt(i);
        const auto number = library.numberAt(i) >= 0 ? juce::String(library.numberAt(i) + (startAtOne ? 1 : 0)) + "  " : juce::String();
        menu.addItem(number + library.nameAt(i), true, file == rig.getPresetFile(), [this, file]
        {
            juce::String error;

            if (! processor.getRig().loadPresetFile(file, error) || error.isNotEmpty())
                juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, "Preset", error);
        });
    }

    if (library.size() == 0)
        menu.addItem("No presets saved yet", false, false, nullptr);

    menu.addSeparator();
    menu.addItem("Save as new preset...", [this] { saveAsNew(); });
    menu.addItem("Open the preset folder", [&library]
    {
        library.getFolder().createDirectory();
        library.getFolder().startAsProcess();
    });

    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&name));
}

void PresetBar::saveAsNew()
{
    promptForText(prompt, "Save as new preset", processor.getRig().getPreset().name, "Save", [this](const juce::String& text)
    {
        juce::String error;

        if (! processor.getRig().saveAsNew(text, error))
            juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, "Could not save", error);

        refresh();
    });
}

void PresetBar::paint(juce::Graphics& g)
{
    // The keys and the display sit in a tray milled into the rack panel (dark in both themes).
    ui::drawRecess(g, getLocalBounds().toFloat().withTrimmedBottom(1.0f), 8.0f, true);
}

void PresetBar::resized()
{
    auto area = getLocalBounds().reduced(8, 5);
    previous.setBounds(area.removeFromLeft(32));
    area.removeFromLeft(4);
    next.setBounds(area.removeFromLeft(32));
    area.removeFromLeft(8);
    save.setBounds(area.removeFromRight(std::clamp(area.getWidth() / 4, 58, 140)));
    area.removeFromRight(8);
    name.setBounds(area);
}

//==============================================================================
class SceneBar::SceneButton final : public juce::TextButton
{
public:
    SceneButton(SceneBar& ownerToUse, int sceneIndex) : owner(ownerToUse), scene(sceneIndex)
    {
        setClickingTogglesState(false);
        setColour(juce::TextButton::buttonOnColourId, theme().accent);
        setColour(juce::TextButton::textColourOnId, juce::Colours::black);
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        dragging = false;

        if (e.mods.isPopupMenu())
            owner.showSceneMenu(scene);
        else
            juce::TextButton::mouseDown(e);
    }

    // Drag sideways to move the scene to another position.
    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
            return;

        if (! dragging && std::abs(e.getDistanceFromDragStartX()) > 10)
            dragging = true;

        if (dragging)
            owner.dragScene(scene, e.getEventRelativeTo(&owner).getPosition());
        else
            juce::TextButton::mouseDrag(e);
    }

    void mouseUp(const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
            return;

        if (dragging)
        {
            dragging = false;
            setState(juce::Button::buttonNormal);
            owner.dropScene(scene, e.getEventRelativeTo(&owner).getPosition());
            return;
        }

        juce::TextButton::mouseUp(e);
    }

    void mouseDoubleClick(const juce::MouseEvent&) override { owner.rename(scene); }

    /**
        One switch of a floor controller: a chrome footswitch, its jewel LED, and a scribble strip (a small
        glass screen) with the scene's number and name, glowing pink when the scene is active.
    */
    void paintButton(juce::Graphics& g, bool highlighted, bool down) override
    {
        const bool active = getToggleState();
        const juce::Colour pink(0xffff2e93), screenPink(0xffff4fa6);
        auto r = getLocalBounds().toFloat().reduced(1.0f, 1.5f);

        // The controller's panel for this switch: dark anodised metal with a bevel.
        g.setColour(juce::Colours::black.withAlpha(0.5f));
        g.fillRoundedRectangle(r.translated(0.0f, 2.0f), 7.0f);
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff2a2930).brighter(highlighted ? 0.08f : 0.0f), r.getX(), r.getY(), juce::Colour(0xff111014),
                                               r.getX(), r.getBottom(), false));
        g.fillRoundedRectangle(r, 7.0f);
        g.setColour(juce::Colours::white.withAlpha(0.12f));
        g.drawLine(r.getX() + 7.0f, r.getY() + 1.0f, r.getRight() - 7.0f, r.getY() + 1.0f, 1.0f);
        g.setColour(active ? pink.withAlpha(0.85f) : juce::Colours::black.withAlpha(0.7f));
        g.drawRoundedRectangle(r, 7.0f, active ? 1.4f : 1.0f);

        // Footswitch and LED on the left.
        const float switchRadius = std::min(13.0f, r.getHeight() * 0.38f);
        const juce::Point<float> footswitch { r.getX() + 6.0f + switchRadius, r.getCentreY() };
        ui::drawStompSwitch(g, footswitch, switchRadius, down);
        ui::drawJewelLed(g, { footswitch.x + switchRadius + 9.0f, r.getCentreY() }, 4.0f, active, pink);

        // The scribble strip.
        const auto strip = r.withTrimmedLeft(switchRadius * 2.0f + 26.0f).reduced(0.0f, r.getHeight() * 0.16f).withTrimmedRight(6.0f);
        ui::drawGlassScreen(g, strip, 4.0f, false);
        auto textArea = strip.reduced(6.0f, 0.0f);
        g.setFont(ui::font(10.0f, ui::Weight::bold, 0.1f));
        ui::drawScreenText(g, juce::String(scene + 1), textArea.removeFromLeft(12.0f), juce::Justification::centredLeft,
                           active ? screenPink : screenPink.withAlpha(0.4f), false);
        // The name at 13.5 pt, smaller if it would not fit the strip.
        auto nameFont = ui::font(13.5f, active ? ui::Weight::bold : ui::Weight::semibold);
        const float width = juce::GlyphArrangement::getStringWidth(nameFont, getButtonText());

        if (width > textArea.getWidth() - 4.0f)
            nameFont = nameFont.withHeight(std::max(9.5f, nameFont.getHeight() * (textArea.getWidth() - 4.0f) / width));

        g.setFont(nameFont);
        ui::drawScreenText(g, getButtonText(), textArea, juce::Justification::centred, active ? screenPink : juce::Colour(0xffd9d6de).withAlpha(0.75f), active);
    }

private:
    SceneBar& owner;
    int scene;
    bool dragging = false;
};

SceneBar::SceneBar(PluginProcessor& processorToUse)
    : processor(processorToUse)
{
    for (int i = 0; i < params::numScenes; ++i)
    {
        auto button = std::make_unique<SceneButton>(*this, i);
        button->onClick = [this, i] { processor.getRig().selectScene(i); refresh(); };
        button->setTooltip("Click: select. Drag sideways: move. Double-click: rename. Right-click: copy, move, MIDI, expression pedal.");
        addAndMakeVisible(*button);
        buttons.push_back(std::move(button));
    }

    refresh();
}

SceneBar::~SceneBar() = default;

void SceneBar::refresh()
{
    auto& rig = processor.getRig();
    const int active = rig.getActiveScene();
    const bool modified = rig.isSceneModified();

    for (int i = 0; i < (int) buttons.size(); ++i)
    {
        auto label = rig.getPreset().scenes[(size_t) i].name;

        if (i == active && modified)
            label << " *";

        buttons[(size_t) i]->setButtonText(label);
        buttons[(size_t) i]->setToggleState(i == active, juce::dontSendNotification);
    }
}

void SceneBar::rename(int scene)
{
    promptForText(prompt, "Rename scene " + juce::String(scene + 1), processor.getRig().getPreset().scenes[(size_t) scene].name,
                  "Rename", [this, scene](const juce::String& text)
                  {
                      processor.getRig().renameScene(scene, text);
                      refresh();
                  });
}

void SceneBar::showSceneMenu(int scene)
{
    auto& rig = processor.getRig();
    juce::PopupMenu menu;
    menu.addSectionHeader("Scene " + juce::String(scene + 1) + ": " + rig.getPreset().scenes[(size_t) scene].name);
    menu.addItem("Rename...", [this, scene] { rename(scene); });

    juce::PopupMenu copyTo;

    for (int other = 0; other < params::numScenes; ++other)
        if (other != scene)
            copyTo.addItem("Scene " + juce::String(other + 1) + " (" + rig.getPreset().scenes[(size_t) other].name + ")",
                           [this, scene, other] { processor.getRig().copyScene(scene, other); refresh(); });

    menu.addSubMenu("Copy this scene to", copyTo);
    menu.addItem("Move left", scene > 0, false, [this, scene] { processor.getRig().moveScene(scene, scene - 1); refresh(); });
    menu.addItem("Move right", scene < params::numScenes - 1, false, [this, scene] { processor.getRig().moveScene(scene, scene + 1); refresh(); });

    // Expression pedal target for this scene: any continuous parameter, the usual ones first.
    juce::PopupMenu expression;
    const auto current = rig.getPreset().scenes[(size_t) scene].expressionTarget;
    const bool learned = ! rig.mappingsFor({ MidiTarget::Kind::expression, 0, {} }).empty();
    expression.addItem(learned ? "Expression pedal MIDI..." : "Learn the expression pedal first (click, then move it)...", [this, scene]
    {
        showMidiLearnMenu(processor, { MidiTarget::Kind::expression, 0, {} }, buttons[(size_t) scene].get());
    });
    expression.addItem("Use this scene's choice in every scene", true, false, [this, current]
    {
        for (int other = 0; other < params::numScenes; ++other)
            processor.getRig().setExpressionTarget(other, current);
    });
    expression.addSeparator();
    expression.addItem("Auto: the foot pedal that is on (Wah, Yowl or Tiptoe)", true, current.isEmpty(),
                       [this, scene] { processor.getRig().setExpressionTarget(scene, {}); });
    expression.addItem("None", true, current == expressionNone, [this, scene] { processor.getRig().setExpressionTarget(scene, expressionNone); });

    const auto addTarget = [this, scene, &current](juce::PopupMenu& to, const juce::String& parameterId, const juce::String& label)
    {
        to.addItem(label, true, current == parameterId,
                   [this, scene, parameterId] { processor.getRig().setExpressionTarget(scene, parameterId); });
    };

    const auto isContinuous = [this](const juce::String& parameterId)
    {
        const int index = processor.parameterIndex(parameterId);
        return index >= 0 && dynamic_cast<juce::AudioParameterFloat*>(processor.parameterAt(index)) != nullptr;
    };

    addTarget(expression, "wah_position", "Wah Position");
    addTarget(expression, "vol_volume", "Volume");
    addTarget(expression, "yowl_position", "Whammy Position");
    expression.addSeparator();

    juce::PopupMenu chain;

    for (int i = 0; i < processor.numParameters(); ++i)
    {
        auto* parameter = processor.parameterAt(i);
        const auto parameterId = parameter->getParameterID();

        if (dynamic_cast<juce::AudioParameterFloat*>(parameter) != nullptr && params::scopeOf(parameterId) != params::Scope::rig
            && parameterId != params::id::tempo)
        {
            if (! findPedalParameter(parameterId))
                addTarget(chain, parameterId, parameter->getName(64));
        }
    }

    expression.addSubMenu("Input, gate, amp, cab and output", chain);

    // Every pedal; its second and third copies only while they are on the board.
    const auto& layout = processor.getRig().getBoardLayout();

    for (int u = 0; u < numPedalUnits; ++u)
    {
        const auto unit = PedalUnit::fromIndex(u);

        if (unit.copy > 0 && ! layout.contains(unit))
            continue;

        const auto& pedal = describe(unit.type);
        const auto& info = unitInfo(unit);
        juce::PopupMenu controls;

        for (size_t k = 0; k < pedal.parameters.size(); ++k)
            if (isContinuous(pedal.parameters[k].id))
                addTarget(controls, info.parameterIds[(int) k], pedal.parameters[k].name);

        expression.addSubMenu(info.typeName + " (" + info.displayName + ")", controls);
    }

    menu.addSubMenu("Expression pedal controls", expression);
    menu.addSeparator();
    menu.addItem("MIDI for this scene...", [this, scene]
    {
        showMidiLearnMenu(processor, { MidiTarget::Kind::scene, scene, {} }, buttons[(size_t) scene].get());
    });

    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(buttons[(size_t) scene].get()));
}

int SceneBar::dropIndexFor(juce::Point<int> position) const
{
    // The position under the pointer: the scene lands there, and the others shift.
    for (int i = 0; i < (int) buttons.size(); ++i)
        if (position.x < buttons[(size_t) i]->getRight())
            return i;

    return (int) buttons.size() - 1;
}

void SceneBar::dragScene(int scene, juce::Point<int> position)
{
    draggedScene = scene;
    dropIndex = dropIndexFor(position);
    repaint();
}

void SceneBar::dropScene(int scene, juce::Point<int> position)
{
    const int to = dropIndexFor(position);
    draggedScene = dropIndex = -1;
    processor.getRig().moveScene(scene, to);
    refresh();
    repaint();
}

void SceneBar::paintOverChildren(juce::Graphics& g)
{
    if (draggedScene < 0 || dropIndex < 0 || dropIndex == draggedScene)
        return;

    // A pink bar on the side of the target where the scene will go.
    const auto target = buttons[(size_t) dropIndex]->getBounds().toFloat();
    const float x = dropIndex > draggedScene ? target.getRight() + 1.5f : target.getX() - 1.5f;
    g.setColour(juce::Colour(0xffff2e93));
    g.fillRoundedRectangle(x - 2.0f, target.getY() - 2.0f, 4.0f, target.getHeight() + 4.0f, 2.0f);
}

void SceneBar::resized()
{
    auto area = getLocalBounds();
    const int width = area.getWidth() / (int) buttons.size();

    for (auto& button : buttons)
        button->setBounds(area.removeFromLeft(width).reduced(3, 0));
}

//==============================================================================
MidiPanel::MidiPanel(PluginProcessor& processorToUse)
    : processor(processorToUse)
{
    title.setText("MIDI controller", juce::dontSendNotification);
    title.setFont(uiFont(15.0f, juce::Font::bold));
    title.setColour(juce::Label::textColourId, theme().accentText);

    programChangeMode.addItem("Program Change selects scenes 1-8", 1);
    programChangeMode.addItem("Program Change selects presets", 2);
    programChangeMode.onChange = [this]
    {
        auto settings = processor.getRig().getMidiSettings();
        settings.programChangeSelectsPresets = programChangeMode.getSelectedId() == 2;
        processor.getRig().setMidiSettings(settings);
    };

    programNumbering.addItem("Program numbers start at 0", 1);
    programNumbering.addItem("Program numbers start at 1", 2);
    programNumbering.onChange = [this]
    {
        auto settings = processor.getRig().getMidiSettings();
        settings.programNumbersStartAtOne = programNumbering.getSelectedId() == 2;
        processor.getRig().setMidiSettings(settings);
    };

    list.setModel(this);
    list.setRowHeight(20);
    list.setColour(juce::ListBox::backgroundColourId, juce::Colours::transparentBlack); // paint() mills a tray for it

    remove.onClick = [this]
    {
        const int row = list.getSelectedRow();
        const auto mappings = processor.getRig().allMappings();

        if (row >= 0 && row < (int) mappings.size())
            processor.getRig().updateMapping(mappings[(size_t) row].mapping, std::nullopt);
    };

    // This preset's footswitch mappings into other presets.
    copyToPresets.setTooltip("Give other presets this preset's own footswitch mappings (theirs are replaced).");
    copyToPresets.onClick = [this] { showCopyMenu(); };

    // The expression pedal: learn which controller it is (each scene chooses what it moves).
    expressionPedal.setTooltip("Learn your expression pedal: click Learn, then move the pedal. Each scene chooses what it controls (right-click a scene).");
    expressionPedal.onClick = [this] { showMidiLearnMenu(processor, { MidiTarget::Kind::expression, 0, {} }, &expressionPedal); };

    pairBluetooth.onClick = [] { juce::BluetoothMidiDevicePairingDialogue::open(); };
    pairBluetooth.setVisible(processor.wrapperType == juce::AudioProcessor::wrapperType_Standalone
                             && juce::BluetoothMidiDevicePairingDialogue::isAvailable());

    hint.setText(platform::menuGesture() + " any knob, switch or scene to learn MIDI.", juce::dontSendNotification);
    addAndMakeVisible(expressionPedal);
    addAndMakeVisible(copyToPresets);
    hint.setFont(uiFont(12.0f));
    hint.setColour(juce::Label::textColourId, theme().dimText);

    for (juce::Component* c : { (juce::Component*) &title, (juce::Component*) &programChangeMode, (juce::Component*) &programNumbering,
                                (juce::Component*) &list, (juce::Component*) &remove, (juce::Component*) &hint })
        addAndMakeVisible(c);

    addChildComponent(pairBluetooth);
    refresh();
}

void MidiPanel::refresh()
{
    const auto& settings = processor.getRig().getMidiSettings();
    const auto mappings = processor.getRig().allMappings();
    programChangeMode.setSelectedId(settings.programChangeSelectsPresets ? 2 : 1, juce::dontSendNotification);
    programNumbering.setSelectedId(settings.programNumbersStartAtOne ? 2 : 1, juce::dontSendNotification);
    list.updateContent();
    list.setVisible(! mappings.empty()); // paint() shows what to do instead
    remove.setEnabled(! mappings.empty());
    copyToPresets.setEnabled(! processor.getRig().getPreset().midiMappings.empty());
    hint.setText(mappings.empty() ? juce::String()
                                  : platform::menuGesture() + " a mapping to change it; select one and Remove to delete it.",
                 juce::dontSendNotification);
    list.repaint();
    repaint();
}

void MidiPanel::paint(juce::Graphics& g)
{
    // The mappings sit in a tray milled into the panel.
    const auto area = list.getBounds().toFloat();
    const auto& t = theme();
    ui::drawRecess(g, area.expanded(1.0f), 8.0f);

    if (list.isVisible())
        return;

    // No mappings yet: how to make one, with a footswitch drawn in the middle.

    const auto centre = area.getCentre().translated(0.0f, -22.0f);
    ui::drawStompSwitch(g, centre, 24.0f, false);
    g.setColour(t.text);
    g.setFont(ui::font(14.0f, ui::Weight::semibold));
    g.drawText("No footswitches learned yet", area.withTop(centre.y + 30.0f).withHeight(20.0f), juce::Justification::centred);
    g.setColour(t.dimText);
    g.setFont(ui::font(12.5f));
    g.drawText(platform::menuGesture() + " a scene, a knob, a switch or Tap, then press the footswitch.", area.withTop(centre.y + 50.0f).withHeight(18.0f),
               juce::Justification::centred);
}

int MidiPanel::getNumRows()
{
    return (int) processor.getRig().allMappings().size();
}

void MidiPanel::showCopyMenu()
{
    auto& rig = processor.getRig();
    auto& library = rig.getLibrary();
    juce::Array<juce::File> others;
    juce::PopupMenu menu;
    menu.addSectionHeader("Copy this preset's " + juce::String((int) rig.getPreset().midiMappings.size()) + " footswitch mappings to");

    for (int i = 0; i < library.size(); ++i)
        if (library.fileAt(i) != rig.getPresetFile())
            others.add(library.fileAt(i));

    menu.addItem(1, "Every other preset (" + juce::String(others.size()) + ")", ! others.isEmpty());
    menu.addSeparator();

    for (int i = 0; i < others.size(); ++i)
        menu.addItem(i + 2, library.nameAt(library.indexOfFile(others[i])));

    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&copyToPresets),
                       [safe = juce::Component::SafePointer<MidiPanel>(this), others](int result)
    {
        if (safe == nullptr || result <= 0)
            return;

        juce::Array<juce::File> files;

        if (result == 1)
            files = others;
        else
            files.add(others[result - 2]);

        const int written = safe->processor.getRig().copyMappingsTo(files);
        safe->hint.setText("Copied to " + juce::String(written) + (written == 1 ? " preset." : " presets."), juce::dontSendNotification);
    });
}

void MidiPanel::paintListBoxItem(int row, juce::Graphics& g, int width, int height, bool selected)
{
    const auto& settings = processor.getRig().getMidiSettings();
    const auto mappings = processor.getRig().allMappings();

    if (row < 0 || row >= (int) mappings.size())
        return;

    const auto& [mapping, inPreset] = mappings[(size_t) row];

    if (selected)
        g.fillAll(theme().accent.withAlpha(0.3f));

    // Where it lives, on the right: this preset only, or every preset.
    const int tagWidth = 90;
    g.setColour(inPreset ? theme().accentText : theme().dimText);
    g.setFont(uiFont(11.0f));
    g.drawText(inPreset ? "this preset" : "all presets", width - tagWidth - 6, 0, tagWidth, height, juce::Justification::centredRight);

    g.setColour(theme().text);
    g.setFont(uiFont(12.5f));
    g.drawText(mapping.source.describe(settings.programNumbersStartAtOne) + "  ->  " + targetName(processor, mapping.target),
               6, 0, width - tagWidth - 18, height, juce::Justification::centredLeft);
}

void MidiPanel::listBoxItemClicked(int row, const juce::MouseEvent& e)
{
    const auto mappings = processor.getRig().allMappings();

    if (e.mods.isPopupMenu() && row >= 0 && row < (int) mappings.size())
        showMidiLearnMenu(processor, mappings[(size_t) row].mapping.target, &list);
}

void MidiPanel::resized()
{
    auto area = getLocalBounds();
    auto top = area.removeFromTop(24);
    title.setBounds(top.removeFromLeft(140));
    pairBluetooth.setBounds(top.removeFromRight(170));
    area.removeFromTop(4);
    auto options = area.removeFromTop(26);
    programChangeMode.setBounds(options.removeFromLeft(options.getWidth() / 2).reduced(0, 1).withTrimmedRight(4));
    programNumbering.setBounds(options.reduced(0, 1));
    area.removeFromTop(6);
    auto bottom = area.removeFromBottom(24);
    remove.setBounds(bottom.removeFromRight(80));
    bottom.removeFromRight(6);
    copyToPresets.setBounds(bottom.removeFromRight(130));
    bottom.removeFromRight(6);
    expressionPedal.setBounds(bottom.removeFromRight(140));
    hint.setBounds(bottom);
    area.removeFromBottom(4);
    list.setBounds(area);
}

//==============================================================================
SetupWizard::SetupWizard(PluginProcessor& processorToUse, std::function<void()> onCloseToUse)
    : processor(processorToUse),
      onClose(std::move(onCloseToUse))
{
    const char* labels[] = { "1. A distortion amp capture (.nam), for amp slot A",
                             "2. A clean amp capture (.nam), for amp slot B",
                             "3. A cab impulse response (.wav), for cab slot A (optional: skip it for amp-cab captures)" };

    for (int i = 0; i < 3; ++i)
    {
        auto& step = steps[(size_t) i];
        step.label.setText(labels[i], juce::dontSendNotification);
        step.label.setFont(uiFont(15.0f));
        step.label.setColour(juce::Label::textColourId, theme().text);
        step.status.setFont(uiFont(13.0f));
        step.load.onClick = [this, i] { choose(i); };
        addAndMakeVisible(step.label);
        addAndMakeVisible(step.status);
        addAndMakeVisible(step.load);
    }

    done.onClick = [this] { onClose(); };
    addAndMakeVisible(done);
    refresh();
}

void SetupWizard::choose(int step)
{
    static juce::File folder = juce::File::getSpecialLocation(juce::File::userHomeDirectory).getChildFile("Downloads");
    const bool isAmp = step < 2;

    chooser = std::make_unique<juce::FileChooser>(isAmp ? "Choose an amp capture (.nam)" : "Choose a cab impulse response",
                                                  folder, platform::pickerPattern(isAmp ? "*.nam" : "*.wav;*.aif;*.aiff;*.flac"));
    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                         [this, step, isAmp](const juce::FileChooser& fc)
                         {
                             const auto file = platform::pickedFile(fc);

                             if (! file.existsAsFile())
                                 return;

                             folder = file.getParentDirectory();
                             processor.getRig().loadSlotFile(isAmp ? SlotKind::amp : SlotKind::cab, isAmp ? step : 0, file);
                             refresh();
                         });
}

void SetupWizard::refresh()
{
    const SlotKind kinds[] = { SlotKind::amp, SlotKind::amp, SlotKind::cab };
    const int slots[] = { 0, 1, 0 };

    for (int i = 0; i < 3; ++i)
    {
        const auto status = processor.getEngine().getSlotStatus(kinds[i], slots[i]);
        auto& label = steps[(size_t) i].status;
        using State = Engine::SlotStatus::State;

        if (status.state == State::loaded)
        {
            label.setText("Loaded: " + status.file.getFileName(), juce::dontSendNotification);
            label.setColour(juce::Label::textColourId, juce::Colour(0xff2ee59d));
        }
        else if (status.state == State::loading)
        {
            label.setText("Loading " + status.pendingFile.getFileName() + "...", juce::dontSendNotification);
            label.setColour(juce::Label::textColourId, juce::Colour(0xffffc23d));
        }
        else
        {
            label.setText(status.error.isNotEmpty() ? status.error : juce::String("Not chosen yet"), juce::dontSendNotification);
            label.setColour(juce::Label::textColourId, status.error.isNotEmpty() ? juce::Colour(0xffff4d4d) : theme().dimText);
        }
    }
}

void SetupWizard::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colours::black.withAlpha(0.75f));
    const auto panel = getLocalBounds().withSizeKeepingCentre(760, 380).toFloat();
    ui::drawPanel(g, panel, {}, 14.0f); // the same brushed plate as the pages' panels
    g.setColour(theme().accent.withAlpha(0.8f));
    g.drawRoundedRectangle(panel.expanded(1.0f), 15.0f, 1.2f);

    auto text = panel.reduced(32.0f, 24.0f);
    g.setColour(theme().accentText);
    g.setFont(uiFont(26.0f, juce::Font::bold));
    g.drawText("Welcome to Dark Prowler", text.removeFromTop(36.0f), juce::Justification::centredLeft);
    g.setColour(theme().dimText);
    g.setFont(uiFont(14.0f));
    g.drawFittedText("The starter rig has three scenes: Distortion (amp A), Clean and Ambient Clean (amp B). "
                     "Choose the files from your disk; downloading straight from TONE3000 arrives in a later version.",
                     text.removeFromTop(44.0f).toNearestInt(), juce::Justification::topLeft, 2);
}

void SetupWizard::resized()
{
    auto area = getLocalBounds().withSizeKeepingCentre(760, 380).reduced(32, 24);
    area.removeFromTop(92);

    for (auto& step : steps)
    {
        auto row = area.removeFromTop(66);
        auto top = row.removeFromTop(30);
        step.load.setBounds(top.removeFromRight(130).reduced(0, 2));
        step.label.setBounds(top);
        step.status.setBounds(row.removeFromTop(24));
    }

    done.setBounds(area.removeFromBottom(34).removeFromRight(120));
}

} // namespace dsg
