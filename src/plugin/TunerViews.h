#pragma once

#include "dsp/Tuner.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <deque>
#include <functional>
#include <optional>
#include <vector>

namespace dsg
{

class PluginProcessor;

/**
    Reads the tuner input and finds the note, on the message thread. Runs all
    the time (not only while the tuner is on), so the small screen in the
    header can show the note while you play.
*/
class TunerReader
{
public:
    explicit TunerReader(PluginProcessor& processor);

    /** Message thread, about 30 times a second. */
    void update(float referenceA4);

    bool hasReading() const noexcept { return reader.hasReading(); }
    const TunerReading& getReading() const noexcept { return reader.getReading(); }
    float getFrequency() const noexcept { return reader.getFrequency(); }

private:
    PluginProcessor& processor;
    dark::TunerReader reader; // shared with Dark Pride: the median of the last readings, the hold as a string fades
};

/** The small screen next to the Tuner button: the note you are playing and how far off it is. Click to open the tuner. */
class MiniTuner final : public juce::Component,
                        public juce::SettableTooltipClient
{
public:
    explicit MiniTuner(const TunerReader& reader);

    std::function<void()> onClick;

    /** Message thread: repaints when what it shows has changed. */
    void refresh();

    void paint(juce::Graphics& g) override;
    void mouseEnter(const juce::MouseEvent&) override { repaint(); }
    void mouseExit(const juce::MouseEvent&) override { repaint(); }
    void mouseUp(const juce::MouseEvent& e) override;

private:
    const TunerReader& reader;
    juce::String shownNote;
    int shownSegment = -100;
};

/** The big tuner, over the pages while the tuner is on. Click anywhere to close it. */
class TunerDisplay final : public juce::Component
{
public:
    TunerDisplay(const TunerReader& reader, PluginProcessor& processor);

    std::function<void()> onClose;

    /** Message thread, about 30 times a second while visible. */
    void refresh() { repaint(); }

    void paint(juce::Graphics& g) override;
    void mouseUp(const juce::MouseEvent& e) override;

    /** Where the tuner's own panel sits (the rest is dimmed). */
    juce::Rectangle<float> panelArea() const;

private:
    const TunerReader& reader;
    PluginProcessor& processor;
};

} // namespace dsg
