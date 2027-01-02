#include "ui/PedalLooks.h"

#include <cmath>

namespace dsg::ui
{

namespace
{
struct Style
{
    juce::uint32 paint, ink;
    PedalIcon icon;
    float wear;
    const char* shortName;
};

// Our tones: pinks, magentas, plum, black, charcoal, cream and silver. Never repeat a neighbour's colour.
Style styleFor(PedalType type)
{
    switch (type)
    {
        case PedalType::compressor: return { 0xff5b1f3e, 0xffffc4dc, PedalIcon::paw, 0.45f, "Velvet" };
        case PedalType::boost: return { 0xfff2a9c6, 0xff1a1416, PedalIcon::pounce, 0.4f, "Pounce" };
        case PedalType::overdrive: return { 0xffd8357c, 0xfff6f1f3, PedalIcon::catHead, 0.55f, "Purr" };
        case PedalType::distortion: return { 0xff1d1b1f, 0xffff2e93, PedalIcon::claw, 0.6f, "Claw" };
        case PedalType::fuzz: return { 0xff8a1d4c, 0xfff3e6d8, PedalIcon::hairball, 0.65f, "Hairball" };
        case PedalType::wah: return { 0xff222025, 0xffff2e93, PedalIcon::prowl, 0.55f, "Prowl" };
        case PedalType::gate: return { 0xff2c2b30, 0xfff6f1f3, PedalIcon::hush, 0.45f, "Hush" };
        case PedalType::chorus: return { 0xffb7798b, 0xfff6f1f3, PedalIcon::mane, 0.5f, "Pride" };
        case PedalType::phaser: return { 0xffe8b9c9, 0xff1a1416, PedalIcon::rosette, 0.45f, "Rosette" };
        case PedalType::flanger: return { 0xff9a97a0, 0xff141216, PedalIcon::whiskers, 0.5f, "Whisker" };
        case PedalType::tremolo: return { 0xff4a1428, 0xffff7fb6, PedalIcon::tail, 0.55f, "Swish" };
        case PedalType::vibrato: return { 0xffc79ac2, 0xfff6f1f3, PedalIcon::nine, 0.45f, "Nine Lives" };
        case PedalType::digitalDelay: return { 0xff3b393e, 0xffff6cb0, PedalIcon::echo, 0.5f, "Echo" };
        case PedalType::tapeDelay: return { 0xffefd9dd, 0xff1a1416, PedalIcon::tape, 0.55f, "Scratch" };
        case PedalType::reverb: return { 0xffe6ddd1, 0xff161417, PedalIcon::sun, 0.4f, "Savanna" };
        case PedalType::graphicEq: return { 0xfff1eef0, 0xffd1006f, PedalIcon::stripes, 0.35f, "Stripes" };
        case PedalType::volume: return { 0xff141316, 0xfff6f1f3, PedalIcon::tiptoe, 0.5f, "Tiptoe" };
        case PedalType::octaver: return { 0xff9c2a5f, 0xfff6f1f3, PedalIcon::litter, 0.5f, "Litter" };
        case PedalType::pitchShifter: return { 0xffff2e93, 0xff141216, PedalIcon::yowl, 0.5f, "Yowl" };
        case PedalType::capture: return { 0xff2a2530, 0xffd9a99b, PedalIcon::copycat, 0.5f, "Copycat" };
        case PedalType::space: return { 0xff3d1b2f, 0xfff3d7e3, PedalIcon::alley, 0.55f, "Alley" };
        case PedalType::looper: return { 0xff17121a, 0xffff4fa6, PedalIcon::tail, 0.5f, "Chaser" };
        case PedalType::transparentDrive: return { 0xffd9a99b, 0xff1a1416, PedalIcon::sphinx, 0.6f, "Sphinx" }; // rose gold: our nod to the gold original
        case PedalType::analogDelay: return { 0xff6b2240, 0xfff2d7e2, PedalIcon::pocketWatch, 0.6f, "Old Tom" }; // a deep wine
        case PedalType::envelopeFilter: return { 0xff121113, 0xffff5aa8, PedalIcon::fangs, 0.55f, "Snarl" };
        case PedalType::optoFilter: return { 0xfff7c6da, 0xff1a1416, PedalIcon::meow, 0.45f, "Meow" };
        case PedalType::attackDecay: return { 0xff2b2230, 0xffd9a99b, PedalIcon::eyes, 0.6f, "Stalk" }; // night, rose-gold print
        case PedalType::dropTune: return { 0xff7a2f6b, 0xfff6e3ee, PedalIcon::slink, 0.55f, "Slink" }; // a dark orchid
        case PedalType::doubler: return { 0xffb9b3bd, 0xff2a1824, PedalIcon::shadow, 0.45f, "Shadow" }; // silver, plum print
    }

    return { 0xff333333, 0xffffffff, PedalIcon::catHead, 0.5f, "" };
}

/** The control the treadle moves, on the expression-pedal pedals. */
bool isTreadle(PedalType type, const juce::String& id)
{
    const auto* treadle = treadleParameter(type);
    return treadle != nullptr && id == treadle;
}

float normalised(const PedalParameterSpec& spec, float plain)
{
    if (spec.maximum <= spec.minimum)
        return 0.0f;

    // The knobs follow the parameter's own skew (a value at `centre` sits at the top).
    if (spec.centre > spec.minimum && spec.centre < spec.maximum)
    {
        const double skew = std::log(0.5) / std::log((spec.centre - spec.minimum) / (spec.maximum - spec.minimum));
        return (float) std::pow((plain - spec.minimum) / (spec.maximum - spec.minimum), skew);
    }

    return juce::jlimit(0.0f, 1.0f, (plain - spec.minimum) / (spec.maximum - spec.minimum));
}

juce::String shortLabel(juce::String name)
{
    if (name.endsWith(" kHz"))
        return name.upToFirstOccurrenceOf(" ", false, false) + "K";

    if (name.endsWith(" Hz"))
        return name.upToFirstOccurrenceOf(" ", false, false);

    return name.replace("Sensitivity", "Sens").replace("Pre-Delay", "Pre-Dly").replace("Saturation", "Sat").replace("Semitones", "Semis").replace("Threshold", "Thresh").replace("Feedback", "Fdbk");
}

/** A choice as a pedal's small screen shows it: capitals, the long words shortened. */
juce::String screenText(const char* choice)
{
    return juce::String(choice).replace(" dotted", " D").replace(" triplet", " T").replace("Expression", "Pedal").toUpperCase();
}
} // namespace

PedalControls controlsFor(PedalUnit unit)
{
    PedalControls controls;
    const auto type = unit.type;
    const auto& descriptor = describe(type);
    const auto& info = unitInfo(unit);
    controls.on = info.onId;

    for (size_t k = 0; k < descriptor.parameters.size(); ++k)
    {
        const auto& spec = descriptor.parameters[k];
        const auto& id = info.parameterIds[(int) k];

        if (isTreadle(type, spec.id))
            controls.treadle = id;
        else if (spec.kind == PedalParameterSpec::Kind::choice)
            controls.displays.push_back(id);
        else if (spec.kind == PedalParameterSpec::Kind::toggle)
            controls.toggles.push_back(id);
        else if (type == PedalType::graphicEq)
            controls.sliders.push_back(id);
        else
            controls.knobs.push_back(id);
    }

    return controls;
}

PedalLook lookFor(PedalUnit unit, const float* values, bool on)
{
    const auto type = unit.type;
    const auto& descriptor = describe(type);
    const auto style = styleFor(type);

    PedalLook look;
    look.name = unit.copy == 0 ? juce::String(style.shortName) : juce::String(style.shortName) + " " + juce::String(unit.copy + 1);
    look.icon = style.icon;
    // Each copy wears differently, so two of the same pedal never look stamped out.
    look.finish = { juce::Colour(style.paint), juce::Colour(style.ink), style.wear, 101u + (juce::uint32) type * 17u + (juce::uint32) unit.copy * 977u };
    look.on = on;
    look.form = type == PedalType::wah || type == PedalType::volume || type == PedalType::pitchShifter ? PedalForm::expression : PedalForm::stomp;

    if (type == PedalType::looper)
        look.buttons = { "STOP", "UNDO", "CLEAR" };

    for (size_t k = 0; k < descriptor.parameters.size(); ++k)
    {
        const auto& spec = descriptor.parameters[k];
        const float plain = values != nullptr ? values[k] : spec.defaultValue;

        // The treadle is the expression pedal's position control.
        if (isTreadle(type, spec.id))
        {
            look.treadle = normalised(spec, plain);
            continue;
        }

        if (spec.kind == PedalParameterSpec::Kind::number)
        {
            PedalKnobInfo knob { shortLabel(spec.name), normalised(spec, plain) };

            if (type == PedalType::graphicEq && knob.label == "Level")
                knob.label = "Lvl";

            if (type == PedalType::graphicEq)
                look.sliders.push_back(knob);
            else
                look.knobs.push_back(knob);
        }
        else if (spec.kind == PedalParameterSpec::Kind::choice)
        {
            const int index = juce::roundToInt(plain);
            const int count = (int) spec.choices.size();
            look.displays.push_back({ spec.name, index >= 0 && index < count ? screenText(spec.choices[(size_t) index]) : juce::String() });
        }
        else
        {
            PedalToggleInfo toggle;
            toggle.label = spec.name;
            toggle.positions = 2;
            toggle.position = juce::roundToInt(plain) > 0 ? 0 : 1; // up = on
            look.toggles.push_back(toggle);
        }
    }

    return look;
}

float widthFactor(PedalType type)
{
    if (type == PedalType::attackDecay)
        return 1.6f; // a wide box for its seven knobs, like the original

    return type == PedalType::wah || type == PedalType::volume || type == PedalType::pitchShifter ? 1.45f : 1.0f;
}

} // namespace dsg::ui
