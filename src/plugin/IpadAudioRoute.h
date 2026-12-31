#pragma once

namespace dsg
{

/**
    iPad only. True while the sound comes out of the built-in speaker and the input is the built-in microphone:
    an amp simulator would howl. False with headphones, or with an audio interface as the input.
*/
bool ipadWouldFeedBack();

/** iPad only. A number that changes when something is plugged in or out. */
unsigned long ipadAudioRouteId();

} // namespace dsg
