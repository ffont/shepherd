/*
  ==============================================================================

    Clip.cpp
    Created: 9 May 2021 9:50:14am
    Author:  Frederic Font Corbera

  ==============================================================================
*/

#include "Clip.h"
#include "AudioClip.h"
#include "Polymeter.h"


Clip::Clip(const juce::ValueTree& _state,
           std::function<juce::Range<double>()> playheadParentSliceGetter,
           std::function<GlobalSettingsStruct()> globalSettingsGetter,
           std::function<TrackSettingsStruct()> trackSettingsGetter,
           std::function<MusicalContext*()> musicalContextGetter)
: state(_state)
{
    getGlobalSettings = globalSettingsGetter;
    getTrackSettings = trackSettingsGetter;
    getMusicalContext = musicalContextGetter;
    
    bindState();
    
    playhead = std::make_unique<Playhead>(state, playheadParentSliceGetter, [this]{ return getLocalSliceLength(); });
    
    startTimer(50); // Check if sequence should be updated and do it!
}

void Clip::loadStateFromOtherClipState(const juce::ValueTree& otherClipState, bool replaceSequenceEventUUIDs)
{
    if (otherClipState.hasType(ShepherdIDs::CLIP)){
        currentQuantizationStep = otherClipState.getProperty(ShepherdIDs::currentQuantizationStep);
        if (replaceSequenceEventUUIDs == true){
            // Note that otherClipState should be a copy of the other clip's state so modifying it here won't modify the original
            for (auto child: otherClipState){
                ShepherdHelpers::updateUuidProperty(child);
            }
        }
        bpmMultiplier = otherClipState.getProperty(ShepherdIDs::bpmMultiplier, ShepherdDefaults::bpmMultiplier);
        wrapEventsAcrossClipLoop = otherClipState.getProperty(ShepherdIDs::wrapEventsAcrossClipLoop, ShepherdDefaults::wrapEventsAcrossClipLoop);
        replaceSequence(otherClipState, otherClipState.getProperty(ShepherdIDs::clipLengthInBeats));
        // The step sequencer's settings, polymeter and the rows' lengths
        for (const auto& id : {ShepherdIDs::editorView, ShepherdIDs::stepRows, ShepherdIDs::stepBaseNote, ShepherdIDs::stepSize, ShepherdIDs::stepDrumNames,
                               ShepherdIDs::stepRowNames, ShepherdIDs::stepPluginNames,
                               ShepherdIDs::polymeter, ShepherdIDs::maxClipLengthInBeats}){
            if (otherClipState.hasProperty(id)){
                state.setProperty(id, otherClipState.getProperty(id), nullptr);
            } else {
                state.removeProperty(id, nullptr);
            }
        }
        for (int i=state.getNumChildren() - 1; i>=0; i--){
            if (state.getChild(i).hasType(ShepherdIDs::STEP_ROW_LENGTH)){
                state.removeChild(i, nullptr);
            }
        }
        for (const auto& child: otherClipState){
            if (child.hasType(ShepherdIDs::STEP_ROW_LENGTH)){
                auto copy = child.createCopy();
                ShepherdHelpers::updateUuidProperty(copy);
                state.addChild(copy, -1, nullptr);
            }
        }
        // The audio of audio clips (and frozen clips stay frozen; the audio files are never deleted, so clips can share them)
        for (int i=state.getNumProperties() - 1; i>=0; i--){
            const auto id = state.getPropertyName(i);
            if (AudioClipIDs::isAudioProperty(id) && !otherClipState.hasProperty(id)){
                state.removeProperty(id, nullptr);
            }
        }
        for (int i=0; i<otherClipState.getNumProperties(); i++){
            const auto id = otherClipState.getPropertyName(i);
            if (AudioClipIDs::isAudioProperty(id)){
                state.setProperty(id, otherClipState.getProperty(id), nullptr);
            }
        }
        // Frozen clips stay frozen (the frozen audio files are never deleted, so clips can share them)
        const auto frozenAudioFile = otherClipState.getProperty(ShepherdIDs::frozenAudioFile).toString();
        if (frozenAudioFile.isNotEmpty()){
            state.setProperty(ShepherdIDs::frozenAudioFile, frozenAudioFile, nullptr);
            if (otherClipState.hasProperty(ShepherdIDs::frozenBpm)){
                state.setProperty(ShepherdIDs::frozenBpm, otherClipState.getProperty(ShepherdIDs::frozenBpm), nullptr);
            } else {
                state.removeProperty(ShepherdIDs::frozenBpm, nullptr);
            }
        } else {
            state.removeProperty(ShepherdIDs::frozenAudioFile, nullptr);
            state.removeProperty(ShepherdIDs::frozenBpm, nullptr);
        }
        updateStateMemberVersions();
    }
}

void Clip::pasteFromClipState(const juce::ValueTree& copiedClipState, bool keepFrozen)
{
    // NOTE: this should NOT be called from RT thread
    if (!copiedClipState.hasType(ShepherdIDs::CLIP)){
        return;
    }
    saveToUndoStack();
    auto copy = copiedClipState.createCopy();  // New UUIDs for its events
    if (!keepFrozen){
        copy.removeProperty(ShepherdIDs::frozenAudioFile, nullptr);
        copy.removeProperty(ShepherdIDs::frozenBpm, nullptr);
    }
    loadStateFromOtherClipState(copy, true);
}

void Clip::bindState()
{
    uuid.referTo(state, ShepherdIDs::uuid, nullptr, ShepherdDefaults::emptyString);
    name.referTo(state, ShepherdIDs::name, nullptr, ShepherdDefaults::emptyString);
    clipLengthInBeats.referTo(state, ShepherdIDs::clipLengthInBeats, nullptr, ShepherdDefaults::clipLengthInBeats);
    bpmMultiplier.referTo(state, ShepherdIDs::bpmMultiplier, nullptr, ShepherdDefaults::bpmMultiplier);
    wrapEventsAcrossClipLoop.referTo(state, ShepherdIDs::wrapEventsAcrossClipLoop, nullptr, ShepherdDefaults::wrapEventsAcrossClipLoop);
    updatePolymeterLengths();
    
    // For variables that have a "state" version and a non-cached version, also assign the non-cached one so it is loaded from state
    stateCurrentQuantizationStep.referTo(state, ShepherdIDs::currentQuantizationStep, nullptr, state.getProperty(ShepherdIDs::currentQuantizationStep));
    currentQuantizationStep = stateCurrentQuantizationStep;
    stateWillStartRecordingAt.referTo(state, ShepherdIDs::willStartRecordingAt, nullptr, ShepherdDefaults::willStartRecordingAt);
    willStartRecordingAt = stateWillStartRecordingAt;
    stateWillStopRecordingAt.referTo(state, ShepherdIDs::willStopRecordingAt, nullptr, ShepherdDefaults::willStopRecordingAt);
    willStopRecordingAt = stateWillStopRecordingAt;
    stateRecording.referTo(state, ShepherdIDs::recording, nullptr, ShepherdDefaults::recording);
    recording = stateRecording;
    
    state.addListener(this);
}

void Clip::updateStateMemberVersions()
{
    // Updates all the stateX versions of the members so that their status gets reflected in the state
    if (stateRecording != recording){
        stateRecording = recording;
    }
    if (stateWillStartRecordingAt != willStartRecordingAt){
        stateWillStartRecordingAt = willStartRecordingAt;
    }
    if (stateWillStopRecordingAt != willStopRecordingAt){
        stateWillStopRecordingAt = willStopRecordingAt;
    }
    if (stateCurrentQuantizationStep != currentQuantizationStep){
        stateCurrentQuantizationStep = currentQuantizationStep;
    }
}

void Clip::timerCallback(){
    const juce::ScopedLock engineLock (ShepherdHelpers::getEngineLock());
        
    // Add pending recorded notes to the sequence
    addRecordedNotesToSequence();

    // A clip without a length that stopped recording: its length goes up to where it stopped (whole beats). The clip
    // may have stopped too, with the transport or its own stop: then processSlice can't set it (its playhead is back
    // at the start, or no longer runs)
    if (recordingStoppedAt >= 0.0 && ! isRecording()){
        if (! hasZeroLength()){
            recordingStoppedAt = -1.0;
        } else if (hasSequenceEvents() || hasAudio.load()){
            // (A stop cued at a bar is seen at the end of the audio block that reached it, a bit after it)
            setClipLength(juce::jmax(1.0, std::ceil(recordingStoppedAt - 0.05)));
            recordingStoppedAt = -1.0;
        }
    }
    
    // Update clip length if requested from the processSlice method (in the RT thread)
    if (shouldUpdateClipLenthInTimerTo > -1.0){
        if (hasZeroLength() && (hasSequenceEvents() || hasAudio.load())){
            setClipLength(shouldUpdateClipLenthInTimerTo);
        }
        shouldUpdateClipLenthInTimerTo = -1.0;
    }
    
    // A clip that got the fixed length to record in it: empty again if recording ended with nothing recorded
    if (lengthPresetForRecording && ! isRecording() && ! isCuedToStartRecording()){
        emptyIfNothingRecorded();
    }
    
    // Recreate the MIDI sequence object and add it to the fifo if it has changed
    if (sequenceNeedsUpdate){
        recreateSequenceAndAddToFifo();
        sequenceNeedsUpdate = false;
    }
    
    // Update stateX member values if these have changed
    updateStateMemberVersions();
    playhead->updateStateMemberVersions();
}

void Clip::playNow()
{
    playhead->playNow();
}

void Clip::playNow(double sliceOffset)
{
    playhead->playNow(sliceOffset);
}

void Clip::playAt(double positionInGlobalPlayhead)
{
    playhead->playAt(positionInGlobalPlayhead);
}

void Clip::playFrom(double positionInClip, double positionInGlobalPlayhead)
{
    if (isRecording()){
        stopRecordingNow();
    }
    clearStopCue();
    startPositionInClip = juce::jlimit(0.0, juce::jmax(0.0, getLengthInBeats()), positionInClip);
    playhead->playAt(positionInGlobalPlayhead);
}

void Clip::stopNow()
{
    if (isRecording()){
        stopRecordingNow();
    }
    playhead->stopNow();
    resetPlayheadPosition();
}

void Clip::stopAt(double positionInGlobalPlayhead)
{
    playhead->stopAt(positionInGlobalPlayhead);
}

void Clip::togglePlayStop()
{
    
    double positionInGlobalPlayhead = getMusicalContext()->getNextQuantizedBarPosition();
    
    if (isPlaying()){
        if (!isCuedToStop()){
            // If clip is playing and not cued to stop, add cue
            stopAt(positionInGlobalPlayhead);
        } else {
            // If already cued to stop, clear the cue so it will continue playing
            clearStopCue();
        }
    } else {
        if (playhead->isCuedToPlay()){
            // If clip is not playing but it is already cued to start, cancel the cue
            playhead->clearPlayCue();
            
            // And if it is also cued to start recording, clear that cue as well
            if (isCuedToStartRecording()){
                clearStartRecordingCue();
            }
        } else {
            if (!hasZeroLength()){
                // If not already cued and clip is not empty, cue to play
                playAt(positionInGlobalPlayhead);
            } else {
                // If clip has no notes, don't cue to play
            }
        }
    }
}

void Clip::clearPlayCue()
{
    playhead->clearPlayCue();
}

void Clip::clearStopCue()
{
    playhead->clearStopCue();
}

void Clip::startRecordingNow()
{
    recording = true;  // Before clearing the cue: never neither (see timerCallback)
    recordingStoppedAt = -1.0;
    clearStartRecordingCue();
    hasJustStoppedRecordingFlag = false;
    willStopRecordingAt = -1.0;
}

void Clip::stopRecordingNow()
{
    // Where it stopped (before the playhead goes back to the start, if the clip stops too): the end of the notes
    // still held, and the length of a clip that had none (see timerCallback)
    recordingStoppedAt = playhead->getCurrentSlice().getEnd();
    clearStopRecordingCue();
    recording = false;
    hasJustStoppedRecordingFlag = true;
    willStopRecordingAt = -1.0;
}

void Clip::startRecordingAt(double positionInClipPlayhead)
{
    willStartRecordingAt = positionInClipPlayhead;
}

void Clip::stopRecordingAt(double positionInClipPlayhead)
{
    willStopRecordingAt = positionInClipPlayhead;
}

void Clip::toggleRecord()
{
    double nextBeatPosition;
    if (!isPlaying()){
        // The clip will start playing (at the next bar) and recording at its start (its playhead may still be where it
        // was when it last stopped)
        nextBeatPosition = 0.0;
    } else if (playhead->getCurrentSlice().getStart() == 0.0){
        nextBeatPosition = 0.0;  // Edge case in which the clip playhead has not yet started and it is exactly 0.0 (happens when arming clip to record with global playhead stopped, or when arming clip to record while clip is stopped (and will start playing at the same time as recording))
    } else {
        if (getLengthInBeats() > 0.0){
            // If clip has length, it could loop, therefore make sure that next beat position will also "loop"
            nextBeatPosition = std::fmod(std::floor(playhead->getCurrentSlice().getStart()) + 1, getLengthInBeats());
        } else {
            // If clip has no length, no need to account for potential "loop" of nextBeatPosition
            nextBeatPosition = std::floor(playhead->getCurrentSlice().getStart()) + 1;
        }
    }
    if (isRecording()){
        stopRecordingNow();
        //stopRecordingAt(nextBeatPosition);  // Record until next integer beat
    } else {
        // Save current sequence state to undo stack so it can be recovered later
        saveToUndoStack();
        
        // If clip is empty and fixed length is set in main componenet, pre-set the length of the clip
        if (hasZeroLength() && getGlobalSettings().fixedLengthRecordingBars > 0){
            setClipLengthToGlobalFixedLength();
            lengthPresetForRecording = true;
        }
        
        if (isCuedToStartRecording()){
            // If clip is already cued to start recording but it has not started, cancel the cue
            clearStartRecordingCue();
            if (isCuedToPlay()){
                clearPlayCue();
            }
            emptyIfNothingRecorded();
        } else {
            // Otherwise, cue the clip to start recording
            startRecordingAt(nextBeatPosition);  // Start recording at next beat integer
            if (!isPlaying()){
                double positionInGlobalPlayhead = getMusicalContext()->getNextQuantizedBarPosition();
                playAt(positionInGlobalPlayhead);
            }
        }
    }
}

void Clip::clearStartRecordingCue()
{
    willStartRecordingAt = -1.0;
}

void Clip::clearStopRecordingCue()
{
    willStopRecordingAt = -1.0;
}

bool Clip::isPlaying()
{
    return playhead->isPlaying();
}

bool Clip::isCuedToPlay()
{
    return playhead->isCuedToPlay();
}

bool Clip::isCuedToStop()
{
    return playhead->isCuedToStop();
}

bool Clip::isRecording()
{
    return recording;
}

bool Clip::isCuedToStartRecording()
{
    return willStartRecordingAt >= 0.0;
}

bool Clip::isCuedToStopRecording()
{
    return willStopRecordingAt >= 0.0;
}

bool Clip::hasActiveStartCues()
{
    return isCuedToPlay() || isCuedToStartRecording();
}

bool Clip::hasActiveStopCues()
{
    return isCuedToStop() || isCuedToStopRecording();
}

bool Clip::hasActiveCues()
{
    return hasActiveStartCues() || hasActiveStopCues();
}

bool Clip::hasZeroLength()
{
    return clipLengthInBeats == 0.0;
}

int Clip::getNumSequenceEvents()
{
    return numSequenceEvents;
}

bool Clip::hasSequenceEvents()
{
    return numSequenceEvents > 0;
}

bool Clip::hasJustStoppedRecording()
{
    // This funciton will return true the first time it is called after recording has been stopped
    // Starting recording resets the flag (even if this function was never called)
    if (hasJustStoppedRecordingFlag){
        hasJustStoppedRecordingFlag = false;
        return true;
    } else {
        return false;
    }
}

void Clip::clearAllCues()
{
    clearPlayCue();
    clearStopCue();
    clearStartRecordingCue();
    clearStopRecordingCue();
}

void Clip::stopClipNowAndClearAllCues()
{
    clearAllCues();
    stopNow();
}

void Clip::setClipLength(double newLength)
{
    // NOTE: this should NOT be called from RT thread
        
    // Stop existing queues to avoid issues with cues becoming invalid (noe sure if this is needed?)
    /*if (hasActiveStopCues()){
        clearStopCue();
        clearStopRecordingCue();
    }*/
        
    clipLengthInBeats = newLength;
    
    if (newLength == 0.0){
        stopClipNowAndClearAllCues();
    }
}

void Clip::setBpmMultiplier(double newBpmMultiplier){
    bpmMultiplier = newBpmMultiplier;
}

void Clip::emptyIfNothingRecorded()
{
    // Message thread. Not while a note being recorded is still held (it is added when released)
    if (! lengthPresetForRecording || ! recordedNoteOnMessagesPendingToAdd.empty()){
        return;
    }
    lengthPresetForRecording = false;
    if (! hasSequenceEvents() && ! hasAudio.load()){
        setClipLength(0.0);  // Stops it and clears its cues
    }
}

void Clip::setClipLengthToGlobalFixedLength()
{
    double newLength = (double)getGlobalSettings().fixedLengthRecordingBars * (double)getMusicalContext()->getMeter();
    setClipLength(newLength);
}


void Clip::clearClipSequence()
{
    // Removes all sequence events from VT
    for (int i=state.getNumChildren() - 1; i>=0; i--){
        auto child = state.getChild(i);
        if (child.hasType (ShepherdIDs::SEQUENCE_EVENT)){
            state.removeChild(i, nullptr);
        }
    }
    
    // Send note off messages for notes being played
    shouldSendRemainingNotesOff = true;
}

void Clip::clearClip()
{
    // NOTE: this should NOT be called from RT thread
    clearClipSequence();
    // And its audio (audio tracks)
    for (int i=state.getNumProperties() - 1; i>=0; i--){
        if (AudioClipIDs::isAudioProperty(state.getPropertyName(i))){
            state.removeProperty(state.getPropertyName(i), nullptr);
        }
    }
    // An empty clip is no longer frozen
    state.removeProperty(ShepherdIDs::frozenAudioFile, nullptr);
    state.removeProperty(ShepherdIDs::frozenBpm, nullptr);
    
    // Also sets new length to 0.0 (and this will strigger stopping the clip and clearing queues)
    setClipLength(0.0);
}

void Clip::doubleSequence()
{
    // NOTE: this should NOT be called from RT thread
    
    // Makes the midi sequence twice as long and duplicates existing events in the second repetition of it
    saveToUndoStack();
    
    // Iterate over all sequence events and re-add them at the end with doubled length
    int numChildrenBeforeDoubling = state.getNumChildren();
    for (int i=0; i<numChildrenBeforeDoubling; i++){
        auto child = state.getChild(i);
        if (child.hasType (ShepherdIDs::SEQUENCE_EVENT) && (int)child.getProperty(ShepherdIDs::type) == SequenceEventType::automation){
            // Lanes: their points (in the clip's length) repeated in the second half
            auto curve = ClipExpression::parse(child.getProperty(ShepherdIDs::points).toString());
            curve.erase(std::remove_if(curve.begin(), curve.end(), [this](const ClipExpression::Point& p){ return p.time >= clipLengthInBeats; }), curve.end());
            const auto size = curve.size();
            for (size_t p=0; p<size; p++){
                curve.push_back({curve[p].time + clipLengthInBeats, curve[p].value});
            }
            child.setProperty(ShepherdIDs::points, ClipExpression::toString(curve), nullptr);
        } else if (child.hasType (ShepherdIDs::SEQUENCE_EVENT)){
            auto childAtDoubleTime = child.createCopy();
            ShepherdHelpers::updateUuidProperty(childAtDoubleTime);  // A new event (its own uuid)
            childAtDoubleTime.setProperty(ShepherdIDs::timestamp, (double)child.getProperty(ShepherdIDs::timestamp) + clipLengthInBeats, nullptr);
            state.addChild(childAtDoubleTime, -1, nullptr);
        }
    }
    setClipLength(clipLengthInBeats * 2);
}


void Clip::saveToUndoStack()
{
    // NOTE: this should NOT be called from RT thread
    
    // Add copy of clip state to the undo stack
    // If more than X elements are added to the stack, remove the older ones
    updateStateMemberVersions(); // Make sure state member versions are updated before adding to stack as ShepherdIDs::clipLengthInBeats will be needed when undoing
    midiSequenceAndClipLengthUndoStack.push_back(state.createCopy());
    if (midiSequenceAndClipLengthUndoStack.size() > allowedUndoLevels){
        midiSequenceAndClipLengthUndoStack.erase(midiSequenceAndClipLengthUndoStack.begin());
    }
}

void Clip::undo()
{
    // NOTE: this should NOT be called from RT thread
    
    // Check if there are any contents available in the undo stack
    // If there are, replace the relevant parts of the current state with the relevant parts of the saved state
    if (midiSequenceAndClipLengthUndoStack.size() > 0){
        auto newState = midiSequenceAndClipLengthUndoStack.back().createCopy();
        replaceSequence(newState, newState.getProperty(ShepherdIDs::clipLengthInBeats));
        midiSequenceAndClipLengthUndoStack.pop_back();
    }
}

void Clip::takePlaybackFrom(Clip& other)
{
    // The sequence that the audio thread renders must be the new one from the next slice
    updateStateMemberVersions();
    recreateSequenceAndAddToFifo();
    sequenceNeedsUpdate = false;
    playhead->takePlaybackFrom(*other.playhead);
    notesCurrentlyPlayed = other.notesCurrentlyPlayed;
    sustainPedalBeingPressed = other.sustainPedalBeingPressed;
    shouldSendRemainingNotesOff = false;
    other.notesCurrentlyPlayed = 0;
    other.sustainPedalBeingPressed = false;
    other.shouldSendRemainingNotesOff = false;
    playhead->updateStateMemberVersions();
    other.playhead->updateStateMemberVersions();
}

void Clip::quantizeSequence(double quantizationStep)
{
    jassert(quantizationStep >= 0.0);
    currentQuantizationStep = quantizationStep;
}

void Clip::replaceSequence(juce::ValueTree newSequence, double newLength)
{
    // NOTE: this should NOT be called from RT thread
    
    // First remove all sequence events
    for (int i=0; i<state.getNumChildren(); i++){
        auto child = state.getChild(i);
        if (child.hasType (ShepherdIDs::SEQUENCE_EVENT)){
            state.removeChild(i, nullptr);
            i = i-1;
        }
    }
    
    shouldSendRemainingNotesOff = true;
    
    // Now add the new sequence events to the clip
    int count = 0;
    for (int i=0; i<newSequence.getNumChildren(); i++){
        auto child = newSequence.getChild(i);
        if (child.hasType (ShepherdIDs::SEQUENCE_EVENT)){
            auto childToAdd = child.createCopy();
            state.addChild(childToAdd, -1, nullptr);
            count += 1;
        }
    }
    numSequenceEvents = count;
    
    // Finally replace length
    setClipLength(newLength);
}

double Clip::getPlayheadPosition()
{
    return playhead->getCurrentSlice().getEnd();
}

void Clip::resetPlayheadPosition()
{
    playhead->resetSlice();
}

double Clip::getLengthInBeats()
{
    return playLengthInBeats.load();
}

double Clip::getDefaultLengthInBeats()
{
    return clipLengthInBeats;
}

bool Clip::isPolymeter()
{
    return Polymeter::isOn(state);
}

void Clip::setStepRowLength(int midiNote, int steps)
{
    auto node = Polymeter::rowLengthNode(state, midiNote);
    if (steps <= 0){
        if (node.isValid()){
            state.removeChild(node, nullptr);
        }
    } else if (node.isValid()){
        node.setProperty(ShepherdIDs::steps, steps, nullptr);
    } else {
        juce::ValueTree row (ShepherdIDs::STEP_ROW_LENGTH);
        ShepherdHelpers::updateUuidProperty(row);  // Named by its uuid in the state updates
        row.setProperty(ShepherdIDs::note, midiNote, nullptr);
        row.setProperty(ShepherdIDs::steps, steps, nullptr);
        state.addChild(row, -1, nullptr);
    }
}

void Clip::updatePolymeterLengths()
{
    // Computed (not undo steps of their own: see Sequencer's isVolatileProperty)
    if (Polymeter::isOn(state) && Polymeter::maxLength(state) <= 0.0){
        // The max length is always on: 64 bars by default (setting it calls this again)
        const int beatsPerBar = getMusicalContext && getMusicalContext() != nullptr ? getMusicalContext()->getMeter() : ShepherdDefaults::meter;
        state.setProperty(ShepherdIDs::maxClipLengthInBeats, (double)(ShepherdDefaults::polymeterMaxLengthBars * beatsPerBar), nullptr);
        return;
    }
    if (Polymeter::isOn(state)){
        state.setProperty(ShepherdIDs::cycleLengthInBeats, Polymeter::cycleLength(state), nullptr);
        state.setProperty(ShepherdIDs::polymeterLengthInBeats, Polymeter::playLength(state), nullptr);
    } else {
        state.removeProperty(ShepherdIDs::cycleLengthInBeats, nullptr);
        state.removeProperty(ShepherdIDs::polymeterLengthInBeats, nullptr);
    }
    playLengthInBeats = Polymeter::playLength(state);
}

bool Clip::getLastSliceInClip (juce::Range<double>& slice, double& length)
{
    if (! lastSliceInClipValid || clipSequenceForRTThread == nullptr || clipSequenceForRTThread->lengthInBeats <= 0.0)
        return false;
    slice = lastSliceInClip;
    length = clipSequenceForRTThread->lengthInBeats;
    return true;
}

void Clip::renderRemainingNoteOffsIntoMidiBuffer(juce::MidiBuffer* bufferToFill, int samplePosition)
{
    if (samplePosition < 0){
        samplePosition = getGlobalSettings().samplesPerSlice - 1;
    }
    // Add midi messages to the buffer to stop all currently playing midi notes
    // Also send sustain pedal off message if sustain was on
    // Add all the messages at the very end of the buffer to make sure they go after any potential note on message sent in this buffer
    int midiOutputChannel = getTrackSettings().midiOutChannel;
    if (midiOutputChannel > -1){
        for (int i=0; i<128; i++){
            bool noteIsActive = notesCurrentlyPlayed[i] == true;
            if (noteIsActive){
                juce::MidiMessage msg = juce::MidiMessage::noteOff(midiOutputChannel, i, 0.0f);
                if (bufferToFill != nullptr) bufferToFill->addEvent(msg, samplePosition);
                notesCurrentlyPlayed.setBit(i, false);
            }
        }
        
        if (sustainPedalBeingPressed){
            juce::MidiMessage msg = juce::MidiMessage::controllerEvent(midiOutputChannel, MIDI_SUSTAIN_PEDAL_CC, 0);  // Sustain pedal down!
            if (bufferToFill != nullptr) bufferToFill->addEvent(msg, samplePosition);
            sustainPedalBeingPressed = false;
        }
    }
}

double Clip::getLocalSliceLength () {
    return (double)getGlobalSettings().samplesPerSlice / (60.0 * getGlobalSettings().sampleRate / getClipBpm());
}

double Clip::getClipBpm() {
    return getMusicalContext()->getBpm() * bpmMultiplier.get();
}

/** Pulls pending ClipSequence from the fifo and assigns to pointer
 */
void Clip::prepareSlice()
{
    // Pull MIDI sequence from the FIFO
    ClipSequence::Ptr t;
    while( clipSequenceObjectsFifo.pull(t) ) { ; }
    if( t != nullptr )
        clipSequenceForRTThread = t;
}

/** Process the current slice of the global playhead to tigger notes that this clip should be playing (if any) and/or record incoming notes to the clip recording sequence (if any).
    @param incommingBuffer                  MIDI buffer with the incoming MIDI notes for that slice
    @param bufferToFill                         MIDI buffer to be filled with notes triggered by this clip
    @param lastMidiNoteOnMessages   list of recent MIDI note on messages triggered during and before this slice
 
 This method should be called for each processed slice of the global playhead, regardless of whether the actual clip is being played or not. The implementation of this method is
 structured as follows:
 
 1) Check if all currently played notes should be stopped and do it if necessary. Also obtain the sequence that will need to be played back as a juce::MidiMessageSequence& object
 
 2) Make some checks about cue times and store them in variables that will be useful later for making comparissons.
 
 3) Trigger clip start if clip should start playing in this slice.
 
 4) If clip is playing (or was just triggered to start playing), trigger any notes of the clip's MIDI sequence that should be triggerd in this slice. This step takes into consideration clip's
 start and stop cue times to make sure no notes are added to "bufferToFill" which should not be added.
 
 5) If clip is playing, make some checks about start/stop recording cue times and store them in variables that will be useful later for making comparissons.
 
 6) If clip is playing, trigger clip "start recording" if it should start recording in this slice. When doing that, automatically add to "recordedMidiMessages" the MIDI notes that were played
 in the last 1/4 beat (which are in "lastMidiNoteOnMessages") as these were most probably intended to be recorded in the clip.
 
 7) If clip is playing and recording (or was just triggered to start recording), add any incoming note to the clip's MIDI sequence that should be recorded during this slice. This step takes
 into consideration clip's start recording and stop recording cue times to make sure no notes are added to "recordedMidiMessages" which should not be added.
 
 8) If clip is playing and recording, and is cued to stop recording in this slice, trigger stop recording.
 
 9) If clip is playing and should loop in this slice, loop clip's playhead position.
 
 10) Trigger clip stop if clip is cued to stop in this slice.
 
 11) If clip was stopped during this slice, send MIDI note off messages for all notes currently being played whose note off messages were not sent (because of the clip being stopped).
 
 12) If clip stopped recording in this slice, add the newly recorded notes to the clip's MIDI sequence, update clip length (if there was none set) and trigger clip loop if after setting the new length
 the clip's playhead has gone beyond it.
 
 
 See comments in the implementation for more details about each step.
 
*/
void Clip::processSlice(juce::MidiBuffer& incommingBuffer, juce::MidiBuffer* bufferToFill, juce::Array<juce::MidiMessage>& lastMidiNoteOnMessages)
{
    // 1) -------------------------------------------------------------------------------------------------
    
    lastSliceInClipValid = false;
    lastSliceRecordedValid = false;
    if (shouldSendRemainingNotesOff){
        renderRemainingNoteOffsIntoMidiBuffer(bufferToFill);
        shouldSendRemainingNotesOff = false;
    }
    
    if (clipSequenceForRTThread == nullptr){
        return;
    }
    juce::MidiMessageSequence& sequenceToRender = clipSequenceForRTThread->sequenceAsMidi();
    
    // A frozen clip plays its audio (in the audio engine) and sends no MIDI: the notes that it was playing when it got
    // frozen stop
    const bool frozen = frozenAudio != nullptr;
    if (frozen && (! notesCurrentlyPlayed.isZero() || sustainPedalBeingPressed)){
        renderRemainingNoteOffsIntoMidiBuffer(bufferToFill);
    }
    
    
    // 2) -------------------------------------------------------------------------------------------------
    
    juce::Range<double> parentSliceInBeats = playhead->getParentSlice();
    bool isCuedToPlayInThisSlice = playhead->isCuedToPlay() && parentSliceInBeats.contains(playhead->getPlayAtCueBeats());
    bool isCuedToStopInThisSlice = playhead->isCuedToStop() && parentSliceInBeats.contains(playhead->getStopAtCueBeats());
    double willStartPlayingAtGlobalBeats = playhead->getPlayAtCueBeats();
    double willStopPlayingAtGlobalBeats = playhead->getStopAtCueBeats();
    
    // 3) -------------------------------------------------------------------------------------------------
    
    if (isCuedToPlayInThisSlice){
        // When calling playNow we set the playhead position so that clip start is not quantized to the start time of the
        // current slice but at the exact block sample corresponding to the start time cue. It starts at the start of the
        // clip, or where playFrom said (an already playing clip restarts there: the notes it plays stop first)
        if (playhead->isPlaying()){
            renderRemainingNoteOffsIntoMidiBuffer(bufferToFill, 0);
        }
        playhead->playNow(playhead->getPlayAtCueBeats() - parentSliceInBeats.getStart() - startPositionInClip);
        startPositionInClip = 0.0;
    }
    
    if (playhead->isPlaying()){
        
        // ----------------------------------------------------------------------------------------------------
        // Acquire current playhead's slice, check if clip will loop in this slice (useful later to do some checks)
        
        playhead->captureSlice();
        const auto sliceInBeats = playhead->getCurrentSlice();
        lastSliceInClip = sliceInBeats;
        lastSliceInClipValid = true;
        
        bool loopingInThisSlice = false;
        if (clipSequenceForRTThread->lengthInBeats > 0.0 && sliceInBeats.contains(clipSequenceForRTThread->lengthInBeats)){
            loopingInThisSlice = true;
        }
        
        // 4) -------------------------------------------------------------------------------------------------
        // If the clip is playing, check if any notes should be added to the current slice
        // Note that if the clip starts in the middle of this slice, playhead->isPlaying() will already be
        // true because start playing cue has already been updated. In this case, we take care of not triggering
        // notes that should happen before the start time cue. Similarly, if the clip is cued to stop in this slice,
        // playhead->isPlaying() will also be true but we make sure that we don't add notes that would happen after
        // stop time cue. Note that some things like note quantization (if any), clip length adjustment, matched note
        // on/offs, etc., are already rendered in the sequence.
        for (int i=0; i < (frozen ? 0 : sequenceToRender.getNumEvents()); i++){
            juce::MidiMessage& msg = sequenceToRender.getEventPointer(i)->message;
            SequenceEventAnnotations* eventAnnotations = clipSequenceForRTThread->annotations[i];  // Note this could be nullptr

            auto renderEventAt = [&](double eventPositionInBeats)
            {
                if (sliceInBeats.contains(eventPositionInBeats))
                {
                    double eventPositionInSliceInBeats = eventPositionInBeats - sliceInBeats.getStart();                
                    double eventPositionInGlobalPlayheadInBeats = eventPositionInSliceInBeats + playhead->getParentSlice().getStart();
                    if (isCuedToStopInThisSlice && eventPositionInGlobalPlayheadInBeats >= willStopPlayingAtGlobalBeats){
                        // Case in which the current event of the sequence falls inside the current slice but the clip is
                        // cued to stop at some point in the middle of the slice and the current event happens after that
                    } else if (isCuedToPlayInThisSlice && eventPositionInGlobalPlayheadInBeats < willStartPlayingAtGlobalBeats) {
                        // Case in which the current event of the sequence falls inside the current slice but the clip is only
                        // cued to start at some point in the middle of the slice and the current event happens before that
                    } else {
                        // Normal case in which notes should be triggered
                    
                        // Check if note should be triggered depending on the chance parameter
                        // Compute chance values for events of type "note on" when the chance property is lower than 1.0,
                        // otherwise there is no need to compute the chance as notes will allways be played
                        // Because note on and note off pairs will refer to the same SequenceEventAnnotations*
                        // object, when the chance is compute for the note on is the same chance value for the
                        // corresponding note off
                        if (eventAnnotations != nullptr && msg.isNoteOn() && eventAnnotations->chance < 1.0){
                            eventAnnotations->lastComputedChance = juce::Random::getSystemRandom().nextFloat();
                        }
                        // If the last computed chance is above the event chance, then skip this message
                        // as it should not be rendered in the buffer
                        // NOTE that events for which "chance" does not make sense, will have set eventAnnotations->chance to
                        // 1.0 and eventAnnotations->lastComputedChance to 0.0 by default
                        if (eventAnnotations != nullptr && eventAnnotations->lastComputedChance > eventAnnotations->chance) {
                            return;
                        }

                        // Calculate note position for the MIDI buffer (in samples)
                        int eventPositionInSliceInSamples = eventPositionInSliceInBeats * (int)std::round(60.0 * getGlobalSettings().sampleRate / getClipBpm());
                        jassert(juce::isPositiveAndBelow(eventPositionInSliceInSamples, getGlobalSettings().samplesPerSlice));
                    
                        // Re-write MIDI channel to use track's configured device, and add note to the buffer
                        int midiOutputChannel = getTrackSettings().midiOutChannel;
                        if (midiOutputChannel > -1){
                            msg.setChannel(midiOutputChannel);
                            if (bufferToFill != nullptr) bufferToFill->addEvent(msg, eventPositionInSliceInSamples);
                        }
                    
                        // If the message is of type controller, also update the internal stored state of the controller
                        if (msg.isController()){
                            auto device = getTrackSettings().outputHwDevice;
                            if (device != nullptr){
                                device->setMidiCCParameterValue(msg.getControllerNumber(), msg.getControllerValue());
                            }
                        }
                    
                        // Keep track of notes currently played so later we can send note offs if needed (also store sustain pedal state)
                        if      (msg.isNoteOn())  notesCurrentlyPlayed.setBit(msg.getNoteNumber(), true);
                        else if (msg.isNoteOff()) notesCurrentlyPlayed.setBit(msg.getNoteNumber(), false);
                        if      (msg.isController() && msg.getControllerName(MIDI_SUSTAIN_PEDAL_CC) && msg.getControllerValue() > 0)  sustainPedalBeingPressed = true;
                        else if (msg.isController() && msg.getControllerName(MIDI_SUSTAIN_PEDAL_CC) && msg.getControllerValue() == 0) sustainPedalBeingPressed = false;
                    }
                }
            };

            const double loopLength = eventAnnotations != nullptr ? eventAnnotations->loopLength : 0.0;
            const double clipLength = clipSequenceForRTThread->lengthInBeats;
            if (loopLength > 0.0 && clipLength > 0.0){
                // Polymeter: the event repeats every loopLength beats (x + k·loopLength) while its note starts before
                // the end of the clip (k < repeats); a note off past the end plays after the clip loops. The slice
                // is [start, end) in the clip, and [0, end - length) after the loop point if it loops in it.
                const double x = msg.getTimeStamp();
                const auto repeats = (juce::int64)std::ceil((clipLength - eventAnnotations->loopStart) / loopLength - 1.0e-9);
                auto renderIn = [&](double from, double to, double offset){
                    for (double wrap: {0.0, clipLength}){
                        for (auto k = juce::jmax((juce::int64)0, (juce::int64)std::ceil((from + wrap - x) / loopLength - 1.0e-9)); k < repeats; k++){
                            const double position = x + (double)k * loopLength - wrap;
                            if (position >= to) break;
                            if (position >= from) renderEventAt(position + offset);
                        }
                    }
                };
                renderIn(sliceInBeats.getStart(), juce::jmin(sliceInBeats.getEnd(), clipLength), 0.0);
                if (loopingInThisSlice){
                    renderIn(0.0, sliceInBeats.getEnd() - clipLength, clipLength);
                }
                continue;
            }

            double eventPositionInBeats = msg.getTimeStamp();
            if (loopingInThisSlice && eventPositionInBeats < sliceInBeats.getStart()){
                // If we're looping and the event position is before the start of the slice, make checks using looped version
                // of the event position to account for the case in which event would fall inside the looped slice
                // See example:
                // Clip notes:      [x---------------][x------ ...
                // Playhead slices: |s0  |s1  |s2  |s3  |s4  |...
                // The clip example above has only one note at the very start of it. In slice 0 (s0), the note will be correctly
                // triggered because it's starting time will be coantined in slice 0. However, the looping of the clip falls
                // in slice 3 (s3), and in that case the slice will start have a range that goes beyond the clip length time
                // (e.g. if clip has length 16.0, this could be 14.0-18.0). Therefore to correctly trigger the note at the start
                // of the clip repetition, we need to check if it is inside the slice by adding the clip length to it (checking
                // for the "looped" version).
                // Note that to make the above example easier we use slice sizes which are much bigger than what they'll really
                // be in the real app
                eventPositionInBeats += clipSequenceForRTThread->lengthInBeats;
            }

            renderEventAt(eventPositionInBeats);
        }
        
        // 5) -------------------------------------------------------------------------------------------------
        
        double willStartRecordingAtClipPlayheadBeats = willStartRecordingAt;
        double willStopRecordingAtClipPlayheadBeats = willStopRecordingAt;
        if (loopingInThisSlice){
            // If clip is looping in this slice, the sliceInBeats range can have the end value happen after the clip's
            // length and therefore "sliceInBeats.contains()" checks can fail if we are not careful and "wrap" the
            // time we're checking. See the example given in step 4, this is the same case but with recording cue times.
            if (willStartRecordingAtClipPlayheadBeats < sliceInBeats.getStart()){
                willStartRecordingAtClipPlayheadBeats += clipSequenceForRTThread->lengthInBeats;
            }
            if (willStopRecordingAtClipPlayheadBeats < sliceInBeats.getStart()){
                willStopRecordingAtClipPlayheadBeats += clipSequenceForRTThread->lengthInBeats;
            }
        }
        bool isCuedToStartRecordingInThisSlice = isCuedToStartRecording() && sliceInBeats.contains(willStartRecordingAtClipPlayheadBeats);
        bool isCuedToStopRecordingInThisSlice = isCuedToStopRecording() && sliceInBeats.contains(willStopRecordingAtClipPlayheadBeats);
                
        // 6) -------------------------------------------------------------------------------------------------
        // We should start recording if the current slice contains the willStartRecordingAt position
        // If we're starting to record, we also check if there are recent notes that were played right before the
        // start recording time and we quantize them to the start recording time as these notes were most probably
        // meant to be recorded and we don't want to skip them.
        
        if (isCuedToStartRecordingInThisSlice){
            startRecordingNow();
            
            for (auto msg: lastMidiNoteOnMessages){
                double startRecordingTimeBeatPositionInGlobalPlayhead = playhead->getParentSlice().getStart() + willStartRecordingAtClipPlayheadBeats - sliceInBeats.getStart();
                double beatsBeforeStartRecordingTimeOfCurrentMessage = startRecordingTimeBeatPositionInGlobalPlayhead - msg.getTimeStamp();
                if ((beatsBeforeStartRecordingTimeOfCurrentMessage > 0) && (beatsBeforeStartRecordingTimeOfCurrentMessage < preRecordingBeatsThreshold)){
                    // If the event time happened in the last 1/4 before the recording start position, quantize it to the start
                    // position (beat 0.0) and add it to the recorded midi sequence
                    msg.setTimeStamp(0.0);
                    recordedMidiMessages.push(msg);
                } else {
                    // If event time is equal or after the start recording time, we ignore it as it will be recorded while iterating
                    // incommingBuffer in the next step (7)
                }
            }
           
        }
    
        // 7) -------------------------------------------------------------------------------------------------
        // If clip is recording (or has started recorded during that slice), iterate over the incomming notes and add them to the record buffer.
        // If the clip only started recording in that slice, make sure we don't add notes that happen before the recording start time cue.
        // Also, if the clip should stop recording in that slice, make sure we don't add notes that happen after the recording stop time cue.
        
        if (recording){
            // The part of the slice recorded (audio tracks record their audio input there)
            lastSliceRecorded = { isCuedToStartRecordingInThisSlice ? willStartRecordingAtClipPlayheadBeats : sliceInBeats.getStart(),
                                  isCuedToStopRecordingInThisSlice ? willStopRecordingAtClipPlayheadBeats : sliceInBeats.getEnd() };
            lastSliceRecordedValid = lastSliceRecorded.getLength() > 0.0;
            for (const auto metadata : incommingBuffer)
            {
                auto msg = metadata.getMessage();
                double eventPositionInBeats = sliceInBeats.getStart() + sliceInBeats.getLength() * metadata.samplePosition / getGlobalSettings().samplesPerSlice;
                
                if (!getGlobalSettings().recordAutomationEnabled && msg.isController()){
                    // If message is of type controller but record automation is not enabled, don't record the message
                } else {
                    
                    if (isCuedToStartRecordingInThisSlice && eventPositionInBeats < willStartRecordingAtClipPlayheadBeats) {
                        // Case in which we started to record in this slice and the current event happens before the start recording time. In
                        // that case we don't want to record the event.
                    } else if (isCuedToStopRecordingInThisSlice &&  eventPositionInBeats > willStopRecordingAtClipPlayheadBeats) {
                        // Case in which we will stop recording in this slice and the currnet event happens after the stop recording time. In
                        // that case we don't want to record the event.
                    } else {
                        // Case in which note should be recorded :)
                        msg.setTimeStamp(eventPositionInBeats);
                        recordedMidiMessages.push(msg);
                        
                        if (recordedMidiMessages.getAvailableSpace() < 10){
                            DBG("WARNING, recording fifo for clip " << getName() << " getting close to full or full");
                            DBG("- Available space: " << clipSequenceObjectsFifo.getAvailableSpace() << ", available for reading: " << clipSequenceObjectsFifo.getNumAvailableForReading());
                        }
                    }
                }
            }
        }
        
        // 8) -------------------------------------------------------------------------------------------------
        
        if (isCuedToStopRecordingInThisSlice){
            stopRecordingNow();
        }
        
        // 9) -------------------------------------------------------------------------------------------------
        // Check if clip length is set and, if current slice contains it, reset slice so the clip loops.
        // Note that in the next slice clip will start with an offset of some samples (positive) because the
        // loop point falls before the end of the current slice and we need to compensate for that.
        // Also consider edge case in which clipLength was changed during playback and set to something lower
        // than the current playhead position.
        
        if ((clipSequenceForRTThread->lengthInBeats > 0.0) && (sliceInBeats.contains(clipSequenceForRTThread->lengthInBeats) || clipSequenceForRTThread->lengthInBeats < sliceInBeats.getStart())){
            playhead->resetSlice(clipSequenceForRTThread->lengthInBeats - sliceInBeats.getEnd());
        }
        
        // ----------------------------------------------------------------------------------------------------
        // Release playeahd slice as we finished processing it
        // Note that releaseSlice sets the end of the playhead slice to be the same as the start. This won't have
        // any negative effect if we've manually set the playhead (e.g. because clip is looping), but it will me
        // "meaningless" as manually setting the playhead aready makes start and end time of the slice to be the same.
        
        playhead->releaseSlice();
        
    }
    
    // 10) -------------------------------------------------------------------------------------------------
    
    if (isCuedToStopInThisSlice){
        stopNow();
    }
    
    // 11) -------------------------------------------------------------------------------------------------
    // If clip has just stopped (because of a cue or because playead.stopNow() has been called externally
    // for some other reason, make sure we send note offs for pending notes
    
    if (playhead->hasJustStopped()){
        renderRemainingNoteOffsIntoMidiBuffer(bufferToFill);
    }
    
    // 12) -------------------------------------------------------------------------------------------------
    // If the clip just stopped recording, update clip length (if needed). This step needs to happen after
    // checking if the clip was cued to stop because stopping the clip might set the hasJustStoppedRecording flag
    
    if (hasJustStoppedRecording()){
        // Set new clip length in main thread if notes exist and clip had no length until now
        double newLength = 0.0;
        if (clipSequenceForRTThread->lengthInBeats == 0.0 && playhead->getCurrentSlice().getEnd() > 0.0){
            // (A clip that stopped too gets its length in timerCallback)
            newLength = std::ceil(playhead->getCurrentSlice().getEnd());
            shouldUpdateClipLenthInTimerTo = newLength;
        }
        if (clipSequenceForRTThread->lengthInBeats == 0.0 && newLength > 0.0 && newLength > playhead->getCurrentSlice().getEnd()){
            // If a new length has just been set, check if the clip should loop in this slice
            playhead->resetSlice(newLength - playhead->getCurrentSlice().getEnd());
        }
    }
}


void Clip::addRecordedNotesToSequence()
{
    // Add messages from the recordedMidiMessages fifo to the state
    // Note that corresponding note on/off messages can arrive in different calls to
    // addRecordedNotesToSequence. We only add a SEQUENCE_EVENT child when we receive
    // a note off message for a corresponding note on which was stored in
    // "recordedNoteOnMessagesPendingToAdd". Meanwhile, the note's expression (pressure,
    // slide and glide, see Expression.h) is kept with it. Controllers (control changes,
    // pitch bend and channel pressure) are added to their lanes (events of type
    // "automation"), replacing what the lane had where new values were recorded.
    
    juce::MidiMessage msg;
    while (recordedMidiMessages.pull(msg)) {
        ClipExpression::Dimension dimension;
        int expressionNote = 0;
        float value = 0.0f;
        juce::String controller;
        if (msg.isNoteOn()){
            // Save the message to the "recordedNoteOnMessagesPendingToAdd" of pending note on messages
            // that will persist consecutive calls to addRecordedNotesToSequence. The expression that came
            // right before it (MPE controllers send it before the note on) is its initial value.
            RecordingNote note;
            note.noteOn = msg;
            auto& preNote = preNoteExpression[(size_t)msg.getNoteNumber()];
            for (int d=0; d<ClipExpression::numDimensions; d++){
                if (preNote[(size_t)d].time >= 0.0 && std::abs(msg.getTimeStamp() - preNote[(size_t)d].time) < 0.01){
                    note.curves[(size_t)d].push_back({0.0, preNote[(size_t)d].value});
                }
                preNote[(size_t)d].time = -1.0;
            }
            recordedNoteOnMessagesPendingToAdd.push_back(note);
        } else if (msg.isNoteOff()){
            // Find the corresponding pending note on message from "recordedNoteOnMessagesPendingToAdd"
            // and create a new SEQUENCE_EVENT of type "note"
            for (int i=0; i<recordedNoteOnMessagesPendingToAdd.size(); i++){
                auto& pending = recordedNoteOnMessagesPendingToAdd[(size_t)i];
                if (pending.noteOn.getNoteNumber() == msg.getNoteNumber()){
                    // Found corresponding note on message, create SEQUENCE_EVENT event and remove the note on message from "recordedNoteOnMessagesPendingToAdd"
                    addRecordedNote(pending, msg.getTimeStamp());
                    recordedNoteOnMessagesPendingToAdd.erase(recordedNoteOnMessagesPendingToAdd.begin() + i);
                    break;
                }
            }
        } else if (ClipExpression::fromMessage(msg, dimension, expressionNote, value)){
            // Per-note expression: added to the curve of its note (the last one of that number), or kept as
            // the initial value of the note on that should follow
            bool found = false;
            for (int i=(int)recordedNoteOnMessagesPendingToAdd.size() - 1; i>=0; i--){
                auto& pending = recordedNoteOnMessagesPendingToAdd[(size_t)i];
                if (pending.noteOn.getNoteNumber() == expressionNote){
                    ClipExpression::addRecordedValue(pending.curves[(size_t)dimension], timeInNote(msg.getTimeStamp(), pending.noteOn.getTimeStamp()), value);
                    found = true;
                    break;
                }
            }
            if (!found && juce::isPositiveAndBelow(expressionNote, 128)){
                preNoteExpression[(size_t)expressionNote][(size_t)dimension] = {msg.getTimeStamp(), value};
            }
        } else if (ClipExpression::controllerFromMessage(msg, controller, value)){
            addRecordedControllerValue(controller, msg.getTimeStamp(), value);
        }
    }
    
    for (auto& [controller, lane] : recordingLanes){
        if (!lane.points.empty()){
            addRecordedPointsToLane(controller, lane);
        }
    }
    
    if (!isRecording()){
        // Notes still held when the recording stopped end there
        if (recordingStoppedAt >= 0.0){
            for (auto& pending: recordedNoteOnMessagesPendingToAdd){
                addRecordedNote(pending, recordingStoppedAt);
            }
        }
        recordedNoteOnMessagesPendingToAdd.clear();
        recordingLanes.clear();
        for (auto& note: preNoteExpression){
            for (auto& value: note){
                value.time = -1.0;
            }
        }
    }
}

void Clip::addRecordedNote(RecordingNote& pending, double noteOffTime)
{
    // A SEQUENCE_EVENT for a recorded note, with its expression
    double timestamp = pending.noteOn.getTimeStamp();
    double duration = timeInNote(noteOffTime, timestamp);
    if (duration <= 0.0){
        return;
    }
    // Polymeter: in its row's length (overdubbing the row's period)
    const double rowLength = Polymeter::loopLength(state, pending.noteOn.getNoteNumber());
    if (rowLength > 0.0){
        timestamp = std::fmod(timestamp, rowLength);
        duration = juce::jmin(duration, rowLength);
    }
    auto event = ShepherdHelpers::createSequenceEventOfTypeNote(timestamp, pending.noteOn.getNoteNumber(), pending.noteOn.getFloatVelocity(), duration);
    for (int d=0; d<ClipExpression::numDimensions; d++){
        auto dim = (ClipExpression::Dimension)d;
        auto& curve = pending.curves[(size_t)d];
        curve.erase(std::remove_if(curve.begin(), curve.end(), [duration](const ClipExpression::Point& p){ return p.time >= duration; }), curve.end());
        if (ClipExpression::isMeaningful(dim, curve)){
            event.setProperty(ClipExpression::identifier(dim), ClipExpression::toString(ClipExpression::simplify(curve, ClipExpression::tolerance(dim))), nullptr);
        }
    }
    state.addChild(event, -1, nullptr);
}

void Clip::addRecordedControllerValue(const juce::String& controller, double time, float value)
{
    const double length = getLengthInBeats();
    if (length > 0.0){
        time = std::fmod(time, length);
        if (time < 0.0){
            time += length;
        }
    }
    auto& lane = recordingLanes[controller];
    if (!lane.lastPoint.empty() && std::abs(lane.lastPoint.back().value - value) < 1.0e-4f){
        return;
    }
    if (!lane.lastPoint.empty() && time > lane.lastPoint.back().time && time - lane.lastPoint.back().time > 1.0 / 12.0){
        // Hold the previous value until right before the new one (otherwise it would be a ramp)
        lane.points.push_back({time - 1.0 / 48.0, lane.lastPoint.back().value});
    }
    lane.points.push_back({time, value});
    lane.lastPoint = {{time, value}};
}

void Clip::recordLaneValue(const juce::String& controller, float value)
{
    double time = 0.0;
    {
        const juce::ScopedLock engineLock (ShepherdHelpers::getEngineLock());
        if (!recording || !getGlobalSettings().recordAutomationEnabled){
            return;
        }
        time = playhead->getCurrentSlice().getStart();
    }
    addRecordedControllerValue(controller, time, juce::jlimit(0.0f, 1.0f, value));
}

double Clip::timeInNote(double time, double noteOnTime)
{
    double relative = time - noteOnTime;
    if (relative < 0.0){
        // If negative, add clip length as playhead will have wrapped
        relative += getLengthInBeats();
    }
    return juce::jmax(0.0, relative);
}

void Clip::addRecordedPointsToLane(const juce::String& controller, RecordingLane& lane)
{
    // The lane (event of type "automation") of the controller, created if there is none
    juce::ValueTree event;
    for (auto child: state){
        if (child.hasType(ShepherdIDs::SEQUENCE_EVENT) && (int)child.getProperty(ShepherdIDs::type) == SequenceEventType::automation
            && child.getProperty(ShepherdIDs::controller).toString() == controller){
            event = child;
            break;
        }
    }
    ClipExpression::Curve curve;
    if (event.isValid()){
        curve = ClipExpression::parse(event.getProperty(ShepherdIDs::points).toString());
    }
    
    // The points recorded in this pass (since recording started, or since the clip looped) replace what the
    // lane had in the time range they cover. They are simplified all together (simplifying each part on its
    // own would keep more points).
    auto writePass = [&](){
        if (lane.pass.empty()){
            return;
        }
        const double from = lane.pass.front().time, to = lane.pass.back().time;
        curve.erase(std::remove_if(curve.begin(), curve.end(), [&](const ClipExpression::Point& p){
            return p.time >= from - 1.0e-4 && p.time <= to + 1.0e-4;  // Times are stored with 4 decimals
        }), curve.end());
        for (const auto& point: ClipExpression::simplify(lane.pass, ClipExpression::controllerTolerance(controller))){
            curve.push_back(point);
        }
        std::stable_sort(curve.begin(), curve.end(), [](const ClipExpression::Point& a, const ClipExpression::Point& b){ return a.time < b.time; });
    };
    for (const auto& point: lane.points){
        if (!lane.pass.empty() && point.time < lane.pass.back().time){
            // The clip looped: a new pass
            writePass();
            lane.pass.clear();
        }
        lane.pass.push_back(point);
    }
    writePass();
    lane.points.clear();
    
    if (!event.isValid()){
        event = juce::ValueTree(ShepherdIDs::SEQUENCE_EVENT);
        ShepherdHelpers::createUuidProperty(event);
        event.setProperty(ShepherdIDs::type, SequenceEventType::automation, nullptr);
        event.setProperty(ShepherdIDs::timestamp, 0.0, nullptr);
        event.setProperty(ShepherdIDs::uTime, 0.0, nullptr);
        event.setProperty(ShepherdIDs::renderedStartTimestamp, -1.0, nullptr);
        event.setProperty(ShepherdIDs::renderedEndTimestamp, -1.0, nullptr);
        event.setProperty(ShepherdIDs::controller, controller, nullptr);
        event.setProperty(ShepherdIDs::points, ClipExpression::toString(curve), nullptr);
        state.addChild(event, -1, nullptr);
    } else {
        event.setProperty(ShepherdIDs::points, ClipExpression::toString(curve), nullptr);
    }
}

void Clip::recreateSequenceAndAddToFifo()
{
    // Create sequence of MIDI messages by reading from SEQUENCE_EVENT elements in the state
    double quantizationStep = currentQuantizationStep;
    
    juce::MidiMessageSequence midiSequence;
    std::vector<std::pair<juce::MidiMessage, SequenceEventAnnotations*>> rawAnnotations;
    auto addMessage = [&](juce::MidiMessage msg, double timestamp, SequenceEventAnnotations* eventAnnotations){
        msg.setTimeStamp(timestamp);
        midiSequence.addEvent(msg);
        // Add the corresponding eventAnnotations object to the annotations list
        // We also need to add the event timestamp as this will be used to sort
        // the annotations vector and make sure it is aligned with the midi message
        // sequence
        rawAnnotations.push_back(std::make_pair(msg, eventAnnotations));
    };
    std::vector<juce::ValueTree> lanes;
    // Polymeter (see Polymeter.h): each event loops at its row's length (its notes are rendered in it once, and repeat
    // while the clip plays, see processSlice), the clip at its polymeter length
    const bool polymeter = Polymeter::isOn(state);
    const double clipLength = getLengthInBeats();
    
    for (int i=0; i<state.getNumChildren(); i++){
        auto sequenceEvent = state.getChild(i);
        if (sequenceEvent.hasType (ShepherdIDs::SEQUENCE_EVENT)){
            if ((int)sequenceEvent.getProperty(ShepherdIDs::type) == SequenceEventType::automation){
                // Lanes are rendered after the rest (see below)
                lanes.push_back(sequenceEvent);
                continue;
            }
            bool shouldRenderEvent = true;
            const bool isNote = (int)sequenceEvent.getProperty(ShepherdIDs::type) == SequenceEventType::note;
            const double loopLength = polymeter ? (isNote ? Polymeter::rowLength(state, sequenceEvent.getProperty(ShepherdIDs::midiNote)) : (double)clipLengthInBeats) : 0.0;
            const double eventsLength = loopLength > 0.0 ? loopLength : (double)clipLengthInBeats;  // Its events are in it
            
            if ((double)sequenceEvent.getProperty(ShepherdIDs::timestamp) < eventsLength) {
                // If event starts before clip length, this will be rendered as MIDI message in the sequence
                
                // Quantize the start time (add uTime to the start time)
                double originalStartTimestamp = (double)sequenceEvent.getProperty(ShepherdIDs::timestamp) + (double)sequenceEvent.getProperty(ShepherdIDs::uTime);
                if (originalStartTimestamp < 0.0){
                    // If start time become negative because of uTime, make start of the event wrap
                    originalStartTimestamp += eventsLength;
                }
                double quantizedStartTimestamp = findNearestQuantizedBeatPosition(originalStartTimestamp, quantizationStep);
                if (loopLength > 0.0 && quantizedStartTimestamp >= loopLength){
                    quantizedStartTimestamp -= loopLength;
                }
                double quantizedEndTimestamp = -1.0;
                
                // If message is of type "note", we also need to calculate the quantized end time (note off)
                // Note that we wrap the end position to be inside the clip length because we are sure that the
                // start time of the event was already inside clip length. Another option would be to set the
                // timestamp to the clip length itself, but then we would not be able to have notes that start
                // in the middle of the clip and finish after the clip has looped
                if (isNote && loopLength > 0.0) {
                    // Polymeter: the note ends before its row loops (its note off repeats with it)
                    quantizedEndTimestamp = juce::jmin(quantizedStartTimestamp + (double)sequenceEvent.getProperty(ShepherdIDs::duration), loopLength - 1.0 / 960.0);
                    if (quantizedEndTimestamp <= quantizedStartTimestamp){
                        quantizedEndTimestamp = juce::jmin(loopLength, quantizedStartTimestamp + 1.0 / 960.0);
                    }
                } else if (isNote) {
                    // A note that ends at the clip's end gets its note off at the loop point (0), which goes before
                    // the note ons at 0 (see sortNoteOffsBeforeNoteOns, in preProcessSequence): a note as long as the clip plays the whole
                    // loop. With wrapEventsAcrossClipLoop off, notes that end after the clip's end are not rendered.
                    const double length = clipLengthInBeats;
                    const double epsilon = 1.0e-9;
                    if (quantizedStartTimestamp >= length - epsilon){
                        quantizedStartTimestamp = 0.0;  // Quantized to the clip's end: it starts at the loop point
                    }
                    // (A note lasts at least 1/960 beats, so that its note off doesn't go before its own note on)
                    quantizedEndTimestamp = quantizedStartTimestamp + juce::jmax(1.0 / 960.0, (double)sequenceEvent.getProperty(ShepherdIDs::duration));
                    if (! wrapEventsAcrossClipLoop && quantizedEndTimestamp > length + epsilon){
                        shouldRenderEvent = false;
                    } else if (length > 0.0){
                        quantizedEndTimestamp = std::fmod(quantizedEndTimestamp, length);
                        if (quantizedEndTimestamp < epsilon || quantizedEndTimestamp > length - epsilon){
                            quantizedEndTimestamp = 0.0;
                        }
                    }
                }
                if (shouldRenderEvent){
                    // Set computed properties, create annotation objects and render MIDI messages
                    sequenceEvent.setProperty(ShepherdIDs::renderedStartTimestamp, quantizedStartTimestamp, nullptr);
                    sequenceEvent.setProperty(ShepherdIDs::renderedEndTimestamp, quantizedEndTimestamp, nullptr);
                    
                    SequenceEventAnnotations* eventAnnotations = new SequenceEventAnnotations();
                    eventAnnotations->sequenceEventUUID = sequenceEvent.getProperty(ShepherdIDs::uuid);
                    eventAnnotations->loopLength = loopLength;
                    eventAnnotations->loopStart = quantizedStartTimestamp;
                    auto messages = ShepherdHelpers::eventValueTreeToMidiMessages(sequenceEvent);
                    if ((int)sequenceEvent.getProperty(ShepherdIDs::type) == SequenceEventType::note && messages.size() == 2) {
                        eventAnnotations->chance = sequenceEvent.getProperty(ShepherdIDs::chance);
                        
                        // The note's expression: its curves sampled from the note on to the note off. The initial
                        // glide and slide go before the note on (so that the note starts with them), the rest after.
                        const int midiNote = sequenceEvent.getProperty(ShepherdIDs::midiNote);
                        const double duration = loopLength > 0.0 ? quantizedEndTimestamp - quantizedStartTimestamp : (double)sequenceEvent.getProperty(ShepherdIDs::duration);
                        std::vector<std::pair<double, juce::MidiMessage>> beforeNoteOn, afterNoteOn;
                        for (auto dimension: {ClipExpression::glide, ClipExpression::slide, ClipExpression::pressure}){
                            const auto curve = ClipExpression::parse(sequenceEvent.getProperty(ClipExpression::identifier(dimension)).toString());
                            ClipExpression::render(curve, ClipExpression::neutral(dimension), 0.0, duration,
                                               [dimension](float value){ return ClipExpression::midiValue(dimension, value); },
                                               [&](double time, int value){
                                double timestamp = quantizedStartTimestamp + time;
                                if (wrapEventsAcrossClipLoop && clipLengthInBeats > 0.0 && loopLength <= 0.0){
                                    timestamp = std::fmod(timestamp, (double)clipLengthInBeats);
                                }
                                auto& list = (time == 0.0 && dimension != ClipExpression::pressure) ? beforeNoteOn : afterNoteOn;
                                list.push_back({timestamp, ClipExpression::toMessage(dimension, midiNote, value)});
                            });
                        }
                        for (auto& [timestamp, msg]: beforeNoteOn) addMessage(msg, timestamp, eventAnnotations);
                        addMessage(messages[0], messages[0].getTimeStamp(), eventAnnotations);
                        for (auto& [timestamp, msg]: afterNoteOn) addMessage(msg, timestamp, eventAnnotations);
                        addMessage(messages[1], messages[1].getTimeStamp(), eventAnnotations);
                    } else {
                        for (auto msg: messages) {
                            addMessage(msg, msg.getTimeStamp(), eventAnnotations);
                        }
                    }
                }
            } else {
                shouldRenderEvent = false;
            }
            
            if (!shouldRenderEvent){
                // If sequence event has timestamp above clip length, don't even render it as MIDI message
                sequenceEvent.setProperty(ShepherdIDs::renderedStartTimestamp, -1.0, nullptr);
                sequenceEvent.setProperty(ShepherdIDs::renderedEndTimestamp, -1.0, nullptr);
            }
        }
    }
    
    // Pre-process de MIDI sequence (update quantization, etc)
    preProcessSequence(midiSequence);
    
    // The lanes: their curves sampled along the whole clip (after the pre-processing, as a pitch bend lane
    // already sets the pitch bend from the start of the clip)
    for (auto& lane: lanes){
        int ccNumber = 0;
        const auto kind = ClipExpression::controllerKind(lane.getProperty(ShepherdIDs::controller).toString(), &ccNumber);
        if (kind == ClipExpression::ControllerKind::none || clipLength <= 0.0){
            continue;
        }
        const auto curve = ClipExpression::parse(lane.getProperty(ShepherdIDs::points).toString());
        ClipExpression::render(curve, 0.0f, 0.0, clipLength,
                           [kind](float value){ return ClipExpression::controllerMidiValue(kind, value); },
                           [&](double time, int value){
            auto msg = ClipExpression::controllerMessage(kind, ccNumber, value);
            msg.setTimeStamp(time);
            midiSequence.addEvent(msg);
        });
    }
    
    // Now re-create annotations vector to make sure event annotations are perfectly aligned with
    // sequence contents after preProcessSequence (and because MidiMessageSequence automatically sorts
    // MIDI messages). Each message of the sequence gets the annotations of the event that rendered the
    // same message at the same time (nullptr if none: messages added by the pre-processing and lanes).
    auto messageKey = [](const juce::MidiMessage& m){
        juce::uint64 bytes = 0;
        const int size = juce::jmin(8, m.getRawDataSize());
        for (int b=0; b<size; b++){
            bytes |= ((juce::uint64)m.getRawData()[b]) << (8 * b);
        }
        return std::make_tuple(m.getTimeStamp(), bytes, m.getRawDataSize());
    };
    std::map<std::tuple<double, juce::uint64, int>, std::deque<SequenceEventAnnotations*>> annotationsByMessage;
    for (auto& [msg, eventAnnotations]: rawAnnotations){
        annotationsByMessage[messageKey(msg)].push_back(eventAnnotations);
    }
    std::vector<SequenceEventAnnotations*> annotations;
    annotations.reserve((size_t)midiSequence.getNumEvents());
    for (int i=0; i<midiSequence.getNumEvents(); i++){
        auto found = annotationsByMessage.find(messageKey(midiSequence.getEventPointer(i)->message));
        if (found == annotationsByMessage.end() || found->second.empty()){
            annotations.push_back(nullptr); // If no matching message was found, add nullptr for "no annotations"
        } else {
            annotations.push_back(found->second.front());
            if (found->second.size() > 1){
                found->second.pop_front();
            }
        }
    }
    jassert(midiSequence.getNumEvents() == annotations.size());
    
    // Creat ClipSequence::Ptr object to share with the RT thread
    ClipSequence::Ptr clipSequenceObject = new ClipSequence();
    clipSequenceObject->lengthInBeats = clipLength;
    clipSequenceObject->midiSequence = midiSequence;
    clipSequenceObject->annotations = annotations;

    clipSequenceObjectsReleasePool.add(clipSequenceObject);  // Add object to release pool so it is never deleted in the audio thread
    clipSequenceObjectsFifo.push(clipSequenceObject);  // Add object to the fifo si it can be pulled from the audio thread (when MIDI messages are added to buffers)
    
    if (clipSequenceObjectsFifo.getAvailableSpace() < 10){
        DBG("WARNING, fifo for clip " << getName() << " getting close to full or full");
        DBG("- Available space: " << clipSequenceObjectsFifo.getAvailableSpace() << ", available for reading: " << clipSequenceObjectsFifo.getNumAvailableForReading());
    }
}

double Clip::findNearestQuantizedBeatPosition(double beatPosition, double quantizationStep)
{
    if (quantizationStep > 0.0){
        return std::round(beatPosition / quantizationStep) * quantizationStep;
    } else {
        return beatPosition;
    }
}

// Puts the note offs before the other messages at the same time, so that a note that ends where another one of the
// same pitch starts (as at the loop point, a note as long as the clip) doesn't stop the new one. MidiMessageSequence
// keeps the order in which messages at the same time were added, which is the order of the clip's events.
static void sortNoteOffsBeforeNoteOns(juce::MidiMessageSequence& sequence)
{
    std::vector<juce::MidiMessage> messages;
    messages.reserve((size_t)sequence.getNumEvents());
    for (int i=0; i<sequence.getNumEvents(); i++){
        messages.push_back(sequence.getEventPointer(i)->message);
    }
    auto before = [](const juce::MidiMessage& a, const juce::MidiMessage& b){
        if (a.getTimeStamp() != b.getTimeStamp()) return a.getTimeStamp() < b.getTimeStamp();
        return a.isNoteOff() && ! b.isNoteOff();
    };
    if (std::is_sorted(messages.begin(), messages.end(), before)){
        return;
    }
    std::stable_sort(messages.begin(), messages.end(), before);
    sequence.clear();
    for (auto& msg: messages){
        sequence.addEvent(msg);
    }
}

void Clip::preProcessSequence(juce::MidiMessageSequence& sequence)
{
    sortNoteOffsBeforeNoteOns(sequence);
    
    // Update sequences noteOn<>noteOff pointers
    updateMatchedNoteOnOffPairs(sequence);
    
    // Remove overlapping note on/offs
    // NOTE: this seems to be not necessary as updateMatchedNoteOnOffPairs is already
    // preventing that issue from happening because it adds extra noteOff messages if
    // two consecutive noteOn messages are found
    // removeOverlappingNotesOfSameNumber(sequence);
    
    // Remove unmatched notes (just in case...)
    // NOTE: No need to remove unmatched notes because the sequence is always generated
    // in a controleld way and therefore we won't have this issue
    //removeUnmatchedNotesFromSequence(sequence);
    
    // Fix "orphan" pitch-bend messages
    makeSureSequenceResetsPitchBend(sequence);
}

void Clip::updateMatchedNoteOnOffPairs(juce::MidiMessageSequence& sequence)
{
    // Use JUCE's updateMatchedPairs which will sequentially iterate the sequence and
    // set pointers from noteOn messages to the following noteOff messages that are
    // found. If two consecutive noteOn messages are found without a noteOff (of the same
    // note number) in the middle, a new noteOff message will be inserted before the second
    // note on.
    sequence.updateMatchedPairs();
    
    // Note that the previous process can still leave some noteOn messages without the
    // pointer to the corresponding noteOffObject if the note off appears before the
    // noteOn in the sequence. This can happen if the notes wrap across clip length, and
    // this is a case not considered by JUCE (JUCE assumes note offs always come after
    // the note on). We could set the references to the matching note off manually but
    // then this will make some of JUCE's code to break (for example when copying a
    // sequence). We opt to leave these note ons without mathing pair like that, as this
    // is only used in the "getIndexOfMatchingKeyUp" midi sequence method and we don't
    // really rely on this.
        
    /*
    for (int i=0; i < sequence.getNumEvents(); i++){
        auto* meh1 = sequence.getEventPointer(i); // midi event holder
        auto& m1 = meh1->message;
        if ((m1.isNoteOn()) && (meh1->noteOffObject == nullptr)){
            // If message is note on, find a note off message with the same note number,
            // channel and which is not being pointer by another note on meh
            auto note = m1.getNoteNumber();
            auto chan = m1.getChannel();
            
            for (int j=0; j < sequence.getNumEvents(); j++){
                auto* meh2 = sequence.getEventPointer(j);
                auto& m2 = meh2->message;
                if (m2.isNoteOff() && m2.getNoteNumber() == note && m2.getChannel() == chan) {
                    // Found a candidate of note off message to use. If it is note already
                    // been pointer by another note on message, use that one
                    bool m2IsAlreadyBeingPointedByAnotherNoteOnMessage = false;
                    for (int k=0; k < sequence.getNumEvents(); k++){
                        auto* meh3 = sequence.getEventPointer(k);
                        auto& m3 = meh3->message;
                        if (m3.isNoteOn() && meh3->noteOffObject == meh2){
                            m2IsAlreadyBeingPointedByAnotherNoteOnMessage = true;
                            break;
                        }
                    }
                    
                    if (!m2IsAlreadyBeingPointedByAnotherNoteOnMessage) {
                        meh1->noteOffObject = meh2;
                        break;
                    }
                }
            }
        }
    }*/
}

void Clip::removeUnmatchedNotesFromSequence(juce::MidiMessageSequence& sequence)
{
    // Check that there are no unmatched note on/offs in the sequence and remove them if that is the case
    // Note that this assumes that sequence.updateMatchedPairs() has been called
    juce::SortedSet<int> eventsToRemove = {};
    for (int i=0; i < sequence.getNumEvents(); i++){
        juce::MidiMessage& msg = sequence.getEventPointer(i)->message;
        if (msg.isNoteOn()){
            int noteOffIndex = getIndexOfMatchingKeyUpInSequence(sequence, i);
            if (noteOffIndex == -1){
                eventsToRemove.add(i);
            }
        }
    }
    
    // Remove the events selected
    // Note that we use SoretedSet for eventsToRemove so we can iterate backwards and make sure that index positions are always decreasing and not repeated
    for (int i=(int)eventsToRemove.size() - 1; i >= 0; i--){
        sequence.deleteEvent(eventsToRemove[i], false);
    }
}

void Clip::removeOverlappingNotesOfSameNumber(juce::MidiMessageSequence& sequence)
{
    // Check that there are no two consecutive note on messages for the same note
    // number. If this is the case remove the second one (and the corresponding
    // note off message)
    juce::SortedSet<int> eventsToRemove = {};
    juce::BigInteger activeNotes = {};
    for (int i=0; i < sequence.getNumEvents(); i++){
        juce::MidiMessage& msg = sequence.getEventPointer(i)->message;
        if (msg.isNoteOn()){
            if (activeNotes[msg.getNoteNumber()] == true){
                // If note is already active it means that no note off was issued before this note on for the same number. Remove this event as we don't allow overlapping events (it could mess things up when storing "notesCurrentlyPlayed"). Also remove matched note off (if any)
                eventsToRemove.add(i);
                int noteOffIndex = getIndexOfMatchingKeyUpInSequence(sequence, i);
                if (noteOffIndex == -1){
                    eventsToRemove.add(noteOffIndex);
                }
                
            } else {
                activeNotes.setBit(msg.getNoteNumber(), true);
            }
        } else if (msg.isNoteOff()) {
            activeNotes.setBit(msg.getNoteNumber(), false);
        }
    }
    
    // Remove the events selected
    // Note that we use SoretedSet for eventsToRemove so we can iterate backwards and make sure that index positions are always decreasing and not repeated
    for (int i=(int)eventsToRemove.size() - 1; i >= 0; i--){
        sequence.deleteEvent(eventsToRemove[i], false);
    }
}

void Clip::makeSureSequenceResetsPitchBend(juce::MidiMessageSequence& sequence)
{
    // Add pitch-bend reset message at the beggining if sequence contains pitch bend messages which do not end at 0
    int lastPitchWheelMessage = 8192;
    for (int i=sequence.getNumEvents() - 1; i>=0; i--){
        juce::MidiMessage& msg = sequence.getEventPointer(i)->message;
        if (msg.isPitchWheel()){
            lastPitchWheelMessage = msg.getPitchWheelValue();
            break;
        }
    }
    if (lastPitchWheelMessage != 8192){
        // NOTE: don't care about the midi channel as it is re-written when message is thrown to the output
        juce::MidiMessage pitchWheelResetMessage = juce::MidiMessage::pitchWheel(1, 8192);
        pitchWheelResetMessage.setTimeStamp(0.0);
        sequence.addEvent(pitchWheelResetMessage);
    }
}

int Clip::getIndexOfMatchingKeyUpInSequence(juce::MidiMessageSequence& sequence, int index)
{
    // This is similar to sequence.getIndexOfMatchingKeyUp(i) but it finds
    // note off messages which can be before the note on and not only after it
    
    if (auto* meh = sequence.getEventPointer(index))
    {
        if (auto* noteOff = meh->noteOffObject)
        {
            for (int i = 0; i < sequence.getNumEvents(); i++)
                if (sequence.getEventPointer(i) == noteOff)
                    return i;

            jassertfalse; // we've somehow got a pointer to a note-off object that isn't in the sequence
        }
    }

    return -1;
}

juce::ValueTree Clip::getSequenceEventWithUUID(const juce::String& uuid)
{
    for (int i=state.getNumChildren() - 1; i>=0; i--){
        auto child = state.getChild(i);
        if (child.hasType (ShepherdIDs::SEQUENCE_EVENT) && child.getProperty(ShepherdIDs::uuid) == uuid){
            return child;
        }
    }
    return juce::ValueTree();
}

void Clip::removeSequenceEventWithUUID(const juce::String& uuid)
{
    auto sequenceEvent = getSequenceEventWithUUID(uuid);
    if (sequenceEvent.isValid()){
        int midiNote = -1;
        if ((int)sequenceEvent.getProperty(ShepherdIDs::type) == SequenceEventType::note){
            midiNote = (int)sequenceEvent.getProperty(ShepherdIDs::midiNote);
        }
        state.removeChild(sequenceEvent, nullptr);
        if (midiNote > -1){
            if (notesCurrentlyPlayed[midiNote] == true && getTrackSettings().outputHwDevice != nullptr){
                juce::MidiMessage msg = juce::MidiMessage::noteOff(getTrackSettings().outputHwDevice->getMidiOutputChannel(), midiNote, 0.0f);
                getTrackSettings().outputHwDevice->sendMidi(msg);
                notesCurrentlyPlayed.setBit(midiNote, false);
            }
        }
    }
}

//==============================================================================

void Clip::valueTreePropertyChanged (juce::ValueTree& treeWhosePropertyHasChanged, const juce::Identifier& property)
{
    // Eg: change in quantization or individual note property
    if ((property == ShepherdIDs::currentQuantizationStep) ||
        (property == ShepherdIDs::clipLengthInBeats) ||
        (property == ShepherdIDs::timestamp) ||
        (property == ShepherdIDs::uTime) ||
        (property == ShepherdIDs::chance) ||
        (property == ShepherdIDs::midiNote) ||
        (property == ShepherdIDs::duration) ||
        (property == ShepherdIDs::eventMidiBytes) ||
        (property == ShepherdIDs::pressure) ||
        (property == ShepherdIDs::slide) ||
        (property == ShepherdIDs::glide) ||
        (property == ShepherdIDs::controller) ||
        (property == ShepherdIDs::points) ||
        (property == ShepherdIDs::midiVelocity)){
        sequenceNeedsUpdate = true;
    }
    if (property == ShepherdIDs::clipLengthInBeats || property == ShepherdIDs::polymeter || property == ShepherdIDs::maxClipLengthInBeats
        || property == ShepherdIDs::stepSize || property == ShepherdIDs::stepBaseNote || property == ShepherdIDs::stepRows
        || (property == ShepherdIDs::steps && treeWhosePropertyHasChanged.hasType(ShepherdIDs::STEP_ROW_LENGTH))){
        updatePolymeterLengths();
        sequenceNeedsUpdate = true;
    }
}

void Clip::valueTreeChildAdded (juce::ValueTree& parentTree, juce::ValueTree& childWhichHasBeenAdded)
{
    // Eg: new note added
    sequenceNeedsUpdate = true;
    if (childWhichHasBeenAdded.hasType(ShepherdIDs::STEP_ROW_LENGTH)){
        updatePolymeterLengths();
    }
    
    // Update "numSequenceEvents"
    int count = 0;
    for (auto child: state) { if (child.hasType(ShepherdIDs::SEQUENCE_EVENT)) {count += 1;}}
    numSequenceEvents = count;
}

void Clip::valueTreeChildRemoved (juce::ValueTree& parentTree, juce::ValueTree& childWhichHasBeenRemoved, int indexFromWhichChildWasRemoved)
{
    // Eg: note removed
    sequenceNeedsUpdate = true;
    if (childWhichHasBeenRemoved.hasType(ShepherdIDs::STEP_ROW_LENGTH)){
        updatePolymeterLengths();
    }
    
    // Update "numSequenceEvents"
    int count = 0;
    for (auto child: state) { if (child.hasType(ShepherdIDs::SEQUENCE_EVENT)) {count += 1;}}
    numSequenceEvents = count;
}

void Clip::valueTreeChildOrderChanged (juce::ValueTree& parentTree, int oldIndex, int newIndex)
{
}

void Clip::valueTreeParentChanged (juce::ValueTree& treeWhoseParentHasChanged)
{
}
