#include "plugin/HardwareComponents.h"

#include "plugin/GearLookMenu.h"
#include "plugin/Parameters.h"
#include "plugin/PluginProcessor.h"
#include "plugin/Rig.h"
#include "plugin/RigPanels.h"
#include "plugin/Platform.h"
#include "ui/AmpArt.h"
#include "ui/Fonts.h"
#include "ui/LongPress.h"
#include "ui/Painters.h"
#include "ui/PedalArt.h"
#include "ui/Theme.h"

namespace dsg
{

HardwarePanel::HardwarePanel(PluginProcessor& processorToUse)
    : processor(processorToUse)
{
    setRepaintsOnMouseActivity(false);
}

float HardwarePanel::valueOf(const juce::String& id) const
{
    const auto* parameter = processor.getParameters().getParameter(id);
    return parameter != nullptr ? parameter->getValue() : 0.0f;
}

int HardwarePanel::indexOf(const juce::String& id) const
{
    const auto* value = processor.getParameters().getRawParameterValue(id);
    return value != nullptr ? juce::roundToInt(value->load()) : 0;
}

std::vector<float> HardwarePanel::watchedValues() const
{
    std::vector<float> values;

    for (const auto& control : controls())
        values.push_back(valueOf(control.parameterId));

    return values;
}

int HardwarePanel::selectedSlot() const
{
    return juce::jlimit(0, Engine::numSlots - 1, indexOf(slotParameterId()));
}

void HardwarePanel::refresh()
{
    auto values = watchedValues();
    auto description = describeSlot(processor, slotKind(), selectedSlot());

    if (values != lastValues || ! (description == lastDescription))
    {
        lastValues = std::move(values);
        lastDescription = std::move(description);
        repaint();
    }
}

void HardwarePanel::paintSlotScreen(juce::Graphics& g) const
{
    const auto d = describeSlot(processor, slotKind(), selectedSlot());
    const auto problem = slotToneColour(SlotDescription::Tone::problem);
    ui::drawSlotScreen(g, screenArea(), params::slotNames[selectedSlot()], d.name, d.detail, slotToneColour(d.tone),
                       d.detailIsProblem ? problem.withAlpha(0.85f) : slotToneColour(SlotDescription::Tone::loaded).withAlpha(0.55f), dropHover);
}

void HardwarePanel::chooseFile()
{
    static juce::File lastFolder[2] { juce::File::getSpecialLocation(juce::File::userHomeDirectory).getChildFile("Downloads"),
                                      juce::File::getSpecialLocation(juce::File::userHomeDirectory).getChildFile("Downloads") };
    const auto kind = slotKind();
    const int slot = selectedSlot();
    const int which = kind == SlotKind::amp ? 0 : 1;

    chooser = std::make_unique<juce::FileChooser>(kind == SlotKind::amp ? "Load an amp capture (.nam) into slot " + params::slotNames[slot]
                                                                        : "Load a cab impulse response into slot " + params::slotNames[slot],
                                                  lastFolder[which], platform::pickerPattern(kind == SlotKind::amp ? "*.nam" : "*.wav;*.aif;*.aiff;*.flac"));

    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                         [safe = juce::Component::SafePointer<HardwarePanel>(this), kind, slot, which](const juce::FileChooser& picked)
                         {
                             const auto file = platform::pickedFile(picked);

                             if (safe == nullptr || ! file.existsAsFile())
                                 return;

                             lastFolder[which] = file.getParentDirectory();
                             safe->processor.getRig().loadSlotFile(kind, slot, file);
                             safe->refresh();
                         });
}

void HardwarePanel::showSlotMenu()
{
    auto& rig = processor.getRig();
    const auto kind = slotKind();
    const int slot = selectedSlot();
    const auto d = describeSlot(processor, kind, slot);
    const bool amp = kind == SlotKind::amp;
    constexpr int loadId = 1, browseId = 2, replaceId = 3, clearId = 4, firstLookId = 100;

    juce::PopupMenu menu;
    menu.addSectionHeader(juce::String(amp ? "Amp slot " : "Cab slot ") + params::slotNames[slot] + (d.hasFile ? ":  " + d.name : juce::String("  (empty)")));
    menu.addItem(loadId, amp ? "Load a capture (.nam)..." : "Load an impulse response (.wav)...");
    menu.addItem(browseId, "Find on TONE3000...");

    if (d.needsReplacement)
        menu.addItem(replaceId, "Find a replacement on TONE3000...");

    menu.addItem(clearId, "Clear", d.hasFile);
    menu.addSeparator();

    juce::PopupMenu looks;
    const int lookCount = addGearLookItems(looks, rig, kind, slot, firstLookId);
    menu.addSubMenu(juce::String("Looks like  (") + gearLookLabel(rig.getSlotLook(kind, slot), kind) + ")", looks, canChooseGearLook(rig, kind, slot));

    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this).withMousePosition(),
                       [safe = juce::Component::SafePointer<HardwarePanel>(this), kind, slot, lookCount](int result)
                       {
                           if (safe == nullptr || result == 0)
                               return;

                           auto& p = safe->processor;

                           if (result == loadId)
                               safe->chooseFile();
                           else if ((result == browseId || result == replaceId) && safe->onTone3000)
                               safe->onTone3000(kind, slot, result == replaceId ? p.getRig().getRecovery(kind, slot).toneId : 0);
                           else if (result == clearId)
                               p.getEngine().requestLoad(kind, slot, {});
                           else if (result >= firstLookId && result < firstLookId + lookCount)
                               chooseGearLook(p.getRig(), kind, slot, result - firstLookId);

                           safe->refresh();

                           if (auto* parent = safe->getParentComponent())
                               parent->repaint();
                       });
}

bool HardwarePanel::isInterestedInFileDrag(const juce::StringArray& files)
{
    return files.size() == 1
           && (slotKind() == SlotKind::amp ? juce::File(files[0]).hasFileExtension(".nam") : juce::File(files[0]).hasFileExtension(".wav;.aif;.aiff;.flac"));
}

void HardwarePanel::fileDragEnter(const juce::StringArray&, int, int)
{
    dropHover = true;
    repaint();
}

void HardwarePanel::fileDragExit(const juce::StringArray&)
{
    dropHover = false;
    repaint();
}

void HardwarePanel::filesDropped(const juce::StringArray& files, int, int)
{
    dropHover = false;
    processor.getRig().loadSlotFile(slotKind(), selectedSlot(), juce::File(files[0]));
    refresh();
    repaint();
}

int HardwarePanel::findControl(juce::Point<float> position) const
{
    const auto all = controls();

    for (size_t i = 0; i < all.size(); ++i)
        if (position.getDistanceFrom(all[i].centre) <= all[i].radius)
            return (int) i;

    return -1;
}

juce::RangedAudioParameter* HardwarePanel::parameterOf(const Control& control) const
{
    return processor.getParameters().getParameter(control.parameterId);
}

void HardwarePanel::mouseMove(const juce::MouseEvent& e)
{
    const int index = findControl(e.position);

    if (index < 0)
    {
        setMouseCursor(screenArea().contains(e.position) ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
        return;
    }

    setMouseCursor(controls()[(size_t) index].kind == Control::Kind::knob ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::PointingHandCursor);
}

void HardwarePanel::mouseDown(const juce::MouseEvent& e)
{
    const int index = findControl(e.position);

    if (index < 0)
    {
        // The screen (any click) or the gear itself (right-click): the slot's menu.
        if (screenArea().contains(e.position) || (e.mods.isPopupMenu() && gearArea().contains(e.position)))
            showSlotMenu();

        return;
    }

    const auto control = controls()[(size_t) index];
    auto* parameter = parameterOf(control);

    if (parameter == nullptr)
        return;

    if (ui::LongPress::isPressing() && flipped != nullptr && flipped == parameter)
    {
        flipped->beginChangeGesture();
        flipped->setValueNotifyingHost(valueBeforeFlip);
        flipped->endChangeGesture();
        refresh();
    }

    flipped = nullptr;

    if (e.mods.isPopupMenu())
    {
        showMidiLearnMenu(processor, { MidiTarget::Kind::parameter, 0, parameter->getParameterID() }, this);
        return;
    }

    if (control.kind != Control::Kind::knob)
    {
        float next = 0.0f;

        if (control.kind == Control::Kind::choice)
        {
            next = parameter->convertTo0to1((float) control.choice);
        }
        else
        {
            const int steps = std::max(2, parameter->getNumSteps());
            const int current = juce::roundToInt(parameter->getValue() * (float) (steps - 1));
            next = (float) ((current + 1) % steps) / (float) (steps - 1);
        }

        flipped = parameter;
        valueBeforeFlip = parameter->getValue();
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost(next);
        parameter->endChangeGesture();
        refresh();
        return;
    }

    dragging = index;
    dragStartValue = parameter->getValue();
    parameter->beginChangeGesture();
    bubble = parameter->getCurrentValueAsText();
    bubbleAt = control.centre.translated(0.0f, -control.radius - 22.0f);
    repaint();
}

void HardwarePanel::mouseDrag(const juce::MouseEvent& e)
{
    if (dragging < 0)
        return;

    const auto all = controls();

    if ((size_t) dragging >= all.size())
        return;

    auto* parameter = parameterOf(all[(size_t) dragging]);

    if (parameter == nullptr)
        return;

    const float fine = e.mods.isShiftDown() ? 0.15f : 1.0f;
    parameter->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, dragStartValue - (float) e.getDistanceFromDragStartY() / 180.0f * fine));
    bubble = parameter->getCurrentValueAsText();
    refresh();
    repaint();
}

void HardwarePanel::mouseUp(const juce::MouseEvent&)
{
    if (dragging >= 0)
    {
        const auto all = controls();

        if ((size_t) dragging < all.size())
            if (auto* parameter = parameterOf(all[(size_t) dragging]))
                parameter->endChangeGesture();
    }

    dragging = -1;
    bubble.clear();
    repaint();
}

void HardwarePanel::mouseDoubleClick(const juce::MouseEvent& e)
{
    const int index = findControl(e.position);

    if (index < 0 || controls()[(size_t) index].kind != Control::Kind::knob)
        return;

    if (auto* parameter = parameterOf(controls()[(size_t) index]))
    {
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost(parameter->getDefaultValue());
        parameter->endChangeGesture();
        refresh();
    }
}

juce::String HardwarePanel::getTooltip()
{
    const auto at = getMouseXYRelative().toFloat();

    if (findControl(at) >= 0)
        return {};

    const bool amp = slotKind() == SlotKind::amp;

    if (screenArea().contains(at))
        return lastDescription.detail + (lastDescription.detail.isNotEmpty() ? "\n" : "")
               + (amp ? "Click: load a capture, find one on TONE3000, clear, or choose how the amp looks. Or drop a .nam on the amp."
                      : "Click: load an impulse response, find one on TONE3000, clear, or choose how the cab looks. Or drop a .wav on the cab.");

    return gearArea().contains(at) ? platform::menuGesture() + (amp ? " the amp: its capture and how it looks (head or combo)" : " the cab: its impulse response and how it looks")
                                   : juce::String();
}

void HardwarePanel::paintOverChildren(juce::Graphics& g)
{
    if (bubble.isEmpty())
        return;

    const auto& theme = ui::currentTheme();
    const auto font = ui::font(14.0f, ui::Weight::semibold);
    const float w = juce::GlyphArrangement::getStringWidth(font, bubble) + 18.0f;
    auto box = juce::Rectangle<float>(w, 26.0f).withCentre(bubbleAt);
    box = box.constrainedWithin(getLocalBounds().toFloat().reduced(2.0f));
    g.setColour(juce::Colours::black.withAlpha(0.35f));
    g.fillRoundedRectangle(box.translated(0.0f, 2.0f), 8.0f);
    g.setColour(theme.name == "Dark" ? theme.raised.brighter(0.1f) : juce::Colours::white);
    g.fillRoundedRectangle(box, 8.0f);
    g.setColour(theme.accent);
    g.drawRoundedRectangle(box, 8.0f, 1.2f);
    g.setColour(theme.text);
    g.setFont(font);
    g.drawText(bubble, box, juce::Justification::centred);
}

//==============================================================================
namespace
{
const char* const ampKnobIds[] { params::id::ampGain, params::id::ampBass, params::id::ampMiddle, params::id::ampTreble, params::id::ampLevel };
const char* const ampKnobNames[] { "Gain", "Bass", "Middle", "Treble", "Level" };
} // namespace

AmpHeadComponent::AmpHeadComponent(PluginProcessor& processorToUse)
    : HardwarePanel(processorToUse)
{
    refresh();
}

GearLook AmpHeadComponent::look() const
{
    return processor.getRig().getSlotLook(SlotKind::amp, indexOf(params::id::ampSlot));
}

int AmpHeadComponent::speakers() const
{
    const auto current = look();
    return current.combo ? current.speakerCount() : 0;
}

juce::Rectangle<float> AmpHeadComponent::headArea() const
{
    // Standing on the stage's floor, as wide as fits: a head is wide and low, a combo taller.
    const auto b = getLocalBounds().toFloat().withTrimmedLeft(52.0f).withTrimmedRight(52.0f).withTrimmedTop(6.0f).withTrimmedBottom(12.0f);
    const float aspect = ui::ampAspect(speakers(), look().speakerInches());
    const float width = std::min(b.getWidth(), b.getHeight() * aspect);
    const float height = width / aspect;
    return { b.getCentreX() - width * 0.5f, b.getBottom() - height, width, height };
}

std::vector<HardwarePanel::Control> AmpHeadComponent::controls() const
{
    const auto parts = ui::ampHeadParts(headArea(), std::size(ampKnobIds), speakers());
    std::vector<Control> result;

    for (size_t i = 0; i < parts.knobs.size(); ++i)
        result.push_back({ Control::Kind::knob, ampKnobIds[i], parts.knobs[i], parts.knobRadius / 0.735f, 0 });

    for (size_t i = 0; i < parts.channels.size(); ++i)
        result.push_back({ Control::Kind::choice, params::id::ampSlot, parts.channels[i].getCentre(), parts.channels[i].getWidth() * 0.7f, (int) i });

    result.push_back({ Control::Kind::toggle, params::id::ampNormalise, parts.normalise, parts.toggleSize * 3.0f, 0 });
    result.push_back({ Control::Kind::toggle, params::id::ampOn, parts.power, parts.toggleSize * 3.0f, 0 });
    return result;
}

const char* AmpHeadComponent::slotParameterId() const
{
    return params::id::ampSlot;
}

juce::Rectangle<float> AmpHeadComponent::screenArea() const
{
    return ui::ampHeadParts(headArea(), std::size(ampKnobIds), speakers()).screen;
}

std::vector<float> AmpHeadComponent::watchedValues() const
{
    auto values = HardwarePanel::watchedValues();

    for (int i = 0; i < 4; ++i)
        values.push_back(processor.getEngine().getSlotStatus(SlotKind::amp, i).state == Engine::SlotStatus::State::loaded ? 1.0f : 0.0f);

    values.push_back((float) (speakers() * 100 + look().speakerInches())); // the box it is drawn as
    return values;
}

void AmpHeadComponent::paint(juce::Graphics& g)
{
    ui::AmpHeadLook look;

    for (size_t i = 0; i < std::size(ampKnobIds); ++i)
        look.knobs.push_back({ ampKnobNames[i], valueOf(ampKnobIds[i]) });

    look.channel = indexOf(params::id::ampSlot);
    look.speakers = speakers();
    look.speakerInches = this->look().speakerInches();

    for (int i = 0; i < 4; ++i)
        look.channelLoaded.push_back(processor.getEngine().getSlotStatus(SlotKind::amp, i).state == Engine::SlotStatus::State::loaded);

    look.normalise = valueOf(params::id::ampNormalise) > 0.5f;
    look.power = valueOf(params::id::ampOn) > 0.5f;
    look.on = look.channel >= 0 && look.channel < 4 && look.channelLoaded[(size_t) look.channel]; // the valves glow when a capture plays
    // The input cable lies on the stage's floor (30 px above the component's bottom) and leaves at the left.
    look.cableEnd = juce::Point<float> { -12.0f, (float) getHeight() - 18.0f };
    ui::drawAmpHead(g, headArea(), look);
    paintSlotScreen(g);
}

//==============================================================================
CabComponent::CabComponent(PluginProcessor& processorToUse)
    : HardwarePanel(processorToUse)
{
    refresh();
}

GearLook CabComponent::look() const
{
    return processor.getRig().getSlotLook(SlotKind::cab, indexOf(params::id::cabSlot));
}

namespace
{
constexpr float plateHeight = 292.0f, plateKnobs = 82.0f; // the box, and how far its knobs sit below where they were before the screen
}

const char* CabComponent::slotParameterId() const
{
    return params::id::cabSlot;
}

juce::Rectangle<float> CabComponent::cabRoom() const
{
    // The cab and its control box, centred on the stage.
    const auto b = getLocalBounds().toFloat().withTrimmedTop(6.0f).withTrimmedBottom(20.0f);
    const float height = std::min(b.getHeight(), b.getWidth() * 0.5f);
    const float group = height * 1.04f + 70.0f + 360.0f;
    return { std::max(b.getX() + 48.0f, b.getCentreX() - group * 0.5f), b.getBottom() - height, height * 1.04f, height };
}

juce::Rectangle<float> CabComponent::cabArea() const
{
    const auto current = look();
    return ui::cabBounds(cabRoom(), current.speakerCount(), current.speakerInches());
}

juce::Rectangle<float> CabComponent::plateArea() const
{
    const auto cab = cabRoom(); // the control box stays where it is, whatever the cab's size
    const float x = cab.getRight() + 70.0f;
    const float width = std::min(360.0f, (float) getWidth() - x - 40.0f);
    return { x, cab.getBottom() - cab.getHeight() * 0.06f - plateHeight, width, plateHeight };
}

juce::Rectangle<float> CabComponent::screenArea() const
{
    const auto plate = plateArea();
    return { plate.getX() + 22.0f, plate.getY() + 32.0f, plate.getWidth() - 44.0f, 46.0f };
}

std::vector<HardwarePanel::Control> CabComponent::controls() const
{
    const auto plate = plateArea();
    const float radius = std::min(30.0f, plate.getWidth() / 9.0f);
    const float y = plate.getY() + plateKnobs + 210.0f * 0.47f;
    std::vector<Control> result;
    const char* const ids[] { params::id::cabHighPass, params::id::cabLowPass, params::id::cabLevel };

    for (int i = 0; i < 3; ++i)
        result.push_back({ Control::Kind::knob, ids[i], { plate.getX() + plate.getWidth() * (0.2f + 0.3f * (float) i), y }, radius / 0.735f, 0 });

    result.push_back({ Control::Kind::toggle, params::id::cabOn, { plate.getX() + plate.getWidth() * 0.2f, plate.getBottom() - 210.0f * 0.17f }, 16.0f, 0 });

    // The slot keys A-D, in a row under the screen.
    for (int i = 0; i < Engine::numSlots; ++i)
        result.push_back({ Control::Kind::choice, params::id::cabSlot, { plate.getCentreX() + ((float) i - 1.5f) * 46.0f, plate.getY() + 99.0f }, 17.0f, i });

    return result;
}

std::vector<float> CabComponent::watchedValues() const
{
    auto values = HardwarePanel::watchedValues();
    values.push_back((float) (look().speakerCount() * 100 + look().speakerInches())); // the box it is drawn as

    for (int i = 0; i < Engine::numSlots; ++i)
        values.push_back(processor.getEngine().getSlotStatus(SlotKind::cab, i).state == Engine::SlotStatus::State::loaded ? 1.0f : 0.0f);

    return values;
}

void CabComponent::paint(juce::Graphics& g)
{
    const bool on = valueOf(params::id::cabOn) > 0.5f;
    const auto cab = cabArea();
    const auto plate = plateArea();
    const auto all = controls();

    // The speaker cable: plugged into the jack plate on the back of the cab, so it comes out from behind
    // the cab's right side, lies on the floor and rises to the plug on the control box's left side.
    // Drawn before the cab, which hides its start.
    const juce::Point<float> plugEnd { plate.getX() - 30.0f, plate.getY() + plate.getHeight() * 0.74f };
    {
        const juce::Point<float> behind { cab.getRight() - 40.0f, cab.getBottom() - cab.getHeight() * 0.3f };
        const float floor = cab.getBottom() + 4.0f;
        juce::Path cable;
        cable.startNewSubPath(behind);
        cable.cubicTo({ cab.getRight() + 18.0f, behind.y + 10.0f }, { cab.getRight() + 6.0f, floor }, { cab.getRight() + 26.0f, floor });
        cable.cubicTo({ plugEnd.x - 6.0f, floor }, { plugEnd.x - 26.0f, plugEnd.y }, plugEnd);

        // Its shadow falls on the floor (down and to the right), softer the higher the cable is.
        g.setColour(juce::Colours::black.withAlpha(0.22f));
        g.strokePath(cable, juce::PathStrokeType(10.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), juce::AffineTransform::translation(3.0f, 6.0f));
        g.setColour(juce::Colours::black.withAlpha(0.4f));
        g.strokePath(cable, juce::PathStrokeType(7.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), juce::AffineTransform::translation(1.5f, 3.0f));
        g.setColour(juce::Colour(0xff121214));
        g.strokePath(cable, juce::PathStrokeType(6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour(juce::Colours::white.withAlpha(0.16f));
        g.strokePath(cable, juce::PathStrokeType(1.2f), juce::AffineTransform::translation(-0.8f, -1.6f));
    }

    ui::drawSpeakerCab(g, cab, { {}, on, look().speakerCount(), look().speakerInches() });

    ui::drawRoseGoldPlate(g, plate, 47);

    // The plug in the box's side: a rubber strain relief, then the chrome barrel up to the socket's nut.
    {
        const float y = plugEnd.y;
        const auto relief = juce::Rectangle<float>(plugEnd.x - 2.0f, y - 4.5f, 14.0f, 9.0f);
        const auto barrel = juce::Rectangle<float>(relief.getRight() - 1.0f, y - 5.5f, plate.getX() - relief.getRight() + 1.0f, 11.0f);
        g.setColour(juce::Colours::black.withAlpha(0.4f));
        g.fillRoundedRectangle(relief.getUnion(barrel).translated(1.5f, 3.5f), 3.0f);
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff2c2b30), 0.0f, relief.getY(), juce::Colour(0xff070708), 0.0f, relief.getBottom(), false));
        g.fillRoundedRectangle(relief, 3.5f);
        g.setColour(juce::Colours::white.withAlpha(0.08f));

        for (int i = 1; i < 4; ++i) // the strain relief's ribs
            g.fillRect(relief.getX() + relief.getWidth() * (float) i / 4.0f, relief.getY() + 1.0f, 0.8f, relief.getHeight() - 2.0f);

        juce::ColourGradient chrome(juce::Colour(0xfff2f2f6), 0.0f, barrel.getY(), juce::Colour(0xff3c3c44), 0.0f, barrel.getBottom(), false);
        chrome.addColour(0.4, juce::Colour(0xffb8b8c0));
        chrome.addColour(0.55, juce::Colour(0xff66666e));
        g.setGradientFill(chrome);
        g.fillRoundedRectangle(barrel, 2.0f);
        g.setColour(juce::Colours::black.withAlpha(0.35f));
        g.fillRect(barrel.getX() + barrel.getWidth() * 0.45f, barrel.getY(), 1.0f, barrel.getHeight()); // knurl line
        g.setColour(juce::Colours::white.withAlpha(0.55f));
        g.fillRect(barrel.getX() + 1.0f, barrel.getY() + 2.0f, barrel.getWidth() - 2.0f, 1.0f);
    }

    const float labelH = 10.5f;
    ui::drawPlateLabel(g, "Cab", { plate.getCentreX(), plate.getY() + 17.0f }, labelH);

    // The slot's screen, and the four slot keys under it (lit: the slot that plays; bright letter: a slot with a file).
    paintSlotScreen(g);
    const int selected = selectedSlot();

    for (int i = 0; i < Engine::numSlots; ++i)
    {
        const auto& control = all[(size_t) (4 + i)];
        const bool lit = i == selected;
        const bool loaded = processor.getEngine().getSlotStatus(SlotKind::cab, i).state == Engine::SlotStatus::State::loaded;
        ui::KeycapLook key;
        key.colour = lit ? juce::Colour(0xffff2e93) : juce::Colour(0xff1c1c20);
        key.corner = 5.0f;
        key.height = 3.0f;
        key.glow = lit ? juce::Colour(0xffff2e93) : juce::Colour();
        const auto top = ui::drawKeycap(g, juce::Rectangle<float>(38.0f, 25.0f).withCentre(control.centre.translated(1.0f, 1.5f)), key);
        g.setColour(lit ? juce::Colours::black : (loaded ? juce::Colour(0xffe8e8ee) : juce::Colour(0xff6c6c74)));
        g.setFont(ui::font(13.0f, ui::Weight::bold));
        g.drawText(params::slotNames[i], top, juce::Justification::centred);
    }

    const char* const names[] { "High-Pass", "Low-Pass", "Level" };

    for (int i = 0; i < 3; ++i)
    {
        const auto& knob = all[(size_t) i];
        const float r = knob.radius * 0.735f;
        ui::drawPlateLabel(g, names[i], knob.centre.translated(0.0f, -r - 18.0f), labelH);
        ui::drawPedalKnob(g, knob.centre, r, valueOf(knob.parameterId));

        // The value under the knob.
        if (const auto* parameter = processor.getParameters().getParameter(knob.parameterId))
        {
            g.setColour(ui::plateInk().withAlpha(0.75f));
            g.setFont(ui::font(11.0f, ui::Weight::medium));
            g.drawText(parameter->getCurrentValueAsText(), juce::Rectangle<float>(110.0f, 16.0f).withCentre(knob.centre.translated(0.0f, r + 24.0f)),
                       juce::Justification::centred);
        }
    }

    const auto& toggle = all[3];
    ui::drawToggleSwitch(g, toggle.centre, 7.0f, on ? 0 : 1, 2);
    g.setColour(ui::plateInk());
    g.setFont(ui::font(11.0f, ui::Weight::bold, 0.14f));
    g.drawText(on ? "CAB ON" : "CAB OFF (AMP ONLY)", juce::Rectangle<float>(plate.getWidth() * 0.6f, 20.0f).withPosition(toggle.centre.x + 22.0f, toggle.centre.y - 10.0f),
               juce::Justification::centredLeft);
    ui::drawJewelLed(g, { plate.getRight() - 30.0f, toggle.centre.y }, 7.0f, on, juce::Colour(0xffff2e93));
}

} // namespace dsg
