#pragma once

#include <juce_core/juce_core.h>

/**
    The author's credit and the licence notice the About card shows (Settings page).

    NOTICE.md (AGPLv3 section 7(b)) asks every copy to keep the credit, visibly, wherever it shows
    credits or legal notices; a test checks these strings against NOTICE.md. The product name is
    written out here on purpose, not taken from DsgIdentity.h: the credit stays even if the
    visible name changes.
*/
namespace dsg::credits
{
inline constexpr const char* product = "Dark Prowler";
inline constexpr const char* author = "Daniel Andrade (Datharniel)";
inline constexpr const char* projectUrl = "https://github.com/Datharniel/guitar-gear";
inline constexpr const char* licenceUrl = "https://github.com/Datharniel/guitar-gear/blob/main/LICENSE.md";
inline constexpr const char* thirdPartyUrl = "https://github.com/Datharniel/guitar-gear/blob/main/THIRD_PARTY.md";

/** "Dark Prowler by Daniel Andrade (Datharniel)". */
inline juce::String byLine()
{
    return juce::String(product) + " by " + author;
}

/** The credit exactly as NOTICE.md quotes it, with its URL. */
inline juce::String creditLine()
{
    return byLine() + juce::String::fromUTF8(" \xe2\x80\x94 ") + projectUrl;
}

/** "Copyright © 2026 Daniel Andrade (Datharniel)", as in NOTICE.md. */
inline juce::String copyright()
{
    return juce::String::fromUTF8("Copyright \xc2\xa9 2026 ") + author;
}
} // namespace dsg::credits
