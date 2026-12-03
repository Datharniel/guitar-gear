#pragma once

#include "dsp/pedals/Pedal.h"

#include <memory>

namespace dsg
{

struct CabImpulse;

/**
    Alley's calls for its room IR. The shared Pedal interface (dark-common) knows nothing of IRs, so the Pedalboard
    reaches these through this class (the space units hold an Alley, nothing else).
*/
class SpacePedalBase : public Pedal
{
public:
    /** Audio thread (or message thread with audio stopped). Takes the samples out of `impulse`. */
    virtual void installSpace(CabImpulse& impulse) noexcept = 0;

    /** Audio thread: no room any more (the pedal passes the guitar through). */
    virtual void clearSpace() noexcept = 0;
};

/** Alley (Space): a room IR (a "space" from TONE3000, or any room or reverb IR from disk), in stereo, with Mix and Level. */
std::unique_ptr<Pedal> makeSpacePedal();

} // namespace dsg
