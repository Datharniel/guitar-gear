#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace dsg
{

/**
    A bar folded away: a thin recessed strip with a chevron, the bar's name and a short summary of what it
    holds (the page and preset, the active scene, the pedals that are on). A click opens the bar again.
*/
class FoldedStrip final : public juce::Button
{
public:
    explicit FoldedStrip(const juce::String& title);

    /** Repaints only when the text changes. */
    void setSummary(const juce::String& newSummary);

    /** A green light blinking at the strip's right end (the folded page keys, away from the rig). */
    void setBeacon(bool lit);

    void paintButton(juce::Graphics& g, bool highlighted, bool down) override;

    static constexpr int height = 22;

private:
    juce::String summary;
    bool beacon = false;
};

/** The small key at a bar's right end that folds it away: a keycap with a chevron pointing up. */
class FoldKey final : public juce::Button
{
public:
    explicit FoldKey(const juce::String& barName);

    void paintButton(juce::Graphics& g, bool highlighted, bool down) override;

    static constexpr int width = 28;
};

} // namespace dsg
