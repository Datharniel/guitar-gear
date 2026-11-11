#include "plugin/HeaderBar.h"

#include "DsgIdentity.h"
#include "plugin/Parameters.h"
#include "plugin/PluginProcessor.h"
#include "ui/Fonts.h"
#include "ui/Painters.h"
#include "ui/Theme.h"

namespace dsg
{

void VerticalMeter::push(float linearPeak)
{
    const float db = juce::Decibels::gainToDecibels(linearPeak, -100.0f);
    shownDb = std::max(db, shownDb - 0.7f);

    if (db >= heldDb)
    {
        heldDb = db;
        holdFrames = 30;
    }
    else if (--holdFrames <= 0)
    {
        heldDb = shownDb;
    }

    repaint();
}

void VerticalMeter::paint(juce::Graphics& g)
{
    const auto& theme = ui::currentTheme();
    const auto area = getLocalBounds().toFloat();
    g.setColour(theme.name == "Dark" ? juce::Colour(0xff26262c) : juce::Colour(0xffe6dde2));
    g.fillRoundedRectangle(area, 2.5f);

    const auto proportion = [](float db) { return juce::jlimit(0.0f, 1.0f, (db + 60.0f) / 60.0f); };
    const float h = area.getHeight() * proportion(shownDb);
    g.setColour(shownDb > -1.0f ? theme.bad : shownDb > -12.0f ? theme.warning : theme.accent);
    g.fillRoundedRectangle(area.withTop(area.getBottom() - h), 2.5f);

    if (heldDb > -60.0f)
    {
        g.setColour(theme.text);
        g.fillRect(area.getX(), area.getBottom() - area.getHeight() * proportion(heldDb), area.getWidth(), 1.5f);
    }
}

//==============================================================================
HeaderBar::HeaderBar(PluginProcessor& processorToUse)
    : processor(processorToUse),
      input(processorToUse, params::id::inputGain, "Input"),
      gateThreshold(processorToUse, params::id::gateThreshold, "Threshold"),
      output(processorToUse, params::id::outputVolume, "Output"),
      gateAttachment(processorToUse.getParameters(), params::id::gateOn, gate),
      tunerAttachment(processorToUse.getParameters(), params::id::tunerOn, tuner),
      presets(processorToUse)
{
    for (auto* knob : { &input, &gateThreshold, &output })
        knob->setCompact(true);

    tuner.setClickingTogglesState(true);
    tuner.setTooltip("Tuner (mutes the output while on, unless set otherwise in Settings)");

    for (juce::Component* c : std::initializer_list<juce::Component*> { &input, &inputMeter, &gate, &gateThreshold, &tuner, &presets, &output, &outputMeter })
        addAndMakeVisible(c);
}

void HeaderBar::update()
{
    inputMeter.push(processor.takeInputPeak());
    outputMeter.push(processor.takeOutputPeak());

    if (processor.takeOutputFault())
        faultUntil = juce::Time::getMillisecondCounter() + 3000;

    const bool showFault = juce::Time::getMillisecondCounter() < faultUntil;
    const double rate = processor.getSampleRate();
    const auto text = "CPU " + juce::String(processor.getCpuLoad() * 100.0, 1) + "%\n"
                    + (rate > 0.0 ? juce::String(rate / 1000.0, 1) + " kHz  |  latency " + juce::String(processor.getLatencySamples()) : juce::String());

    if (text != status || showFault != fault)
    {
        status = text;
        fault = showFault;
        repaint();
    }
}

void HeaderBar::paint(juce::Graphics& g)
{
    const auto& theme = ui::currentTheme();
    const auto area = getLocalBounds().toFloat();

    // A leopard band along the top edge (decoration only: never behind text or knobs).
    {
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(area.withHeight(8.0f).toNearestInt());
        ui::drawLeopard(g, area.withHeight(8.0f), ui::LeopardVariant::classic, theme, 23, 0.35f);
    }

    auto logo = area.withTrimmedTop(8.0f).removeFromLeft(230.0f).reduced(20.0f, 0.0f);
    g.setColour(theme.accentText);
    g.setFont(ui::font(25.0f, ui::Weight::bold, 0.02f));
    g.drawText(juce::CharPointer_UTF8(identity::pluginName), logo.withTrimmedBottom(18.0f), juce::Justification::bottomLeft);
    g.setColour(theme.dimText);
    g.setFont(ui::font(11.0f, ui::Weight::medium, 0.14f));
    g.drawText(juce::String::fromUTF8("AMPS \xc2\xb7 PEDALS \xc2\xb7 SCENES"), logo.withTrimmedTop(logo.getHeight() - 22.0f),
               juce::Justification::topLeft);

    auto right = area.withTrimmedTop(8.0f).removeFromRight(112.0f).reduced(8.0f, 14.0f);
    g.setColour(fault ? theme.bad : theme.dimText);
    g.setFont(ui::font(11.5f, ui::Weight::medium));
    g.drawFittedText(fault ? "Invalid audio\nwas silenced" : status, right.toNearestInt(), juce::Justification::centredRight, 2);

    // Separators between the groups.
    g.setColour(theme.dimText.withAlpha(0.18f));

    for (const int x : { 232, 356, 566, 676, 1046, 1162 })
        g.fillRect((float) x, area.getY() + 22.0f, 1.0f, area.getHeight() - 36.0f);
}

void HeaderBar::resized()
{
    // Fixed columns (the separators in paint() sit between them).
    const auto column = [this](int x0, int x1) { return juce::Rectangle<int>(x0, 8, x1 - x0, getHeight() - 8); };

    auto in = column(244, 350);
    input.setBounds(in.removeFromLeft(80).reduced(0, 4));
    inputMeter.setBounds(in.removeFromLeft(8).withTrimmedLeft(0).reduced(0, 18).translated(6, 0));

    auto gateArea = column(368, 560);
    gate.setBounds(gateArea.removeFromLeft(96).withSizeKeepingCentre(90, 26));
    gateThreshold.setBounds(gateArea.removeFromLeft(86).reduced(0, 4));

    tuner.setBounds(column(578, 666).withSizeKeepingCentre(80, 34));
    presets.setBounds(column(688, 1036).withSizeKeepingCentre(348, 40));

    auto out = column(1056, 1156);
    output.setBounds(out.removeFromLeft(80).reduced(0, 4));
    outputMeter.setBounds(out.removeFromLeft(8).reduced(0, 18).translated(6, 0));
}

} // namespace dsg
