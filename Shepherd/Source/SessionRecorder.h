/*
  ==============================================================================

    SessionRecorder.h

    Records what the session plays to WAV files. Armed, it records while the
    transport plays: from when it starts playing until it stops, and again
    (in a new file) each time it plays, until it is disarmed (which stops a
    recording too). It records the main mix (the tracks with the master
    volume, without the metronome or previews) and, with multitrack, each
    track (after its gain and pan), all in stereo. Tracks that were completely
    silent (every sample would be 0 in the file) are not saved.

    The files are named "<YYYYMMDD-HHMM> <session name>.wav" (when the
    recording started), with "-2", "-3"... if that name is taken, and the
    tracks' "<that name>-<track name>.wav".

    While armed, writers are ready in advance (temporary files in the folder),
    so that the audio thread starts writing at the first block that plays; a
    background thread writes what they get to the disk (what is recorded does
    not stay in memory). When a recording ends, its files get their names and
    new writers are made ready.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include <atomic>
#include <functional>
#include <memory>
#include <vector>

class SessionRecorder : private juce::Timer
{
public:
    enum class Status { off, armed, recording };

    SessionRecorder();
    ~SessionRecorder() override;

    // Message thread
    void setArmed (bool shouldBeArmed);
    bool isArmed() const { return armed; }
    Status getStatus() const;
    void setFolder (const juce::File& newFolder);  // An invalid file: the default folder
    juce::File getFolder() const { return folder != juce::File() ? folder : getDefaultFolder ? getDefaultFolder() : juce::File(); }
    bool usesDefaultFolder() const { return folder == juce::File(); }
    void setMultitrack (bool shouldRecordTracks);
    bool isMultitrack() const { return multitrack; }
    /** The files of the last recording that ended (the mix first). */
    juce::Array<juce::File> getLastFiles() const { return lastFiles; }

    std::function<juce::File()> getDefaultFolder;          // When no folder was set
    std::function<juce::String()> getSessionName;
    std::function<juce::StringArray()> getTrackNames;     // Of the session's tracks, in order
    std::function<void (const juce::String&)> onMessage;  // A recording saved, or an error
    std::function<void()> onStatusChanged;

    // Audio thread (holding the engine lock), for each block the engine renders
    void prepare (double newSampleRate, int maximumBlockSize);
    /** Whether it records this block (the transport plays, not counting in, and it is armed). */
    bool beginBlock (bool playing);
    void addTrack (int trackIndex, const juce::AudioBuffer<float>& audio, int numSamples);  // Its 2 channels
    void addMix (const juce::AudioBuffer<float>& buffer, int startSample, int numSamples, int numChannels, float gain);
    void endBlock (int numSamples);  // Silence for the tracks that weren't rendered (they stay in step)

private:
    struct Writer
    {
        juce::File file;
        std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> writer;
        float peak = 0.0f;  // The loudest sample written (audio thread; read when the take ends)
    };
    struct Take
    {
        Writer mix;
        std::vector<Writer> tracks;
        double sampleRate = 0.0;
        juce::int64 startedAt = 0;  // When it started recording (ms)
        bool recorded = false;
    };

    void timerCallback() override;
    std::unique_ptr<Take> createTake (int numTracks);
    std::unique_ptr<Writer> createWriter (const juce::File& file, double rate);
    /** Ends a take: its files with their names (or deleted, if it recorded nothing). */
    void finishTake (std::unique_ptr<Take> take);
    void notifyStatus();

    juce::File folder;
    bool armed = false, multitrack = false;
    juce::Array<juce::File> lastFiles;
    juce::TimeSliceThread writerThread { "Session recorder" };
    int temporaryCount = 0;

    // Shared with the audio thread (under the engine lock)
    std::unique_ptr<Take> take;  // Ready (armed) or recording
    bool recordingNow = false, takeEnded = false;
    std::vector<bool> tracksWritten;
    double sampleRate = 0.0;
    juce::AudioBuffer<float> mixScratch, silence;
    std::atomic<int> droppedBlocks { 0 };  // Writes that didn't fit (the disk was too slow)
    std::atomic<Status> status { Status::off };
    Status statusNotified = Status::off;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SessionRecorder)
};
