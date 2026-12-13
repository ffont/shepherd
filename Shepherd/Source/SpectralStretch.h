#pragma once

#include <JuceHeader.h>

struct AudioClipPlayback;

namespace SpectralStretch
{
    /** Render one cycle of the audio clip into a new WAV file. Called by the audio loader. */
    bool render (const AudioClipPlayback&, double beats, double bpm, double factor, double windowSeconds, const juce::File&, const juce::ThreadPoolJob&);
}
