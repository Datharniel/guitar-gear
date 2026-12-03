#pragma once

#include "dsp/pedals/PedalDsp.h"
#include "engine/CapturePedal.h"
#include "engine/PedalCatalog.h"
#include "engine/SpacePedal.h"

#include "dark/pedals/Pedalboard.h"

#include <juce_core/juce_core.h>

#include <cstdint>
#include <optional>
#include <span>

namespace dsg
{

// The pedalboard lives in dark-common (external/dark-common/src/dark/pedals/Pedalboard.h), shared with the other
// Dark apps: fix it there. These classes add what is ours: pedal units (types and copies), the preset keys, the
// catalog's defaults, and the Copycat, Alley and looper calls.

static_assert(numPedalUnits <= dark::maxBoardUnits, "dark-common's board holds at most maxBoardUnits units");

/** One bit per pedal unit (PedalUnit::index()). */
using PedalMask = dark::UnitMask;

/**
    Which pedals are on the board, in which zone and in which order. Part of a preset, not automatable. Plain data
    (dark-common's, with nothing added), so it can cross to the audio thread through a lock-free queue.
*/
struct BoardLayout : dark::BoardLayout
{
    /** What a new preset starts with: no pedals (the player picks the ones he wants). */
    static BoardLayout defaultLayout();

    /** Every pedal in its default zone and order (the engine's own default, tools and tests). */
    static BoardLayout allPedals();

    bool contains(PedalUnit unit) const noexcept { return dark::BoardLayout::contains(unit.index()); }
    std::optional<PedalZone> zoneOf(PedalUnit unit) const noexcept { return dark::BoardLayout::zoneOf(unit.index()); }

    /** Removes the pedal if present, then inserts it into `zone` at `position` (clamped). Units with no pedal are ignored. */
    void place(PedalUnit unit, PedalZone zone, int position) noexcept;
    void remove(PedalUnit unit) noexcept { dark::BoardLayout::remove(unit.index()); }

    /** The first copy of `type` not on the board, if any is left. */
    std::optional<PedalUnit> freeCopy(PedalType type) const noexcept;

    /** How many copies of `type` are on the board. */
    int countOf(PedalType type) const noexcept;

    /** {"pre": ["wah", "overdrive", "overdrive_2", ...], "post": [...]} for presets. */
    juce::var toVar() const;

    /** Unknown names are skipped; a void or malformed value gives the default (empty) layout. */
    static BoardLayout fromVar(const juce::var& value);
};

static_assert(sizeof(BoardLayout) == sizeof(dark::BoardLayout), "the layout crosses to the audio thread as dark-common's");

/**
    Dark Prowler's pedalboard: dark-common's, with every unit of our catalog (copies included) and the calls for
    our own pedals. See dark::Pedalboard for what it does (order, bypass crossfades, trails, latency, layout fades).
*/
class Pedalboard : public dark::Pedalboard
{
public:
    struct Settings : dark::Pedalboard::Settings
    {
        /** Every control at its catalog default, every pedal off. */
        static Settings defaults();

        /** Sets one control by parameter ID ("od_drive", "od_drive_2") or a switch ("od_on"). False if unknown. */
        bool set(const juce::String& parameterId, float plainValue);
    };

    Pedalboard();

    /** Message thread. The audio thread switches to it with a short fade. */
    void setLayout(const BoardLayout& layout);
    const BoardLayout& getLayout() const noexcept { return layout; }

    /** Latency of one pedal (after prepare()). */
    int getPedalLatency(PedalUnit unit) const noexcept { return getUnitLatency(unit.index()); }

    /** Audio thread. Mono, in place. */
    void processPre(float* samples, int numSamples, const Settings& settings, const PedalContext& context) noexcept
    {
        float* channels[] = { samples };
        processZone(PedalZone::pre, channels, 1, numSamples, settings, context);
    }

    /** Audio thread. Stereo (or mono), in place. Also applies the layout fade. */
    void processPost(float* const* channels, int numChannels, int numSamples, const Settings& settings,
                     const PedalContext& context) noexcept
    {
        processZone(PedalZone::post, channels, numChannels, numSamples, settings, context);
    }

    /** For tests: one pedal instance. */
    Pedal& pedal(PedalUnit unit) noexcept { return *unitPedal(unit.index()); }

    /** A Copycat's model (see CapturePedalBase). `copy` is 0 to maxPedalCopies - 1. */
    NamModel* installCapture(int copy, NamModel* model) noexcept { return capturePedal(copy).installCapture(model); }
    NamModel* popCaptureDisposal(int copy) noexcept { return capturePedal(copy).popCaptureDisposal(); }
    NamModel* getCapture(int copy) const noexcept
    {
        return static_cast<const CapturePedalBase*>(unitPedal(PedalUnit(PedalType::capture, copy).index()))->getCapture();
    }
    bool takeCaptureFailed(int copy) noexcept { return capturePedal(copy).takeCaptureFailed(); }

    /** Audio thread: the looper's transport. */
    void looperCommand(LooperCommand command) noexcept { pedal(PedalType::looper).looperCommand(command); }

    /** Any thread: what the looper is doing. */
    LooperStatus getLooperStatus() const noexcept { return unitPedal((int) PedalType::looper)->getLooperStatus(); }

    /** A Space pedal's room IR (see SpacePedalBase). */
    void installSpace(int copy, CabImpulse& impulse) noexcept { spacePedal(copy).installSpace(impulse); }
    void clearSpace(int copy) noexcept { spacePedal(copy).clearSpace(); }

private:
    // The capture and space units always hold a Copycat and an Alley (createPedal).
    CapturePedalBase& capturePedal(int copy) noexcept { return static_cast<CapturePedalBase&>(pedal({ PedalType::capture, copy })); }
    SpacePedalBase& spacePedal(int copy) noexcept { return static_cast<SpacePedalBase&>(pedal({ PedalType::space, copy })); }

    BoardLayout layout; // what the message thread asked for last (dark::Pedalboard keeps its own copy for the audio thread)
};

} // namespace dsg
