/*
  ==============================================================================

    AudioUnitInfo.mm

    (Apple platforms; without JUCE's headers, whose names clash with the
    system's)

  ==============================================================================
*/

#include <AudioToolbox/AudioToolbox.h>

bool isAudioUnitV3 (void* audioUnit)
{
    if (audioUnit == nullptr)
        return false;
    AudioComponentDescription description {};
    if (AudioComponentGetDescription (AudioComponentInstanceGetComponent ((AudioComponentInstance) audioUnit), &description) != noErr)
        return false;
    return (description.componentFlags & kAudioComponentFlag_IsV3AudioUnit) != 0;
}
