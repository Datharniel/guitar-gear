#include "plugin/Tone3000Page.h"

#include "plugin/Parameters.h"
#include "plugin/PluginProcessor.h"
#include "plugin/ProvisionalStyle.h"
#include "plugin/Rig.h"
#include "ui/AmpArt.h"
#include "ui/Painters.h"

namespace dsg
{

namespace
{
using namespace provisional;
using t3k::Gear;

constexpr int rowHeight = 52;
constexpr int imageSize = 150;

const t3k::Client::List listKinds[] { t3k::Client::List::favorited, t3k::Client::List::created, t3k::Client::List::downloaded,
                                      t3k::Client::List::trending, t3k::Client::List::latest };

struct ToneAndModels
{
    t3k::Tone tone;
    juce::Array<t3k::Model> models;
};

juce::String describeModel(const t3k::Model& m)
{
    juce::String text = m.name.isNotEmpty() ? m.name : "Model " + juce::String(m.id);

    if (m.architecture.isNotEmpty())
        text << "  (A" << m.architecture << (m.size.isNotEmpty() ? ", " + m.size : juce::String()) << ")";
    else if (m.size.isNotEmpty())
        text << "  (" << m.size << ")";

    return text;
}
} // namespace

struct Tone3000Page::Detail
{
    t3k::Tone tone;
    juce::Array<t3k::Model> models;
    bool loading = false;
};

//==============================================================================
Tone3000Page::Tone3000Page(PluginProcessor& processorToUse)
    : processor(processorToUse)
{
    for (auto* label : { &status, &message, &notice })
    {
        label->setFont(uiFont(13.5f));
        label->setColour(juce::Label::textColourId, colours::text());
    }

    status.setFont(uiFont(15.0f, juce::Font::bold));
    message.setJustificationType(juce::Justification::centredLeft);
    website.setColour(juce::HyperlinkButton::textColourId, colours::accent());
    website.setFont(uiFont(13.0f), false, juce::Justification::centred);

    connect.onClick = [this] { connectOrDisconnect(); };
    cancelFlow.onClick = [this] { service->getFlow().cancel(); };

    browseTarget.addItemList({ "Amps (NAM)", "Amps + cab (NAM)", "Cabs (IR)", "Pedals (NAM)", "Spaces", "All types" }, 1);
    browseTarget.setSelectedItemIndex(0, juce::dontSendNotification);
    browseTarget.onChange = [this] { reloadList(false); };
    browse.onClick = [this] { withIntroduction([this] { startBrowse(currentTarget()); }); };

    listChoice.addItemList({ "My favorites", "Created by me", "Downloaded by me", "Trending", "Latest" }, 1);
    listChoice.setSelectedItemIndex(3, juce::dontSendNotification); // opens on Trending (listKinds[3])
    listChoice.onChange = [this] { reloadList(false); };
    refresh.onClick = [this] { reloadList(false); };

    search.setTextToShowWhenEmpty("Search these lists by title...", colours::dimText());
    search.setColour(juce::TextEditor::backgroundColourId, colours::raised());
    search.setColour(juce::TextEditor::textColourId, colours::text());
    search.setFont(uiFont(14.0f));
    search.setTooltip("Filters your lists by title. To search the whole TONE3000 catalogue, use Browse TONE3000 (its own search, in the browser).");
    search.onTextChange = [this] { searchChanged(); };
    search.onReturnKey = [this] { searchChangedAt = 0; reloadList(false); };
    more.onClick = [this] { reloadList(true); };

    list.setModel(this);
    list.setRowHeight(rowHeight);
    list.setColour(juce::ListBox::backgroundColourId, juce::Colours::transparentBlack); // paint() mills a pocket for it

    description.setMultiLine(true, true);
    description.setReadOnly(true);
    description.setScrollbarsShown(true);
    description.setColour(juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack); // on the floor of the detail tray
    description.setColour(juce::TextEditor::textColourId, colours::dimText());
    description.setColour(juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);

    load.onClick = [this] { downloadAndLoad(); };
    openOnWebsite.onClick = [this]
    {
        // The link comes from TONE3000's answer: open only a web page, never a file or another kind of link.
        if (detail != nullptr && detail->tone.url.startsWithIgnoreCase("https://"))
            juce::URL(detail->tone.url).launchInDefaultBrowser();
    };

    notice.setText("Dark Prowler uses TONE3000 to give you access to a huge library of Neural Amp Modeler (NAM) "
                   "captures and impulse responses (IRs) of real gear, created by a global community of musicians.\n\n"
                   "You sign in and choose tones on tone3000.com, in your web browser. Dark Prowler is a personal "
                   "project, not an official TONE3000 partner.",
                   juce::dontSendNotification);
    notice.setJustificationType(juce::Justification::topLeft);
    notice.setColour(juce::Label::backgroundColourId, colours::raised());
    noticeContinue.onClick = [this]
    {
        service->markIntroductionSeen();
        notice.setVisible(false);
        noticeContinue.setVisible(false);
        noticeCancel.setVisible(false);

        if (auto then = std::move(afterNotice))
            then();
    };
    noticeCancel.onClick = [this]
    {
        afterNotice = nullptr;
        notice.setVisible(false);
        noticeContinue.setVisible(false);
        noticeCancel.setVisible(false);
    };

    for (juce::Component* c : std::initializer_list<juce::Component*> {
             &status, &connect, &website, &browseTarget, &browse, &listChoice, &refresh, &search, &more, &list,
             &models, &loadInto, &load, &openOnWebsite, &description, &message })
        addAndMakeVisible(c);

    addChildComponent(cancelFlow);
    addChildComponent(notice);
    addChildComponent(noticeContinue);
    addChildComponent(noticeCancel);

    service->addChangeListener(this);
    updateStatus();
    updateDetail();
}

Tone3000Page::~Tone3000Page()
{
    service->removeChangeListener(this);
}

//==============================================================================
void Tone3000Page::changeListenerCallback(juce::ChangeBroadcaster*)
{
    updateStatus();

    if (service->isConnected() && ! listLoadedOnce && isShowing())
        reloadList(false);
}

void Tone3000Page::searchChanged()
{
    // Search after a short pause in typing, not on every key.
    searchChangedAt = juce::Time::getMillisecondCounter();
    startTimerHz(4);
}

void Tone3000Page::timerCallback()
{
    updateStatus();

    if (searchChangedAt != 0 && juce::Time::getMillisecondCounter() - searchChangedAt > 400)
    {
        searchChangedAt = 0;
        reloadList(false);
    }

    if (! service->getFlow().isActive() && searchChangedAt == 0)
        stopTimer();
}

void Tone3000Page::pageShown()
{
    updateStatus();

    if (service->isConnected() && ! listLoadedOnce)
        reloadList(false);
}

void Tone3000Page::updateStatus()
{
    const bool flowActive = service->getFlow().isActive();
    juce::String text;

    if (! service->hasApiKey())
        text = "No TONE3000 API key in this build: put T3K_PUBLISHABLE_KEY in the .env file and rebuild.";
    else if (service->getFlow().isExchanging())
        text = "Signing in to TONE3000...";
    else if (flowActive)
        text = "Waiting for your web browser: sign in and pick a tone on tone3000.com...";
    else if (service->isConnected())
        text = "Connected to TONE3000" + (service->getUser().username.isNotEmpty() ? " as " + service->getUser().name() : juce::String());
    else
        text = "Not connected to TONE3000";

    status.setText(text, juce::dontSendNotification);
    connect.setButtonText(service->isConnected() ? "Disconnect" : "Connect...");
    connect.setEnabled(service->hasApiKey() && ! flowActive);
    cancelFlow.setVisible(flowActive);
    browse.setEnabled(service->hasApiKey() && ! flowActive);

    for (auto* c : std::initializer_list<juce::Component*> { &listChoice, &refresh, &search })
        c->setEnabled(service->isConnected());

    more.setVisible(service->isConnected() && page < totalPages && listChoice.getSelectedItemIndex() < 3);
}

void Tone3000Page::setMessage(const juce::String& text, bool isError)
{
    message.setText(text, juce::dontSendNotification);
    message.setColour(juce::Label::textColourId, isError ? colours::bad() : colours::dimText());
}

//==============================================================================
void Tone3000Page::withIntroduction(std::function<void()> then)
{
    if (service->hasSeenIntroduction())
    {
        then();
        return;
    }

    afterNotice = std::move(then);
    notice.setVisible(true);
    noticeContinue.setVisible(true);
    noticeCancel.setVisible(true);
    notice.toFront(false);
    noticeContinue.toFront(false);
    noticeCancel.toFront(false);
}

void Tone3000Page::connectOrDisconnect()
{
    if (service->isConnected())
    {
        service->disconnect();
        tones.clear();
        list.updateContent();
        listLoadedOnce = false;
        setMessage("Disconnected. The models you downloaded stay on this Mac.");
        return;
    }

    withIntroduction([this]
    {
        t3k::AuthFlow::Request request;
        request.kind = t3k::AuthFlow::Request::Kind::connect;
        startFlow(request);
    });
}

juce::String Tone3000Page::gearsFor(Target target) const
{
    switch (target)
    {
        case Target::amp: return "amp";
        case Target::ampCab: return "amp-cab";
        case Target::cab: return "cab";
        case Target::pedal: return "pedal";
        case Target::space: return "space";
        case Target::all: return {};
    }

    return {};
}

Tone3000Page::Target Tone3000Page::currentTarget() const
{
    return (Target) juce::jlimit(0, (int) Target::all, browseTarget.getSelectedItemIndex());
}

juce::String Tone3000Page::formatFor(Target target) const
{
    switch (target)
    {
        case Target::amp:
        case Target::ampCab:
        case Target::pedal: return "nam";
        case Target::cab: return "ir";
        case Target::space: return {}; // not documented yet: whatever TONE3000 has
        case Target::all: return {};
    }

    return {};
}

void Tone3000Page::startBrowse(Target target)
{
    t3k::AuthFlow::Request request;
    request.kind = t3k::AuthFlow::Request::Kind::selectTone;
    request.gears = gearsFor(target);
    request.format = formatFor(target);
    startFlow(request);
}

namespace
{
Tone3000Page::Target targetFor(SlotKind kind)
{
    switch (kind)
    {
        case SlotKind::amp: return Tone3000Page::Target::amp;
        case SlotKind::cab: return Tone3000Page::Target::cab;
        case SlotKind::pedal: return Tone3000Page::Target::pedal;
        case SlotKind::space: break;
    }

    return Tone3000Page::Target::space;
}
} // namespace

void Tone3000Page::browseFor(SlotKind kind, int slot)
{
    pendingSlot = std::make_pair(kind, slot);
    browseTarget.setSelectedItemIndex((int) targetFor(kind), juce::dontSendNotification);
    reloadList(false); // the lists show the same kind
    withIntroduction([this, kind]
    {
        // An amp slot takes both amps and amps with a cab.
        t3k::AuthFlow::Request request;
        request.kind = t3k::AuthFlow::Request::Kind::selectTone;
        request.gears = kind == SlotKind::amp ? juce::String("amp_amp-cab") : gearsFor(targetFor(kind));
        request.format = formatFor(targetFor(kind));
        startFlow(request);
    });
}

void Tone3000Page::findReplacement(SlotKind kind, int slot, int toneId)
{
    pendingSlot = std::make_pair(kind, slot);
    t3k::AuthFlow::Request request;
    request.kind = t3k::AuthFlow::Request::Kind::loadTone;
    request.toneId = toneId;
    request.gears = kind == SlotKind::amp ? juce::String("amp_amp-cab") : gearsFor(targetFor(kind));
    request.format = formatFor(targetFor(kind));
    withIntroduction([this, request] { startFlow(request); });
}

void Tone3000Page::startFlow(const t3k::AuthFlow::Request& request)
{
    const int originalTone = request.toneId;

    const bool started = service->getFlow().begin(request, [safe = juce::Component::SafePointer<Tone3000Page>(this), originalTone](t3k::AuthFlow::Outcome outcome)
    {
        if (safe == nullptr)
            return;

        using Status = t3k::AuthFlow::Outcome::Status;
        safe->updateStatus();

        switch (outcome.status)
        {
            case Status::picked:
                safe->setMessage(originalTone > 0 && outcome.toneId != originalTone
                                     ? "TONE3000 offered a replacement for the missing tone: pick a model and load it."
                                     : "Pick a model and load it.");
                safe->showTone(outcome.toneId);
                safe->reloadList(false);
                break;

            case Status::connected:
                safe->setMessage("Connected.");
                safe->reloadList(false);
                break;

            case Status::canceled:
                safe->setMessage(safe->service->isConnected() ? "Nothing picked (still connected)." : "Canceled.");
                safe->reloadList(false);
                break;

            case Status::failed:
                safe->setMessage(outcome.error, true);
                break;
        }
    });

    if (! started)
        setMessage(service->getFlow().isActive() ? "A TONE3000 window is already open in the browser (Cancel sign-in to start again)."
                                                 : "Could not start the TONE3000 sign-in.",
                   true);
    else
        setMessage("Opened tone3000.com in your web browser.");

    updateStatus();
    startTimerHz(2);
}

//==============================================================================
void Tone3000Page::reloadList(bool append)
{
    if (! service->isConnected())
        return;

    if (listLoading)
    {
        reloadWhenDone = reloadWhenDone || ! append;
        return;
    }

    const int requestedPage = append ? page + 1 : 1;
    const auto kind = listKinds[(size_t) juce::jlimit(0, 4, listChoice.getSelectedItemIndex())];
    const auto target = currentTarget();
    listLoading = true;
    listLoadedOnce = true;

    // The API's lists take one `gear` at a time: Amps asks for amp and amp-cab and merges them.
    // The format is checked here (Cabs shows only IRs). Latest takes no filter at all.
    juce::Array<Gear> gears;

    switch (target)
    {
        case Target::amp: gears = { Gear::amp }; break;
        case Target::ampCab: gears = { Gear::ampCab }; break;
        case Target::cab: gears = { Gear::cab }; break;
        case Target::pedal: gears = { Gear::pedal }; break;
        case Target::space: gears = { Gear::space }; break;
        case Target::all: break;
    }

    const auto format = formatFor(target);
    const auto text = search.getText().trim();
    auto* svc = &*service;
    service->run<t3k::Result<t3k::Page>>([svc, kind, requestedPage, gears, format, text]() -> t3k::Result<t3k::Page>
    {
        t3k::Page merged;
        merged.page = requestedPage;
        const bool filterByRequest = kind != t3k::Client::List::latest && ! gears.isEmpty();
        const juce::Array<Gear> requests = filterByRequest ? gears : juce::Array<Gear> { Gear::unknown };

        for (const auto gear : requests)
        {
            const auto result = svc->getClient().listTones(kind, requestedPage, 25, gear, text);

            if (! result.ok())
                return result;

            merged.totalPages = std::max(merged.totalPages, result.value->totalPages);

            for (const auto& tone : result.value->tones)
            {
                const bool wantedGear = gears.isEmpty() || gears.contains(tone.gear);
                const bool wantedFormat = format.isEmpty() || tone.format == format;
                // Trending and latest take no query: filter their few tones here.
                const bool wantedText = text.isEmpty() || tone.title.containsIgnoreCase(text);
                const bool seen = std::any_of(merged.tones.begin(), merged.tones.end(), [&](const t3k::Tone& t) { return t.id == tone.id; });

                if (wantedGear && wantedFormat && wantedText && ! seen)
                    merged.tones.add(tone);
            }
        }

        return t3k::Result<t3k::Page>::success(merged);
    },
                                         [safe = juce::Component::SafePointer<Tone3000Page>(this), append](t3k::Result<t3k::Page> result)
    {
        if (safe == nullptr)
            return;

        safe->listLoading = false;

        if (std::exchange(safe->reloadWhenDone, false))
        {
            safe->reloadList(false); // a newer choice: this answer is stale
            return;
        }

        if (! result.ok())
        {
            safe->setMessage(result.error.message, true);
            return;
        }

        if (! append)
            safe->tones.clear();

        safe->tones.addArray(result.value->tones);
        safe->page = result.value->page;
        safe->totalPages = result.value->totalPages;
        safe->list.updateContent();
        safe->list.repaint();
        safe->updateStatus();

        if (safe->tones.isEmpty())
            safe->setMessage(safe->search.getText().trim().isNotEmpty()
                                 ? "No tones match. To search the whole catalogue, use Browse TONE3000."
                                 : "Nothing of this type in this list. Use Browse TONE3000 to find tones.");
    });
}

int Tone3000Page::getNumRows()
{
    return tones.size();
}

void Tone3000Page::paintListBoxItem(int row, juce::Graphics& g, int width, int height, bool selected)
{
    if (row < 0 || row >= tones.size())
        return;

    const auto& tone = tones.getReference(row);
    const auto& theme = ui::currentTheme();

    // Each tone on its own card; the selected one lit, with a pink edge.
    const auto card = juce::Rectangle<float>(4.0f, 3.0f, (float) width - 8.0f, (float) height - 6.0f);

    if (selected)
    {
        g.setColour(theme.accent.withAlpha(theme.name == "Dark" ? 0.12f : 0.09f));
        g.fillRoundedRectangle(card, 9.0f);
        g.setColour(theme.accent.withAlpha(0.6f));
        g.drawRoundedRectangle(card.reduced(0.5f), 9.0f, 1.0f);
    }
    else if (row > 0)
    {
        g.setColour(theme.text.withAlpha(0.06f));
        g.fillRect(14.0f, 0.0f, (float) width - 28.0f, 1.0f);
    }

    auto area = card.toNearestInt().reduced(8, 6);
    const auto thumb = area.removeFromLeft(area.getHeight()).toFloat();

    {
        // The tone's picture with rounded corners and a fine frame.
        juce::Graphics::ScopedSaveState state(g);
        juce::Path clip;
        clip.addRoundedRectangle(thumb, 6.0f);
        g.reduceClipRegion(clip);

        if (const auto* image = tone.images.isEmpty() ? nullptr : imageFor(tone.images[0]))
            g.drawImage(*image, thumb, juce::RectanglePlacement::centred | juce::RectanglePlacement::fillDestination);
        else
        {
            g.setColour(colours::raised().brighter(0.1f));
            g.fillRect(thumb);
            ui::drawSigil(g, thumb.getCentre(), thumb.getWidth() * 0.32f, theme.accent.withAlpha(0.35f));
        }
    }

    g.setColour(theme.text.withAlpha(0.15f));
    g.drawRoundedRectangle(thumb.reduced(0.5f), 6.0f, 1.0f);

    area.removeFromLeft(12);
    auto titleRow = area.removeFromTop(area.getHeight() / 2);
    g.setColour(tone.isLoadable() ? colours::text() : colours::dimText());
    g.setFont(ui::font(14.5f, ui::Weight::semibold));
    g.drawText(tone.title, titleRow, juce::Justification::bottomLeft, true);

    // A chip with the kind of gear, then the format and the creator.
    auto info = area.withTrimmedTop(3);
    const auto chipText = t3k::gearLabel(tone.gear).toUpperCase();
    const auto chipFont = ui::font(10.0f, ui::Weight::bold, 0.1f);
    const float chipWidth = juce::GlyphArrangement::getStringWidth(chipFont, chipText) + 14.0f;
    const auto chip = juce::Rectangle<float>((float) info.getX(), (float) info.getY(), chipWidth, 17.0f);
    g.setColour(theme.accent.withAlpha(0.14f));
    g.fillRoundedRectangle(chip, 8.5f);
    g.setColour(theme.accentText);
    g.setFont(chipFont);
    g.drawText(chipText, chip, juce::Justification::centred);

    g.setColour(colours::dimText());
    g.setFont(ui::font(12.0f));
    g.drawText(t3k::formatLabel(tone.format) + juce::String::fromUTF8("  \xc2\xb7  ") + tone.creator.name() + (tone.isLoadable() ? juce::String() : "  (not supported)"),
               info.withTrimmedLeft((int) chipWidth + 8).withHeight(17), juce::Justification::centredLeft, true);
}

void Tone3000Page::selectedRowsChanged(int lastRowSelected)
{
    if (lastRowSelected >= 0 && lastRowSelected < tones.size())
        showTone(tones.getReference(lastRowSelected));
}

//==============================================================================
void Tone3000Page::showTone(int toneId)
{
    detail = std::make_unique<Detail>();
    detail->tone.id = toneId;
    detail->loading = true;
    updateDetail();

    auto* svc = &*service;
    service->run<t3k::Result<ToneAndModels>>([svc, toneId]() -> t3k::Result<ToneAndModels>
    {
        const auto tone = svc->getClient().getTone(toneId);

        if (! tone.ok())
            return t3k::Result<ToneAndModels>::failure(tone.error);

        const auto found = svc->getClient().listModels(*tone.value);

        if (! found.ok())
            return t3k::Result<ToneAndModels>::failure(found.error);

        return t3k::Result<ToneAndModels>::success({ *tone.value, *found.value });
    },
    [safe = juce::Component::SafePointer<Tone3000Page>(this), toneId](t3k::Result<ToneAndModels> result)
    {
        if (safe == nullptr || safe->detail == nullptr || safe->detail->tone.id != toneId)
            return;

        if (! result.ok())
        {
            safe->detail.reset();
            safe->setMessage(result.error.message, true);
            safe->updateDetail();
            return;
        }

        safe->detail->tone = result.value->tone;
        safe->detail->models = result.value->models;
        safe->detail->loading = false;
        safe->updateDetail();
    });
}

void Tone3000Page::showTone(const t3k::Tone& tone)
{
    showTone(tone.id);
}

void Tone3000Page::fillLoadTargets()
{
    loadInto.clear(juce::dontSendNotification);

    if (detail == nullptr || detail->loading)
        return;

    const auto& tone = detail->tone;
    const bool ampCapture = tone.format == "nam" && (tone.gear == Gear::amp || tone.gear == Gear::ampCab);
    const bool cabIr = tone.format == "ir" && tone.gear != Gear::space;
    const bool pedalCapture = tone.format == "nam" && tone.gear == Gear::pedal;

    // A pedal file goes into one of its copies: the one that asked for it, otherwise the first.
    const auto addCopies = [this](SlotKind kind, PedalType type, const juce::String& typeName)
    {
        for (int copy = 0; copy < maxPedalCopies; ++copy)
            loadInto.addItem(unitInfo({ type, copy }).displayName + " pedal (" + typeName + ")", copy + 1);

        const int copy = pendingSlot && pendingSlot->first == kind ? juce::jlimit(0, maxPedalCopies - 1, pendingSlot->second) : 0;
        loadInto.setSelectedItemIndex(copy, juce::dontSendNotification);
    };

    if (pedalCapture)
    {
        addCopies(SlotKind::pedal, PedalType::capture, "NAM Capture");
        return;
    }

    if (tone.format == "ir" && tone.gear == Gear::space)
    {
        addCopies(SlotKind::space, PedalType::space, "Space");
        return;
    }

    if (ampCapture || cabIr)
    {
        const auto kind = ampCapture ? SlotKind::amp : SlotKind::cab;
        const juce::String prefix = ampCapture ? "Amp slot " : "Cab slot ";

        for (int i = 0; i < Engine::numSlots; ++i)
            loadInto.addItem(prefix + params::slotNames[i], i + 1);

        // The slot that asked for it, otherwise the active one.
        int slot = juce::roundToInt(processor.getParameters().getRawParameterValue(ampCapture ? params::id::ampSlot : params::id::cabSlot)->load());

        if (pendingSlot && pendingSlot->first == kind)
            slot = pendingSlot->second;

        loadInto.setSelectedItemIndex(slot, juce::dontSendNotification);
    }
}

void Tone3000Page::updateDetail()
{
    const bool has = detail != nullptr && ! detail->loading;
    models.clear(juce::dontSendNotification);

    if (has)
    {
        for (int i = 0; i < detail->models.size(); ++i)
            models.addItem(describeModel(detail->models.getReference(i)), i + 1);

        models.setSelectedItemIndex(0, juce::dontSendNotification);
        description.setText(detail->tone.description.isNotEmpty() ? detail->tone.description : juce::String("No description."), false);

        if (detail->models.isEmpty())
            setMessage("This tone has no models this plugin can load.", true);
    }
    else
    {
        description.setText(detail != nullptr ? "Loading..." : juce::String(), false);
    }

    fillLoadTargets();

    for (auto* c : std::initializer_list<juce::Component*> { &models, &loadInto, &load, &openOnWebsite, &description })
        c->setVisible(detail != nullptr);

    models.setEnabled(has && ! detail->models.isEmpty());
    loadInto.setEnabled(loadInto.getNumItems() > 0);
    load.setEnabled(has && ! detail->models.isEmpty() && loadInto.getNumItems() > 0);
    openOnWebsite.setEnabled(has && detail->tone.url.isNotEmpty());

    if (has && loadInto.getNumItems() == 0)
        setMessage("This plugin cannot load this kind of tone.", true);

    repaint();
}

void Tone3000Page::downloadAndLoad()
{
    if (detail == nullptr || detail->loading || models.getSelectedItemIndex() < 0 || loadInto.getSelectedItemIndex() < 0)
        return;

    const auto tone = detail->tone;
    const auto model = detail->models[models.getSelectedItemIndex()];
    const bool pedal = tone.format == "nam" && tone.gear == Gear::pedal;
    const bool space = tone.format == "ir" && tone.gear == Gear::space;
    const bool amp = tone.format == "nam" && ! pedal;
    const int slot = loadInto.getSelectedItemIndex();
    load.setEnabled(false);
    setMessage("Downloading " + model.name + "...");

    service->download(tone, model, [safe = juce::Component::SafePointer<Tone3000Page>(this), tone, amp, pedal, space, slot](t3k::Result<t3k::Service::Fetched> result)
    {
        if (safe == nullptr)
            return;

        safe->load.setEnabled(true);

        if (! result.ok())
        {
            safe->setMessage(result.error.message, true);
            return;
        }

        auto& p = safe->processor;
        const auto kind = pedal ? SlotKind::pedal : space ? SlotKind::space : amp ? SlotKind::amp : SlotKind::cab;
        p.getEngine().requestLoad(kind, slot, result.value->file); // for the pedals, `slot` is the copy

        // Hear it: select the slot in this scene.
        const auto setPlain = [&p](const juce::String& id, float plain)
        {
            if (auto* parameter = p.getParameters().getParameter(id))
            {
                parameter->beginChangeGesture();
                parameter->setValueNotifyingHost(parameter->convertTo0to1(plain));
                parameter->endChangeGesture();
            }
        };

        if (pedal || space)
        {
            // The pedal goes on the board if it is not there yet (Copycat before the amp, Alley after the cab), and on in this scene.
            const PedalUnit unit { pedal ? PedalType::capture : PedalType::space, slot };
            auto layout = p.getRig().getBoardLayout();

            if (! layout.contains(unit))
            {
                layout.place(unit, pedal ? PedalZone::pre : PedalZone::post, numPedalUnits);
                p.getRig().setBoardLayout(layout);
            }

            setPlain(unitInfo(unit).onId, 1.0f);
            safe->pendingSlot.reset();
            safe->setMessage("Loaded \"" + tone.title + "\" into the " + unitInfo(unit).displayName + " pedal. Save the preset to keep it.");
            p.bumpStatusVersion();
            return;
        }

        setPlain(amp ? params::id::ampSlot : params::id::cabSlot, (float) slot);
        juce::String text = "Loaded \"" + tone.title + "\" into " + (amp ? "amp" : "cab") + " slot " + params::slotNames[slot] + ".";

        // An amp + cab capture already has its cab: the cab stage is switched off in this scene.
        if (tone.gear == Gear::ampCab)
        {
            setPlain(params::id::cabOn, 0.0f);
            text << " It includes a cab, so the Cab is off in this scene.";
        }

        safe->pendingSlot.reset();
        safe->setMessage(text + " Save the preset to keep it.");
        p.bumpStatusVersion();
    });
}

const juce::Image* Tone3000Page::imageFor(const juce::String& url)
{
    if (const auto it = images.find(url); it != images.end())
        return it->second.isValid() ? &it->second : nullptr;

    if (url.isEmpty() || imagesRequested.count(url) > 0)
        return nullptr;

    imagesRequested.insert(url);
    auto* svc = &*service;
    service->runImage<t3k::Result<juce::MemoryBlock>>([svc, url] { return svc->getClient().fetchPublic(url); },
                                                 [safe = juce::Component::SafePointer<Tone3000Page>(this), url](t3k::Result<juce::MemoryBlock> result)
    {
        if (safe == nullptr)
            return;

        safe->images[url] = result.ok() ? juce::ImageFileFormat::loadFrom(result.value->getData(), result.value->getSize()) : juce::Image();
        safe->list.repaint();
        safe->repaint();
    });

    return nullptr;
}

//==============================================================================
void Tone3000Page::paintOverChildren(juce::Graphics& g)
{
    if (! tones.isEmpty() || ! list.isVisible())
        return;

    // An empty list: say why, with the sigil.
    const auto area = list.getBounds().toFloat();
    const auto& theme = ui::currentTheme();
    ui::drawSigil(g, area.getCentre().translated(0.0f, -40.0f), 46.0f, theme.accent.withAlpha(0.18f));

    const auto text = ! service->isConnected() ? juce::String("Connect to TONE3000 to see your favorites, your downloads and what is trending.")
                      : listLoading           ? juce::String("Loading...")
                                              : juce::String("Nothing here yet. Browse TONE3000 to find tones, or pick another list.");
    g.setColour(theme.dimText);
    g.setFont(ui::font(13.5f, ui::Weight::medium));
    g.drawFittedText(text, area.withTrimmedTop(area.getHeight() * 0.5f + 20.0f).withHeight(44.0f).reduced(30.0f, 0.0f).toNearestInt(),
                     juce::Justification::centredTop, 2);
}

void Tone3000Page::paint(juce::Graphics& g)
{
    ui::drawPanel(g, getLocalBounds().toFloat(), {}, 10.0f);

    // Branding, as the TONE3000 API terms ask.
    g.setColour(colours::dimText());
    g.setFont(uiFont(12.5f));
    g.drawText("Powered by TONE3000", website.getBounds().translated(-136, 0).withWidth(130), juce::Justification::centredRight);

    // The list and the detail panel each sit in a tray milled into the panel.
    if (list.isVisible())
        ui::drawRecess(g, list.getBounds().toFloat().expanded(1.0f), 8.0f);

    const auto detailArea = getLocalBounds().reduced(14).withTrimmedTop(96).withTrimmedLeft(560);
    ui::drawRecess(g, detailArea.toFloat(), 8.0f);

    auto inner = detailArea.reduced(14);
    auto top = inner.removeFromTop(imageSize);
    const auto imageArea = top.removeFromLeft(imageSize);

    if (detail == nullptr)
    {
        ui::drawSigil(g, detailArea.toFloat().getCentre().translated(0.0f, -70.0f), 70.0f, juce::Colour(0xffff2e93).withAlpha(0.18f));
        g.setColour(colours::dimText());
        g.setFont(uiFont(14.0f));
        g.drawText("Pick a tone in a list, or Browse TONE3000.", detailArea.withTrimmedTop(detailArea.getHeight() / 2 + 30).withHeight(24), juce::Justification::centred);
        return;
    }

    const auto& tone = detail->tone;

    if (const auto* image = tone.images.isEmpty() ? nullptr : imageFor(tone.images[0]))
        g.drawImage(*image, imageArea.toFloat(), juce::RectanglePlacement::centred);
    else
    {
        g.setColour(colours::surface());
        g.fillRoundedRectangle(imageArea.toFloat(), 6.0f);
    }

    top.removeFromLeft(14);
    g.setColour(colours::text());
    g.setFont(uiFont(19.0f, juce::Font::bold));
    g.drawText(detail->loading ? juce::String("Loading...") : tone.title, top.removeFromTop(30), juce::Justification::centredLeft, true);

    if (! detail->loading)
    {
        g.setColour(colours::accent());
        g.setFont(uiFont(14.0f));
        g.drawText(t3k::gearLabel(tone.gear) + "  |  " + t3k::formatLabel(tone.format), top.removeFromTop(22), juce::Justification::centredLeft);
        g.setColour(colours::text());
        g.drawText("by " + tone.creator.name(), top.removeFromTop(22), juce::Justification::centredLeft);
        g.setColour(colours::dimText());
        g.drawText("License: " + t3k::licenseLabel(tone.license), top.removeFromTop(22), juce::Justification::centredLeft);
        g.drawText(juce::String(detail->models.size()) + " model" + (detail->models.size() == 1 ? "" : "s") + " this plugin can load",
                   top.removeFromTop(22), juce::Justification::centredLeft);
    }
}

void Tone3000Page::resized()
{
    auto area = getLocalBounds().reduced(14);

    // Connection row
    auto row = area.removeFromTop(30);
    connect.setBounds(row.removeFromRight(120));
    row.removeFromRight(8);
    website.setBounds(row.removeFromRight(110));
    row.removeFromRight(140); // "Powered by TONE3000"
    cancelFlow.setBounds(row.removeFromRight(130));
    row.removeFromRight(8);
    status.setBounds(row);
    area.removeFromTop(14);

    // Browse row
    row = area.removeFromTop(30);
    auto left = row.removeFromLeft(540);
    browse.setBounds(left.removeFromRight(170));
    left.removeFromRight(8);
    browseTarget.setBounds(left.removeFromLeft(220));
    area.removeFromTop(22);

    // Lists on the left
    auto lists = area.removeFromLeft(540);
    auto controls = lists.removeFromTop(28);
    refresh.setBounds(controls.removeFromRight(80));
    controls.removeFromRight(8);
    listChoice.setBounds(controls.removeFromLeft(200));
    controls.removeFromLeft(8);
    search.setBounds(controls);
    lists.removeFromTop(8);
    message.setBounds(lists.removeFromBottom(40));
    more.setBounds(lists.removeFromBottom(30).removeFromLeft(100));
    lists.removeFromBottom(6);
    list.setBounds(lists);

    // Detail on the right
    auto detailArea = area.withTrimmedLeft(20).reduced(14);
    detailArea.removeFromTop(imageSize + 12);
    auto actions = detailArea.removeFromBottom(30);
    openOnWebsite.setBounds(actions.removeFromRight(150));
    detailArea.removeFromBottom(10);
    auto loadRow = detailArea.removeFromBottom(30);
    load.setBounds(loadRow.removeFromRight(170));
    loadRow.removeFromRight(8);
    loadInto.setBounds(loadRow);
    detailArea.removeFromBottom(8);
    models.setBounds(detailArea.removeFromBottom(30));
    detailArea.removeFromBottom(8);
    description.setBounds(detailArea);

    notice.setBounds(getLocalBounds().withSizeKeepingCentre(520, 220));
    noticeContinue.setBounds(notice.getRight() - 230, notice.getBottom() + 8, 110, 30);
    noticeCancel.setBounds(notice.getRight() - 110, notice.getBottom() + 8, 110, 30);
}

} // namespace dsg
