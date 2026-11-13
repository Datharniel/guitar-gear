#include "plugin/PluginEditor.h"

#include "plugin/DrumsPage.h"
#include "plugin/FretMapPage.h"
#include "plugin/HeaderBar.h"
#include "plugin/Pages.h"
#include "plugin/Parameters.h"
#include "plugin/PluginProcessor.h"
#include "plugin/Rig.h"
#include "plugin/RigPage.h"
#include "plugin/RigPanels.h"
#include "plugin/RigWidgets.h"
#include "plugin/Tone3000Page.h"
#include "plugin/TunerViews.h"
#include "ui/Fonts.h"
#include "ui/FretMapArt.h"
#include "ui/Painters.h"
#include "ui/PedalArt.h"
#include "ui/Theme.h"

namespace dsg
{

namespace
{
constexpr int refreshHz = 30;
constexpr int headerHeight = 92;
constexpr int tabsHeight = 44;

/** A page key in the recessed tab rail: dark metal, a jewel LED lit on the page shown, engraved text. */
class TabKey final : public juce::TextButton
{
public:
    void paintButton(juce::Graphics& g, bool highlighted, bool down) override
    {
        const auto& theme = ui::currentTheme();
        const bool dark = theme.name == "Dark";
        const bool active = getToggleState();
        const juce::Colour pink(0xffff2e93);
        auto r = getLocalBounds().toFloat().reduced(1.0f, 1.5f);

        if (down)
            r = r.translated(0.0f, 0.8f);

        g.setColour(juce::Colours::black.withAlpha(dark ? 0.5f : 0.15f));
        g.fillRoundedRectangle(r.translated(0.0f, 1.5f), 8.0f);
        const auto top = active ? (dark ? juce::Colour(0xff3a2030) : juce::Colour(0xffffe3ef)) : (dark ? juce::Colour(0xff2a282e) : juce::Colour(0xfffbf8fa));
        const auto bottom = active ? (dark ? juce::Colour(0xff1d1018) : juce::Colour(0xfff6c8dc)) : (dark ? juce::Colour(0xff151418) : juce::Colour(0xffe9e4e8));
        g.setGradientFill(juce::ColourGradient(top.brighter(highlighted ? 0.08f : 0.0f), r.getX(), r.getY(), bottom, r.getX(), r.getBottom(), false));
        g.fillRoundedRectangle(r, 8.0f);
        g.setColour(juce::Colours::white.withAlpha(dark ? 0.1f : 0.8f));
        g.drawLine(r.getX() + 8.0f, r.getY() + 1.0f, r.getRight() - 8.0f, r.getY() + 1.0f, 1.0f);
        g.setColour(active ? pink.withAlpha(0.9f) : juce::Colours::black.withAlpha(dark ? 0.6f : 0.12f));
        g.drawRoundedRectangle(r, 8.0f, active ? 1.4f : 1.0f);

        // FretMap's key carries its symbol (a slice of neck whose dot lights) instead of the jewel.
        const bool symbol = getButtonText() == "FretMap";

        if (symbol)
            ui::drawFretMapSymbol(g, { r.getX() + 7.0f, r.getCentreY() - 7.0f, 20.0f, 14.0f }, active);
        else
            ui::drawJewelLed(g, { r.getX() + 14.0f, r.getCentreY() }, 4.0f, active, pink);

        g.setFont(ui::font(13.5f, active ? ui::Weight::bold : ui::Weight::semibold, 0.04f));
        const auto text = r.withTrimmedLeft(symbol ? 28.0f : 22.0f);
        g.setColour(juce::Colours::black.withAlpha(dark ? 0.6f : 0.0f));
        g.drawText(getButtonText(), text.translated(0.0f, 1.0f), juce::Justification::centred);
        g.setColour(active ? (dark ? juce::Colours::white : theme.accentText) : theme.text.withAlpha(0.8f));
        g.drawText(getButtonText(), text, juce::Justification::centred);
    }
};
constexpr int scenesHeight = 46;
constexpr int margin = 16;

/** Four corner brackets: full screen (or, in a host, as big as the screen allows). */
class FullScreenButton final : public juce::Button
{
public:
    FullScreenButton() : juce::Button("Full screen")
    {
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
        setTooltip(juce::JUCEApplicationBase::isStandaloneApp() ? "Full screen (click again to leave)"
                                                                 : "Make the window as big as the screen allows (click again to go back)");
    }

    void paintButton(juce::Graphics& g, bool highlighted, bool down) override
    {
        // A key like the page keys beside it: its wall below, a body lit from above, sinking when pressed.
        const auto& theme = ui::currentTheme();
        const bool dark = theme.name == "Dark";
        auto area = getLocalBounds().toFloat().reduced(1.0f, 1.5f).withTrimmedBottom(1.5f);
        g.setColour(juce::Colours::black.withAlpha(dark ? 0.6f : 0.18f));
        g.fillRoundedRectangle(area.translated(0.0f, 2.0f), 8.0f);

        if (down)
            area = area.translated(0.0f, 1.0f);

        g.setGradientFill(juce::ColourGradient((dark ? juce::Colour(0xff2a282e) : juce::Colour(0xfffbf8fa)).brighter(highlighted ? 0.08f : 0.0f), area.getX(),
                                               area.getY(), dark ? juce::Colour(0xff151418) : juce::Colour(0xffe9e4e8), area.getX(), area.getBottom(), false));
        g.fillRoundedRectangle(area, 8.0f);
        g.setColour(juce::Colours::white.withAlpha(dark ? 0.1f : 0.8f));
        g.drawLine(area.getX() + 8.0f, area.getY() + 1.0f, area.getRight() - 8.0f, area.getY() + 1.0f, 1.0f);
        g.setColour(highlighted || down ? theme.accent.withAlpha(down ? 0.9f : 0.6f) : juce::Colours::black.withAlpha(dark ? 0.6f : 0.14f));
        g.drawRoundedRectangle(area, 8.0f, highlighted || down ? 1.2f : 1.0f);

        // Corner brackets pointing out.
        const auto icon = area.withSizeKeepingCentre(16.0f, 14.0f);
        const float arm = 5.0f;
        juce::Path brackets;

        for (const auto corner : { icon.getTopLeft(), icon.getTopRight(), icon.getBottomLeft(), icon.getBottomRight() })
        {
            const float dx = corner.x < icon.getCentreX() ? arm : -arm;
            const float dy = corner.y < icon.getCentreY() ? arm : -arm;
            brackets.startNewSubPath(corner.x + dx, corner.y);
            brackets.lineTo(corner);
            brackets.lineTo(corner.x, corner.y + dy);
        }

        g.setColour(highlighted || down ? theme.accentText : theme.text.withAlpha(0.8f));
        g.strokePath(brackets, juce::PathStrokeType(1.8f, juce::PathStrokeType::mitered, juce::PathStrokeType::square));
    }
};
} // namespace

/** Everything inside the window, laid out at the base size; the editor scales it. */
class PluginEditor::Content final : public juce::Component
{
public:
    Content(PluginProcessor& p, const ui::InterfaceSettings& interfaceSettings)
        : processor(p),
          header(p),
          presetBar(p),
          scenes(p),
          rig(p),
          presets(p),
          tone3000(p),
          settings(p, interfaceSettings.theme, interfaceSettings.scale),
          drums(p),
          fretMap(p, header.getTunerReader()),
          tunerDisplay(header.getTunerReader(), p)
    {
        for (size_t i = 0; i < tabs.size(); ++i)
        {
            auto& tab = tabs[i];
            const auto tabPage = tabPages[i];
            tab.setButtonText(tabName(tabPage));
            tab.setClickingTogglesState(false);
            tab.setRadioGroupId(31);
            tab.onClick = [this, tabPage] { if (onTab) onTab(tabPage); };
            addAndMakeVisible(tab);
        }

        rig.onTone3000 = [this](SlotKind kind, int slot, int replaceToneId)
        {
            if (onTab)
                onTab(Page::tone3000);

            if (replaceToneId > 0)
                tone3000.findReplacement(kind, slot, replaceToneId);
            else
                tone3000.browseFor(kind, slot);
        };

        fullScreen.onClick = [this] { if (onFullScreen) onFullScreen(); };
        addAndMakeVisible(fullScreen);

        // The preset bar sits beside the page keys (dark hardware in both themes).
        presetBar.setLookAndFeel(&rackLook);
        addAndMakeVisible(presetBar);

        tunerDisplay.onClose = [this]
        {
            if (auto* parameter = processor.getParameters().getParameter(params::id::tunerOn))
            {
                parameter->beginChangeGesture();
                parameter->setValueNotifyingHost(0.0f);
                parameter->endChangeGesture();
            }
        };

        learnBanner.setButtonText("Waiting for MIDI: press a footswitch or move a controller  (click to cancel)");
        learnBanner.setToggleState(true, juce::dontSendNotification);
        learnBanner.onClick = [this] { processor.cancelMidiLearn(); learnBanner.setVisible(false); };

        for (juce::Component* c : std::initializer_list<juce::Component*> { &header, &scenes, &rig })
            addAndMakeVisible(c);

        for (juce::Component* c : std::initializer_list<juce::Component*> { &presets, &tone3000, &settings, &drums, &fretMap, &tunerDisplay, &learnBanner })
            addChildComponent(c);

        auto& r = processor.getRig();

        if (r.needsSetup() && ! r.setupWizardDismissed)
        {
            wizard = std::make_unique<SetupWizard>(processor, [this]
            {
                processor.getRig().setupWizardDismissed = true;
                juce::MessageManager::callAsync([safe = juce::Component::SafePointer<Content>(this)]
                {
                    if (safe != nullptr)
                        safe->wizard.reset();
                });
            });
            addAndMakeVisible(*wizard);
        }

        setSize(baseWidth, baseHeight);
    }

    std::function<void(Page)> onTab;
    std::function<void()> onFullScreen;

    void show(Page shown)
    {
        for (size_t i = 0; i < tabs.size(); ++i)
            tabs[i].setToggleState(tabPages[i] == shown, juce::dontSendNotification);

        rig.setVisible(shown == Page::rig);
        presets.setVisible(shown == Page::presets);
        tone3000.setVisible(shown == Page::tone3000);
        settings.setVisible(shown == Page::settings);
        drums.setVisible(shown == Page::drums);
        fretMap.setVisible(shown == Page::fretMap);

        if (shown == Page::presets)
            presets.refresh();

        if (shown == Page::tone3000)
            tone3000.pageShown();

        current = shown;
    }

    void showSection(ChainStrip::Section which) { rig.show(which); }

    SettingsPage& getSettings() { return settings; }

    void update()
    {
        header.update();

        const bool tuning = processor.getParameters().getRawParameterValue(params::id::tunerOn)->load() > 0.5f;
        tunerDisplay.setVisible(tuning);

        if (tuning)
            tunerDisplay.refresh();

        if (current == Page::presets)
            presets.update();
        else
            processor.getMidiMonitorQueue().popAll([](const MidiEvent&) {}); // keep the queue moving

        const int version = processor.getStatusVersion();
        const bool periodic = ++frame % (refreshHz / 2) == 0;

        if (version != lastVersion || periodic)
        {
            const bool changed = version != lastVersion;
            lastVersion = version;
            presetBar.refresh();
            scenes.refresh();

            if (wizard != nullptr)
                wizard->refresh();

            if (current == Page::presets && changed)
                presets.refresh();
        }

        if (current == Page::rig)
            rig.refresh();

        if (current == Page::drums)
            drums.update();

        if (current == Page::fretMap)
            fretMap.update();

        learnBanner.setVisible(processor.isLearningMidi());
    }

    void paint(juce::Graphics& g) override
    {
        const auto& theme = ui::currentTheme();
        const auto area = getLocalBounds().toFloat();
        const bool dark = theme.name == "Dark";

        // The chassis: powder-coated steel (black, or off-white in the light theme) with a fine speckle.
        g.fillAll(dark ? theme.background : juce::Colour(0xfff1ecef));
        ui::drawPowderCoat(g, area, theme);

        // A faint pink haze from above and darker corners, so the pages feel lit rather than flat.
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xffff2e93).withAlpha(dark ? 0.06f : 0.04f), area.getCentreX(), area.getY() + 90.0f,
                                               juce::Colour(0xffff2e93).withAlpha(0.0f), area.getCentreX(), area.getBottom(), true));
        g.fillRect(area);
        g.setGradientFill(juce::ColourGradient(juce::Colours::black.withAlpha(0.0f), area.getCentreX(), area.getCentreY(),
                                               juce::Colours::black.withAlpha(dark ? 0.35f : 0.08f), area.getX(), area.getY(), true));
        g.fillRect(area);

        // The page keys sit in a recessed rail: darker inside, a shadow along its top edge, light along the bottom.
        ui::drawRecess(g, tabArea().toFloat().expanded(4.0f), 12.0f);
    }

    void resized() override
    {
        auto area = getLocalBounds();
        header.setBounds(area.removeFromTop(headerHeight));
        learnBanner.setBounds(header.getBounds().reduced(240, 22));

        auto tabsRow = area.removeFromTop(tabsHeight).reduced(margin, 6);
        auto t = tabArea();

        for (auto& tab : tabs)
            tab.setBounds(t.removeFromLeft(t.getWidth() / (int) (&tabs.back() - &tab + 1)).reduced(2, 0));

        fullScreen.setBounds(tabsRow.getRight() - 40, headerHeight + 4, 40, tabsHeight - 8); // level with the tab pill

        const int presetLeft = tabArea().getRight() + 24;
        presetBar.setBounds(presetLeft, headerHeight + 2, std::min(440, fullScreen.getX() - 16 - presetLeft), tabsHeight - 4);
        area.removeFromTop(4);
        scenes.setBounds(area.removeFromTop(scenesHeight).reduced(margin - 3, 3));
        area.removeFromTop(10);
        const auto pageArea = area.reduced(margin, 0).withTrimmedBottom(margin);

        for (juce::Component* c : std::initializer_list<juce::Component*> { &rig, &presets, &tone3000, &settings, &drums, &fretMap })
            c->setBounds(pageArea);

        tunerDisplay.setBounds(getLocalBounds().withTrimmedTop(headerHeight)); // over everything but the header (its Tuner button closes it too)

        if (wizard != nullptr)
            wizard->setBounds(getLocalBounds());
    }

private:
    juce::Rectangle<int> tabArea() const { return { margin + 4, headerHeight + 8, 672, tabsHeight - 16 }; }

    // The page keys in order (the enum keeps its values: Drums came last).
    static constexpr std::array<Page, 6> tabPages { Page::rig, Page::presets, Page::drums, Page::fretMap, Page::tone3000, Page::settings };

    static const char* tabName(Page page)
    {
        switch (page)
        {
            case Page::rig: return "Rig";
            case Page::presets: return "Presets";
            case Page::drums: return "Drums";
            case Page::fretMap: return "FretMap";
            case Page::tone3000: return "TONE3000";
            case Page::settings: return "Settings";
        }

        return "";
    }

    PluginProcessor& processor;
    ui::LookAndFeel rackLook { ui::Theme::dark() }; // before the components that use it
    HeaderBar header;
    PresetBar presetBar;
    std::array<TabKey, 6> tabs;
    FullScreenButton fullScreen;
    SceneBar scenes;
    RigPage rig;
    PresetsPage presets;
    Tone3000Page tone3000;
    SettingsPage settings;
    DrumsPage drums;
    FretMapPage fretMap;
    TunerDisplay tunerDisplay;
    juce::TextButton learnBanner;
    std::unique_ptr<SetupWizard> wizard;
    Page current = Page::rig;
    int lastVersion = -1;
    int frame = 0;
};

//==============================================================================
PluginEditor::PluginEditor(PluginProcessor& processorToUse)
    : AudioProcessorEditor(processorToUse),
      pluginProcessor(processorToUse),
      settings(ui::InterfaceSettings::load())
{
    savedScale = settings.scale;
    const float initialScale = settings.scale;

    {
        // Setting up the window resizes it on the way; none of that is the player choosing a size.
        const juce::ScopedValueSetter<bool> guard(settingSize, true);
        rebuild();
        constrainer.setSizeLimits((int) (baseWidth * ui::InterfaceSettings::minimumScale), (int) (baseHeight * ui::InterfaceSettings::minimumScale),
                                  (int) (baseWidth * ui::InterfaceSettings::maximumScale), (int) (baseHeight * ui::InterfaceSettings::maximumScale));
        constrainer.setFixedAspectRatio((double) baseWidth / (double) baseHeight);
        setConstrainer(&constrainer);
        setResizable(true, true);
    }

    applyScale(initialScale);
    startTimerHz(refreshHz);
}

PluginEditor::~PluginEditor()
{
    stopTimer();

    if (std::abs(settings.scale - savedScale) > 0.001f)
        settings.save();

    content.reset();
    setLookAndFeel(nullptr);
}

void PluginEditor::rebuild()
{
    // A new theme: new look and new components (they pick their colours up when created).
    content.reset();
    ui::setCurrentTheme(settings.theme == "Light" ? ui::Theme::light() : ui::Theme::dark());
    auto newLook = std::make_unique<ui::LookAndFeel>(ui::currentTheme());
    setLookAndFeel(newLook.get());
    lookAndFeel = std::move(newLook);

    content = std::make_unique<Content>(pluginProcessor, settings);
    content->onTab = [this](Page p) { showPage(p); };
    content->getSettings().onThemeChange = [this](const juce::String& theme)
    {
        if (theme == settings.theme)
            return;

        settings.theme = theme;
        settings.save();
        savedScale = settings.scale;

        // Rebuild after this click has finished (the button that called us is deleted).
        juce::MessageManager::callAsync([safe = juce::Component::SafePointer<PluginEditor>(this)]
        {
            if (safe != nullptr)
            {
                safe->rebuild();
                safe->resized();
            }
        });
    };
    content->getSettings().onScaleChange = [this](float scale) { scaleBeforeFit = 0.0f; applyScale(scale); };
    content->onFullScreen = [this] { toggleFullScreen(); };
    addAndMakeVisible(*content);
    content->show(page);
    content->showSection(section);
}

void PluginEditor::setTheme(const juce::String& themeName)
{
    settings.theme = themeName;
    rebuild();
    resized();
}

void PluginEditor::applyScale(float scale)
{
    scale = juce::jlimit(ui::InterfaceSettings::minimumScale, ui::InterfaceSettings::maximumScale, scale);
    settings.scale = scale;
    const juce::ScopedValueSetter<bool> guard(settingSize, true);
    setSize(juce::roundToInt((float) baseWidth * scale), juce::roundToInt((float) baseHeight * scale));
}

void PluginEditor::showPage(Page newPage)
{
    page = newPage;
    content->show(page);
}

void PluginEditor::showRigSection(ChainStrip::Section newSection)
{
    section = newSection;
    content->showSection(section);
}

void PluginEditor::refreshNow()
{
    content->update();
}

void PluginEditor::timerCallback()
{
    content->update();

    // Full screen can also be switched from the window's title bar: lay the window out again when it changes.
    if (const bool fullScreen = isFullScreen(); fullScreen != wasFullScreen)
    {
        wasFullScreen = fullScreen;

        if (auto* window = getTopLevelComponent(); window != nullptr && window != this)
            window->resized();
    }

    // Remember a size chosen by dragging the window corner, a second after it settles.
    if (std::abs(settings.scale - savedScale) > 0.001f && ++settleTicks > refreshHz)
    {
        settleTicks = 0;
        settings.save();
        savedScale = settings.scale;
    }
}

bool PluginEditor::isFullScreen() const
{
    if (! juce::JUCEApplicationBase::isStandaloneApp())
        return false;

    auto* window = dynamic_cast<juce::ResizableWindow*>(getTopLevelComponent());
    return window != nullptr && window->isFullScreen();
}

void PluginEditor::toggleFullScreen()
{
    if (juce::JUCEApplicationBase::isStandaloneApp())
    {
        if (auto* window = dynamic_cast<juce::ResizableWindow*>(getTopLevelComponent()))
            window->setFullScreen(! window->isFullScreen());

        return;
    }

    // In a host the window is the host's: the most we can do is grow the editor to fill the screen.
    if (scaleBeforeFit > 0.0f)
    {
        const float previous = scaleBeforeFit;
        scaleBeforeFit = 0.0f;
        applyScale(previous);
        return;
    }

    const auto* display = juce::Desktop::getInstance().getDisplays().getDisplayForRect(getScreenBounds());

    if (display == nullptr)
        return;

    const auto room = display->userBounds;
    const float fit = std::min(((float) room.getWidth() - 20.0f) / (float) baseWidth,
                               ((float) room.getHeight() - 70.0f) / (float) baseHeight); // the host's title bar and borders
    scaleBeforeFit = settings.scale;
    applyScale(fit);
}

void PluginEditor::Constrainer::checkBounds(juce::Rectangle<int>& bounds, const juce::Rectangle<int>& previous, const juce::Rectangle<int>& limits,
                                            bool isStretchingTop, bool isStretchingLeft, bool isStretchingBottom, bool isStretchingRight)
{
    if (owner.isFullScreen())
        return; // the screen sets the size; resized() fits the drawing in

    juce::ComponentBoundsConstrainer::checkBounds(bounds, previous, limits, isStretchingTop, isStretchingLeft, isStretchingBottom, isStretchingRight);
}

void PluginEditor::paint(juce::Graphics& g)
{
    g.fillAll(ui::currentTheme().background);
}

void PluginEditor::resized()
{
    // Scale the drawing to fit, centred (in full screen the window's shape is the screen's).
    const float scale = std::min((float) getWidth() / (float) baseWidth, (float) getHeight() / (float) baseHeight);
    const float x = ((float) getWidth() - (float) baseWidth * scale) * 0.5f;
    const float y = ((float) getHeight() - (float) baseHeight * scale) * 0.5f;

    if (! settingSize && ! isFullScreen())
        settings.scale = juce::jlimit(ui::InterfaceSettings::minimumScale, ui::InterfaceSettings::maximumScale, scale);

    if (content != nullptr)
    {
        content->setTransform(juce::AffineTransform::scale(scale).translated(x, y));
        content->setBounds(0, 0, baseWidth, baseHeight);
    }
}

} // namespace dsg
