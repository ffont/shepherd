/*
  ==============================================================================

    AudioFilePicker.h

    iOS: the system's document picker for audio files (UIDocumentPickerViewController
    with the "audio" content type, opening a copy of the file in the app's
    sandbox). JUCE's FileChooser showed an empty picker on the iPad.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>

namespace AudioFilePicker
{
   #if JUCE_IOS
    /** Shows the picker; the callback gets the copy of the file picked (in the app's temporary folder), or an invalid
        File if it was cancelled. Message thread. */
    void pick (std::function<void (const juce::File&)> callback);
   #endif
}
