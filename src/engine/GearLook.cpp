#include "engine/GearLook.h"

#include <array>

namespace dsg
{

namespace
{
constexpr std::array<CabShape, 6> allShapes { CabShape::fourTwelve, CabShape::twoTwelve, CabShape::oneTwelve,
                                              CabShape::fourTen,    CabShape::twoTen,    CabShape::oneTen };

/** The nearest shape we draw for a speaker count and size (8x10 bass cabs become 4x10, 15s become 12s...). */
CabShape shapeFor(int count, int inches)
{
    const bool tens = inches <= 10;

    if (count >= 3)
        return tens ? CabShape::fourTen : CabShape::fourTwelve;

    if (count == 2)
        return tens ? CabShape::twoTen : CabShape::twoTwelve;

    return tens ? CabShape::oneTen : CabShape::oneTwelve;
}

bool validSize(int count, int inches)
{
    return (count == 1 || count == 2 || count == 4 || count == 8) && (inches == 8 || inches == 10 || inches == 12 || inches == 15);
}

bool isDigit(juce::juce_wchar c)
{
    return c >= '0' && c <= '9';
}

/** "4x12", "4 x 12", "4×12", then the short forms "412", "212", "110" as their own number. */
std::optional<CabShape> explicitSize(const juce::String& text)
{
    const auto s = text.toLowerCase().replace(juce::String::fromUTF8("\xc3\x97"), "x");
    const int length = s.length();

    for (int i = 0; i < length; ++i)
    {
        if (! isDigit(s[i]) || (i > 0 && isDigit(s[i - 1])))
            continue;

        // The count: one digit, then optional spaces, an "x", optional spaces, and two digits.
        int j = i + 1;

        if (j < length && isDigit(s[j]))
        {
            // Three digits on their own: the short form ("412").
            if (j + 1 < length && isDigit(s[j + 1]) && (j + 2 >= length || ! isDigit(s[j + 2])))
            {
                const int count = s[i] - '0';
                const int inches = (s[j] - '0') * 10 + (s[j + 1] - '0');

                if (validSize(count, inches))
                    return shapeFor(count, inches);
            }

            continue;
        }

        while (j < length && s[j] == ' ')
            ++j;

        if (j >= length || s[j] != 'x')
            continue;

        ++j;

        while (j < length && s[j] == ' ')
            ++j;

        if (j + 1 < length && isDigit(s[j]) && isDigit(s[j + 1]) && (j + 2 >= length || ! isDigit(s[j + 2])))
        {
            const int count = s[i] - '0';
            const int inches = (s[j] - '0') * 10 + (s[j + 1] - '0');

            if (validSize(count, inches))
                return shapeFor(count, inches);
        }
    }

    return std::nullopt;
}

struct KnownAmp
{
    const char* name; // lower case, as it appears in names
    CabShape speakers;
    bool combo;       // sold as a combo (the amp is drawn as one)
};

// Well-known amps and cabs whose speakers are part of their name. Order matters: longer names first.
constexpr KnownAmp knownAmps[] {
    { "super reverb", CabShape::fourTen, true },
    { "blues junior", CabShape::oneTwelve, true },
    { "blues jr", CabShape::oneTwelve, true },
    { "blues deluxe", CabShape::oneTwelve, true },
    { "hot rod deluxe", CabShape::oneTwelve, true },
    { "jazz chorus", CabShape::twoTwelve, true },
    { "jc-120", CabShape::twoTwelve, true },
    { "jc120", CabShape::twoTwelve, true },
    { "twin", CabShape::twoTwelve, true },
    { "deluxe", CabShape::oneTwelve, true },
    { "princeton", CabShape::oneTen, true },
    { "vibrolux", CabShape::twoTen, true },
    { "bassman", CabShape::fourTen, true },
    { "champ", CabShape::oneTen, true },
    { "ac30", CabShape::twoTwelve, true },
    { "ac 30", CabShape::twoTwelve, true },
    { "ac-30", CabShape::twoTwelve, true },
    { "ac15", CabShape::oneTwelve, true },
    { "ac 15", CabShape::oneTwelve, true },
    { "ac-15", CabShape::oneTwelve, true },
    { "oversized", CabShape::fourTwelve, false },
};

std::optional<KnownAmp> knownAmp(const juce::String& text)
{
    const auto s = text.toLowerCase();

    for (const auto& amp : knownAmps)
        if (s.contains(amp.name))
            return amp;

    return std::nullopt;
}
} // namespace

int GearLook::speakerCount() const noexcept
{
    switch (speakers)
    {
        case CabShape::fourTwelve:
        case CabShape::fourTen: return 4;
        case CabShape::twoTwelve:
        case CabShape::twoTen: return 2;
        case CabShape::oneTwelve:
        case CabShape::oneTen: return 1;
    }

    return 4;
}

int GearLook::speakerInches() const noexcept
{
    return speakers == CabShape::fourTen || speakers == CabShape::twoTen || speakers == CabShape::oneTen ? 10 : 12;
}

juce::String gearLookToText(const GearLook& look, SlotKind kind)
{
    const auto size = juce::String(look.speakerCount()) + "x" + juce::String(look.speakerInches());

    if (kind == SlotKind::amp)
        return look.combo ? "combo " + size : juce::String("head");

    return size;
}

std::optional<GearLook> gearLookFromText(const juce::String& text, SlotKind kind)
{
    const auto t = text.trim().toLowerCase();

    if (t.isEmpty())
        return std::nullopt;

    if (kind == SlotKind::amp)
    {
        if (t == "head")
            return GearLook {};

        if (! t.startsWith("combo "))
            return std::nullopt;
    }

    for (const auto shape : allShapes)
    {
        const GearLook look { kind == SlotKind::amp, shape };

        if (gearLookToText(look, kind) == t)
            return look;
    }

    return std::nullopt;
}

juce::String gearLookLabel(const GearLook& look, SlotKind kind)
{
    const auto size = juce::String(look.speakerCount()) + "x" + juce::String(look.speakerInches());

    if (kind == SlotKind::amp)
        return look.combo ? "Combo " + size : juce::String("Head");

    return size + " cabinet";
}

std::vector<GearLook> gearLookChoices(SlotKind kind)
{
    std::vector<GearLook> choices;

    if (kind == SlotKind::amp)
        choices.push_back({});

    for (const auto shape : allShapes)
        choices.push_back({ kind == SlotKind::amp, shape });

    return choices;
}

GearLook guessGearLook(SlotKind kind, const juce::String& names, bool capturedWithCab)
{
    const auto size = explicitSize(names);
    const auto known = knownAmp(names);

    if (kind != SlotKind::amp)
        return { false, size.value_or(known.has_value() ? known->speakers : CabShape::fourTwelve) };

    // Amps: a combo when a name says so or names one; or when the capture includes a combo-sized cab.
    const bool saysCombo = names.toLowerCase().contains("combo");
    const auto speakers = size.value_or(known.has_value() ? known->speakers : CabShape::oneTwelve);
    const bool comboSized = size.has_value() && *size != CabShape::fourTwelve;

    if (saysCombo || (known.has_value() && known->combo) || (capturedWithCab && comboSized))
        return { true, speakers };

    return {};
}

} // namespace dsg
