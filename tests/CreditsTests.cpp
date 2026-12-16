#include "plugin/Credits.h"

#include <catch2/catch_test_macros.hpp>

// NOTICE.md (AGPLv3 section 7(b)) asks every copy to keep the author's credit wherever it shows credits or
// legal notices. The Settings page's About card shows it from plugin/Credits.h: if one changes, change both.
TEST_CASE("The About card's credit and copyright match NOTICE.md", "[credits]")
{
    const auto notice = juce::File(DSG_TEST_DATA_DIR).getParentDirectory().getParentDirectory().getChildFile("NOTICE.md");
    REQUIRE(notice.existsAsFile());

    const auto text = notice.loadFileAsString();
    CHECK(text.contains(dsg::credits::creditLine()));
    CHECK(text.contains(dsg::credits::copyright()));
    CHECK(text.contains(dsg::credits::projectUrl));
}
