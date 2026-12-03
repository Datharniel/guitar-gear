#pragma once

#include "dsp/pedals/Pedal.h"

#include <memory>

namespace dsg
{

class NamModel;

/**
    Copycat's calls for its NAM capture. The shared Pedal interface (dark-common) knows nothing of NAM, so the
    Pedalboard reaches these through this class (the capture units hold a Copycat, nothing else).
*/
class CapturePedalBase : public Pedal
{
public:
    /** Audio thread. Puts a prepared model in (or null). Returns a model to delete off the audio thread, or null. */
    virtual NamModel* installCapture(NamModel* model) noexcept = 0;

    /** Audio thread, after process(): a model finished with, to delete off the audio thread. */
    virtual NamModel* popCaptureDisposal() noexcept = 0;

    /** Message thread, audio stopped: the model in the pedal. */
    virtual NamModel* getCapture() const noexcept = 0;

    /** Any thread: the capture produced invalid audio since the last call. */
    virtual bool takeCaptureFailed() noexcept = 0;
};

/** Copycat: a NAM capture of a pedal from TONE3000 or disk, with Gain before it and Level after it. */
std::unique_ptr<Pedal> makeCapturePedal();

} // namespace dsg
