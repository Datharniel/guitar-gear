#pragma once

#include "engine/Engine.h"
#include "engine/MidiMonitor.h"
#include "plugin/Controls.h"
#include "plugin/RigPanels.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <deque>

namespace dsg
{

class PluginProcessor;

/** Horizontal peak meter, -60 dBFS to 0 dBFS. */
class LevelMeter final : public juce::Component
{
public:
    explicit LevelMeter(juce::String labelText);

    /** Message thread. Linear peak since the last update. */
    void pushPeak(float linearPeak);

    void paint(juce::Graphics& g) override;

private:
    juce::String label;
    float displayedDb = -100.0f;
    float heldDb = -100.0f;
    int holdFrames = 0;
};

/** Shows the most recent MIDI messages, newest at the top. */
class MidiMonitorView final : public juce::Component
{
public:
    static constexpr size_t maxLines = 12;

    void add(const MidiEvent& event, bool programNumbersStartAtOne);
    void clear();
    void setDroppedCount(std::uint32_t count);
    /** Message thread, regularly: lets the activity LED go out. */
    void tick();

    void paint(juce::Graphics& g) override;

private:
    struct Line
    {
        juce::String time;
        juce::String text;
    };

    std::deque<Line> lines;
    juce::uint32 lastMessageAt = 0;
    bool ledShown = false;
    std::uint32_t dropped = 0;
};

/** What a slot's glass screen says: the slot list's rows, and the screens on the amp and on the cab's control box. */
struct SlotDescription
{
    enum class Tone
    {
        loaded,  // pink
        busy,    // amber: loading, downloading
        problem, // red: missing, failed
        empty    // dim
    };

    juce::String name, detail;
    Tone tone = Tone::empty;
    bool detailIsProblem = false; // the detail line is an error message (red)
    bool needsReplacement = false; // a TONE3000 tone that is gone: "Find" looks for another
    bool hasFile = false;

    bool operator==(const SlotDescription&) const = default;
};

SlotDescription describeSlot(PluginProcessor& processor, SlotKind kind, int slot);

/** The colour a screen shows a tone in. */
juce::Colour slotToneColour(SlotDescription::Tone tone);

/**
    One row per slot (A-D): select button, file name and status, Load and Clear.
    Files can also be dropped onto a row.
*/
class SlotList final : public juce::Component,
                       public juce::FileDragAndDropTarget
{
public:
    SlotList(PluginProcessor& processor, SlotKind kind, const char* slotParameterId);

    void refresh();
    void resized() override;
    void paint(juce::Graphics& g) override;

    /** The row's TONE3000 button: browse for this slot (toneId 0), or find a replacement for a missing tone. */
    std::function<void(SlotKind kind, int slot, int replaceToneId)> onTone3000;

    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void fileDragEnter(const juce::StringArray& files, int x, int y) override;
    void fileDragMove(const juce::StringArray& files, int x, int y) override;
    void fileDragExit(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

private:
    struct Row
    {
        juce::TextButton select, load { "Load..." }, clear { "Clear" }, tone3000 { "T3K" };
        juce::Label name, detail;
    };

    void choose(int slot);
    void selectSlot(int slot);
    int rowAt(int y) const;
    bool accepts(const juce::File& file) const;

    PluginProcessor& processor;
    SlotKind kind;
    juce::RangedAudioParameter* slotParameter = nullptr;
    std::array<Row, Engine::numSlots> rows;
    std::array<juce::Rectangle<float>, Engine::numSlots> screens; // the glass screen behind each row's name
    std::unique_ptr<juce::FileChooser> chooser;
    int dragRow = -1;
};

} // namespace dsg
