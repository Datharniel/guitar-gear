#include "plugin/IpadAudioRoute.h"

#import <AVFoundation/AVFoundation.h>

namespace dsg
{

bool ipadWouldFeedBack()
{
    AVAudioSessionRouteDescription* route = [AVAudioSession sharedInstance].currentRoute;
    bool microphone = route.inputs.count == 0; // not known yet: be careful
    bool speaker = route.outputs.count == 0;

    for (AVAudioSessionPortDescription* port in route.inputs)
        microphone = microphone || [port.portType isEqualToString: AVAudioSessionPortBuiltInMic];

    for (AVAudioSessionPortDescription* port in route.outputs)
        speaker = speaker || [port.portType isEqualToString: AVAudioSessionPortBuiltInSpeaker]
                          || [port.portType isEqualToString: AVAudioSessionPortBuiltInReceiver];

    return microphone && speaker;
}

unsigned long ipadAudioRouteId()
{
    AVAudioSessionRouteDescription* route = [AVAudioSession sharedInstance].currentRoute;
    unsigned long id = 1;

    for (AVAudioSessionPortDescription* port in [route.inputs arrayByAddingObjectsFromArray: route.outputs])
        id = id * 31 + (unsigned long) [port.UID hash];

    return id;
}

} // namespace dsg
