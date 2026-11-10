#pragma once

#include "ui/Painters.h"
#include "ui/Theme.h"

#include <juce_gui_basics/juce_gui_basics.h>

/**
    Compares candidate fonts on the plugin's own elements (header, scenes,
    knobs, a pedal, small text), side by side, for the player to choose.
    Fonts are read from a folder of static TTFs: <Family>-Regular/Medium/SemiBold/Bold.ttf.
*/
class FontSheet final : public juce::Component
{
public:
    struct Family
    {
        juce::String name, licence;
        juce::Typeface::Ptr regular, medium, semibold, bold;
    };

    FontSheet(std::vector<Family> familiesToShow, dsg::ui::Theme themeToUse)
        : families(std::move(familiesToShow)), theme(std::move(themeToUse))
    {
        setSize(520 * (int) families.size(), 1000);
    }

    static juce::Typeface::Ptr load(const juce::File& file)
    {
        juce::MemoryBlock data;
        return file.loadFileAsData(data) ? juce::Typeface::createSystemTypefaceFor(data.getData(), data.getSize()) : nullptr;
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(theme.background);

        for (size_t i = 0; i < families.size(); ++i)
            paintFamily(g, families[i], getLocalBounds().withWidth(520).withX((int) i * 520).reduced(16).toFloat());
    }

private:
    static juce::Font font(const juce::Typeface::Ptr& typeface, float height, float kerning = 0.0f)
    {
        return juce::Font(juce::FontOptions(typeface).withHeight(height).withKerningFactor(kerning));
    }

    void paintFamily(juce::Graphics& g, const Family& f, juce::Rectangle<float> area)
    {
        using namespace dsg::ui;

        g.setColour(theme.surface);
        g.fillRoundedRectangle(area, 12.0f);
        auto inner = area.reduced(18.0f);

        // Family name
        g.setColour(theme.dimText);
        g.setFont(font(f.medium, 15.0f, 0.08f));
        g.drawText(f.name.toUpperCase() + "   (" + f.licence + ")", inner.removeFromTop(22.0f), juce::Justification::centredLeft);
        inner.removeFromTop(10.0f);

        // Header with a leopard band
        auto header = inner.removeFromTop(86.0f);
        {
            juce::Graphics::ScopedSaveState s(g);
            juce::Path clip;
            clip.addRoundedRectangle(header, 10.0f);
            g.reduceClipRegion(clip);
            drawLeopard(g, header, LeopardVariant::classic, theme, 17, 0.8f);
            g.setColour(theme.background.withAlpha(0.82f));
            g.fillRect(header.reduced(0.0f, 14.0f).withTrimmedLeft(0.0f));
        }

        auto headerText = header.reduced(16.0f, 18.0f);
        g.setColour(theme.accentText);
        g.setFont(font(f.bold, 30.0f, 0.02f));
        g.drawText("D'S GUITAR GEAR", headerText, juce::Justification::centredLeft);
        g.setColour(theme.dimText);
        g.setFont(font(f.medium, 13.0f, 0.06f));
        g.drawText("CPU 9.2%   48 kHz", headerText, juce::Justification::centredRight);
        inner.removeFromTop(16.0f);

        // Preset bar
        auto preset = inner.removeFromTop(44.0f);
        g.setColour(theme.raised);
        g.fillRoundedRectangle(preset, 8.0f);
        g.setColour(theme.text);
        g.setFont(font(f.semibold, 20.0f));
        g.drawText("03   Crunch Rig  -  Plexi into V30", preset.reduced(14.0f, 0.0f), juce::Justification::centredLeft);
        inner.removeFromTop(12.0f);

        // Scenes
        auto scenes = inner.removeFromTop(38.0f);
        const char* names[] { "DISTORTION", "CLEAN", "AMBIENT", "LEAD" };

        for (int i = 0; i < 4; ++i)
        {
            auto b = scenes.removeFromLeft((inner.getWidth() - 18.0f) / 4.0f).reduced(i == 0 ? 0.0f : 3.0f, 0.0f);
            g.setColour(i == 0 ? theme.accent : theme.raised);
            g.fillRoundedRectangle(b, 7.0f);
            g.setColour(i == 0 ? juce::Colours::black : theme.text);
            g.setFont(font(f.semibold, 14.0f, 0.06f));
            g.drawText(names[i], b, juce::Justification::centred);
        }

        inner.removeFromTop(24.0f);

        // Amp knobs
        auto knobs = inner.removeFromTop(150.0f);
        const char* labels[] { "GAIN", "BASS", "MIDDLE", "TREBLE" };
        const float values[] { 0.72f, 0.5f, 0.38f, 0.62f };
        const char* texts[] { "7.2", "5.0", "3.8", "6.2" };

        for (int i = 0; i < 4; ++i)
        {
            auto k = knobs.removeFromLeft(inner.getWidth() / 4.0f);
            g.setColour(theme.dimText);
            g.setFont(font(f.semibold, 13.0f, 0.12f));
            g.drawText(labels[i], k.removeFromTop(20.0f), juce::Justification::centred);
            auto value = k.removeFromBottom(22.0f);
            drawKnob(g, k.withSizeKeepingCentre(100.0f, 100.0f), values[i], theme, false);
            g.setColour(theme.text);
            g.setFont(font(f.medium, 16.0f));
            g.drawText(texts[i], value, juce::Justification::centred);
        }

        inner.removeFromTop(24.0f);

        // A pedal
        auto pedal = inner.removeFromTop(250.0f).withSizeKeepingCentre(200.0f, 250.0f);
        g.setColour(theme.raised.brighter(0.05f));
        g.fillRoundedRectangle(pedal, 12.0f);
        g.setColour(theme.accent.withAlpha(0.6f));
        g.drawRoundedRectangle(pedal, 12.0f, 1.5f);
        auto p = pedal.reduced(14.0f);
        g.setColour(theme.text);
        g.setFont(font(f.bold, 22.0f));
        g.drawText("Purr Drive", p.removeFromTop(28.0f), juce::Justification::centred);
        g.setColour(theme.dimText);
        g.setFont(font(f.medium, 11.0f, 0.2f));
        g.drawText("OVERDRIVE", p.removeFromTop(16.0f), juce::Justification::centred);
        p.removeFromTop(8.0f);
        auto row = p.removeFromTop(86.0f);

        for (int i = 0; i < 2; ++i)
        {
            auto k = row.removeFromLeft(p.getWidth() / 2.0f);
            g.setColour(theme.dimText);
            g.setFont(font(f.semibold, 11.0f, 0.12f));
            g.drawText(i == 0 ? "DRIVE" : "TONE", k.removeFromTop(16.0f), juce::Justification::centred);
            drawKnob(g, k.withSizeKeepingCentre(60.0f, 60.0f), i == 0 ? 0.4f : 0.55f, theme, false);
        }

        drawLed(g, p.removeFromTop(22.0f).withSizeKeepingCentre(14.0f, 14.0f), true, theme);
        drawFootswitch(g, p.withSizeKeepingCentre(64.0f, 64.0f), true, theme);
        inner.removeFromTop(24.0f);

        // Small text
        g.setColour(theme.text);
        g.setFont(font(f.regular, 15.0f));
        g.drawFittedText("Pick a tone in a list, or Browse TONE3000. Delays in sync follow 120.0 BPM.\n"
                         "Fender Super Reverb 1965 - Edge of Breakup  |  Amp + Cab  |  NAM  |  by AmalgamAudio",
                         inner.removeFromTop(60.0f).toNearestInt(), juce::Justification::topLeft, 3);
        g.setColour(theme.dimText);
        g.setFont(font(f.regular, 12.5f));
        g.drawText("0123456789  -12.5 dB  440 Hz  2.50 s  100%  1/8 dotted", inner.removeFromTop(20.0f), juce::Justification::centredLeft);
    }

    std::vector<Family> families;
    dsg::ui::Theme theme;
};
