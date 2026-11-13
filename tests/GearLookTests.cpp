#include "engine/GearLook.h"
#include "engine/Preset.h"
#include "plugin/GearLookMenu.h"
#include "plugin/PluginProcessor.h"
#include "plugin/Rig.h"
#include "plugin/RigPage.h"
#include "plugin/RigWidgets.h"

#include <catch2/catch_test_macros.hpp>

using dsg::CabShape;
using dsg::GearLook;
using dsg::SlotKind;

namespace
{
/** Runs the processor as a host would (audio blocks and the editor's timer) until `done`, for at most a few seconds. */
template <typename Done>
bool runUntil(dsg::PluginProcessor& processor, Done&& done)
{
    juce::AudioBuffer<float> silence(2, 128);
    juce::MidiBuffer midi;

    for (int i = 0; i < 3000; ++i)
    {
        silence.clear();
        processor.processBlock(silence, midi);
        processor.updateFromEngine();

        if (done())
            return true;

        juce::Thread::sleep(2);
    }

    return false;
}

using SlotState = dsg::Engine::SlotStatus::State;

SlotState stateOf(dsg::PluginProcessor& processor, SlotKind kind, int slot)
{
    return processor.getEngine().getSlotStatus(kind, slot).state;
}
} // namespace

TEST_CASE("Cab looks are guessed from explicit sizes, short forms and well-known amps; 4x12 otherwise", "[gearlook]")
{
    const auto cab = [](const juce::String& names) { return dsg::guessGearLook(SlotKind::cab, names).speakers; };

    CHECK(cab("Mesa Oversized V30 1 SM58 2") == CabShape::fourTwelve);
    CHECK(cab("Marshall 1960A 4x12 SM57") == CabShape::fourTwelve);
    CHECK(cab("Bogner 2 x 12 Open Back") == CabShape::twoTwelve);
    CHECK(cab("Orange PPC212") == CabShape::twoTwelve); // the model name carries the size
    CHECK(cab("Orange 212 cab") == CabShape::twoTwelve);
    CHECK(cab(juce::String::fromUTF8("Celestion 1\xc3\x97" "12 Creamback")) == CabShape::oneTwelve);
    CHECK(cab("Fender Twin Reverb IR") == CabShape::twoTwelve);
    CHECK(cab("Princeton Reverb room mic") == CabShape::oneTen);
    CHECK(cab("Bassman 4x10") == CabShape::fourTen);
    CHECK(cab("SVT 8x10") == CabShape::fourTen);
    CHECK(cab("Vox AC30 Blue") == CabShape::twoTwelve);
    CHECK(cab("2x10 Vibrolux") == CabShape::twoTen);
    CHECK(cab("1x15 bass") == CabShape::oneTwelve);
    CHECK(cab("EVH 5150III JCM800 1960") == CabShape::fourTwelve); // model numbers are not sizes
    CHECK(cab("") == CabShape::fourTwelve);
}

TEST_CASE("Amps are heads unless a name says combo, names a combo, or a combo-sized cab came with the capture", "[gearlook]")
{
    const auto amp = [](const juce::String& names, bool withCab = false) { return dsg::guessGearLook(SlotKind::amp, names, withCab); };

    CHECK(amp("EVH 5150III Red") == GearLook {});
    CHECK(amp("Friedman BE100 4x12", true) == GearLook {}); // a head into a 4x12
    CHECK(amp("Fender Twin Reverb") == GearLook { true, CabShape::twoTwelve });
    CHECK(amp("65 Deluxe Reverb") == GearLook { true, CabShape::oneTwelve });
    CHECK(amp("Mesa Mark V combo") == GearLook { true, CabShape::oneTwelve });
    CHECK(amp("Mark V 1x12", true) == GearLook { true, CabShape::oneTwelve });
    CHECK(amp("Mark V 1x12", false) == GearLook {}); // the size alone: only with its cab in the capture
    CHECK(amp("Bassman 59 reissue") == GearLook { true, CabShape::fourTen });
}

TEST_CASE("Looks round-trip as text and through a preset file", "[gearlook]")
{
    for (const auto kind : { SlotKind::amp, SlotKind::cab })
    {
        for (const auto& look : dsg::gearLookChoices(kind))
        {
            const auto text = dsg::gearLookToText(look, kind);
            const auto back = dsg::gearLookFromText(text, kind);
            REQUIRE(back.has_value());
            CHECK(*back == look);
            CHECK(dsg::gearLookLabel(look, kind).isNotEmpty());
        }
    }

    CHECK(dsg::gearLookChoices(SlotKind::amp).size() == 7);
    CHECK(dsg::gearLookChoices(SlotKind::cab).size() == 6);
    CHECK_FALSE(dsg::gearLookFromText("combo 4x12", SlotKind::cab).has_value());
    CHECK_FALSE(dsg::gearLookFromText("3x11", SlotKind::cab).has_value());
    CHECK_FALSE(dsg::gearLookFromText("", SlotKind::amp).has_value());

    dsg::Preset preset;
    preset.name = "Looks";
    preset.cabs[0] = { "/tmp/a.wav", {}, {}, "2x10" };
    preset.amps[1] = { "/tmp/b.nam", {}, {}, "combo 1x12" };
    const auto parsed = dsg::Preset::fromJson(preset.toJson());
    REQUIRE(parsed.preset.has_value());
    CHECK(parsed.preset->cabs[0].look == "2x10");
    CHECK(parsed.preset->amps[1].look == "combo 1x12");
    CHECK(parsed.preset->amps[0].look.isEmpty());
}

TEST_CASE("The looks menu: the guess first, then every look; a choice goes through the rig and back to the guess", "[gearlook]")
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    dsg::PluginProcessor processor;
    processor.prepareToPlay(48000.0, 128);
    auto& rig = processor.getRig();

    // An empty slot has nothing to choose a look for (the starter rig's amp taken out first).
    processor.getEngine().requestLoad(SlotKind::amp, 2, {});
    REQUIRE(runUntil(processor, [&] { return stateOf(processor, SlotKind::amp, 2) == SlotState::empty; }));
    CHECK_FALSE(dsg::canChooseGearLook(rig, SlotKind::amp, 2));

    processor.getEngine().requestLoad(SlotKind::amp, 2, juce::File(DSG_NAM_EXAMPLES_DIR).getChildFile("lstm.nam"));
    REQUIRE(runUntil(processor, [&] { return stateOf(processor, SlotKind::amp, 2) == SlotState::loaded; }));
    REQUIRE(dsg::canChooseGearLook(rig, SlotKind::amp, 2));

    // Nothing chosen yet: the guess (a head: the name says nothing else) is ticked.
    auto choices = dsg::gearLookChoicesFor(rig, SlotKind::amp, 2);
    REQUIRE(choices.size() == dsg::gearLookChoices(SlotKind::amp).size() + 1);
    CHECK_FALSE(choices[0].look.has_value());
    CHECK(choices[0].ticked);
    CHECK(choices[0].label.contains(dsg::gearLookLabel(GearLook {}, SlotKind::amp)));

    for (size_t i = 1; i < choices.size(); ++i)
        CHECK_FALSE(choices[i].ticked);

    // Choose each look in turn: the rig draws the slot that way and the menu ticks it, and only it.
    for (size_t i = 1; i < choices.size(); ++i)
    {
        dsg::chooseGearLook(rig, SlotKind::amp, 2, (int) i);
        REQUIRE(choices[i].look.has_value());
        CHECK(rig.isSlotLookChosen(SlotKind::amp, 2));
        CHECK(rig.getSlotLook(SlotKind::amp, 2) == *choices[i].look);

        const auto now = dsg::gearLookChoicesFor(rig, SlotKind::amp, 2);

        for (size_t k = 0; k < now.size(); ++k)
            CHECK(now[k].ticked == (k == i));
    }

    // The other slots are untouched, an index outside the menu does nothing, and the first item goes back to the guess.
    CHECK_FALSE(rig.isSlotLookChosen(SlotKind::amp, 0));
    const auto before = rig.getSlotLook(SlotKind::amp, 2);
    dsg::chooseGearLook(rig, SlotKind::amp, 2, 99);
    dsg::chooseGearLook(rig, SlotKind::amp, 2, -1);
    CHECK(rig.getSlotLook(SlotKind::amp, 2) == before);

    dsg::chooseGearLook(rig, SlotKind::amp, 2, 0);
    CHECK_FALSE(rig.isSlotLookChosen(SlotKind::amp, 2));
    CHECK(rig.getSlotLook(SlotKind::amp, 2) == rig.guessSlotLook(SlotKind::amp, 2));
    CHECK(dsg::gearLookChoicesFor(rig, SlotKind::amp, 2)[0].ticked);
}

TEST_CASE("A slot's screen says what is in it: empty, loaded, or a problem in red", "[gearlook][slots]")
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    dsg::PluginProcessor processor;
    processor.prepareToPlay(48000.0, 128);
    using Tone = dsg::SlotDescription::Tone;

    // The starter rig's amps taken out: empty slots (a file that fails to load keeps the previous one playing).
    processor.getEngine().requestLoad(SlotKind::amp, 2, {});
    processor.getEngine().requestLoad(SlotKind::amp, 3, {});
    REQUIRE(runUntil(processor, [&] { return stateOf(processor, SlotKind::amp, 2) == SlotState::empty && stateOf(processor, SlotKind::amp, 3) == SlotState::empty; }));
    const auto empty = dsg::describeSlot(processor, SlotKind::amp, 2);
    CHECK(empty.name == "EMPTY");
    CHECK(empty.tone == Tone::empty);
    CHECK_FALSE(empty.hasFile);
    CHECK_FALSE(empty.detailIsProblem);

    processor.getEngine().requestLoad(SlotKind::amp, 2, juce::File(DSG_NAM_EXAMPLES_DIR).getChildFile("lstm.nam"));
    processor.getEngine().requestLoad(SlotKind::amp, 3, juce::File("/no/such/folder/Missing Capture.nam"));
    REQUIRE(runUntil(processor, [&]
    {
        const auto missingState = stateOf(processor, SlotKind::amp, 3);
        return stateOf(processor, SlotKind::amp, 2) == SlotState::loaded && (missingState == SlotState::failed || missingState == SlotState::missing);
    }));

    const auto loaded = dsg::describeSlot(processor, SlotKind::amp, 2);
    CHECK(loaded.name == "lstm");
    CHECK(loaded.tone == Tone::loaded);
    CHECK(loaded.hasFile);
    CHECK(loaded.detail.isNotEmpty());
    CHECK_FALSE(loaded.detailIsProblem);

    // A file that is not there: the name and the reason, as a problem (the screens show it in red).
    const auto missing = dsg::describeSlot(processor, SlotKind::amp, 3);
    CHECK(missing.tone == Tone::problem);
    CHECK(missing.hasFile);
    CHECK(missing.detailIsProblem);
    CHECK(missing.detail.isNotEmpty());
    CHECK(dsg::slotToneColour(missing.tone) != dsg::slotToneColour(loaded.tone));

    // Cleared: empty again.
    processor.getEngine().requestLoad(SlotKind::amp, 3, {});
    REQUIRE(runUntil(processor, [&] { return stateOf(processor, SlotKind::amp, 3) == SlotState::empty; }));
    CHECK(dsg::describeSlot(processor, SlotKind::amp, 3) == empty);
}

TEST_CASE("The slot drawers start closed, open and close, and each page remembers its own state", "[slots]")
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    dsg::PluginProcessor processor;
    processor.prepareToPlay(48000.0, 128);
    dsg::setSlotDrawerOpen(SlotKind::amp, false);
    dsg::setSlotDrawerOpen(SlotKind::cab, false);

    {
        dsg::AmpSection amp(processor);
        dsg::CabSection cab(processor);
        amp.setSize(1248, 520);
        cab.setSize(1248, 520);
        auto* ampDrawer = dynamic_cast<dsg::SlotDrawer*>(amp.getChildComponent(1));
        auto* cabDrawer = dynamic_cast<dsg::SlotDrawer*>(cab.getChildComponent(1));
        REQUIRE(ampDrawer != nullptr);
        REQUIRE(cabDrawer != nullptr);

        // Closed: only the handle is on the stage, and the gear has the whole width.
        CHECK_FALSE(ampDrawer->isOpen());
        CHECK(ampDrawer->getRight() == dsg::SlotDrawer::handleWidth);
        CHECK(amp.getChildComponent(0)->getWidth() == amp.getWidth());
        CHECK_FALSE(ampDrawer->hitTest(10, 10));                                               // the hidden panel takes no clicks
        CHECK(ampDrawer->hitTest(dsg::SlotDrawer::panelWidth + 10, ampDrawer->getHeight() / 2)); // the handle does

        ampDrawer->setOpen(true, false);
        CHECK(ampDrawer->isOpen());
        CHECK(ampDrawer->getX() == 0);
        CHECK(ampDrawer->hitTest(10, 10));
        CHECK_FALSE(cabDrawer->isOpen()); // the cab's page keeps its own
    }

    // A new editor in the same session: the amp's drawer is still open, the cab's still closed.
    dsg::AmpSection amp(processor);
    dsg::CabSection cab(processor);
    amp.setSize(1248, 520);
    cab.setSize(1248, 520);
    CHECK(dynamic_cast<dsg::SlotDrawer*>(amp.getChildComponent(1))->isOpen());
    CHECK_FALSE(dynamic_cast<dsg::SlotDrawer*>(cab.getChildComponent(1))->isOpen());
    dsg::setSlotDrawerOpen(SlotKind::amp, false);
}
