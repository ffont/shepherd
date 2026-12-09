/*
  ==============================================================================

    AudioClip.h

    The clips of audio tracks (a track whose source is "audio"): each clip can
    have an audio file, which it plays from its start (in the file) for the
    clip's length (in beats), looping as the MIDI clips do. Properties of the
    CLIP:

    - audioFile: the file, in the data location's "audio" folder
    - audioStart: where in the file (seconds) the clip's first beat is
    - audioGain: dB
    - audioSpeed: playback speed (as a tape: also the pitch), 1 = as recorded
    - audioStretch: time stretch (2 = twice as long, the pitch unchanged)
    - audioPitch: pitch shift in semitones (the length unchanged)
    - audioBpm: the tempo of the audio (the clip's tempo when the file was
      loaded or recorded, or the tempo Freesound gives for the sound)
    - audioFollowTempo: the audio is stretched by audioBpm / the clip's tempo
      (as well as by audioStretch), so that it follows the tempo: its length
      in beats stays the same at any tempo. Changing audioFollowTempo or
      audioBpm changes the clip's length (whole beats) so that it plays the
      same part of the audio (see Sequencer::processClipAction)

    The stretched (or pitch shifted) audio is computed in the background
    (Signalsmith Stretch, as SOURCE does), and the clip plays it.

    The audio tracks' clips record their audio input: in place of what the
    clip had where it records ("replace") or added to it ("overdub"), the
    track's audioRecordMode.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>

namespace AudioClipIDs
{
    #define DECLARE_AUDIO_CLIP_ID(name) const juce::Identifier name (#name);
    DECLARE_AUDIO_CLIP_ID (audioFile)
    DECLARE_AUDIO_CLIP_ID (audioStart)
    DECLARE_AUDIO_CLIP_ID (audioGain)
    DECLARE_AUDIO_CLIP_ID (audioSpeed)
    DECLARE_AUDIO_CLIP_ID (audioStretch)
    DECLARE_AUDIO_CLIP_ID (audioPitch)
    DECLARE_AUDIO_CLIP_ID (audioBpm)
    DECLARE_AUDIO_CLIP_ID (audioFollowTempo)
    #undef DECLARE_AUDIO_CLIP_ID

    inline bool isAudioProperty (const juce::Identifier& id) { return id.toString().startsWith ("audio") && id.toString() != "audioInput"; }
}

/** Audio stretched in time (stretch: 2 = twice as long) and shifted in pitch (semitones), with Signalsmith Stretch. */
std::shared_ptr<const juce::AudioBuffer<float>> stretchAudio (const juce::AudioBuffer<float>& original, double sampleRate, double stretch, float pitch);

/** A stretch rounded so that small changes of the tempo don't stretch the audio again and again (1 if it's close). */
inline double roundedStretch (double stretch)
{
    stretch = juce::jlimit (0.25, 4.0, std::round (stretch * 1000.0) / 1000.0);
    return std::abs (stretch - 1.0) < 0.0015 ? 1.0 : stretch;
}

/** An audio file, loaded and (if needed) stretched / pitch shifted. Immutable once made. */
struct AudioClipSource
{
    juce::String file;
    double sampleRate = 44100.0;
    double originalSeconds = 0.0;                              // The file's length
    float stretch = 1.0f, pitch = 0.0f;
    std::shared_ptr<const juce::AudioBuffer<float>> audio;     // Stereo, stretched (as long as the file times stretch)
    static constexpr int peakBlock = 256;
    std::vector<float> peaks;                                  // The audio's peak in each block of peakBlock samples

    /** Loads the file and applies the stretch and pitch (on a background thread). nullptr if it can't be read. */
    static std::shared_ptr<const AudioClipSource> make (const juce::File& file, float stretch, float pitch);
    static juce::String keyFor (const juce::String& file, float stretch, float pitch);
};

/** What an audio clip plays: its source, and where and how. Immutable once made (the clip gets a new one). */
struct AudioClipPlayback
{
    std::shared_ptr<const AudioClipSource> source;
    double start = 0.0;   // Seconds in the file
    double speed = 1.0;
    float gain = 1.0f;

    /** The sample of the source's audio at a time of the clip (seconds from its first beat). */
    double sampleAt (double seconds) const
    {
        return (start * source->stretch + seconds * speed) * source->sampleRate;
    }
    /** Adds the audio of a slice of the clip (beats, wrapped at its length) to a buffer (audio thread). */
    void render (juce::AudioBuffer<float>& destination, juce::Range<double> slice, double clipLength, int numSamples, double hostSampleRate, bool applyGain = true) const;
    /** The peak (0..1) of the audio between two times of the clip (seconds), for drawing. */
    float peakBetween (double fromSeconds, double toSeconds) const;
};
