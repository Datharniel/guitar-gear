#include "plugin/HeaderBar.h"

#include "DsgIdentity.h"
#include "plugin/Parameters.h"
#include "plugin/PluginProcessor.h"
#include "ui/AmpArt.h"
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
    g.setColour(juce::Colour(0xff050506));
    g.fillRoundedRectangle(area, 2.5f);
    g.setColour(juce::Colours::white.withAlpha(0.08f));
    g.drawRoundedRectangle(area.expanded(0.5f), 3.0f, 1.0f);

    const auto proportion = [](float db) { return juce::jlimit(0.0f, 1.0f, (db + 60.0f) / 60.0f); };
    const float h = area.getHeight() * proportion(shownDb);
    g.setColour(shownDb > -1.0f ? theme.bad : shownDb > -12.0f ? theme.warning : theme.accent);
    g.fillRoundedRectangle(area.withTop(area.getBottom() - h), 2.5f);

    if (heldDb > -60.0f)
    {
        g.setColour(juce::Colours::white);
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
      tunerReader(processorToUse),
      presets(processorToUse)
{
    for (auto* knob : { &input, &gateThreshold, &output })
    {
        knob->setCompact(true);
        knob->setTextColours(juce::Colour(0xffb9b9c2), juce::Colours::white); // the rack panel is dark in both themes
    }

    gate.setColour(juce::ToggleButton::textColourId, juce::Colour(0xffe8e8ee));

    tuner.setClickingTogglesState(true);
    tuner.setTooltip("Tuner (mutes the output while on, unless set otherwise in Settings)");
    miniTuner.onClick = [this] { tuner.setToggleState(true, juce::sendNotification); }; // opens the big tuner

    for (juce::Component* c : std::initializer_list<juce::Component*> { &input, &inputMeter, &gate, &gateThreshold, &tuner, &miniTuner, &presets, &output,
                                                                        &outputMeter })
        addAndMakeVisible(c);

    setLookAndFeel(&rackLook);
}

HeaderBar::~HeaderBar()
{
    setLookAndFeel(nullptr);
}

void HeaderBar::update()
{
    inputMeter.push(processor.takeInputPeak());
    outputMeter.push(processor.takeOutputPeak());
    tunerReader.update(processor.getParameters().getRawParameterValue(params::id::tunerReference)->load());
    miniTuner.refresh();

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

    // A rack panel: dark brushed metal (in both themes), a bevel and rack screws at the ends.
    {
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff1f1e23), 0.0f, area.getY(), juce::Colour(0xff0c0b0e), 0.0f, area.getBottom(), false));
        g.fillRect(area);
        juce::Random random(41);

        for (float y = area.getY() + 8.0f; y < area.getBottom(); y += 2.0f)
        {
            g.setColour(juce::Colours::white.withAlpha(0.008f + 0.016f * random.nextFloat()));
            g.fillRect(area.getX(), y, area.getWidth(), 1.0f);
        }

        g.setColour(juce::Colours::black.withAlpha(0.8f));
        g.fillRect(area.getX(), area.getBottom() - 2.0f, area.getWidth(), 2.0f);
        g.setColour(juce::Colours::white.withAlpha(0.06f));
        g.fillRect(area.getX(), area.getBottom() - 3.0f, area.getWidth(), 1.0f);

        // The sigil, faint, behind the name.
        ui::drawSigil(g, { 118.0f, area.getCentreY() + 4.0f }, 34.0f, juce::Colour(0xffff2e93).withAlpha(0.09f));

        for (const float x : { 8.0f, area.getRight() - 8.0f })
            for (const float y : { area.getY() + 22.0f, area.getBottom() - 16.0f })
            {
                g.setGradientFill(juce::ColourGradient(juce::Colour(0xffd8d8de), x - 2.0f, y - 2.0f, juce::Colour(0xff3c3c44), x + 3.0f, y + 3.0f, true));
                g.fillEllipse(x - 4.0f, y - 4.0f, 8.0f, 8.0f);
                g.setColour(juce::Colour(0xff1a1a1e));
                g.drawLine(x - 2.6f, y - 1.5f, x + 2.6f, y + 1.5f, 1.2f);
            }
    }

    // A leopard band along the top edge (decoration only: never behind text or knobs).
    {
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(area.withHeight(8.0f).toNearestInt());
        ui::drawLeopard(g, area.withHeight(8.0f), ui::LeopardVariant::classic, theme, 23, 0.35f);
    }

    auto logo = area.withTrimmedTop(8.0f).removeFromLeft(222.0f).reduced(18.0f, 0.0f);
    g.setColour(juce::Colour(0xffff2e93));
    g.setFont(ui::font(25.0f, ui::Weight::bold, 0.02f));
    g.drawText(juce::CharPointer_UTF8(identity::pluginName), logo.withTrimmedBottom(18.0f), juce::Justification::bottomLeft);
    g.setColour(juce::Colour(0xff9a97a3));
    g.setFont(ui::font(11.0f, ui::Weight::medium, 0.14f));
    g.drawText(juce::String::fromUTF8("AMPS \xc2\xb7 PEDALS \xc2\xb7 SCENES"), logo.withTrimmedTop(logo.getHeight() - 22.0f),
               juce::Justification::topLeft);

    auto right = area.withTrimmedTop(8.0f).removeFromRight(112.0f).reduced(8.0f, 14.0f);
    g.setColour(fault ? theme.bad : juce::Colour(0xff9a97a3));
    g.setFont(ui::font(11.5f, ui::Weight::medium));
    g.drawFittedText(fault ? "Invalid audio\nwas silenced" : status, right.toNearestInt(), juce::Justification::centredRight, 2);

    // Separators between the groups.
    g.setColour(juce::Colours::white.withAlpha(0.08f));

    for (const int x : { 222, 342, 530, 728, 1050, 1162 })
        g.fillRect((float) x, area.getY() + 22.0f, 1.0f, area.getHeight() - 36.0f);
}

void HeaderBar::resized()
{
    // Fixed columns (the separators in paint() sit between them).
    const auto column = [this](int x0, int x1) { return juce::Rectangle<int>(x0, 8, x1 - x0, getHeight() - 8); };

    auto in = column(232, 336);
    input.setBounds(in.removeFromLeft(80).reduced(0, 4));
    inputMeter.setBounds(in.removeFromLeft(8).reduced(0, 18).translated(6, 0));

    auto gateArea = column(350, 524);
    gate.setBounds(gateArea.removeFromLeft(90).withSizeKeepingCentre(84, 26));
    gateThreshold.setBounds(gateArea.removeFromLeft(84).reduced(0, 4));

    auto tunerArea = column(540, 720);
    tuner.setBounds(tunerArea.removeFromLeft(76).withSizeKeepingCentre(72, 34));
    tunerArea.removeFromLeft(6);
    miniTuner.setBounds(tunerArea.withSizeKeepingCentre(tunerArea.getWidth(), 54));

    presets.setBounds(column(738, 1042).withSizeKeepingCentre(304, 40));

    auto out = column(1060, 1156);
    output.setBounds(out.removeFromLeft(80).reduced(0, 4));
    outputMeter.setBounds(out.removeFromLeft(8).reduced(0, 18).translated(6, 0));
}

} // namespace dsg
