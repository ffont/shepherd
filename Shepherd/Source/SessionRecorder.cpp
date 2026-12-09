/*
  ==============================================================================

    SessionRecorder.cpp

  ==============================================================================
*/

#include "SessionRecorder.h"
#include "helpers_shepherd.h"

namespace
{
    constexpr int maxTracks = 64;
    constexpr double bufferSeconds = 2.0;  // What each writer holds until its thread writes it to the disk
}

SessionRecorder::SessionRecorder()
{
    tracksWritten.assign (maxTracks, false);
    writerThread.startThread();
    startTimerHz (10);
}

SessionRecorder::~SessionRecorder()
{
    stopTimer();
    std::unique_ptr<Take> last;
    {
        const juce::ScopedLock engineLock (ShepherdHelpers::getEngineLock());
        last = std::move (take);
        recordingNow = false;
    }
    if (last != nullptr)
        finishTake (std::move (last));
    writerThread.stopThread (4000);
}

SessionRecorder::Status SessionRecorder::getStatus() const
{
    return status.load();
}

void SessionRecorder::notifyStatus()
{
    const auto now = status.load();
    if (now != statusNotified)
    {
        statusNotified = now;
        if (onStatusChanged)
            onStatusChanged();
    }
}

void SessionRecorder::setArmed (bool shouldBeArmed)
{
    if (shouldBeArmed == armed)
        return;
    std::unique_ptr<Take> ended;
    {
        const juce::ScopedLock engineLock (ShepherdHelpers::getEngineLock());
        armed = shouldBeArmed;
        if (! armed)
        {
            // Stops a recording (saved) and drops the writers ready for the next one
            ended = std::move (take);
            recordingNow = false;
            takeEnded = false;
        }
        status.store (armed ? Status::armed : Status::off);
    }
    if (ended != nullptr)
        finishTake (std::move (ended));
    if (armed)
        timerCallback();  // Writers ready now
    notifyStatus();
}

void SessionRecorder::setFolder (const juce::File& newFolder)
{
    folder = getDefaultFolder && newFolder == getDefaultFolder() ? juce::File() : newFolder;
    timerCallback();  // The writers ready in the new folder (not a recording, which ends where it started)
}

void SessionRecorder::setMultitrack (bool shouldRecordTracks)
{
    multitrack = shouldRecordTracks;
    timerCallback();
}

//==============================================================================
// Audio thread

void SessionRecorder::prepare (double newSampleRate, int maximumBlockSize)
{
    sampleRate = newSampleRate;
    mixScratch.setSize (2, maximumBlockSize, false, true, false);
    silence.setSize (2, maximumBlockSize, false, true, false);
    silence.clear();
}

bool SessionRecorder::beginBlock (bool playing)
{
    if (recordingNow && (! playing || take == nullptr || take->sampleRate != sampleRate))
    {
        // Stopped (or the audio device changed): the message thread saves it, and makes new writers ready
        recordingNow = false;
        takeEnded = take != nullptr;
        status.store (armed ? Status::armed : Status::off);
        return false;
    }
    if (! recordingNow && playing && armed && take != nullptr && ! takeEnded && ! take->recorded && take->sampleRate == sampleRate)
    {
        recordingNow = true;
        take->recorded = true;
        take->startedAt = juce::Time::currentTimeMillis();
        status.store (Status::recording);
    }
    if (recordingNow)
        std::fill (tracksWritten.begin(), tracksWritten.end(), false);
    return recordingNow;
}

void SessionRecorder::addTrack (int trackIndex, const juce::AudioBuffer<float>& audio, int numSamples)
{
    if (! recordingNow || ! juce::isPositiveAndBelow (trackIndex, (int) take->tracks.size()) || audio.getNumChannels() < 2)
        return;
    auto& writer = take->tracks[(size_t) trackIndex];
    if (writer.writer != nullptr && ! writer.writer->write (audio.getArrayOfReadPointers(), numSamples))
        droppedBlocks++;
    writer.peak = juce::jmax (writer.peak, audio.getMagnitude (0, 0, numSamples), audio.getMagnitude (1, 0, numSamples));
    tracksWritten[(size_t) trackIndex] = true;
}

void SessionRecorder::addMix (const juce::AudioBuffer<float>& buffer, int startSample, int numSamples, int numChannels, float gain)
{
    if (! recordingNow || take->mix.writer == nullptr || numSamples > mixScratch.getNumSamples() || numChannels < 1)
        return;
    for (int c = 0; c < 2; ++c)
        mixScratch.copyFrom (c, 0, buffer, juce::jmin (c, numChannels - 1), startSample, numSamples);
    mixScratch.applyGain (0, numSamples, gain);
    if (! take->mix.writer->write (mixScratch.getArrayOfReadPointers(), numSamples))
        droppedBlocks++;
}

void SessionRecorder::endBlock (int numSamples)
{
    if (! recordingNow || numSamples > silence.getNumSamples())
        return;
    for (size_t t = 0; t < take->tracks.size() && t < tracksWritten.size(); ++t)
        if (! tracksWritten[t] && take->tracks[t].writer != nullptr && ! take->tracks[t].writer->write (silence.getArrayOfReadPointers(), numSamples))
            droppedBlocks++;
}

//==============================================================================
// Message thread

void SessionRecorder::timerCallback()
{
    // A recording that ended: saved
    std::unique_ptr<Take> ended;
    {
        const juce::ScopedLock engineLock (ShepherdHelpers::getEngineLock());
        if (takeEnded)
        {
            ended = std::move (take);
            takeEnded = false;
        }
    }
    if (ended != nullptr)
        finishTake (std::move (ended));

    // Armed: writers ready for the next recording (again if the tracks, the folder or the sample rate changed)
    if (armed)
    {
        const int numTracks = multitrack && getTrackNames ? juce::jmin (maxTracks, getTrackNames().size()) : 0;
        double rate = 0.0;
        bool needsNew = false;
        {
            const juce::ScopedLock engineLock (ShepherdHelpers::getEngineLock());
            rate = sampleRate;
            needsNew = take == nullptr
                       || (! recordingNow && ! takeEnded && ((int) take->tracks.size() != numTracks || take->sampleRate != sampleRate
                                                             || ! take->mix.file.isAChildOf (getFolder())));
        }
        if (needsNew && rate > 0.0)
        {
            auto fresh = createTake (numTracks);  // Creating the files: outside the lock
            if (fresh != nullptr)
            {
                fresh->sampleRate = rate;
                std::unique_ptr<Take> replaced;
                {
                    const juce::ScopedLock engineLock (ShepherdHelpers::getEngineLock());
                    if (take == nullptr || (! recordingNow && ! takeEnded))
                    {
                        replaced = std::move (take);
                        take = std::move (fresh);
                    }
                    else
                    {
                        replaced = std::move (fresh);  // It started recording meanwhile
                    }
                }
                if (replaced != nullptr)
                    finishTake (std::move (replaced));  // Recorded nothing: deleted
            }
        }
    }

    if (const int dropped = droppedBlocks.exchange (0); dropped > 0 && onMessage)
        onMessage ("Session recording: the disk was too slow, some audio was lost");
    notifyStatus();
}

std::unique_ptr<SessionRecorder::Writer> SessionRecorder::createWriter (const juce::File& file, double rate)
{
    auto stream = std::unique_ptr<juce::FileOutputStream> (file.createOutputStream());
    if (stream == nullptr)
        return nullptr;
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> writer (wav.createWriterFor (stream.get(), rate, 2, 24, {}, 0));
    if (writer == nullptr)
        return nullptr;
    stream.release();  // Owned by the writer
    auto result = std::make_unique<Writer>();
    result->file = file;
    result->writer = std::make_unique<juce::AudioFormatWriter::ThreadedWriter> (writer.release(), writerThread,
                                                                                 juce::roundToInt (rate * bufferSeconds));
    return result;
}

std::unique_ptr<SessionRecorder::Take> SessionRecorder::createTake (int numTracks)
{
    double rate = 0.0;
    {
        const juce::ScopedLock engineLock (ShepherdHelpers::getEngineLock());
        rate = sampleRate;
    }
    const auto location = getFolder();
    if (rate <= 0.0 || ! location.createDirectory())
    {
        if (onMessage)
            onMessage ("Session recording: can't write in " + location.getFullPathName());
        return nullptr;
    }
    auto newTake = std::make_unique<Take>();
    auto temporaryFile = [&] { return location.getNonexistentChildFile (".shepherd-recording-" + juce::String (++temporaryCount), ".wav", false); };
    auto mix = createWriter (temporaryFile(), rate);
    if (mix == nullptr)
    {
        if (onMessage)
            onMessage ("Session recording: can't write in " + location.getFullPathName());
        return nullptr;
    }
    newTake->mix = std::move (*mix);
    for (int t = 0; t < numTracks; ++t)
    {
        auto track = createWriter (temporaryFile(), rate);
        newTake->tracks.push_back (track != nullptr ? std::move (*track) : Writer {});
    }
    return newTake;
}

void SessionRecorder::finishTake (std::unique_ptr<Take> ended)
{
    // The writers write what they have left and close their files
    std::vector<Writer*> writers { &ended->mix };
    for (auto& track : ended->tracks)
        writers.push_back (&track);
    for (auto* writer : writers)
        writer->writer.reset();
    if (! ended->recorded)
    {
        for (auto* writer : writers)
            writer->file.deleteFile();
        return;
    }

    // "<YYYYMMDD-HHMM> <session name>", with "-2"... if it is taken
    const auto location = ended->mix.file.getParentDirectory();
    auto sessionName = getSessionName ? juce::File::createLegalFileName (getSessionName().trim()) : juce::String();
    auto base = juce::Time (ended->startedAt).formatted ("%Y%m%d-%H%M") + (sessionName.isNotEmpty() ? " " + sessionName : juce::String());
    auto name = base;
    for (int n = 2; location.getChildFile (name + ".wav").exists(); ++n)
        name = base + "-" + juce::String (n);
    lastFiles.clear();
    const auto mixFile = location.getChildFile (name + ".wav");
    if (ended->mix.file.moveFileTo (mixFile))
        lastFiles.add (mixFile);
    const auto trackNames = getTrackNames ? getTrackNames() : juce::StringArray();
    int numTracksSaved = 0;
    for (size_t t = 0; t < ended->tracks.size(); ++t)
    {
        const auto& track = ended->tracks[t];
        if (! track.file.existsAsFile())
            continue;
        // A completely silent track (below the smallest 24-bit value: its file is all zeros) is not saved
        if (track.peak < 1.0f / 8388608.0f)
        {
            track.file.deleteFile();
            continue;
        }
        auto trackName = juce::File::createLegalFileName (trackNames[(int) t].trim());
        if (trackName.isEmpty())
            trackName = "Track " + juce::String ((int) t + 1);
        auto file = location.getChildFile (name + "-" + trackName + ".wav");
        if (file.exists())
            file = file.getNonexistentSibling (false);
        if (track.file.moveFileTo (file))
        {
            lastFiles.add (file);
            numTracksSaved++;
        }
    }
    if (onMessage)
        onMessage ("Recorded " + mixFile.getFileName()
                   + (numTracksSaved > 0 ? " and " + juce::String (numTracksSaved) + (numTracksSaved == 1 ? " track" : " tracks") : juce::String()));
}
