#pragma once

#include "ui/Painters.h"
#include "ui/Theme.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace dsg::ui
{

/**
    The design sheet the player picks from (PLANO.md, "Processo de design"):
    three leopard variants, three knob styles, two footswitches and three LEDs,
    for one theme, plus the palette with its contrast ratios.
    Rendered to PNG by tools/snapshot.
*/
class DesignSheet final : public juce::Component
{
public:
    static constexpr int sheetWidth = 1600;
    static constexpr int sheetHeight = 1240;

    explicit DesignSheet(Theme themeToShow);
    void paint(juce::Graphics& g) override;

private:
    void paintPalette(juce::Graphics& g, juce::Rectangle<float> area) const;
    void paintLeopards(juce::Graphics& g, juce::Rectangle<float> area) const;
    void paintKnobs(juce::Graphics& g, juce::Rectangle<float> area) const;
    void paintSwitches(juce::Graphics& g, juce::Rectangle<float> area) const;
    void sectionTitle(juce::Graphics& g, juce::Rectangle<float>& area, const juce::String& title) const;

    Theme theme;
};

} // namespace dsg::ui
