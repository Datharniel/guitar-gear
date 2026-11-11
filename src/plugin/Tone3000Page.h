#pragma once

#include "engine/SlotLoader.h"
#include "t3k/Service.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <map>
#include <set>

namespace dsg
{

class PluginProcessor;

/**
    Provisional TONE3000 page (milestone 5; the final look is milestone 6).

    - Connect / Disconnect, with a one-time notice before the first sign-in.
    - "Browse TONE3000": the Select flow in the browser, filtered to what the
      chosen target loads (amp captures, cab IRs, pedal captures, spaces).
    - the player's lists: Favorites, Created, Downloaded, Trending, Latest.
    - Tone details: image, title, type, format, creator, licence, description,
      model choice, "Download and load" into an amp or cab slot, and a link to
      the tone on tone3000.com.
    - "Powered by TONE3000" and a link to tone3000.com, as the API terms ask.
*/
class Tone3000Page final : public juce::Component,
                           private juce::ChangeListener,
                           private juce::ListBoxModel,
                           private juce::Timer
{
public:
    explicit Tone3000Page(PluginProcessor& processor);
    ~Tone3000Page() override;

    /** From a slot's TONE3000 button: browse for that kind, and load the result into that slot. */
    void browseFor(SlotKind kind, int slot);

    /** For a preset whose tone became private or was deleted: Load Tone, which can offer a replacement. */
    void findReplacement(SlotKind kind, int slot, int toneId);

    /** The page became visible. */
    void pageShown();

    void paint(juce::Graphics& g) override;
    void paintOverChildren(juce::Graphics& g) override;
    void resized() override;

    /** What the browser and the lists show. */
    enum class Target
    {
        amp,    // amp only (no cab), NAM
        ampCab, // amp + cab, NAM
        cab,    // Cabinet, IR
        pedal,  // Pedal, NAM
        space,
        all
    };

private:
    /** The type chosen at the top: it filters both Browse TONE3000 and the lists. */

    Target currentTarget() const;

    struct Detail;

    void changeListenerCallback(juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void searchChanged();
    juce::uint32 searchChangedAt = 0;

    int getNumRows() override;
    void paintListBoxItem(int row, juce::Graphics& g, int width, int height, bool selected) override;
    void selectedRowsChanged(int lastRowSelected) override;

    void connectOrDisconnect();
    void withIntroduction(std::function<void()> then);
    void startBrowse(Target target);
    void startFlow(const t3k::AuthFlow::Request& request);
    void reloadList(bool append);
    void showTone(int toneId);
    void showTone(const t3k::Tone& tone);
    void downloadAndLoad();
    void updateStatus();
    void updateDetail();
    void setMessage(const juce::String& text, bool isError = false);
    const juce::Image* imageFor(const juce::String& url);
    juce::String gearsFor(Target target) const;
    juce::String formatFor(Target target) const;
    void fillLoadTargets();

    PluginProcessor& processor;
    juce::SharedResourcePointer<t3k::Service> service;

    // Connection
    juce::Label status;
    juce::TextButton connect, cancelFlow { "Cancel sign-in" };
    juce::HyperlinkButton website { "tone3000.com", juce::URL("https://www.tone3000.com") };

    // Browse
    juce::ComboBox browseTarget; // the type: Browse and the lists
    juce::TextButton browse { "Browse TONE3000..." };

    // Lists
    juce::ComboBox listChoice;
    juce::TextEditor search; // filters the lists by title
    juce::TextButton refresh { "Refresh" }, more { "More" };
    juce::ListBox list;
    juce::Array<t3k::Tone> tones;
    int page = 1, totalPages = 1;
    bool listLoading = false;
    bool reloadWhenDone = false; // the type or list changed while loading

    // Detail
    std::unique_ptr<Detail> detail;
    juce::ComboBox models, loadInto;
    juce::TextButton load { "Download and load" }, openOnWebsite { "Open on TONE3000" };
    juce::TextEditor description;

    juce::Label message;
    juce::Label notice; // the one-time introduction
    juce::TextButton noticeContinue { "Continue" }, noticeCancel { "Cancel" };
    std::function<void()> afterNotice;

    // Where the next picked tone should go (from a slot's button)
    std::optional<std::pair<SlotKind, int>> pendingSlot;

    std::map<juce::String, juce::Image> images;
    std::set<juce::String> imagesRequested;
    bool listLoadedOnce = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Tone3000Page)
};

} // namespace dsg
