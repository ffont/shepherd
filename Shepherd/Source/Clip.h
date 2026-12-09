/*
  ==============================================================================

    Clip.h
    Created: 9 May 2021 9:50:14am
    Author:  Frederic Font Corbera

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "helpers_shepherd.h"
#include "Playhead.h"
#include "MusicalContext.h"
#include "HardwareDevice.h"
#include "Fifo.h"
#include "ReleasePool.h"
#include "Expression.h"


struct TrackSettingsStruct {
    int midiOutChannel;
    HardwareDevice* outputHwDevice;
};

struct SequenceEventAnnotations: juce::ReferenceCountedObject  
{
    // Struct to store sequence event properties that are needed for rendering the 
    // sequence in Clip::processSlice method (for example to support the "chance" feature)
    juce::String sequenceEventUUID = "";
    float chance = 1.0;
    float lastComputedChance = 0.0;
    // Polymeter (see Polymeter.h): the event repeats every loopLength beats from the start of the clip, as long as
    // its note starts (loopStart, the note on) before the end of the clip. 0: it plays once per loop of the clip.
    double loopLength = 0.0;
    double loopStart = 0.0;
};

struct ClipSequence: juce::ReferenceCountedObject
{
    using Ptr = juce::ReferenceCountedObjectPtr<ClipSequence>;
    double lengthInBeats = 0.0;
    std::vector<SequenceEventAnnotations*> annotations;
    juce::MidiMessageSequence midiSequence = {};
    juce::MidiMessageSequence& sequenceAsMidi() {
        // Using helper function here as in the future we might want to store sequences with another format other than MIDI
        return midiSequence;
    }
};

class Clip: protected juce::ValueTree::Listener,
            private juce::Timer
{
public:
    Clip(const juce::ValueTree& state,
         std::function<juce::Range<double>()> playheadParentSliceGetter,
         std::function<GlobalSettingsStruct()> globalSettingsGetter,
         std::function<TrackSettingsStruct()> trackSettingsGetter,
         std::function<MusicalContext*()> musicalContextGetter
         );
    void loadStateFromOtherClipState(const juce::ValueTree& _state, bool replaceSequenceEventUUIDs);
    /** Paste: the content of a copied clip replaces this one's (it can be undone with the clip's undo). Its frozen audio
        only with keepFrozen (pasted in the same track; in another one it plays the MIDI). */
    void pasteFromClipState(const juce::ValueTree& copiedClipState, bool keepFrozen);
    void bindState();
    void updateStateMemberVersions();
    juce::ValueTree state;
    
    juce::String getUUID() { return uuid.get(); };
    juce::String getName() { return name.get(); };
    void stopAsyncTimer(){stopTimer();};
    
    double getLocalSliceLength();
    double getClipBpm();
    void prepareSlice();
    void processSlice(juce::MidiBuffer& incommingBuffer, juce::MidiBuffer* bufferToFill, juce::Array<juce::MidiMessage>& lastMidiNoteOnMessages);
    void renderRemainingNoteOffsIntoMidiBuffer(juce::MidiBuffer* bufferToFill, int samplePosition = -1);  // -1: at the end
    bool shouldSendRemainingNotesOff = false;
    double startPositionInClip = 0.0;  // Where the clip starts when its play cue comes (playFrom; then back to 0)
    
    void playNow();
    void playNow(double sliceOffset);
    void playAt(double positionInGlobalPlayhead);
    void playFrom(double positionInClip, double positionInGlobalPlayhead);  // Plays from that position of the clip, at that global position
    void stopNow();
    void stopAt(double positionInGlobalPlayhead);
    void togglePlayStop();
    void clearPlayCue();
    void clearStopCue();
    
    void startRecordingNow();
    void stopRecordingNow();
    void startRecordingAt(double positionInClipPlayhead);
    void stopRecordingAt(double positionInClipPlayhead);
    void toggleRecord();
    void clearStartRecordingCue();
    void clearStopRecordingCue();
    
    void setClipLength(double newLength);
    void setBpmMultiplier(double newBpmMultiplier);
    void setClipLengthToGlobalFixedLength();
    void clearClipSequence();
    void clearClip();
    void doubleSequence();
    void quantizeSequence(double quantizationStep);
    void replaceSequence(juce::ValueTree newSequence, double newLength);
    void resetPlayheadPosition();
    void undo();
    /** Continues the playback of another clip with the same content (e.g. its copy, when a scene is duplicated), from
        the same position and without cutting its notes; the other clip stops silently. Message thread, holding the
        engine lock. */
    void takePlaybackFrom(Clip& other);
    
    double getPlayheadPosition();
    /** The length the clip plays and loops at: clipLengthInBeats, or with polymeter its polymeter length. */
    double getLengthInBeats();
    /** clipLengthInBeats (with polymeter, the length of the rows that have none of their own). */
    double getDefaultLengthInBeats();
    bool isPolymeter();
    /** Polymeter: a row's length in steps (0: it uses the default length). Message thread. */
    void setStepRowLength(int midiNote, int steps);
    /** Writes cycleLengthInBeats and polymeterLengthInBeats to the state (removed with polymeter off). Message thread. */
    void updatePolymeterLengths();
    /** Audio thread (after processSlice): the part of the clip played in the last slice, in beats of the clip (its end
        can go past the length when it loops), and the length the audio thread uses. False if the clip is not playing
        or has no length. */
    bool getLastSliceInClip (juce::Range<double>& slice, double& length);
    /** The audio of a frozen clip (see TrackAudioEngine::freezeClip): set by the audio engine holding the engine lock,
        read on the audio thread. While set, the clip plays this audio and sends no MIDI. */
    std::shared_ptr<const juce::AudioBuffer<float>> frozenAudio;
    /** Audio tracks: the clip's audio (set by the audio engine, holding the engine lock; see AudioClip.h). */
    std::shared_ptr<const struct AudioClipPlayback> audioPlayback;
    /** Whether it has audio (or is recording it): its length is set when it stops recording, as with notes. */
    std::atomic<bool> hasAudio { false };
    /** Audio thread: the part of the last slice in which the clip recorded (clip beats), and the slice. */
    bool getLastSliceRecorded (juce::Range<double>& recorded, juce::Range<double>& slice) const
    {
        if (! lastSliceRecordedValid)
            return false;
        recorded = lastSliceRecorded;
        slice = lastSliceInClip;
        return true;
    }
    juce::String frozenAudioLoadedFrom;  // The file of frozenAudio (message thread)
    bool isFrozen() const { return state.getProperty (ShepherdIDs::frozenAudioFile).toString().isNotEmpty(); }
    /** While the clip records (and records automation): a value (0..1) of a lane that is not MIDI, such as a plugin
        parameter (see TrackAudioEngine::parameterChangedByUser), at the current position. Message thread. */
    void recordLaneValue (const juce::String& controller, float value);
    bool isPlaying();
    bool isCuedToPlay();
    bool isCuedToStop();
    bool isRecording();
    bool isCuedToStartRecording();
    bool isCuedToStopRecording();
    bool hasActiveStartCues();
    bool hasActiveStopCues();
    bool hasActiveCues();
    bool hasZeroLength();
    bool hasSequenceEvents();
    int getNumSequenceEvents();
    
    juce::ValueTree getSequenceEventWithUUID(const juce::String& uuid);
    void removeSequenceEventWithUUID(const juce::String& uuid);
    
protected:
    
    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;
    void valueTreeChildAdded (juce::ValueTree& parentTree, juce::ValueTree&) override;
    void valueTreeChildRemoved (juce::ValueTree& parentTree, juce::ValueTree&, int) override;
    void valueTreeChildOrderChanged (juce::ValueTree& parentTree, int, int) override;
    void valueTreeParentChanged (juce::ValueTree&) override;
    
private:
    
    juce::CachedValue<juce::String> uuid;
    juce::CachedValue<juce::String> name;
    juce::CachedValue<double> clipLengthInBeats;
    juce::CachedValue<double> bpmMultiplier;
    juce::CachedValue<bool> wrapEventsAcrossClipLoop;
    std::atomic<double> playLengthInBeats { 0.0 };  // What getLengthInBeats returns (see updatePolymeterLengths)
    
    // The following members (starting with stateX) have non-CachedValue equivalents below which are the ones really used.
    // The stateX versions are used to copy the values to the state so that these get send to the UI
    juce::CachedValue<bool> stateRecording;
    juce::CachedValue<double> stateWillStartRecordingAt;
    juce::CachedValue<double> stateWillStopRecordingAt;
    juce::CachedValue<double> stateCurrentQuantizationStep;
    
    bool recording = ShepherdDefaults::recording;
    double willStartRecordingAt = ShepherdDefaults::willStopRecordingAt;
    double willStopRecordingAt = ShepherdDefaults::willStopRecordingAt;
    double currentQuantizationStep = ShepherdDefaults::currentQuantizationStep;
    int numSequenceEvents = 0;
    double shouldUpdateClipLenthInTimerTo = -1.0;
    // The clip was empty and got the fixed length when armed to record (message thread): if recording ends with
    // nothing recorded, it is empty again (see emptyIfNothingRecorded)
    bool lengthPresetForRecording = false;
    void emptyIfNothingRecorded();
    
    std::unique_ptr<Playhead> playhead;
    juce::Range<double> lastSliceInClip;  // The slice processed last (audio thread, see getLastSliceInClip)
    bool lastSliceInClipValid = false;
    juce::Range<double> lastSliceRecorded;
    bool lastSliceRecordedValid = false;
    
    // Keep notes while recording (with their expression, see Expression.h), and the lanes of the controllers
    Fifo<juce::MidiMessage, 4096> recordedMidiMessages;
    struct RecordingNote {
        juce::MidiMessage noteOn;
        std::array<ClipExpression::Curve, ClipExpression::numDimensions> curves;
    };
    std::vector<RecordingNote> recordedNoteOnMessagesPendingToAdd = {};
    struct PreNoteValue { double time = -1.0; float value = 0.0f; };
    std::array<std::array<PreNoteValue, ClipExpression::numDimensions>, 128> preNoteExpression;  // Expression that came right before its note on
    struct RecordingLane {
        ClipExpression::Curve points;  // Recorded since the last time they were added to the lane
        ClipExpression::Curve pass;    // Recorded since recording started or the clip looped (already in the lane)
        ClipExpression::Curve lastPoint;   // The last point recorded (to hold its value until the next)
    };
    std::map<juce::String, RecordingLane> recordingLanes;
    void addRecordedPointsToLane(const juce::String& controller, RecordingLane& lane);
    void addRecordedControllerValue(const juce::String& controller, double time, float value);
    double timeInNote(double time, double noteOnTime);
    double hasJustStoppedRecordingFlag = false;
    double preRecordingBeatsThreshold = 0.20;  // When starting to record, if notes are played up to this amount before the recording start position, quantize them to the recording start position
    void addRecordedNotesToSequence();
    void addRecordedNote(RecordingNote& pending, double noteOffTime);
    double recordingStoppedAt = -1.0;  // Clip beats; -1 while recording or once used (engine lock)
    bool hasJustStoppedRecording();
    
    std::vector<juce::ValueTree> midiSequenceAndClipLengthUndoStack;
    int allowedUndoLevels = 5;
    void saveToUndoStack();
    bool shouldUndo = false;
    
    juce::BigInteger notesCurrentlyPlayed = 0;
    bool sustainPedalBeingPressed = false;
    std::function<GlobalSettingsStruct()> getGlobalSettings;
    std::function<TrackSettingsStruct()> getTrackSettings;
    std::function<MusicalContext*()> getMusicalContext;
    
    void clearAllCues();
    void stopClipNowAndClearAllCues();

    // Pre-processing of MIDI sequence
    double findNearestQuantizedBeatPosition(double beatPosition, double quantizationStep);
    void preProcessSequence(juce::MidiMessageSequence& sequence);
    void updateMatchedNoteOnOffPairs(juce::MidiMessageSequence& sequence);
    void removeUnmatchedNotesFromSequence(juce::MidiMessageSequence& sequence);
    void removeOverlappingNotesOfSameNumber(juce::MidiMessageSequence& sequence);
    void makeSureSequenceResetsPitchBend(juce::MidiMessageSequence& sequence);
    int getIndexOfMatchingKeyUpInSequence(juce::MidiMessageSequence& sequence, int index);
    
    // Trigger re-creation of sequences and do other async tasks
    void timerCallback() override;
    
    // Real-time thread state sharing stuff
    void recreateSequenceAndAddToFifo();
    Fifo<ClipSequence::Ptr, 20> clipSequenceObjectsFifo;
    ReleasePool<ClipSequence> clipSequenceObjectsReleasePool; // ReleasePool<ClipSequence::Ptr> ?
    ClipSequence::Ptr clipSequenceForRTThread = new ClipSequence();
    bool sequenceNeedsUpdate = true;
    
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Clip)
};

struct ClipList: public drow::ValueTreeObjectList<Clip>
{
    ClipList (const juce::ValueTree& v,
              std::function<juce::Range<double>()> playheadParentSliceGetter,
              std::function<GlobalSettingsStruct()> globalSettingsGetter,
              std::function<TrackSettingsStruct()> trackSettingsGetter,
              std::function<MusicalContext*()> musicalContextGetter)
    : drow::ValueTreeObjectList<Clip> (v)
    {
        getPlayheadParentSlice = playheadParentSliceGetter;
        getGlobalSettings = globalSettingsGetter;
        getTrackSettings = trackSettingsGetter;
        getMusicalContext = musicalContextGetter;
        rebuildObjects();
    }

    ~ClipList()
    {
        freeObjects();
    }

    bool isSuitableType (const juce::ValueTree& v) const override
    {
        return v.hasType (ShepherdIDs::CLIP);
    }

    Clip* createNewObject (const juce::ValueTree& v) override
    {
        return new Clip (v,
                         getPlayheadParentSlice,
                         getGlobalSettings,
                         getTrackSettings,
                         getMusicalContext);
    }

    void deleteObject (Clip* c) override
    {
        c->stopAsyncTimer();
        delete c;
    }

    void newObjectAdded (Clip*) override    {}
    void objectRemoved (Clip*) override     {}
    void objectOrderChanged() override      {}
    
    Clip* getObjectWithUUID(const juce::String& uuid) {
        for (auto* object: objects){
            if (object->getUUID() == uuid){
                return object;
            }
        }
        return nullptr;
    }
    
    std::function<juce::Range<double>()> getPlayheadParentSlice;
    std::function<GlobalSettingsStruct()> getGlobalSettings;
    std::function<TrackSettingsStruct()> getTrackSettings;
    std::function<MusicalContext*()> getMusicalContext;
};

