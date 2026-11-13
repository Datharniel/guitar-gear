#include "ui/Fonts.h"

#include "DsgAssets.h"

namespace dsg::ui
{

namespace
{
juce::Typeface::Ptr typeface(Weight weight)
{
    static const juce::Typeface::Ptr faces[] {
        juce::Typeface::createSystemTypefaceFor(dsg_assets::InterRegular_ttf, dsg_assets::InterRegular_ttfSize),
        juce::Typeface::createSystemTypefaceFor(dsg_assets::InterMedium_ttf, dsg_assets::InterMedium_ttfSize),
        juce::Typeface::createSystemTypefaceFor(dsg_assets::InterSemiBold_ttf, dsg_assets::InterSemiBold_ttfSize),
        juce::Typeface::createSystemTypefaceFor(dsg_assets::InterBold_ttf, dsg_assets::InterBold_ttfSize),
    };
    return faces[(int) weight];
}
} // namespace

juce::Font font(float height, Weight weight, float kerning)
{
    return juce::Font(juce::FontOptions(typeface(weight)).withHeight(height).withKerningFactor(kerning));
}

juce::Font logoFont(float height, float kerning)
{
    static const auto face = juce::Typeface::createSystemTypefaceFor(dsg_assets::MetalManiaRegular_ttf, dsg_assets::MetalManiaRegular_ttfSize);
    return juce::Font(juce::FontOptions(face).withHeight(height).withKerningFactor(kerning));
}

} // namespace dsg::ui
