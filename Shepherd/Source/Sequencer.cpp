/*
  ==============================================================================

    Sequencer.cpp
    Created: 10 Jun 2022 12:07:14pm
    Author:  Frederic Font Corbera

  ==============================================================================
*/

#include "Sequencer.h"
#include "DeviceDefinitions.h"
#include "AudioClip.h"

namespace
{
    // The expression of a note (pressure, slide, glide curves, see Expression.h) and the lanes (events of type
    // "automation"), from the event data of the /clip/setSequence and /clip/editSequence actions
    void setExpressionProperties (juce::ValueTree& sequenceEvent, const juce::var& eventData)
    {
        for (auto* id : { &ShepherdIDs::pressure, &ShepherdIDs::slide, &ShepherdIDs::glide, &ShepherdIDs::controller, &ShepherdIDs::points })
        {
            if (! eventData.hasProperty (*id))
                continue;
            const auto text = eventData[*id].toString();
            if (text.isEmpty() && *id != ShepherdIDs::points)
                sequenceEvent.removeProperty (*id, nullptr);
            else
                sequenceEvent.setProperty (*id, text, nullptr);
        }
    }

    juce::ValueTree createAutomationEvent (const juce::var& eventData)
    {
        juce::ValueTree sequenceEvent {ShepherdIDs::SEQUENCE_EVENT};
        ShepherdHelpers::createUuidProperty (sequenceEvent);
        sequenceEvent.setProperty (ShepherdIDs::type, SequenceEventType::automation, nullptr);
        sequenceEvent.setProperty (ShepherdIDs::timestamp, 0.0, nullptr);
        sequenceEvent.setProperty (ShepherdIDs::uTime, 0.0, nullptr);
        sequenceEvent.setProperty (ShepherdIDs::renderedStartTimestamp, -1.0, nullptr);
        sequenceEvent.setProperty (ShepherdIDs::renderedEndTimestamp, -1.0, nullptr);
        sequenceEvent.setProperty (ShepherdIDs::points, "", nullptr);
        setExpressionProperties (sequenceEvent, eventData);
        return sequenceEvent;
    }

    /** The uuid a state update names a node by (see valueTreePropertyChanged): its own, or, for a node without one (a
        track's audio settings, TRACK_AUDIO), its parent's (the TRACK). The update also says the node's type. */
    juce::String uuidForStateUpdate (const juce::ValueTree& tree, const juce::ValueTree& parent)
    {
        if (tree.hasProperty (ShepherdIDs::uuid) || ! parent.isValid())
            return tree[ShepherdIDs::uuid].toString();
        return parent[ShepherdIDs::uuid].toString();
    }

    // Session history: properties that are not the session's content (playback, recording, monitoring, settings, the
    // plugin states stored when saving)
    bool isVolatileProperty (const juce::Identifier& id)
    {
        static const juce::Identifier ids[] = {
            ShepherdIDs::playing, ShepherdIDs::willPlayAt, ShepherdIDs::willStopAt, ShepherdIDs::recording,
            ShepherdIDs::willStartRecordingAt, ShepherdIDs::willStopRecordingAt, ShepherdIDs::playheadPositionInBeats,
            ShepherdIDs::doingCountIn, ShepherdIDs::countInPlayheadPositionInBeats, ShepherdIDs::barCount,
            ShepherdIDs::inputMonitoring, ShepherdIDs::shouldToggleIsPlaying, ShepherdIDs::fixedLengthRecordingBars,
            ShepherdIDs::recordAutomationEnabled, ShepherdIDs::metronomeOn, ShepherdIDs::metronomeVolume, ShepherdIDs::version,
            ShepherdIDs::renderedStartTimestamp, ShepherdIDs::renderedEndTimestamp, "pluginState", "freezing",
            ShepherdIDs::cycleLengthInBeats, ShepherdIDs::polymeterLengthInBeats };
        for (const auto& volatileId : ids)
            if (id == volatileId)
                return true;
        return false;
    }

    void stripVolatileProperties (juce::ValueTree tree)
    {
        for (int i = tree.getNumProperties() - 1; i >= 0; --i)
            if (isVolatileProperty (tree.getPropertyName (i)))
                tree.removeProperty (tree.getPropertyName (i), nullptr);
        for (int i = tree.getNumChildren() - 1; i >= 0; --i)
        {
            auto child = tree.getChild (i);
            stripVolatileProperties (child);
            // The audio settings of a track that has none (created when they are read)
            if (child.getType().toString() == "TRACK_AUDIO" && child.getNumProperties() == 0 && child.getNumChildren() == 0)
                tree.removeChild (i, nullptr);
        }
    }

    /** Same type, properties (in any order) and children. */
    bool treesEqual (const juce::ValueTree& a, const juce::ValueTree& b)
    {
        if (a.getType() != b.getType() || a.getNumProperties() != b.getNumProperties() || a.getNumChildren() != b.getNumChildren())
            return false;
        for (int i = 0; i < a.getNumProperties(); ++i)
        {
            const auto name = a.getPropertyName (i);
            if (! b.hasProperty (name) || a[name] != b[name])
                return false;
        }
        for (int i = 0; i < a.getNumChildren(); ++i)
            if (! treesEqual (a.getChild (i), b.getChild (i)))
                return false;
        return true;
    }

    juce::ValueTree strippedCopy (const juce::ValueTree& tree)
    {
        auto copy = tree.createCopy();
        stripVolatileProperties (copy);
        return copy;
    }

    /** Sets the content properties of a tree to those of another (adding, changing and removing them), except some. */
    void copyContentProperties (juce::ValueTree target, const juce::ValueTree& source, std::initializer_list<juce::Identifier> except)
    {
        auto excluded = [&] (const juce::Identifier& id)
        {
            for (const auto& e : except)
                if (e == id)
                    return true;
            return isVolatileProperty (id);
        };
        for (int i = target.getNumProperties() - 1; i >= 0; --i)
        {
            const auto name = target.getPropertyName (i);
            if (! excluded (name) && ! source.hasProperty (name))
                target.removeProperty (name, nullptr);
        }
        for (int i = 0; i < source.getNumProperties(); ++i)
        {
            const auto name = source.getPropertyName (i);
            if (! excluded (name) && target[name] != source[name])
                target.setProperty (name, source[name], nullptr);
        }
    }
}


//==============================================================================
Sequencer::Sequencer()
{
    // Initialize state as root
    state = ShepherdHelpers::createDefaultStateRoot();
    
    // Make sure data location exists
    juce::File location = getDataLocation();
    if (!location.exists()){
        location.createDirectory();
    }
    
    // Start timer for recurring tasks
    startTimer (50);
    
    // Pre allocate memory for MIDI buffers
    // My rough tests indicate that 1 midi message takes 9 int8 array positions in the midibuffer.data structure
    // (therefore 9 bytes?). These buffers are cleared at every slice, so some milliseconds only, no need to make them super
    // big but make them considerably big to be on the safe side.
    midiClockMessages.ensureSize(MIDI_BUFFER_MIN_BYTES);
    midiMetronomeMessages.ensureSize(MIDI_BUFFER_MIN_BYTES);
    pushMidiClockMessages.ensureSize(MIDI_BUFFER_MIN_BYTES);
    inputScratch.ensureSize(MIDI_BUFFER_MIN_BYTES);
    monitoringNotesMidiBuffer.ensureSize(MIDI_BUFFER_MIN_BYTES);

    // Init hardware devices
    initializeHardwareDevices();

    // Load some settings from file
    sendMidiClockMidiDeviceNames = getListStringPropertyFromSettingsFile("midiDevicesToSendClockTo");
    sendMetronomeMidiDeviceName = getStringPropertyFromSettingsFile("metronomeMidiDevice");
    
    // Init MIDI
    // Better to do it after hardware devices so we init devices needed in hardware devices as well
    initializeMIDIInputs();
    initializeMIDIOutputs();
    midiDeviceListConnection = juce::MidiDeviceListConnection::make ([this] { midiDeviceListChanged = true; });
    notesMonitoringMidiOutput = juce::MidiOutput::createNewDevice(SHEPHERD_NOTES_MONITORING_MIDI_DEVICE_NAME);
    updateMidiPortsNode();
    deviceDefinitions = std::make_unique<DeviceDefinitions>(*this);
    
    // Init WebSockets
    initializeWS();
    
    // The sessions made before session folders, in folders; the working folders of sessions not saved (when the app
    // closed); then the last session opened or saved (a new session if there is none)
    moveOldSessionsToSessionFolders();
    getDataLocation().getChildFile(".unsaved").deleteRecursively();
    loadSessionFromFile(readLastSessionFile());

    sequencerInitialized = true;
}

Sequencer::~Sequencer()
{
    wsServer.stop();
}

void Sequencer::bindState()
{
    state.addListener(this);
    
    juce::ValueTree sessionState = state.getChildWithName(ShepherdIDs::SESSION);
    name.referTo(sessionState, ShepherdIDs::name, nullptr, ShepherdDefaults::emptyString);
    fixedLengthRecordingBars.referTo(sessionState, ShepherdIDs::fixedLengthRecordingBars, nullptr, ShepherdDefaults::fixedLengthRecordingBars);
    recordAutomationEnabled.referTo(sessionState, ShepherdIDs::recordAutomationEnabled, nullptr, ShepherdDefaults::recordAutomationEnabled);
    fixedVelocity.referTo(state, ShepherdIDs::fixedVelocity, nullptr, ShepherdDefaults::fixedVelocity);
    
    state.setProperty(ShepherdIDs::dataLocation, getDataLocation().getFullPathName(), nullptr);
    renderWithInternalSynth.referTo(state, ShepherdIDs::renderWithInternalSynth, nullptr, ShepherdDefaults::renderWithInternalSynth);
}

juce::File Sequencer::getDataLocation() {
    // (SHEPHERD_DEBUG_DATA_LOCATION: another folder, for testing)
    static const auto debugLocation = juce::SystemStats::getEnvironmentVariable("SHEPHERD_DEBUG_DATA_LOCATION", {});
    if (juce::File::isAbsolutePath(debugLocation))
        return juce::File(debugLocation);
    return juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile(SHEPHERD_DATA_DIRECTORY_NAME);
}

namespace
{
    /** The names of the audio files that clips in a tree use (audio clips' and frozen clips'). */
    void collectSessionAudioFiles (const juce::ValueTree& tree, std::set<juce::String>& audioClips, std::set<juce::String>& frozen)
    {
        if (tree.hasType (ShepherdIDs::CLIP))
        {
            if (const auto name = tree.getProperty (AudioClipIDs::audioFile).toString(); name.isNotEmpty())
                audioClips.insert (name);
            if (const auto name = tree.getProperty (ShepherdIDs::frozenAudioFile).toString(); name.isNotEmpty())
                frozen.insert (name);
            return;
        }
        for (const auto& child : tree)
            collectSessionAudioFiles (child, audioClips, frozen);
    }

    /** Whether a session's file is in a folder of its own (named as the file), not one of the old sessions. */
    bool isInSessionFolder (const juce::File& file)
    {
        return file.getParentDirectory().getFileName() == file.getFileNameWithoutExtension();
    }

    /** Copies a folder's files to another folder (not those it has already). */
    void copyMissingFiles (const juce::File& from, const juce::File& to)
    {
        for (const auto& file : from.findChildFiles (juce::File::findFiles, false))
            if (! file.getFileName().startsWithChar ('.') && ! to.getChildFile (file.getFileName()).exists()
                && to.createDirectory())
                file.copyFileTo (to.getChildFile (file.getFileName()));
    }
}

juce::File Sequencer::getSessionFolder()
{
    if (sessionFile != juce::File())
        return sessionFile.getParentDirectory();
    if (workingFolder == juce::File())
        workingFolder = getDataLocation().getChildFile(".unsaved").getChildFile(juce::Uuid().toString());
    return workingFolder;
}

juce::File Sequencer::findSessionAudioFile (const juce::String& name, bool frozen)
{
    const auto file = (frozen ? getSessionFreezeFolder() : getSessionAudioClipsFolder()).getChildFile (name);
    if (name.isEmpty() || file.existsAsFile())
        return file;
    const auto old = getDataLocation().getChildFile (frozen ? "frozen" : "audio").getChildFile (name);
    return old.existsAsFile() ? old : file;
}

juce::File Sequencer::sessionFileFor (const juce::String& nameOrPath)
{
    if (! juce::File::isAbsolutePath (nameOrPath))
    {
        const auto name = juce::File::createLegalFileName (nameOrPath.trim());
        return getSessionsFolder().getChildFile (name).getChildFile (name + ".xml");
    }
    const juce::File path (nameOrPath);
    if (path.existsAsFile())
        return path;
    if (path.hasFileExtension ("xml"))
        return isInSessionFolder (path) ? path : path.getSiblingFile (path.getFileNameWithoutExtension()).getChildFile (path.getFileName());
    return path.getChildFile (path.getFileName() + ".xml");
}

bool Sequencer::saveSessionTo (const juce::File& file, juce::String& error)
{
    JUCE_ASSERT_MESSAGE_THREAD
    const auto folder = file.getParentDirectory();
    const auto name = file.getFileNameWithoutExtension();
    if (name.isEmpty() || ! folder.createDirectory())
    {
        error = "Can't write in " + folder.getFullPathName();
        return false;
    }
    // Saved in another folder: the files of the session go with it. The ones of sessions made before session
    // folders (the "audio" and "frozen" folders of the data location) are copied to its folder too
    const auto previousFolder = getSessionFolder();
    if (previousFolder != folder)
    {
        copyMissingFiles (previousFolder.getChildFile ("audio_clips"), folder.getChildFile ("audio_clips"));
        copyMissingFiles (previousFolder.getChildFile ("freeze"), folder.getChildFile ("freeze"));
    }
    {
        std::set<juce::String> audioClips, frozen;
        collectSessionAudioFiles (state.getChildWithName(ShepherdIDs::SESSION), audioClips, frozen);
        for (const auto& [names, isFrozen] : { std::pair { &audioClips, false }, std::pair { &frozen, true } })
            for (const auto& fileName : *names)
            {
                const auto destination = folder.getChildFile (isFrozen ? "freeze" : "audio_clips").getChildFile (fileName);
                const auto source = getDataLocation().getChildFile (isFrozen ? "frozen" : "audio").getChildFile (fileName);
                if (! destination.existsAsFile() && source.existsAsFile() && destination.getParentDirectory().createDirectory())
                    source.copyFileTo (destination);
            }
    }
    // The session's name is its folder's
    state.getChildWithName(ShepherdIDs::SESSION).setProperty(ShepherdIDs::name, name, nullptr);
    const auto outputFile = file;

    // Get the part of the state that corresponds to the session, remove things from it like playhead positions,
    // play/recording state and other things which are "voaltile"
    juce::ValueTree savedState = state.getChildWithName(ShepherdIDs::SESSION).createCopy();
    savedState.setProperty (ShepherdIDs::playheadPositionInBeats, ShepherdDefaults::playheadPosition, nullptr);
    savedState.setProperty (ShepherdIDs::playing, ShepherdDefaults::playing, nullptr);
    savedState.setProperty (ShepherdIDs::doingCountIn, ShepherdDefaults::doingCountIn, nullptr);
    savedState.setProperty (ShepherdIDs::countInPlayheadPositionInBeats, ShepherdDefaults::playheadPosition, nullptr);
    savedState.setProperty (ShepherdIDs::barCount, ShepherdDefaults::barCount, nullptr);
    for (auto t: savedState) {
        if (t.hasType(ShepherdIDs::TRACK)) {
            for (auto c: t) {
                if (c.hasType(ShepherdIDs::CLIP)) {
                    c.setProperty (ShepherdIDs::recording, ShepherdDefaults::recording, nullptr);
                    c.setProperty (ShepherdIDs::willStartRecordingAt, ShepherdDefaults::willStartRecordingAt, nullptr);
                    c.setProperty (ShepherdIDs::willStopRecordingAt, ShepherdDefaults::willStopRecordingAt, nullptr);
                    c.setProperty (ShepherdIDs::playing, ShepherdDefaults::playing, nullptr);
                    c.setProperty (ShepherdIDs::willPlayAt, ShepherdDefaults::willPlayAt, nullptr);
                    c.setProperty (ShepherdIDs::willStopAt, ShepherdDefaults::willStopAt, nullptr);
                    c.setProperty (ShepherdIDs::playheadPositionInBeats, ShepherdDefaults::playheadPosition, nullptr);
                    for (auto se: c) {
                        if (se.hasType(ShepherdIDs::SEQUENCE_EVENT)) {
                            // Do nothing...
                        }
                    }
                }
            }
        }
    }
    
    // Update version
    savedState.setProperty (ShepherdIDs::version, ProjectInfo::versionString , nullptr);
    
    auto xml = std::unique_ptr<juce::XmlElement> (savedState.createXml());
    if (xml == nullptr || ! xml->writeTo(outputFile)) {
        error = "Could not write " + outputFile.getFullPathName();
        return false;
    }

    // The session is not modified anymore (its history is kept)
    commitSessionEdit(true);
    savedSnapshot = currentSnapshot;
    sessionModified = false;
    setSessionFile(outputFile);
    addRecentSession(sessionFile);
    deleteUnusedSessionFiles();
    return true;
}

void Sequencer::deleteUnusedSessionFiles()
{
    // The files in the session's folder that neither the session, its history (undo and redo) nor the copied clips
    // use. Files changed in the last minutes are kept (freezing, recording or downloading may not have finished)
    std::set<juce::String> audioClips, frozen;
    collectSessionAudioFiles (state.getChildWithName(ShepherdIDs::SESSION), audioClips, frozen);
    for (const auto* stack : { &undoStack, &redoStack })
        for (const auto& snapshot : *stack)
            collectSessionAudioFiles (snapshot, audioClips, frozen);
    collectSessionAudioFiles (copiedClip.state, audioClips, frozen);
    for (const auto& copied : copiedSceneClips)
        collectSessionAudioFiles (copied.state, audioClips, frozen);
    const auto recent = juce::Time::getCurrentTime() - juce::RelativeTime::minutes (2);
    for (const auto& [folder, used] : { std::pair { getSessionAudioClipsFolder(), &audioClips }, std::pair { getSessionFreezeFolder(), &frozen } })
        for (const auto& file : folder.findChildFiles (juce::File::findFiles, false))
            if (used->count (file.getFileName()) == 0 && file.getLastModificationTime() < recent)
                file.deleteFile();
}

bool Sequencer::validateAndUpdateStateToLoad(juce::ValueTree& stateToCheck)
{
    // Makes sure that the state VT can be loaded by doing some checks. Also makes changes to it
    // which could be necessary for bakcwards compatiblity (e.g., adding missing properties which were
    // not available in older versions of shepherd, etc
    
    // Check root element type
    if (!stateToCheck.hasType(ShepherdIDs::SESSION)){
        DBG("Root element is not of type SESSION");
        DBG(stateToCheck.toXmlString());
        return false;
    }
    
    // Make sure structure has correct child types
    std::vector<int> numClipsPerTrack = {};
    for (int i=0; i<stateToCheck.getNumChildren(); i++){
        auto firstLevelChild = stateToCheck.getChild(i);
        if (!firstLevelChild.hasType(ShepherdIDs::TRACK)){
            DBG("Session element contains child elements of type other than TRACK");
            return false;
        }
        
        if (firstLevelChild.hasType(ShepherdIDs::TRACK)){
            int nClips = 0;
            for (int j=0; j<firstLevelChild.getNumChildren(); j++){
                auto secondLevelChild = firstLevelChild.getChild(j);
                if (secondLevelChild.hasType("TRACK_AUDIO")){
                    // Audio settings of the track in the native app (TrackAudioEngine), after the clips
                    continue;
                }
                if (!secondLevelChild.hasType(ShepherdIDs::CLIP)){
                    DBG("Track element contains child elements of type other than CLIP");
                    return false;
                }
                
                if (secondLevelChild.hasType(ShepherdIDs::CLIP)){
                    nClips += 1;
                    for (int k=0; k<secondLevelChild.getNumChildren(); k++){
                        auto thirdLevelChild = secondLevelChild.getChild(k);
                        if (!thirdLevelChild.hasType(ShepherdIDs::SEQUENCE_EVENT)){
                            DBG("Clip element contains child elements of type other than SEQUENCE_EVENT");
                            return false;
                        }
                    }
                }
            }
            numClipsPerTrack.push_back(nClips);
        }
    }
    
    // Check that numClipsPerTrack is a vector in which all values are the same number
    for (int i=0; i<numClipsPerTrack.size()-1; i++){
        if (numClipsPerTrack[i] != numClipsPerTrack[i+1]){
            DBG("Inconsistent number of clips per track");
            return false;
        }
    }
    
    return true;
}

void Sequencer::loadSession(juce::ValueTree& stateToLoad)
{
    // Make some checks about the state which is about to be loaded, and if all is fine, proceed loading state
    if (validateAndUpdateStateToLoad(stateToLoad)){
        
        // If sequencer is initialized remove event listeners, etc
        if (sequencerInitialized){
            // If sequencer is playing, first stop playback (give some sleep time so
            // the RT thread has time to be executed and clips set to stop (with note offs sent)
            if (musicalContext->playheadIsPlaying()){ shouldToggleIsPlaying = true; }
            juce::Time::waitForMillisecondCounter(juce::Time::getMillisecondCounter() + 50);

            // Remove current state VT listener
            state.removeListener(this);
        }
        
        // Remove current session state and assign new one
        if (state.getChildWithName(ShepherdIDs::SESSION).isValid()){
            state.removeChild(state.getChildWithName(ShepherdIDs::SESSION), nullptr);
        }
        state.addChild(stateToLoad, 0, nullptr);
        
        // Add state change listener and bind cached properties to state properties
        bindState();
        
        // Initialize musical context
        musicalContext = std::make_unique<MusicalContext>([this]{return getGlobalSettings();}, state.getChildWithName(ShepherdIDs::SESSION));
        const int metronomeMidiChannel = getIntPropertyFromSettingsFile("metronomeMidiChannel");
        if (metronomeMidiChannel >= 1 && metronomeMidiChannel <= 16){  // 0 or -1: not in the settings file
            musicalContext->setMetronomeMidiChannel(metronomeMidiChannel);
        }
        
        // Initialize tracks
        tracks = std::make_unique<TrackList>(state.getChildWithName(ShepherdIDs::SESSION),
                                             [this]{
                                                 return juce::Range<double>{musicalContext->getPlayheadPositionInBeats(), musicalContext->getPlayheadPositionInBeats() + musicalContext->getSliceLengthInBeats()};
                                             },
                                             [this]{
                                                 return getGlobalSettings();
                                             },
                                             [this]{
                                                 return musicalContext.get();
                                             },
                                             [this](juce::String deviceName, HardwareDeviceType type){
                                                 return getHardwareDeviceByName(deviceName, type);
                                             },
                                             [this](juce::String deviceName){
                                                 return getMidiOutputDeviceData(deviceName);
                                             });
        
        resetSessionHistory();

        // Send message to frontend indiating that Shepherd is ready to rock
        sendMessageToController(juce::OSCMessage(ACTION_ADDRESS_STARTED_MESSAGE));  // For new state synchroniser
    } else {
        DBG("ERROR: Could not load session data as it is incompatible or it has inconsistencies...");
        loadNewEmptySession(DEFAULT_NUM_TRACKS, DEFAULT_NUM_SCENES);
    }
}

void Sequencer::loadNewEmptySession(int numTracks, int numScenes)
{
    deleteWorkingFolder();
    setSessionFile(juce::File());
    DBG("Loading new empty state with " << numTracks << " tracks and " << numScenes << " scenes");
    juce::ValueTree stateToLoad = ShepherdHelpers::createDefaultSession(hardwareDevices->getAvailableOutputHardwareDeviceNames(), numTracks, numScenes);
    stateToLoad.setProperty(ShepherdIDs::name, "", nullptr);  // It gets its name when it is saved
    loadSession(stateToLoad);
}

void Sequencer::loadSessionFromFile(const juce::File& file)
{
    juce::ValueTree stateToLoad;
    if (file.existsAsFile()){
        if (auto xml = std::unique_ptr<juce::XmlElement> (juce::XmlDocument::parse (file))){
            DBG("Loading session from: " << file.getFullPathName());
            stateToLoad = juce::ValueTree::fromXml (*xml);
        }
    }
    if (! stateToLoad.isValid()){
        loadNewEmptySession(DEFAULT_NUM_TRACKS, DEFAULT_NUM_SCENES);
        return;
    }
    deleteWorkingFolder();
    // A session in its folder has the folder's name. A file of a session made before session folders is loaded as a
    // new session (its audio files are found where they were), which saving puts in a folder
    setSessionFile(isInSessionFolder(file) ? file : juce::File());
    stateToLoad.setProperty(ShepherdIDs::name, file.getFileNameWithoutExtension(), nullptr);
    if (sessionFile != juce::File())
        addRecentSession(sessionFile);
    loadSession(stateToLoad);
}

void Sequencer::setSessionFile (const juce::File& file)
{
    sessionFile = file;
    state.setProperty(ShepherdIDs::sessionFile, file.getFullPathName(), nullptr);
    if (onSessionFileChanged)
        onSessionFileChanged();
}

void Sequencer::deleteWorkingFolder()
{
    if (workingFolder != juce::File())
        workingFolder.deleteRecursively();
    workingFolder = juce::File();
}

namespace
{
    // Session files in the settings file: paths in the data location are kept relative to it (on iOS, the app's
    // folder changes when it is installed again)
    juce::String settingsPathFor (const juce::File& file, const juce::File& dataLocation)
    {
        return file.isAChildOf (dataLocation) ? file.getRelativePathFrom (dataLocation).replaceCharacter ('\\', '/') : file.getFullPathName();
    }

    juce::File fileFromSettingsPath (const juce::String& path, const juce::File& dataLocation)
    {
        return juce::File::isAbsolutePath (path) ? juce::File (path) : dataLocation.getChildFile (path);
    }
}

juce::Array<juce::File> Sequencer::getRecentSessions()
{
    juce::Array<juce::File> files;
    for (const auto& path : getListStringPropertyFromSettingsFile("recentSessions")){
        const auto file = fileFromSettingsPath(path, getDataLocation());
        if (file.existsAsFile())
            files.addIfNotAlreadyThere(file);
    }
    return files;
}

void Sequencer::addRecentSession (const juce::File& file)
{
    juce::Array<juce::var> paths { settingsPathFor(file, getDataLocation()) };
    for (const auto& other : getRecentSessions())
        if (other != file && paths.size() < maxRecentSessions)
            paths.add(settingsPathFor(other, getDataLocation()));
    setSettingsFileProperty("recentSessions", paths);
}

void Sequencer::forgetRecentSession (const juce::File& file)
{
    juce::Array<juce::var> paths;
    for (const auto& other : getRecentSessions())
        if (other != file)
            paths.add(settingsPathFor(other, getDataLocation()));
    setSettingsFileProperty("recentSessions", paths);
}

juce::File Sequencer::readLastSessionFile()
{
    const auto recent = getRecentSessions();
    return recent.isEmpty() ? juce::File() : recent.getFirst();
}

void Sequencer::moveOldSessionsToSessionFolders()
{
    // Sessions made before session folders ("<name>.xml" in the data location, their audio files in its "audio" and
    // "frozen" folders): each to "sessions/<name>/<name>.xml" with the files it uses. The old files are moved to
    // "old sessions" (the audio folders are left as they are)
    const auto location = getDataLocation();
    std::vector<juce::File> moved;
    auto oldSessions = location.findChildFiles (juce::File::findFiles, false, "*.xml");
    std::sort (oldSessions.begin(), oldSessions.end(), [] (const auto& a, const auto& b) { return a.getLastModificationTime() < b.getLastModificationTime(); });
    for (const auto& file : oldSessions){
        auto xml = juce::XmlDocument::parse (file);
        if (xml == nullptr || ! xml->hasTagName (ShepherdIDs::SESSION.toString()))
            continue;  // Not a session (e.g. the audio device's settings)
        auto name = juce::File::createLegalFileName (file.getFileNameWithoutExtension());
        auto folder = getSessionsFolder().getChildFile (name);
        for (int n = 2; folder.exists(); ++n)
            folder = getSessionsFolder().getChildFile (name + " " + juce::String (n));
        name = folder.getFileName();
        if (! folder.createDirectory())
            continue;
        auto session = juce::ValueTree::fromXml (*xml);
        session.setProperty (ShepherdIDs::name, name, nullptr);
        std::set<juce::String> audioClips, frozen;
        collectSessionAudioFiles (session, audioClips, frozen);
        for (const auto& [names, isFrozen] : { std::pair { &audioClips, false }, std::pair { &frozen, true } })
            for (const auto& fileName : *names){
                const auto source = location.getChildFile (isFrozen ? "frozen" : "audio").getChildFile (fileName);
                const auto destination = folder.getChildFile (isFrozen ? "freeze" : "audio_clips").getChildFile (fileName);
                if (source.existsAsFile() && destination.getParentDirectory().createDirectory())
                    source.copyFileTo (destination);
            }
        const auto newFile = folder.getChildFile (name + ".xml");
        auto newXml = session.createXml();
        if (newXml == nullptr || ! newXml->writeTo (newFile)){
            folder.deleteRecursively();
            continue;
        }
        newFile.setLastModificationTime (file.getLastModificationTime());
        const auto backup = location.getChildFile ("old sessions");
        if (backup.createDirectory())
            file.moveFileTo (backup.getNonexistentChildFile (file.getFileNameWithoutExtension(), ".xml", false));
        moved.push_back (newFile);
        DBG("Moved session " << file.getFullPathName() << " to " << newFile.getFullPathName());
    }
    if (moved.empty())
        return;
    // In the recent sessions (the last one opened, from the old "lastSession.txt", first)
    for (const auto& file : moved)
        addRecentSession (file);
    const auto lastSession = location.getChildFile ("lastSession.txt");
    const auto lastName = lastSession.loadFileAsString().trim();
    for (const auto& file : moved)
        if (lastName.isNotEmpty() && juce::File::createLegalFileName (lastName) == file.getFileNameWithoutExtension())
            addRecentSession (file);
}

juce::String Sequencer::getStringPropertyFromSettingsFile(juce::String propertyName)
{
    juce::String returnValue = "";
    juce::File backendSettingsLocation = getDataLocation().getChildFile("backendSettings").withFileExtension("json");
    if (backendSettingsLocation.existsAsFile()){
        juce::var parsedJson;
        auto result = juce::JSON::parse(backendSettingsLocation.loadFileAsString(), parsedJson);
        if (result.wasOk())
        {
            if (parsedJson.isObject()){
                returnValue = parsedJson.getProperty(propertyName, "").toString();
            }
        }
    }
    return returnValue;
}

int Sequencer::getIntPropertyFromSettingsFile(juce::String propertyName)
{
    int returnValue = -1;
    juce::File backendSettingsLocation = getDataLocation().getChildFile("backendSettings").withFileExtension("json");
    if (backendSettingsLocation.existsAsFile()){
        juce::var parsedJson;
        auto result = juce::JSON::parse(backendSettingsLocation.loadFileAsString(), parsedJson);
        if (result.wasOk())
        {
            if (parsedJson.isObject()){
                returnValue = (int)parsedJson.getProperty(propertyName, "");
            }
        }
    }
    return returnValue;
}

std::vector<juce::String> Sequencer::getListStringPropertyFromSettingsFile(juce::String propertyName)
{
    std::vector<juce::String> returnValue = {};
    juce::File backendSettingsLocation = getDataLocation().getChildFile("backendSettings").withFileExtension("json");
    if (backendSettingsLocation.existsAsFile()){
        juce::var parsedJson;
        auto result = juce::JSON::parse(backendSettingsLocation.loadFileAsString(), parsedJson);
        if (result.wasOk())
        {
            if (parsedJson.isObject()){
                juce::var rawElement = parsedJson.getProperty(propertyName, juce::var());
                if (rawElement.isArray()){
                
                    juce::Array<juce::var>* deviceNames = rawElement.getArray();
                    for (juce::var element: *deviceNames){
                        returnValue.push_back(element.toString());
                    }
                }
            }
        }
    }
    return returnValue;
}

juce::String Sequencer::serliaizeOSCMessage(const juce::OSCMessage& message)
{
    juce::String actionName = message.getAddressPattern().toString();
    juce::StringArray actionParameters = {};
    for (int i=0; i<message.size(); i++){
        if (message[i].isString()){
            actionParameters.add(message[i].getString());
        } else if (message[i].isInt32()){
            actionParameters.add((juce::String)message[i].getInt32());
        } else if (message[i].isFloat32()){
            actionParameters.add((juce::String)message[i].getFloat32());
        }
    }
    juce::String serializedParameters = actionParameters.joinIntoString(SERIALIZATION_SEPARATOR);
    juce::String actionMessage = actionName + ":" + serializedParameters;
    return actionMessage;
}

void Sequencer::sendWSMessage(const juce::OSCMessage& message) {
    #if USE_WS_SERVER
    wsServer.sendToAll([this, &message] { return serliaizeOSCMessage(message).toStdString(); });
    #else
    juce::ignoreUnused(message);
    #endif
}

void Sequencer::sendMessageToController(const juce::OSCMessage& message) {
    sendWSMessage(message);
}

void Sequencer::wsMessageReceived (const juce::String& serializedMessage, ShepherdWebSocketsServer::Connection connection)
{
    // An optional request id first ("#<id> "): the result goes back to the controller that sent it
    juce::String message = serializedMessage;
    juce::String requestId;
    if (message.startsWithChar('#') && message.containsChar(' ')){
        requestId = message.substring(1, message.indexOfChar(' '));
        message = message.fromFirstOccurrenceOf(" ", false, false);
    }
    juce::String action = message.substring(0, message.indexOf(":"));
    juce::String serializedParameters = message.indexOf(":") >= 0 ? message.substring(message.indexOf(":") + 1) : juce::String();
    juce::StringArray actionParameters;
    actionParameters.addTokens (serializedParameters, (juce::String)SERIALIZATION_SEPARATOR, "");
    // Messages arrive on the WebSocket server thread, but the state must only be modified on the message thread
    std::weak_ptr<bool> alive = aliveFlag;
    juce::MessageManager::callAsync ([this, alive, action, actionParameters, requestId, connection] {
        if (alive.lock() == nullptr)
            return;
        ActionCompletion onFinished;
        if (requestId.isNotEmpty()){
            onFinished = [this, alive, requestId, connection] (const ActionResult& result) {
                if (alive.lock() != nullptr)
                    sendActionResult(connection, requestId, result);
            };
        }
        const auto result = performAction (action, actionParameters, onFinished);
        if (requestId.isNotEmpty())
            sendActionResult(connection, requestId, result);  // After the state updates the action caused
    });
}

void Sequencer::sendActionResult (ShepherdWebSocketsServer::Connection connection, const juce::String& requestId, const ActionResult& result)
{
    // /actionResult:<id>;<ok|error|started>;<error text (without ;)>;<result JSON>
    const auto json = result.result.isVoid() || result.result.isUndefined() ? juce::String("{}") : juce::JSON::toString(result.result, true);
    const juce::String message = juce::String(ACTION_ADDRESS_ACTION_RESULT) + ":" + requestId + SERIALIZATION_SEPARATOR + result.statusText()
                               + SERIALIZATION_SEPARATOR + result.error.replaceCharacter(';', ',') + SERIALIZATION_SEPARATOR + json;
    wsServer.sendTo(connection, message.toStdString());
}

ActionResult Sequencer::performAction (const juce::String& action, const juce::StringArray& parameters, ActionCompletion onFinished)
{
    JUCE_ASSERT_MESSAGE_THREAD
    // Edits are grouped into one step of the history until they pause, but only repeats of the same action on the
    // same target (a knob turned, a note dragged): another action starts a new step
    const auto actionKey = action + ";" + parameters[0];
    if (actionKey != lastActionKey && sessionEditPending && ! restoringSession){
        const juce::ScopedLock engineLock (ShepherdHelpers::getEngineLock());  // It asks the clips if they record
        commitSessionEdit(false);
    }
    lastActionKey = actionKey;
    // The audio engine's actions first (without the engine lock: they take it when they need it)
    if (audioActionHandler != nullptr){
        if (auto result = audioActionHandler(action, parameters, onFinished)){
            return *result;
        }
    }
    return processMessageFromController (action, parameters);
}

int Sequencer::getTrackIndexWithUUID (const juce::String& trackUUID)
{
    if (tracks == nullptr || trackUUID.isEmpty())
        return -1;
    for (int i=0; i<tracks->objects.size(); i++){
        if (tracks->objects[i]->getUUID() == trackUUID){
            return i;
        }
    }
    return -1;
}

int Sequencer::getClipIndexWithUUID (int trackIndex, const juce::String& clipUUID)
{
    if (tracks == nullptr || !juce::isPositiveAndBelow(trackIndex, tracks->objects.size()) || clipUUID.isEmpty())
        return -1;
    auto* track = tracks->objects[trackIndex];
    for (int i=0; i<track->getNumberOfClips(); i++){
        if (track->getClipAt(i)->getUUID() == clipUUID){
            return i;
        }
    }
    return -1;
}

juce::MidiBuffer* Sequencer::getTrackLastSliceMidiBuffer (int trackIndex)
{
    if (tracks == nullptr || ! juce::isPositiveAndBelow (trackIndex, tracks->objects.size()))
        return nullptr;
    return tracks->objects[trackIndex]->getLastSliceMidiBuffer();
}

void Sequencer::reportPlayedNotes (int trackIndex, const juce::MidiBuffer& midi, int numSamples)
{
    auto* track = tracks->objects[trackIndex];
    const int clipIndex = watchedClip.load();
    auto* clip = track->getPlayingClip();
    if (clip == nullptr || !juce::isPositiveAndBelow(clipIndex, track->getNumberOfClips()) || track->getClipAt(clipIndex) != clip)
        return;
    juce::Range<double> slice;
    double length = 0.0;
    if (!clip->getLastSliceInClip(slice, length) || length <= 0.0)
        return;
    for (const auto metadata: midi){
        const auto message = metadata.getMessage();
        if (!message.isNoteOnOrOff())
            continue;
        const double beat = std::fmod(slice.getStart() + (double)metadata.samplePosition / juce::jmax(1, numSamples) * slice.getLength(), length);
        playedNotes.push({ message.getNoteNumber(), message.getFloatVelocity(), beat, message.isNoteOn() });
    }
}

Clip* Sequencer::getTrackPlayingClip (int trackIndex)
{
    if (tracks == nullptr || ! juce::isPositiveAndBelow (trackIndex, tracks->objects.size()))
        return nullptr;
    return tracks->objects[trackIndex]->getPlayingClip();
}

Sequencer::CopiedClip Sequencer::copyOfClip (int trackIndex, int clipIndex)
{
    CopiedClip copied;
    if (auto* clip = getClipAt (trackIndex, clipIndex)){
        copied.state = clip->state.createCopy();
        copied.trackUuid = tracks->objects[trackIndex]->getUUID();
        copied.fromAudioTrack = tracks->objects[trackIndex]->isAudioTrack();
        copied.sessionFolder = getSessionFolder();
    }
    return copied;
}

ActionResult Sequencer::pasteClipCopy (const CopiedClip& copied, int trackIndex, int clipIndex)
{
    auto* clip = getClipAt (trackIndex, clipIndex);
    if (clip == nullptr || ! copied.state.isValid())
        return ActionResult::fail ("No clip to paste");
    const bool toAudioTrack = tracks->objects[trackIndex]->isAudioTrack();
    auto state = copied.state;
    // An empty clip (no notes nor audio) is pasted anywhere
    const bool empty = copied.state.getNumChildren() == 0 && copied.state.getProperty (AudioClipIDs::audioFile).toString().isEmpty()
                       && copied.state.getProperty (ShepherdIDs::frozenAudioFile).toString().isEmpty();
    if (empty) {}
    else if (copied.fromAudioTrack && ! toAudioTrack)
        return ActionResult::fail ("Audio clips can't be copied to note clips");
    else if (! copied.fromAudioTrack && toAudioTrack)
    {
        // A frozen note clip: its frozen audio as an audio clip (the file copied to the audio folder), else nothing
        const auto frozenName = copied.state.getProperty (ShepherdIDs::frozenAudioFile).toString();
        auto frozenFile = copied.sessionFolder.getChildFile ("freeze").getChildFile (frozenName);
        if (! frozenFile.existsAsFile())
            frozenFile = findSessionAudioFile (frozenName, true);
        if (frozenName.isEmpty() || ! frozenFile.existsAsFile())
            return ActionResult::fail ("Note clips can't be copied to audio clips");
        const auto audioFile = getSessionAudioClipsFolder().getChildFile (frozenName);
        if (! audioFile.existsAsFile() && ! (audioFile.getParentDirectory().createDirectory() && frozenFile.copyFileTo (audioFile)))
            return ActionResult::fail ("Couldn't copy the frozen audio");
        const double multiplier = copied.state.getProperty (ShepherdIDs::bpmMultiplier, ShepherdDefaults::bpmMultiplier);
        const double bpm = copied.state.getProperty (ShepherdIDs::frozenBpm, musicalContext->getBpm() * multiplier);  // Clips frozen before frozenBpm: the tempo now
        state = juce::ValueTree (ShepherdIDs::CLIP);
        for (const auto& id : { ShepherdIDs::uuid, ShepherdIDs::name, ShepherdIDs::clipLengthInBeats, ShepherdIDs::bpmMultiplier, ShepherdIDs::currentQuantizationStep, ShepherdIDs::wrapEventsAcrossClipLoop })
            if (copied.state.hasProperty (id))
                state.setProperty (id, copied.state.getProperty (id), nullptr);
        state.setProperty (AudioClipIDs::audioFile, frozenName, nullptr);
        state.setProperty (AudioClipIDs::audioBpm, std::round (bpm * 100.0) / 100.0, nullptr);
        state.setProperty (AudioClipIDs::audioFollowTempo, true, nullptr);
    }
    // Copied from another session: the audio files it uses are copied to this session's folder
    if (copied.sessionFolder != juce::File() && copied.sessionFolder != getSessionFolder())
    {
        for (const auto& [id, subfolder] : { std::pair { AudioClipIDs::audioFile, "audio_clips" }, std::pair { ShepherdIDs::frozenAudioFile, "freeze" } })
        {
            const auto name = state.getProperty (id).toString();
            const auto source = copied.sessionFolder.getChildFile (subfolder).getChildFile (name);
            const auto destination = getSessionFolder().getChildFile (subfolder).getChildFile (name);
            if (name.isNotEmpty() && source.existsAsFile() && ! destination.existsAsFile()
                && ! (destination.getParentDirectory().createDirectory() && source.copyFileTo (destination)))
                return ActionResult::fail ("Couldn't copy the clip's audio");
        }
    }
    const juce::ScopedLock engineLock (ShepherdHelpers::getEngineLock());
    clip->pasteFromClipState (state, copied.trackUuid == tracks->objects[trackIndex]->getUUID());
    return ActionResult::ok();
}

void Sequencer::copyClip (int trackIndex, int clipIndex)
{
    JUCE_ASSERT_MESSAGE_THREAD
    copiedClip = copyOfClip (trackIndex, clipIndex);
}

ActionResult Sequencer::pasteClip (int trackIndex, int clipIndex)
{
    JUCE_ASSERT_MESSAGE_THREAD
    return pasteClipCopy (copiedClip, trackIndex, clipIndex);
}

ActionResult Sequencer::copyClipTo (int fromTrackIndex, int fromClipIndex, int toTrackIndex, int toClipIndex)
{
    JUCE_ASSERT_MESSAGE_THREAD
    return pasteClipCopy (copyOfClip (fromTrackIndex, fromClipIndex), toTrackIndex, toClipIndex);
}

void Sequencer::copySceneClips (int sceneIndex)
{
    JUCE_ASSERT_MESSAGE_THREAD
    copiedSceneClips.clear();
    if (tracks == nullptr)
        return;
    for (int t = 0; t < tracks->objects.size(); ++t)
        copiedSceneClips.push_back (copyOfClip (t, sceneIndex));
}

ActionResult Sequencer::pasteSceneClips (int sceneIndex)
{
    JUCE_ASSERT_MESSAGE_THREAD
    juce::StringArray notPasted;
    juce::String reason;
    for (int t = 0; t < (int) copiedSceneClips.size(); ++t)
    {
        const auto result = pasteClipCopy (copiedSceneClips[(size_t) t], t, sceneIndex);
        if (result.isError() && copiedSceneClips[(size_t) t].state.isValid())
        {
            notPasted.add (juce::String (t + 1));
            reason = result.error;
        }
    }
    if (notPasted.isEmpty())
        return ActionResult::ok();
    return ActionResult::fail ((notPasted.size() == 1 ? "Track " : "Tracks ") + notPasted.joinIntoString (", ")
                               + " not pasted: " + reason.substring (0, 1).toLowerCase() + reason.substring (1));
}

Clip* Sequencer::getClipAt (int trackIndex, int clipIndex)
{
    if (tracks == nullptr || ! juce::isPositiveAndBelow (trackIndex, tracks->objects.size()))
        return nullptr;
    auto* track = tracks->objects[trackIndex];
    if (! juce::isPositiveAndBelow (clipIndex, track->getNumberOfClips()))
        return nullptr;
    return track->getClipAt (clipIndex);
}

int Sequencer::getTrackMidiOutputChannel (int trackIndex)
{
    if (tracks == nullptr || ! juce::isPositiveAndBelow (trackIndex, tracks->objects.size()))
        return 1;
    return tracks->objects[trackIndex]->getMidiOutputChannel();
}

void Sequencer::setTrackSendsMidiToOutputDevice (int trackIndex, bool shouldSend)
{
    const juce::ScopedLock engineLock (ShepherdHelpers::getEngineLock());
    if (tracks != nullptr && juce::isPositiveAndBelow (trackIndex, tracks->objects.size()))
        tracks->objects[trackIndex]->setSendMidiToOutputDevice (shouldSend);
}

void Sequencer::setTrackIsAudio (int trackIndex, bool isAudio)
{
    const juce::ScopedLock engineLock (ShepherdHelpers::getEngineLock());
    if (tracks != nullptr && juce::isPositiveAndBelow (trackIndex, tracks->objects.size()))
        tracks->objects[trackIndex]->setAudioTrack (isAudio);
}

bool Sequencer::trackMonitorsInput (int trackIndex)
{
    return tracks != nullptr && juce::isPositiveAndBelow (trackIndex, tracks->objects.size())
        && tracks->objects[trackIndex]->inputMonitoringEnabled();
}

void Sequencer::initializeWS() {
    wsServer.setSequencerPointer(this);
    wsServer.setAllowOtherDevices(getIntPropertyFromSettingsFile("allowOtherDevicesToConnect") == 1);
    wsServer.start();
}

void Sequencer::setWebSocketsAllowOtherDevices (bool shouldAllow)
{
    wsServer.setAllowOtherDevices(shouldAllow);
    setSettingsFileProperty("allowOtherDevicesToConnect", shouldAllow);  // Kept in the settings file
}

void Sequencer::setPushClockOutput (const juce::String& deviceName)
{
    JUCE_ASSERT_MESSAGE_THREAD
    if (deviceName == pushClockOutputName)
        return;
    const juce::ScopedLock engineLock (ShepherdHelpers::getEngineLock());
    pushClockOutputName = deviceName;
    shouldStartSendingPushMidiClockBurst = true;
    initializeMIDIOutputs();  // Opens it (or tries again later)
}

void Sequencer::setSettingsFileProperty (const juce::String& name, const juce::var& value)
{
    auto file = getDataLocation().getChildFile("backendSettings").withFileExtension("json");
    juce::var json = file.existsAsFile() ? juce::JSON::parse(file) : juce::var(new juce::DynamicObject());
    if (! json.isObject())
        return;  // A file that doesn't parse is left as it is
    json.getDynamicObject()->setProperty(name, value);
    file.replaceWithText(juce::JSON::toString(json));
}

bool Sequencer::midiOutputDeviceAlreadyInitialized(const juce::String& deviceName)
{
    for (auto deviceData: midiOutDevices){
        if (deviceData != nullptr && deviceData->name == deviceName){
            // If device already initialized, early return
            return true;
        }
        if (deviceName == INTERNAL_OUTPUT_MIDI_DEVICE_NAME && deviceData->name == deviceName){
            // If device name is INTERNAL_OUTPUT_MIDI_DEVICE_NAME, early return
            return true;
        }
    }
    return false;
}

bool Sequencer::midiInputDeviceAlreadyInitialized(const juce::String& deviceName)
{
    for (auto deviceData: midiInDevices){
        if (deviceData != nullptr && deviceData->name == deviceName){
            // If device already initialized, early return
            return true;
        }
    }
    return false;
}

void Sequencer::initializeMIDIInputs()
{
    JUCE_ASSERT_MESSAGE_THREAD
    
    std::cout << "Initializing MIDI input devices" << std::endl;
    
    lastTimeMidiInputInitializationAttempted = juce::Time::getMillisecondCounter();
    
    bool someFailedInitialization = false;
    
    // Initialize all MIDI devices required by available hardware devices (also re-initialize those that have been already initialized)
    for (auto hwDevice: hardwareDevices->objects){
        if (hwDevice->isTypeInput()){
            if (!midiInputDeviceAlreadyInitialized(hwDevice->getMidiInputDeviceName())){
                // If device has not been initialized, initialize it and add it to midiInDevices
                auto midiDeviceData = initializeMidiInputDevice(hwDevice->getMidiInputDeviceName());
                if (midiDeviceData == nullptr) {
                    DBG("Failed to initialize input MIDI device for hardware device: " << hwDevice->getMidiInputDeviceName());
                    someFailedInitialization = true;
                } else {
                    midiInDevices.add(midiDeviceData);
                }
            } else if (hwDevice->getMidiInputDeviceName() != ON_SCREEN_KEYBOARD_MIDI_DEVICE_NAME) {
                // If device is already initialized, then re-initialize it and replace existing one
                auto initializedMidiDevice = getMidiInputDeviceData(hwDevice->getMidiInputDeviceName());
                
                for (int i=0; i<midiInDevices.size(); i++){
                    if (midiInDevices[i] != nullptr) {
                        if (midiInDevices[i]->identifier == initializedMidiDevice->identifier){
                            midiInDevices[i]->device->stop();
                            midiInDevices[i]->device.reset();  // Closed before its collector goes away
                            auto reinitializedMidiDeviceData = initializeMidiInputDevice(hwDevice->getMidiInputDeviceName());
                            if (reinitializedMidiDeviceData == nullptr)
                                someFailedInitialization = true;
                            midiInDevices.set(i, reinitializedMidiDeviceData);
                            break;
                        }
                    }                    
                }
            }
        }
    }
    
    // Remove elements from midiInDevices that could be remaining null pointers of previous sessions
    for (int i=midiInDevices.size() - 1; i>=0; i--){
        if (midiInDevices[i] == nullptr){
            midiInDevices.remove(i);
        }
    }
    
    for (auto device: midiInDevices){
        std::cout << "- " << device->name << std::endl;
    }
    
    if (!someFailedInitialization) shouldTryInitializeMidiInputs = false;
}

void Sequencer::initializeMIDIOutputs()
{
    JUCE_ASSERT_MESSAGE_THREAD
    
    std::cout << "Initializing MIDI output devices" << std::endl;
    
    lastTimeMidiOutputInitializationAttempted = juce::Time::getMillisecondCounter();
    
    bool someFailedInitialization = false;
    
    // Initialize all MIDI devices required by available hardware devices
    for (auto hwDevice: hardwareDevices->objects){
        if (hwDevice->isTypeOutput()){
            if (!midiOutputDeviceAlreadyInitialized(hwDevice->getMidiOutputDeviceName())){
                auto midiDeviceData = initializeMidiOutputDevice(hwDevice->getMidiOutputDeviceName());
                if (midiDeviceData == nullptr) {
                    DBG("Failed to initialize output MIDI device for hardware device: " << hwDevice->getMidiOutputDeviceName());
                    someFailedInitialization = true;
                } else {
                    midiOutDevices.add(midiDeviceData);
                }
            }
        }
    }
    
    // Initialize midi output devices used for clock
    for (auto midiDeviceName: sendMidiClockMidiDeviceNames){
        if (!midiOutputDeviceAlreadyInitialized(midiDeviceName)){
            auto midiDeviceData = initializeMidiOutputDevice(midiDeviceName);
            if (midiDeviceData == nullptr) {
                DBG("Failed to initialize midi device for clock: " << midiDeviceName);
                someFailedInitialization = true;
            } else {
                midiOutDevices.add(midiDeviceData);
            }
        }
    }
    
    // Init metronome decice
    if (!midiOutputDeviceAlreadyInitialized(sendMetronomeMidiDeviceName)){
        auto midiDeviceData = initializeMidiOutputDevice(sendMetronomeMidiDeviceName);
        if (midiDeviceData == nullptr) {
            DBG("Failed to initialize midi device for metronome: " << sendMetronomeMidiDeviceName);
            someFailedInitialization = true;
        } else {
            midiOutDevices.add(midiDeviceData);
        }
    }
    
    // Initialize Push midi output (used for sending clock messages to push and sync animations with Shepherd tempo)
    juce::String pushMidiOutDeviceName = pushClockOutputName.isNotEmpty() ? pushClockOutputName : getStringPropertyFromSettingsFile("pushClockDeviceName");
    sendPushLikeMidiClockBursts = false;
    sendPushMidiClockDeviceNames.clear();
    if (pushMidiOutDeviceName != ""){
        sendPushLikeMidiClockBursts = true;  // Enable sending of push-like midi clock bursts to device indicated
        sendPushMidiClockDeviceNames = {pushMidiOutDeviceName};
        if (!midiOutputDeviceAlreadyInitialized(pushMidiOutDeviceName)){
            auto pushMidiDevice = initializeMidiOutputDevice(pushMidiOutDeviceName);
            if (pushMidiDevice == nullptr) {
                DBG("Failed to initialize push midi device: " << pushMidiOutDeviceName);
                someFailedInitialization = true;
            } else {
                midiOutDevices.add(pushMidiDevice);
            }
        }
    }
    
    // Remove elements from midiOutDevices that could be remaining null pointers of previous sessions
    for (int i=midiOutDevices.size() - 1; i>=0; i--){
        if (midiOutDevices[i] == nullptr){
            midiOutDevices.remove(i);
        }
    }
    
    for (auto device: midiOutDevices){
        std::cout << "- " << device->name << std::endl;
    }
    
    if (!someFailedInitialization) shouldTryInitializeMidiOutputs = false;
}

MidiOutputDeviceData* Sequencer::initializeMidiOutputDevice(juce::String deviceName)
{
    JUCE_ASSERT_MESSAGE_THREAD
    
    if (deviceName == INTERNAL_OUTPUT_MIDI_DEVICE_NAME){
        // If trying to initialize the internal device name, we create a MidiOutputDeviceData object without an actual midi device
        MidiOutputDeviceData* deviceData = new MidiOutputDeviceData();
        deviceData->buffer.ensureSize(MIDI_BUFFER_MIN_BYTES);
        deviceData->identifier = INTERNAL_OUTPUT_MIDI_DEVICE_NAME;
        deviceData->name = INTERNAL_OUTPUT_MIDI_DEVICE_NAME;
        deviceData->device = nullptr;  // Set device to nullptr as this is an internal device and does not correspond to any real midi device
        return deviceData;
    }
    
    auto midiOutputs = juce::MidiOutput::getAvailableDevices();
    juce::String outDeviceIdentifier = "";
    for (int i=0; i<midiOutputs.size(); i++){
        if (midiOutputs[i].name == deviceName){
            outDeviceIdentifier = midiOutputs[i].identifier;
        }
    }
    
    MidiOutputDeviceData* deviceData = new MidiOutputDeviceData();
    deviceData->buffer.ensureSize(MIDI_BUFFER_MIN_BYTES);
    deviceData->identifier = outDeviceIdentifier;
    deviceData->name = deviceName;
    deviceData->device = juce::MidiOutput::openDevice(outDeviceIdentifier);
    if (deviceData->device != nullptr){
        return deviceData;
    } else {
        delete deviceData; // Delete created MidiOutputDeviceData to avoid memory leaks with created buffer
        std::cout << "- ERROR " << deviceName << ". Available MIDI OUT devices: ";
        for (int i=0; i<midiOutputs.size(); i++){
            std::cout << midiOutputs[i].name << ((i != (midiOutputs.size() - 1)) ? ", ": "");
        }
        std::cout << std::endl;
        return nullptr;
    }
}

void Sequencer::setInfoNodeProperty (const juce::Identifier& nodeType, const juce::Identifier& property, const juce::var& value)
{
    JUCE_ASSERT_MESSAGE_THREAD
    auto node = state.getChildWithName(nodeType);
    if (!node.isValid()){
        node = juce::ValueTree(nodeType);
        state.appendChild(node, nullptr);
    }
    const auto text = juce::JSON::toString(value, true);
    if (node[property].toString() != text){
        node.setProperty(property, text, nullptr);
    }
}

void Sequencer::updateMidiPortsNode()
{
    // The ports, and whether a hardware device uses them
    juce::StringArray usedInputs, usedOutputs;
    if (auto* devices = getHardwareDeviceDefinitions().getArray()){
        for (const auto& device: *devices){
            usedInputs.add(device.getProperty("midiInputDeviceName", "").toString());
            usedOutputs.add(device.getProperty("midiOutputDeviceName", "").toString());
        }
    }
    auto list = [] (const juce::Array<juce::MidiDeviceInfo>& ports, const juce::StringArray& used)
    {
        juce::Array<juce::var> array;
        for (const auto& port: ports){
            auto* object = new juce::DynamicObject();
            object->setProperty("name", port.name);
            object->setProperty("identifier", port.identifier);
            object->setProperty("used", used.contains(port.name));
            array.add(juce::var(object));
        }
        return juce::var(array);
    };
    setInfoNodeProperty(ShepherdIDs::MIDI_PORTS, "inputs", list(juce::MidiInput::getAvailableDevices(), usedInputs));
    setInfoNodeProperty(ShepherdIDs::MIDI_PORTS, "outputs", list(juce::MidiOutput::getAvailableDevices(), usedOutputs));
}

void Sequencer::reopenChangedMidiDevices()
{
    JUCE_ASSERT_MESSAGE_THREAD
    updateMidiPortsNode();
    
    // Called with the engine lock held. The opened devices whose port is no longer there (or is another one with the
    // same name) are closed and removed, then the devices the hardware devices need are opened again (the ones that
    // can't be opened now are tried again every 2 seconds, see timerCallback).
    const auto availableOutputs = juce::MidiOutput::getAvailableDevices();
    const auto availableInputs = juce::MidiInput::getAvailableDevices();
    auto isAvailable = [] (const juce::Array<juce::MidiDeviceInfo>& available, const juce::String& name, const juce::String& identifier)
    {
        return std::any_of (available.begin(), available.end(), [&] (const auto& info) { return info.name == name && info.identifier == identifier; });
    };
    
    bool outputsChanged = false;
    for (int i=midiOutDevices.size() - 1; i>=0; i--){
        auto* deviceData = midiOutDevices[i];
        if (deviceData == nullptr || deviceData->name == INTERNAL_OUTPUT_MIDI_DEVICE_NAME) continue;
        if (!isAvailable (availableOutputs, deviceData->name, deviceData->identifier)){
            std::cout << "MIDI output device gone or changed: " << deviceData->name << std::endl;
            midiOutDevices.remove(i);
            outputsChanged = true;
        }
    }
    
    bool inputsChanged = false;
    for (int i=midiInDevices.size() - 1; i>=0; i--){
        auto* deviceData = midiInDevices[i];
        if (deviceData == nullptr || deviceData->name == ON_SCREEN_KEYBOARD_MIDI_DEVICE_NAME) continue;
        if (!isAvailable (availableInputs, deviceData->name, deviceData->identifier)){
            std::cout << "MIDI input device gone or changed: " << deviceData->name << std::endl;
            if (deviceData->device != nullptr){
                deviceData->device->stop();
                deviceData->device.reset();  // Closed before its collector goes away
            }
            midiInDevices.remove(i);
            inputsChanged = true;
        }
    }
    
    // Open the missing ones now (a device that was not connected before may be there now)
    if (outputsChanged || shouldTryInitializeMidiOutputs){
        initializeMIDIOutputs();
    }
    if (inputsChanged || shouldTryInitializeMidiInputs){
        initializeMIDIInputs();
    }
}

MidiOutputDeviceData* Sequencer::getMidiOutputDeviceData(juce::String deviceName)
{
    for (auto deviceData: midiOutDevices){
        if (deviceData != nullptr && deviceData->name == deviceName){
            return deviceData;
        }
    }
    // If function did not yet return, it means the requested output device has not yet been initialized
    // Set a flag so the device gets initialized in the message thread and return null pointer.
    // NOTE: we could check if we're in the message thread and, if this is the case, initialize the device
    // instead of setting a flag, but this optimization is probably not necessary.
    shouldTryInitializeMidiOutputs = true;
    return nullptr;
}

MidiInputDeviceData* Sequencer::initializeMidiInputDevice(juce::String deviceName)
{
    JUCE_ASSERT_MESSAGE_THREAD
    
    if (deviceName == ON_SCREEN_KEYBOARD_MIDI_DEVICE_NAME){
        // The native UI's keyboard: a MidiInputDeviceData without an actual midi device, whose collector receives the
        // messages from addOnScreenKeyboardMessage
        MidiInputDeviceData* deviceData = new MidiInputDeviceData();
        deviceData->buffer.ensureSize(MIDI_BUFFER_MIN_BYTES);
        deviceData->collector.ensureStorageAllocated(MIDI_BUFFER_MIN_BYTES);
        deviceData->identifier = ON_SCREEN_KEYBOARD_MIDI_DEVICE_NAME;
        deviceData->name = ON_SCREEN_KEYBOARD_MIDI_DEVICE_NAME;
        deviceData->device = nullptr;
        if (sampleRate > 0){
            deviceData->collector.reset(sampleRate);
        }
        return deviceData;
    }
    
    auto midiInputs = juce::MidiInput::getAvailableDevices();
    juce::String inDeviceIdentifier = "";
    for (int i=0; i<midiInputs.size(); i++){
        if (midiInputs[i].name == deviceName){
            inDeviceIdentifier = midiInputs[i].identifier;
        }
    }
    
    MidiInputDeviceData* deviceData = new MidiInputDeviceData();
    deviceData->buffer.ensureSize(MIDI_BUFFER_MIN_BYTES);
    deviceData->collector.ensureStorageAllocated(MIDI_BUFFER_MIN_BYTES);
    deviceData->identifier = inDeviceIdentifier;
    deviceData->name = deviceName;
    deviceData->device = juce::MidiInput::openDevice(inDeviceIdentifier, &deviceData->collector);
    if (sampleRate > 0){
        // If sample rate has already been set (this is a midi in device being initialized of late), then use if to reset collectpr
        deviceData->collector.reset(sampleRate);
    }
    
    if (deviceData->device != nullptr){
        deviceData->device->start();
        return deviceData;
    } else {
        delete deviceData; // Delete created MidiInputDeviceData to avoid memory leaks with created buffer
        std::cout << "- ERROR " << deviceName << ". Available MIDI IN devices: ";
        for (int i=0; i<midiInputs.size(); i++){
            std::cout << midiInputs[i].name << ((i != (midiInputs.size() - 1)) ? ", ": "");
        }
        std::cout << std::endl;
        return nullptr;
    }
}

MidiInputDeviceData* Sequencer::getMidiInputDeviceData(juce::String deviceName)
{
    for (auto deviceData: midiInDevices){
        if (deviceData != nullptr && deviceData->name == deviceName){
            return deviceData;
        }
    }
    // If function did not yet return, it means the requested input device has not yet been initialized
    // Set a flag so the device gets initialized in the message thread and return null pointer.
    // NOTE: we could check if we're in the message thread and, if this is the case, initialize the device
    // instead of setting a flag, but this optimization is probably not necessary.
    shouldTryInitializeMidiInputs = true;
    return nullptr;
}

void Sequencer::addOnScreenKeyboardMessage(const juce::MidiMessage& message)
{
    JUCE_ASSERT_MESSAGE_THREAD
    if (sampleRate <= 0){
        return;  // The collectors are reset when the audio starts (they need the sample rate)
    }
    for (auto deviceData: midiInDevices){
        if (deviceData != nullptr && deviceData->name == ON_SCREEN_KEYBOARD_MIDI_DEVICE_NAME){
            auto timedMessage = message;
            timedMessage.setTimeStamp(juce::Time::getMillisecondCounterHiRes() * 0.001);
            deviceData->collector.addMessageToQueue(timedMessage);
            return;
        }
    }
}

void Sequencer::previewNote(int trackIndex, int note, float velocity, double durationInBeats)
{
    JUCE_ASSERT_MESSAGE_THREAD
    if (tracks == nullptr || !juce::isPositiveAndBelow(trackIndex, juce::jmin(tracks->objects.size(), (int)previewNotes.size()))
        || !juce::isPositiveAndBelow(note, 128) || sampleRate <= 0){
        return;
    }
    const juce::ScopedLock engineLock (ShepherdHelpers::getEngineLock());
    auto& preview = previewNotes[(size_t)trackIndex];
    if (preview.note >= 0 && preview.started){
        // The note the track is previewing stops before the new one
        preview.noteToStop = preview.note;
        preview.channelToStop = preview.channel;
    }
    const double bpm = juce::jmax(1.0, musicalContext->getBpm());
    preview.note = note;
    preview.channel = tracks->objects[trackIndex]->getMidiOutputChannel();
    preview.velocity = juce::jlimit(0.01f, 1.0f, velocity);
    preview.started = false;
    preview.samplesLeft = juce::jmax((juce::int64)1, (juce::int64)(juce::jmax(0.05, durationInBeats) * 60.0 / bpm * sampleRate));
}

void Sequencer::renderPreviewNotes(int sliceNumSamples)
{
    for (int t = 0; t < juce::jmin(tracks->objects.size(), (int)previewNotes.size()); t++){
        auto& preview = previewNotes[(size_t)t];
        if (preview.noteToStop < 0 && preview.note < 0){
            continue;
        }
        auto* buffer = tracks->objects[t]->getLastSliceMidiBuffer();
        if (preview.noteToStop >= 0){
            buffer->addEvent(juce::MidiMessage::noteOff(preview.channelToStop, preview.noteToStop), 0);
            preview.noteToStop = -1;
        }
        if (preview.note < 0){
            continue;
        }
        if (!preview.started){
            buffer->addEvent(juce::MidiMessage::noteOn(preview.channel, preview.note, preview.velocity), 0);
            preview.started = true;
        }
        if (preview.samplesLeft < sliceNumSamples){
            buffer->addEvent(juce::MidiMessage::noteOff(preview.channel, preview.note), (int)preview.samplesLeft);
            preview.note = -1;
        } else {
            preview.samplesLeft -= sliceNumSamples;
        }
    }
}

void Sequencer::collectorsRetrieveLatestBlockOfMessages(int sliceNumSamples)
{
    for (auto deviceData: midiInDevices){
        if (deviceData != nullptr){
            deviceData->collector.removeNextBlockOfMessages (deviceData->buffer, sliceNumSamples);
        }
    }
}

void Sequencer::resetMidiInCollectors(double sampleRate)
{
    for (auto deviceData: midiInDevices){
        if (deviceData != nullptr){
            deviceData->collector.reset(sampleRate);
        }
    }
}

void Sequencer::clearMidiDeviceInputBuffers()
{
    for (auto deviceData: midiInDevices){
        if (deviceData != nullptr){
            deviceData->buffer.clear();
        }
    }
}


void Sequencer::clearMidiDeviceOutputBuffers()
{
    for (auto deviceData: midiOutDevices){
        if (deviceData != nullptr){
            deviceData->buffer.clear();
        }
    }
}

void Sequencer::clearMidiTrackBuffers()
{
    for (auto track: tracks->objects){
        track->clearMidiBuffers();
    }
}

void Sequencer::sendMidiDeviceOutputBuffers()
{
    for (auto deviceData: midiOutDevices){
        if (deviceData != nullptr && deviceData->name != INTERNAL_OUTPUT_MIDI_DEVICE_NAME){
            deviceData->device->sendBlockOfMessagesNow(deviceData->buffer);
        }
    }
}

void Sequencer::writeMidiToDevicesMidiBuffer(juce::MidiBuffer& buffer, std::vector<juce::String> midiOutDeviceNames)
{
    for (auto deviceName: midiOutDeviceNames){
        auto deviceData = getMidiOutputDeviceData(deviceName);
        if (deviceData != nullptr){
            auto bufferToWrite = &deviceData->buffer;
            if (bufferToWrite != nullptr){
                if (buffer.getNumEvents() > 0){
                    bufferToWrite->addEvents(buffer, 0, samplesPerSlice, 0);
                }
            }
        }
    }
}

void Sequencer::initializeHardwareDevices()
{
    juce::ValueTree hardwareDevicesState (ShepherdIDs::HARDWARE_DEVICES);
    
    // Initialize INPUT and OUTPUT hardware devices from the definitions file
    juce::File hardwareDeviceDefinitionsLocation = getDataLocation().getChildFile("hardwareDevices").withFileExtension("json");
    if (hardwareDeviceDefinitionsLocation.existsAsFile()){
        std::cout << "Initializing Hardware Devices from JSON file" << std::endl;
        juce::var parsedJson;
        auto result = juce::JSON::parse(hardwareDeviceDefinitionsLocation.loadFileAsString(), parsedJson);
        if (!result.wasOk())
        {
            std::cout << "Error parsing JSON: " + result.getErrorMessage() << std::endl;
        } else {
            // At the top level, the JSON file should be an array
            if (!parsedJson.isArray()){
                std::cout << "Devices configuration file has wrong contents or can't be read. Are permissions granted to access the file?" << std::endl;
            } else {
                for (int i=0; i<parsedJson.size(); i++){
                    // Each element in the array should be an object element with the properties needed to create the hardware device
                    juce::var deviceInfo = parsedJson[i];
                    if (!parsedJson.isObject()){
                        std::cout << "Devices configuration file has wrong contents or can't be read." << std::endl;
                        continue;
                    }
                    juce::String type = deviceInfo.getProperty("type", "output").toString();
                    juce::String name = deviceInfo.getProperty("name", "NoName").toString();
                    juce::String shortName = deviceInfo.getProperty("shortName", name).toString();
                    if (type == "output"){
                        juce::String midiOutDeviceName = deviceInfo.getProperty("midiOutputDeviceName", "NoMIDIOutDevice").toString();
                        int midiChannel = (int)deviceInfo.getProperty("midiChannel", "NoMIDIOutDevice");
                        auto device = ShepherdHelpers::createOutputHardwareDevice(name, shortName, midiOutDeviceName, midiChannel);
                        // Optional: the audio interface inputs where the device's audio comes in (e.g. "1-2" or "3"),
                        // used to mix it in the native app
                        device.setProperty(ShepherdIDs::audioInputChannels, deviceInfo.getProperty("audioInputChannels", "").toString(), nullptr);
                        // Optional: MPE ("mpe": true), and its number of member channels (default 15)
                        device.setProperty(ShepherdIDs::mpe, (bool) deviceInfo.getProperty("mpe", false), nullptr);
                        device.setProperty(ShepherdIDs::mpeMemberChannels, (int) deviceInfo.getProperty("mpeMemberChannels", MpeConverter::maxMemberChannels), nullptr);
                        hardwareDevicesState.addChild(device, -1, nullptr);
                    } else if (type == "input"){
                        juce::String midiInDeviceName = deviceInfo.getProperty("midiInputDeviceName", "NoMIDIInDevice").toString();
                        bool controlChangeMessagesAreRelative = (bool)deviceInfo.getProperty("controlChangeMessagesAreRelative", ShepherdDefaults::controlChangeMessagesAreRelative);
                        int allowedMidiInputChannel = (int)deviceInfo.getProperty("allowedMidiInputChannel", ShepherdDefaults::allowedMidiInputChannel);
                        bool allowNoteMessages = (bool)deviceInfo.getProperty("allowNoteMessages", ShepherdDefaults::allowNoteMessages);
                        bool allowControllerMessages = (bool)deviceInfo.getProperty("allowControllerMessages", ShepherdDefaults::allowControllerMessages);
                        bool allowPitchBendMessages = (bool)deviceInfo.getProperty("allowPitchBendMessages", ShepherdDefaults::allowPitchBendMessages);
                        bool allowAftertouchMessages = (bool)deviceInfo.getProperty("allowAftertouchMessages", ShepherdDefaults::allowAftertouchMessages);
                        bool allowChannelPressureMessages = (bool)deviceInfo.getProperty("allowChannelPressureMessages", ShepherdDefaults::allowChannelPressureMessages);
                        juce::String notesMapping = deviceInfo.getProperty("notesMapping", "").toString(); // Empty string will be standard 1-128 mapping
                        juce::String controlChangeMapping = deviceInfo.getProperty("controlChangeMapping", "").toString(); // Empty string will be standard 1-128 mapping
                        auto inputDevice = ShepherdHelpers::createInputHardwareDevice(name,
                                                                                         shortName,
                                                                                         midiInDeviceName,
                                                                                         controlChangeMessagesAreRelative,
                                                                                         allowedMidiInputChannel,
                                                                                         allowNoteMessages,
                                                                                         allowControllerMessages,
                                                                                         allowPitchBendMessages,
                                                                                         allowAftertouchMessages,
                                                                                         allowChannelPressureMessages,
                                                                                         notesMapping,
                                                                                         controlChangeMapping);
                        // Optional: the controller sends MPE ("mpe": true; also detected when it sends an MPE Configuration Message)
                        inputDevice.setProperty(ShepherdIDs::mpe, (bool) deviceInfo.getProperty("mpe", false), nullptr);
                        hardwareDevicesState.addChild(inputDevice, -1, nullptr);
                    }
                }
            }
        }
    } else {
        std::cout << "No hardware devices configuration file found at " << hardwareDeviceDefinitionsLocation.getFullPathName() << std::endl;
        std::cout << "There will be no MIDI going in and out if there are no hardware devices defined :) " << std::endl;
    }
    
    #if CREATE_INTERNAL_HW_OUTPUT_DEVICES
    // Now add internal output devices for midi channels 1-16
    for (int channel=1; channel<=16; channel++){
        hardwareDevicesState.addChild(ShepherdHelpers::createOutputHardwareDevice("Internal ch " + (juce::String)channel,
                                                                                  "Int" + (juce::String)channel,
                                                                                  INTERNAL_OUTPUT_MIDI_DEVICE_NAME,
                                                                                  channel), -1, nullptr);
    }
    #endif
    
    #if SHEPHERD_NATIVE_UI
    // The on-screen keyboard of the native UI, as an input device
    hardwareDevicesState.addChild(ShepherdHelpers::createInputHardwareDevice("On-screen keyboard",
                                                                             "Keys",
                                                                             ON_SCREEN_KEYBOARD_MIDI_DEVICE_NAME,
                                                                             ShepherdDefaults::controlChangeMessagesAreRelative,
                                                                             ShepherdDefaults::allowedMidiInputChannel,
                                                                             ShepherdDefaults::allowNoteMessages,
                                                                             ShepherdDefaults::allowControllerMessages,
                                                                             ShepherdDefaults::allowPitchBendMessages,
                                                                             ShepherdDefaults::allowAftertouchMessages,
                                                                             ShepherdDefaults::allowChannelPressureMessages,
                                                                             "",
                                                                             ""), -1, nullptr);
    #endif
    
    // Now do create the actual HardwareDevice objects
    if (state.getChildWithName(ShepherdIDs::HARDWARE_DEVICES).isValid()){
        // Remove existing child (if any?)
        state.removeChild(state.getChildWithName(ShepherdIDs::HARDWARE_DEVICES), nullptr);
    }
    state.addChild(hardwareDevicesState, -1, nullptr);
    hardwareDevices = std::make_unique<HardwareDeviceList>(state.getChildWithName(ShepherdIDs::HARDWARE_DEVICES),
                                                           [this](juce::String deviceName){return getMidiOutputDeviceData(deviceName);},
                                                           [this](juce::String deviceName){return getMidiInputDeviceData(deviceName);}
                                                           );
    std::cout << "Output Hardware Devices initialized:" << std::endl;
    for (auto deviceName: hardwareDevices->getAvailableOutputHardwareDeviceNames()){
        std::cout << "- " << deviceName << std::endl;
    }
    /*std::cout << "Input Hardware Devices initialized:" << std::endl;
    for (auto deviceName: hardwareDevices->getAvailableInputHardwareDeviceNames()){
        std::cout << "- " << deviceName << std::endl;
    }*/
}

HardwareDevice* Sequencer::getHardwareDeviceByName(juce::String name, HardwareDeviceType type)
{
    for (auto device: hardwareDevices->objects){
        if ((device->getShortName() == name || device->getName() == name) && (type == device->getType())){
            return device;
        }
    }
    // If no hardware device is available with that name and for that type, simply return null pointer
    return nullptr;
}

bool Sequencer::isOutputDeviceMpe(const juce::String& deviceName)
{
    auto* device = getHardwareDeviceByName(deviceName, HardwareDeviceType::output);
    return device != nullptr && device->isMpe();
}

bool Sequencer::setOutputDeviceMpe(const juce::String& deviceName, bool shouldBeMpe)
{
    auto* device = getHardwareDeviceByName(deviceName, HardwareDeviceType::output);
    if (device == nullptr){
        return false;
    }
    device->setMpe(shouldBeMpe);  // The sequencer sends the MPE configuration message with the next slice
    // Kept in the devices file (the device's entry, by name)
    auto file = getDataLocation().getChildFile("hardwareDevices").withFileExtension("json");
    auto json = juce::JSON::parse(file);
    auto* entries = json.getArray();
    if (entries == nullptr){
        return false;
    }
    bool found = false;
    for (auto& entry: *entries){
        if (auto* object = entry.getDynamicObject()){
            if (entry.getProperty("type", "output").toString() == "output"
                && (entry.getProperty("name", "").toString() == device->getName() || entry.getProperty("shortName", "").toString() == device->getShortName())){
                if (shouldBeMpe){
                    object->setProperty("mpe", true);
                } else {
                    object->removeProperty("mpe");
                }
                found = true;
            }
        }
    }
    return found && file.replaceWithText(juce::JSON::toString(json));
}

juce::var Sequencer::getHardwareDeviceDefinitions()
{
    auto file = getDataLocation().getChildFile("hardwareDevices").withFileExtension("json");
    auto json = file.existsAsFile() ? juce::JSON::parse(file) : juce::var();
    return json.isArray() ? json : juce::var(juce::Array<juce::var>());
}

bool Sequencer::setHardwareDeviceDefinitions(const juce::var& definitions, const std::map<juce::String, juce::String>& renamedShortNames)
{
    JUCE_ASSERT_MESSAGE_THREAD
    auto file = getDataLocation().getChildFile("hardwareDevices").withFileExtension("json");
    if (!definitions.isArray() || !file.replaceWithText(juce::JSON::toString(definitions))){
        return false;
    }
    {
        // The audio thread uses the devices while holding the engine lock
        const juce::ScopedLock engineLock (ShepherdHelpers::getEngineLock());
        std::vector<juce::String> trackDevices;
        for (auto track: tracks->objects){
            const auto name = track->getOutputHardwareDeviceName();
            auto renamed = renamedShortNames.find(name);
            trackDevices.push_back(renamed != renamedShortNames.end() ? renamed->second : name);
            track->clearOutputHardwareDevice();
        }
        initializeHardwareDevices();
        for (int i=0; i<tracks->objects.size(); i++){
            tracks->objects[i]->setOutputHardwareDeviceByName(trackDevices[(size_t)i]);
        }
        initializeMIDIInputs();
        initializeMIDIOutputs();
    }
    updateMidiPortsNode();
    return true;
}

Track* Sequencer::getTrackWithUUID(juce::String trackUUID)
{
    return tracks->getObjectWithUUID(trackUUID);
}

//==============================================================================
void Sequencer::prepareSequencer (int samplesPerBlockExpected, double _sampleRate)
{
    sampleRate = _sampleRate;
    samplesPerSlice = samplesPerBlockExpected; // We store samplesPerBlockExpected calling it samplesPerSlice as in our MIDI sequencer context we call our processig blocks "slices"
    resetMidiInCollectors (_sampleRate);
}

/** Process each audio block (in our case, we call it "slice" and only process MIDI data), ask each track to provide notes to be triggered during that slice, handle MIDI input and global playhead transport.
    @param bufferToFill                  JUCE's AudioSourceChannelInfo reference of audio buffer to fill (we don't use that as we don't genrate audio)
 
 The implementation of this method is
 struecutred as follows:
 
 1) Check if main component has been fully initialized, if not do not proceed with getNextMIDISlice as we might be referencing some objects which have not yet been fully initialized (Tracks, HardwareDevices...)
    
 2) Clear all MIDI buffers so we can re-fill them with events corresponding to the current slice. These includes hardware device buffers, track buffers and other auxiliary buffers. Clearing the buffers does not free their pre-allocated memory, so this is fine in the RT thread.
     
 3) Check if tempo or meter should be updated and, in case we're doing a count in, check if count in finishes in this slice
     
 4) Update musical context bar counter
    
 5) Get MIDI messages from MIDI inputs (external MIDI controller and Push's pads/encoders) and merge them into a single stream. Send that stream to the different tracks for input monitoring. Also, keep track of the last N played notes as this will be used to quantize events at the start of a recording.

 6) Check if global playhead should be start/stopped and act accordingly

 7) Process the current slice in each track: trigger playing clips' notes and, if needed, record incoming MIDI in clip(s)
    
 8) Add generated MIDI buffers per track to the corresponding hardware device MIDI output buffer. Note that several tracks might be using the same hardware device (albeit using different MIDI channels) so at this point MIDI from several tracks might be merged in the hardware device MIDI buffers.
          
 9) Render metronome and clock MIDI messages into MIDI clock and metronome auxiliary buffers. Also render MIDI clock messages in Push's MIDI buffer, used to synchronize Push colour animations with Shepherd session tempo. Copy metronome and clock messages to the corresponding hardware device buffers according to Shepherd settings.
     
 10) Send the actual messages added to each hardware device's MIDI buffer
     
 11) Send monitored track notes to the notes MIDI output (if any selected). This is used by the Shepherd Controller to show feedback about notes being currently played.

 12) Update playhead position if global playhead is playing
 
 See comments in the implementation for more details about each step.
 
*/
void Sequencer::getNextMIDISlice (int sliceNumSamples)
{
    // 1) -------------------------------------------------------------------------------------------------
    if (!sequencerInitialized){
        return;
    }
    
    // 2) -------------------------------------------------------------------------------------------------
    
    clearMidiDeviceInputBuffers();
    clearMidiDeviceOutputBuffers();
    clearMidiTrackBuffers();
    midiClockMessages.clear();
    midiMetronomeMessages.clear();
    pushMidiClockMessages.clear();
    monitoringNotesMidiBuffer.clear();
    
    // 3) -------------------------------------------------------------------------------------------------
    
    double sliceLengthInBeats = musicalContext->getSliceLengthInBeats();
    
    // Check if count-in finished and global's playhead "is playing" state should be toggled
    if (!musicalContext->playheadIsPlaying() && musicalContext->playheadIsDoingCountIn()){
        if (musicalContext->getMeter() >= musicalContext->getCountInPlayheadPositionInBeats() && musicalContext->getMeter() < musicalContext->getCountInPlayheadPositionInBeats() + sliceLengthInBeats){
            // Count in finishes in the current slice (getNextMIDISlice)
            // Align global playhead position with coutin buffer offset so that it starts at correct offset
            musicalContext->setPlayheadPosition(-(musicalContext->getMeter() - musicalContext->getCountInPlayheadPositionInBeats()));
            shouldToggleIsPlaying = true;
            musicalContext->setPlayheadIsDoingCountIn(false);
            musicalContext->setCountInPlayheadPosition(0.0);
        }
    }
    
    // 4) -------------------------------------------------------------------------------------------------
    
    // This must be called before musicalContext.renderMetronomeInSlice to make sure metronome "high tone" is played when bar changes
    musicalContext->updateBarsCounter(juce::Range<double>{musicalContext->getPlayheadPositionInBeats(), musicalContext->getPlayheadPositionInBeats() + sliceLengthInBeats});
    
    // 5) -------------------------------------------------------------------------------------------------
    
    // Collect messages from different MIDI inputs and put them into a single buffer
    collectorsRetrieveLatestBlockOfMessages(sliceNumSamples);
    
    for (auto inputDevice: hardwareDevices->objects){
        // NOTE: iterating hardwareDevices could be problematic without a lock if devices are
        // added/removed. However this not something that will be happening as hw devices should
        // not be created or removed...

        if (inputDevice->isTypeInput() && inputDevice->isMidiInitialized()){
            auto inputDeviceData = getMidiInputDeviceData(inputDevice->getMidiInputDeviceName());
            if (inputDeviceData == nullptr) { continue; }
            juce::MidiBuffer& deviceLastBlockOfMessages = inputDeviceData->buffer;
            
            // Fixed velocity: every note on with that velocity
            if (const int velocity = fixedVelocity.get(); velocity > 0 && !deviceLastBlockOfMessages.isEmpty()){
                inputScratch.clear();
                for (const auto metadata: deviceLastBlockOfMessages){
                    auto msg = metadata.getMessage();
                    if (msg.isNoteOn()){
                        msg.setVelocity((float)juce::jmin(127, velocity)/127.0f);
                    }
                    inputScratch.addEvent(msg, metadata.samplePosition);
                }
                deviceLastBlockOfMessages.swapWith(inputScratch);
            }
            
            // Note repeat (the UI's keyboard and the Push's pads)
            if (inputDevice->getMidiInputDeviceName() == ON_SCREEN_KEYBOARD_MIDI_DEVICE_NAME){
                noteRepeat.process(deviceLastBlockOfMessages, inputScratch, sliceNumSamples, sliceLengthInBeats,
                                   musicalContext->playheadIsPlaying(), musicalContext->getPlayheadPositionInBeats(), noteRepeatStep.load());
            }
            
            // MPE input: decoded once (the tracks take the notes and their expression)
            inputDevice->prepareIncomingBlock();
            
            // Iterate through all tracks and pass them the current input device to see if they want to do anything with it (if they have input monitoring enabled)
            // and if they need to process it (e.g. update control change values from relative controllers or change midi notes). The processed messages will be stored
            // in track's incomingMidiBuffer, and this will later be used by clips being played from that track
            for (auto track: tracks->objects){
                track->processInputMessagesFromInputHardwareDevice(inputDevice,
                                                                   musicalContext->getSliceLengthInBeats(),
                                                                   sliceNumSamples,
                                                                   musicalContext->getCountInPlayheadPositionInBeats(),
                                                                   musicalContext->getPlayheadPositionInBeats(),
                                                                   musicalContext->getMeter(),
                                                                   musicalContext->playheadIsDoingCountIn());
            }
        }
    }
    
    // 6) -------------------------------------------------------------------------------------------------
    
    if (shouldToggleIsPlaying){
        if (musicalContext->playheadIsPlaying()){
            // If global playhead is playing but it should be toggled, stop all tracks/clips and reset playhead and musical context
            for (auto track: tracks->objects){
                track->clipsRenderRemainingNoteOffsIntoMidiBuffer();
                track->stopAllPlayingClips(true, true, true);
            }
            musicalContext->setPlayheadIsPlaying(false);
            musicalContext->setPlayheadPosition(0.0);
            musicalContext->resetCounters();
            musicalContext->renderMidiStopInSlice(midiClockMessages);
        } else {
            // If global playhead is stopped but it should be toggled, set all tracks/clips to the start position and toggle to play
            // Also send MIDI start message for devices syncing to MIDI clock
            for (auto track: tracks->objects){
                track->clipsResetPlayheadPosition();
            }
            musicalContext->setPlayheadIsPlaying(true);
            musicalContext->renderMidiStartInSlice(midiClockMessages);
        }
        shouldToggleIsPlaying = false;
    }
    
    // 7) -------------------------------------------------------------------------------------------------
    
    for (auto track: tracks->objects){
        track->clipsPrepareSlice();  // Pull sequences form the clip fifo
    }
    
    if (musicalContext->playheadIsPlaying()){
        for (auto track: tracks->objects){
            track->clipsProcessSlice();  // No need to pass buffers here because Clip objects will retrieve them from its parent track object
        }
    }
    renderPreviewNotes(sliceNumSamples);  // The clip editor's notes (previewNote)

    // The tracks' MIDI effects (on the clips' notes and the input; what is recorded is the input as played)
    {
        const bool playing = musicalContext->playheadIsPlaying();
        const MidiEffectContext context { playing ? musicalContext->getPlayheadPositionInBeats() : freeRunningBeat, sliceLengthInBeats, sliceNumSamples, playing };
        freeRunningBeat = playing ? 0.0 : freeRunningBeat + sliceLengthInBeats;
        for (int t = 0; t < tracks->objects.size(); t++){
            if (processMidiEffects)
                processMidiEffects(t, *tracks->objects[t]->getLastSliceMidiBuffer(), context);
            if (t == watchedTrack.load())
                reportPlayedNotes(t, *tracks->objects[t]->getLastSliceMidiBuffer(), sliceNumSamples);
        }
        if (afterMidiEffects)
            afterMidiEffects();
    }
    
    // 8) -------------------------------------------------------------------------------------------------
    
    for (auto track: tracks->objects){
        track->writeLastSliceMidiBufferToHardwareDeviceMidiBuffer();
    }
    
    for (auto outputDevice: hardwareDevices->objects){
        // Send "arbitrary" messages pending to be sent in every hardware device
        // NOTE: iterating hardwareDevices could be problematic without a lock if devices are
        // added/removed. However this not something that will be happening as hw devices should
        // not be created or removed...
        if (outputDevice->isTypeOutput() && outputDevice->isMidiInitialized()){
            outputDevice->renderPendingMidiMessagesToRenderInBuffer();
        }
    }
    
    // 9) -------------------------------------------------------------------------------------------------
    
    musicalContext->renderMetronomeInSlice(midiMetronomeMessages);
    if (sendMidiClock){
        musicalContext->renderMidiClockInSlice(midiClockMessages);
    }
    
    if (sendPushLikeMidiClockBursts){
        // To sync Shepherd tempo with Push's button/pad animation tempo, a number of MIDI clock messages wrapped by a start and a stop
        // message should be sent to Push.
        if ((shouldStartSendingPushMidiClockBurst) && (musicalContext->playheadIsPlaying())){
            lastTimePushMidiClockBurstStarted = juce::Time::getMillisecondCounter();
            shouldStartSendingPushMidiClockBurst = false;
            musicalContext->renderMidiStartInSlice(pushMidiClockMessages);
        }
        if (lastTimePushMidiClockBurstStarted > -1.0){
            double timeNow = juce::Time::getMillisecondCounter();
            if (timeNow - lastTimePushMidiClockBurstStarted < PUSH_MIDI_CLOCK_BURST_DURATION_MILLISECONDS){
                pushMidiClockMessages.addEvents(midiClockMessages, 0, sliceNumSamples, 0);
            } else if (timeNow - lastTimePushMidiClockBurstStarted > PUSH_MIDI_CLOCK_BURST_DURATION_MILLISECONDS){
                musicalContext->renderMidiStopInSlice(pushMidiClockMessages);
                lastTimePushMidiClockBurstStarted = -1.0;
            }
        }
    }
    
    // Add metronome and MIDI clock messages to the corresponding hardware device buffers according to settings
    // Also send MIDI clock message to Push
    writeMidiToDevicesMidiBuffer(midiClockMessages, sendMidiClockMidiDeviceNames);
    if (sendMetronomeMidiDeviceName != ""){
        writeMidiToDevicesMidiBuffer(midiMetronomeMessages, {sendMetronomeMidiDeviceName});
    }
    if (sendPushLikeMidiClockBursts){
        writeMidiToDevicesMidiBuffer(pushMidiClockMessages, sendPushMidiClockDeviceNames);
    }
    
    
    // 10) -------------------------------------------------------------------------------------------------
    
    sendMidiDeviceOutputBuffers();
    
    // 11) -------------------------------------------------------------------------------------------------
    // The notes of the monitored track, for the UI (also without the monitoring MIDI output, e.g. on iOS)
    if (activeUiNotesMonitoringTrack != lastMonitoredTrack){
        lastMonitoredTrack = activeUiNotesMonitoringTrack;
        for (auto& bits: monitoredNotes) bits.store(0, std::memory_order_relaxed);
    }
    if (activeUiNotesMonitoringTrack != ""){
        auto track = getTrackWithUUID(activeUiNotesMonitoringTrack);
        auto buffer = track != nullptr ? track->getLastSliceMidiBuffer() : nullptr;
        if (buffer != nullptr){
            for (auto event: *buffer){
                auto msg = event.getMessage();
                if (msg.isNoteOnOrOff() && msg.getChannel() == track->getMidiOutputChannel()){
                    const int note = msg.getNoteNumber();
                    const juce::uint32 bit = 1u << (note % 32);
                    if (msg.isNoteOn()) monitoredNotes[(size_t) (note / 32)].fetch_or(bit, std::memory_order_relaxed);
                    else monitoredNotes[(size_t) (note / 32)].fetch_and(~bit, std::memory_order_relaxed);
                }
            }
        }
    }
    if ((notesMonitoringMidiOutput != nullptr) && (activeUiNotesMonitoringTrack != "")){
        auto track = getTrackWithUUID(activeUiNotesMonitoringTrack);
        if (track != nullptr){
            auto buffer = track->getLastSliceMidiBuffer();
            if (buffer != nullptr){
                for (auto event: *buffer){
                    auto msg = event.getMessage();
                    if (msg.isNoteOnOrOff() && msg.getChannel() == track->getMidiOutputChannel()){
                        monitoringNotesMidiBuffer.addEvent(msg, event.samplePosition);
                    }
                }
                notesMonitoringMidiOutput->sendBlockOfMessagesNow(monitoringNotesMidiBuffer);
            }
        }
    }
    
    // 12) -------------------------------------------------------------------------------------------------
    
    if (musicalContext->playheadIsPlaying()){
        musicalContext->setPlayheadPosition(musicalContext->getPlayheadPositionInBeats() + sliceLengthInBeats);
    } else {
        if (musicalContext->playheadIsDoingCountIn()) {
            musicalContext->setCountInPlayheadPosition(musicalContext->getCountInPlayheadPositionInBeats() + sliceLengthInBeats);
        }
    }
}

//==============================================================================

GlobalSettingsStruct Sequencer::getGlobalSettings()
{
    GlobalSettingsStruct settings;
    settings.fixedLengthRecordingBars = fixedLengthRecordingBars;
    settings.sampleRate = sampleRate;
    settings.samplesPerSlice = samplesPerSlice;
    settings.recordAutomationEnabled = recordAutomationEnabled;
    return settings;
}

//==============================================================================
void Sequencer::timerCallback()
{
    const juce::ScopedLock engineLock (ShepherdHelpers::getEngineLock());
    if (midiDeviceListChanged.exchange (false)){
        reopenChangedMidiDevices();
    }
    
    if (shouldTryInitializeMidiOutputs){
        if (juce::Time::getMillisecondCounter() - lastTimeMidiOutputInitializationAttempted > 2000){
            // If at least one of the MIDI devices is not properly connected and 2 seconds have passed since last
            // time we tried to initialize them, try to initialize again
            initializeMIDIOutputs();
        }
    }
    
    if (shouldTryInitializeMidiInputs){
        if (juce::Time::getMillisecondCounter() - lastTimeMidiInputInitializationAttempted > 2000){
            // If at least one of the MIDI devices is not properly connected and 2 seconds have passed since last
            // time we tried to initialize them, try to initialize again
            initializeMIDIInputs();
        }
    }
    
    // Update musical context stateX members
    musicalContext->updateStateMemberVersions();

    // Scenes with a length: the next one plays at their end
    updateSceneFollow();

    // A step of the session's history once the edits stop for a moment
    if (sessionEditPending && ! restoringSession && juce::Time::getMillisecondCounterHiRes() * 0.001 - lastSessionEditTime >= 0.4){
        commitSessionEdit(false);
    }
}

//==============================================================================
// Session history

juce::ValueTree Sequencer::createSessionSnapshot()
{
    return strippedCopy(state.getChildWithName(ShepherdIDs::SESSION));
}

void Sequencer::resetSessionHistory()
{
    undoStack.clear();
    redoStack.clear();
    currentSnapshot = createSessionSnapshot();
    savedSnapshot = currentSnapshot;
    sessionModified = false;
    sessionEditPending = false;
}

void Sequencer::noteSessionTreeChanged (const juce::ValueTree& tree)
{
    if (restoringSession)
        return;
    const auto session = state.getChildWithName(ShepherdIDs::SESSION);
    if (session.isValid() && (tree == session || tree.isAChildOf(session))){
        sessionEditPending = true;
        lastSessionEditTime = juce::Time::getMillisecondCounterHiRes() * 0.001;
    }
}

void Sequencer::commitSessionEdit (bool evenIfRecording)
{
    if (! sessionEditPending)
        return;
    if (! evenIfRecording && tracks != nullptr){
        // A recording is a single step (when it ends)
        for (auto* track: tracks->objects)
            for (int c=0; c<track->getNumberOfClips(); c++)
                if (track->getClipAt(c)->isRecording())
                    return;
    }
    sessionEditPending = false;
    auto snapshot = createSessionSnapshot();
    if (treesEqual(snapshot, currentSnapshot))
        return;
    undoStack.push_back(currentSnapshot);
    if ((int)undoStack.size() > maxUndoSteps)
        undoStack.erase(undoStack.begin());
    redoStack.clear();
    currentSnapshot = snapshot;
    sessionModified = ! treesEqual(currentSnapshot, savedSnapshot);
}

bool Sequencer::undo()
{
    const juce::ScopedLock engineLock (ShepherdHelpers::getEngineLock());
    commitSessionEdit(true);
    if (undoStack.empty())
        return false;
    redoStack.push_back(currentSnapshot);
    auto target = undoStack.back();
    undoStack.pop_back();
    restoreSessionSnapshot(target);
    return true;
}

bool Sequencer::redo()
{
    const juce::ScopedLock engineLock (ShepherdHelpers::getEngineLock());
    commitSessionEdit(true);
    if (redoStack.empty())
        return false;
    undoStack.push_back(currentSnapshot);
    auto target = redoStack.back();
    redoStack.pop_back();
    restoreSessionSnapshot(target);
    return true;
}

void Sequencer::restoreSessionSnapshot (const juce::ValueTree& snapshot)
{
    // Only what changed, through the clips and the musical context (so that what plays follows), without stopping
    auto session = state.getChildWithName(ShepherdIDs::SESSION);
    if (! session.isValid() || tracks == nullptr)
        return;
    restoringSession = true;
    if ((double)snapshot.getProperty(ShepherdIDs::bpm, ShepherdDefaults::bpm) != musicalContext->getBpm())
        musicalContext->setBpm((double)snapshot.getProperty(ShepherdIDs::bpm, ShepherdDefaults::bpm));
    if ((int)snapshot.getProperty(ShepherdIDs::meter, ShepherdDefaults::meter) != musicalContext->getMeter() && ! musicalContext->playheadIsDoingCountIn())
        musicalContext->setMeter((int)snapshot.getProperty(ShepherdIDs::meter, ShepherdDefaults::meter));
    copyContentProperties(session, snapshot, { ShepherdIDs::bpm, ShepherdIDs::meter });

    int trackIndex = 0;
    for (const auto& trackSnapshot: snapshot){
        if (! trackSnapshot.hasType(ShepherdIDs::TRACK))
            continue;
        if (trackIndex >= tracks->objects.size())
            break;
        auto* track = tracks->objects[trackIndex++];
        auto trackState = track->state;
        const auto device = trackSnapshot.getProperty(ShepherdIDs::outputHardwareDeviceName).toString();
        if (device != track->getOutputHardwareDeviceName())
            track->setOutputHardwareDeviceByName(device);
        copyContentProperties(trackState, trackSnapshot, { ShepherdIDs::outputHardwareDeviceName });

        // The scenes added, removed or moved: the track's clips as in the snapshot (by uuid), then their content
        {
            juce::StringArray snapshotUuids;
            for (const auto& clipSnapshot: trackSnapshot)
                if (clipSnapshot.hasType(ShepherdIDs::CLIP))
                    snapshotUuids.add(clipSnapshot.getProperty(ShepherdIDs::uuid).toString());
            for (int c = track->getNumberOfClips() - 1; c >= 0; c--)
                if (!snapshotUuids.contains(track->getClipAt(c)->getUUID()))
                    track->removeClipAt(c);
            int position = 0;
            for (const auto& clipSnapshot: trackSnapshot){
                if (!clipSnapshot.hasType(ShepherdIDs::CLIP))
                    continue;
                const auto uuid = clipSnapshot.getProperty(ShepherdIDs::uuid).toString();
                int current = -1;
                for (int c = 0; c < track->getNumberOfClips(); c++)
                    if (track->getClipAt(c)->getUUID() == uuid)
                        current = c;
                if (current < 0){
                    auto copy = clipSnapshot.createCopy();
                    ShepherdHelpers::addClipPlaybackDefaults(copy);
                    track->insertClipAt(position, copy);
                } else if (current != position){
                    track->moveClip(current, position);
                }
                position++;
            }
        }
        int clipIndex = 0;
        juce::ValueTree audioSnapshot;
        for (const auto& clipSnapshot: trackSnapshot){
            if (clipSnapshot.getType().toString() == "TRACK_AUDIO"){
                audioSnapshot = clipSnapshot;
                continue;
            }
            if (! clipSnapshot.hasType(ShepherdIDs::CLIP) || clipIndex >= track->getNumberOfClips())
                continue;
            auto* clip = track->getClipAt(clipIndex++);
            if (treesEqual(strippedCopy(clip->state), clipSnapshot))
                continue;
            clip->replaceSequence(clipSnapshot, (double)clipSnapshot.getProperty(ShepherdIDs::clipLengthInBeats, 0.0));
            clip->quantizeSequence((double)clipSnapshot.getProperty(ShepherdIDs::currentQuantizationStep, 0.0));
            clip->setBpmMultiplier((double)clipSnapshot.getProperty(ShepherdIDs::bpmMultiplier, ShepherdDefaults::bpmMultiplier));
            clip->updateStateMemberVersions();
            copyContentProperties(clip->state, clipSnapshot, { ShepherdIDs::clipLengthInBeats, ShepherdIDs::currentQuantizationStep, ShepherdIDs::bpmMultiplier });
            // Polymeter: the rows' lengths
            for (int i = clip->state.getNumChildren() - 1; i >= 0; --i)
                if (clip->state.getChild(i).hasType(ShepherdIDs::STEP_ROW_LENGTH))
                    clip->state.removeChild(i, nullptr);
            for (const auto& child: clipSnapshot)
                if (child.hasType(ShepherdIDs::STEP_ROW_LENGTH))
                    clip->state.addChild(child.createCopy(), -1, nullptr);
        }

        // The audio settings (TRACK_AUDIO, after the clips), keeping the plugin states
        auto audio = trackState.getChildWithName("TRACK_AUDIO");
        const bool sameAudio = audio.isValid() ? audioSnapshot.isValid() && treesEqual(strippedCopy(audio), audioSnapshot)
                                               : ! audioSnapshot.isValid();
        if (! sameAudio){
            if (! audioSnapshot.isValid()){
                trackState.removeChild(audio, nullptr);
            } else if (! audio.isValid()){
                trackState.addChild(audioSnapshot.createCopy(), -1, nullptr);
            } else {
                std::map<juce::String, juce::var> pluginStates;  // By effect uuid ("": the instrument)
                pluginStates[""] = audio.getProperty("pluginState");
                for (const auto& effect: audio)
                    pluginStates[effect.getProperty(ShepherdIDs::uuid).toString()] = effect.getProperty("pluginState");
                audio.copyPropertiesAndChildrenFrom(audioSnapshot, nullptr);
                if (! pluginStates[""].isVoid())
                    audio.setProperty("pluginState", pluginStates[""], nullptr);
                for (auto effect: audio){
                    const auto it = pluginStates.find(effect.getProperty(ShepherdIDs::uuid).toString());
                    if (it != pluginStates.end() && ! it->second.isVoid())
                        effect.setProperty("pluginState", it->second, nullptr);
                }
            }
        }
    }
    if (sceneFollow.scene >= getNumScenes()){
        clearSceneFollowCues();
        sceneFollow = {};
    }
    restoringSession = false;
    sessionEditPending = false;
    currentSnapshot = createSessionSnapshot();
    sessionModified = ! treesEqual(currentSnapshot, savedSnapshot);
    if (onSessionRestored)
        onSessionRestored();
}

//==============================================================================
void Sequencer::playScene(int sceneN)
{
    // The cues of the scene that followed another go (this one plays instead); this one follows, if it has a length
    clearSceneFollowCues();
    sceneFollow = { sceneN, musicalContext->getNextQuantizedBarPosition(), false };
    if ((tracks->objects.size() > 0)  && (sceneN < tracks->objects[0]->getNumberOfClips())){
        for (auto track: tracks->objects){
            auto clip = track->getClipAt(sceneN);
            track->stopAllPlayingClipsExceptFor(sceneN, false, true, false);
            clip->clearStopCue();
            if (!clip->isPlaying() && !clip->isCuedToPlay()){
                clip->togglePlayStop();
            }
        }
    }
}

ActionResult Sequencer::duplicateScene(int sceneN)
{
    // A new scene after it with copies of its clips (and its name and length). The clips of the scene that play (or
    // are cued) go on playing in the copy, seamlessly (the new scene plays)
    auto result = addScene(sceneN + 1);
    if (result.isError())
        return result;
    setSceneName(sceneN + 1, getSceneName(sceneN));
    if (getSceneLength(sceneN) > 0.0)
        setSceneLength(sceneN + 1, getSceneLength(sceneN));
    for (auto* track: tracks->objects){
        auto* original = track->getClipAt(sceneN);
        auto* copy = track->getClipAt(sceneN + 1);
        copy->loadStateFromOtherClipState(original->state.createCopy(), true);
        if ((original->isPlaying() || original->isCuedToPlay()) && !original->isRecording() && !original->isCuedToStartRecording()){
            copy->takePlaybackFrom(*original);
        }
    }
    return result;
}

juce::Array<juce::var> Sequencer::getSceneList(const juce::Identifier& id)
{
    juce::Array<juce::var> values;
    const auto value = state.getChildWithName(ShepherdIDs::SESSION).getProperty(id).toString();
    if (value.isNotEmpty()){
        const auto parsed = juce::JSON::parse(value);  // kept alive: getArray() points into it
        if (auto* array = parsed.getArray())
            values.addArray(*array);
    }
    return values;
}

void Sequencer::setSceneList(const juce::Identifier& id, juce::Array<juce::var> values)
{
    auto session = state.getChildWithName(ShepherdIDs::SESSION);
    auto isEmptyValue = [] (const juce::var& v) { return v.isString() ? v.toString().isEmpty() : (v.isVoid() || (double)v == 0.0); };
    while (! values.isEmpty() && isEmptyValue(values.getLast()))
        values.removeLast();
    if (values.isEmpty()){
        session.removeProperty(id, nullptr);
        return;
    }
    session.setProperty(id, juce::JSON::toString(juce::var(values), true), nullptr);
}

void Sequencer::insertSceneListEntries(int sceneN)
{
    for (const auto& id: { ShepherdIDs::sceneNames, ShepherdIDs::sceneLengths }){
        auto values = getSceneList(id);
        if (sceneN < values.size()){
            values.insert(sceneN, id == ShepherdIDs::sceneNames ? juce::var(juce::String()) : juce::var(0.0));
            setSceneList(id, values);
        }
    }
}

void Sequencer::removeSceneListEntries(int sceneN)
{
    for (const auto& id: { ShepherdIDs::sceneNames, ShepherdIDs::sceneLengths }){
        auto values = getSceneList(id);
        if (sceneN < values.size()){
            values.remove(sceneN);
            setSceneList(id, values);
        }
    }
}

void Sequencer::moveSceneListEntries(int fromSceneN, int toSceneN)
{
    for (const auto& id: { ShepherdIDs::sceneNames, ShepherdIDs::sceneLengths }){
        auto values = getSceneList(id);
        if (fromSceneN >= values.size() && toSceneN >= values.size())
            continue;
        const bool names = id == ShepherdIDs::sceneNames;
        while (values.size() <= juce::jmax(fromSceneN, toSceneN))
            values.add(names ? juce::var(juce::String()) : juce::var(0.0));
        values.move(fromSceneN, toSceneN);
        setSceneList(id, values);
    }
}

juce::StringArray Sequencer::getSceneNames()
{
    juce::StringArray names;
    for (const auto& name: getSceneList(ShepherdIDs::sceneNames))
        names.add(name.toString());
    return names;
}

void Sequencer::setSceneNames(const juce::StringArray& names)
{
    juce::Array<juce::var> values;
    for (const auto& name: names)
        values.add(name);
    setSceneList(ShepherdIDs::sceneNames, values);
}

int Sequencer::getNumScenes()
{
    return tracks != nullptr && tracks->objects.size() > 0 ? tracks->objects[0]->getNumberOfClips() : 0;
}

double Sequencer::getSceneLength(int sceneN)
{
    const auto values = getSceneList(ShepherdIDs::sceneLengths);
    return juce::isPositiveAndBelow(sceneN, values.size()) ? juce::jmax(0.0, (double)values[sceneN]) : 0.0;
}

void Sequencer::setSceneLength(int sceneN, double beats)
{
    auto values = getSceneList(ShepherdIDs::sceneLengths);
    while (values.size() <= sceneN)
        values.add(0.0);
    values.set(sceneN, beats);
    setSceneList(ShepherdIDs::sceneLengths, values);
}

ActionResult Sequencer::addScene(int position)
{
    const int numScenes = getNumScenes();
    if (tracks == nullptr || tracks->objects.size() == 0){
        return ActionResult::fail("The session has no tracks");
    }
    if (numScenes >= MAX_NUM_SCENES){
        return ActionResult::fail("There can't be more than " + juce::String(MAX_NUM_SCENES) + " scenes");
    }
    position = juce::jlimit(0, numScenes, position);
    insertSceneListEntries(position);
    int trackN = 0;
    for (auto* track: tracks->objects){
        ++trackN;
        track->insertClipAt(position, ShepherdHelpers::createDefaultClip("Clip " + juce::String(trackN) + "-" + juce::String(position + 1)));
    }
    if (sceneFollow.scene >= position)
        sceneFollow.scene++;
    juce::DynamicObject::Ptr result = new juce::DynamicObject();
    result->setProperty("scene", position);
    return ActionResult::ok(juce::var(result.get()));
}

ActionResult Sequencer::removeScene(int sceneN)
{
    if (getNumScenes() <= 1){
        return ActionResult::fail("The last scene can't be removed");
    }
    if (sceneFollow.scene == sceneN || (sceneFollow.nextCued && sceneFollow.scene + 1 == sceneN)){
        clearSceneFollowCues();
        sceneFollow = {};
    } else if (sceneFollow.scene > sceneN){
        sceneFollow.scene--;
    }
    for (auto* track: tracks->objects){
        track->removeClipAt(sceneN);
    }
    removeSceneListEntries(sceneN);
    return ActionResult::ok();
}

ActionResult Sequencer::moveScene(int sceneN, int newPosition)
{
    const int numScenes = getNumScenes();
    if (!juce::isPositiveAndBelow(newPosition, numScenes)){
        return ActionResult::fail("No scene " + juce::String(newPosition));
    }
    if (newPosition == sceneN){
        return ActionResult::ok();
    }
    // The scene that follows: the one after it is cued, which may not be the next one anymore
    if (sceneFollow.scene >= 0){
        clearSceneFollowCues();
        sceneFollow.nextCued = false;
        if (sceneFollow.scene == sceneN)
            sceneFollow.scene = newPosition;
        else if (sceneN < sceneFollow.scene && newPosition >= sceneFollow.scene)
            sceneFollow.scene--;
        else if (sceneN > sceneFollow.scene && newPosition <= sceneFollow.scene)
            sceneFollow.scene++;
    }
    for (auto* track: tracks->objects){
        track->moveClip(sceneN, newPosition);
    }
    moveSceneListEntries(sceneN, newPosition);
    return ActionResult::ok();
}

void Sequencer::playSceneAt(int sceneN, double positionInGlobalPlayhead)
{
    for (auto* track: tracks->objects){
        for (int c = 0; c < track->getNumberOfClips(); c++){
            auto* clip = track->getClipAt(c);
            if (c == sceneN){
                if (clip->isPlaying()){
                    clip->clearStopCue();
                } else if (!clip->hasZeroLength()){
                    clip->clearPlayCue();
                    clip->playAt(positionInGlobalPlayhead);
                }
            } else {
                if (clip->isCuedToPlay())
                    clip->clearPlayCue();
                if (clip->isPlaying() && !clip->isRecording()){
                    clip->clearStopCue();
                    clip->stopAt(positionInGlobalPlayhead);
                }
            }
        }
    }
}

void Sequencer::stopClipsAt(double positionInGlobalPlayhead)
{
    for (auto* track: tracks->objects){
        for (int c = 0; c < track->getNumberOfClips(); c++){
            auto* clip = track->getClipAt(c);
            if (clip->isCuedToPlay() && !clip->isPlaying())
                clip->clearPlayCue();
            if (clip->isPlaying() && !clip->isRecording()){
                clip->clearStopCue();
                clip->stopAt(positionInGlobalPlayhead);
            }
        }
    }
}

void Sequencer::clearSceneFollowCues()
{
    // The next scene's clips cued to play, and the others cued to stop (at the end of the scene)
    if (! sceneFollow.nextCued || tracks == nullptr)
        return;
    for (auto* track: tracks->objects){
        for (int c = 0; c < track->getNumberOfClips(); c++){
            auto* clip = track->getClipAt(c);
            if (c == sceneFollow.scene + 1 && clip->isCuedToPlay() && !clip->isPlaying())
                clip->clearPlayCue();
            if (clip->isPlaying() && clip->isCuedToStop() && !clip->isRecording())
                clip->clearStopCue();
        }
    }
    sceneFollow.nextCued = false;
}

void Sequencer::updateSceneFollow()
{
    // Timer (holding the engine lock): a bar before the end of the scene (or when it starts, if it is shorter), the
    // next scene is cued to play at its end; when it starts, it is the scene that follows
    const bool playing = musicalContext->playheadIsPlaying();
    if (sceneFollowWasPlaying && !playing){
        sceneFollow = {};  // Stopped: the playhead starts again from the beginning
    }
    sceneFollowWasPlaying = playing;
    if (sceneFollow.scene < 0 || !playing || musicalContext->playheadIsDoingCountIn() || tracks == nullptr)
        return;
    const double position = musicalContext->getPlayheadPositionInBeats();
    const double length = getSceneLength(sceneFollow.scene);
    if (length <= 0.0){
        if (sceneFollow.nextCued)
            clearSceneFollowCues();  // The length was removed
        return;
    }
    double end = sceneFollow.start + length;
    if (!sceneFollow.nextCued){
        if (position < sceneFollow.start || position < end - (double)musicalContext->getMeter())
            return;
        if (end <= position + 0.05){
            end = std::ceil(position + 0.05);  // Too late (the timer was late): at the next beat
            sceneFollow.start = end - length;
        }
        if (sceneFollow.scene + 1 >= getNumScenes()){
            stopClipsAt(end);  // The last scene: its clips stop at its end
        } else {
            playSceneAt(sceneFollow.scene + 1, end);
        }
        sceneFollow.nextCued = true;
    } else if (position >= end){
        if (sceneFollow.scene + 1 >= getNumScenes()){
            sceneFollow = {};  // The last scene stopped
            return;
        }
        sceneFollow = { sceneFollow.scene + 1, end, false };
        lastAdvancedScene = sceneFollow.scene;
        sceneAdvanceCount++;
    }
}

juce::String Sequencer::getSceneName(int sceneN)
{
    return getSceneNames()[sceneN];
}

void Sequencer::setSceneName(int sceneN, const juce::String& newName)
{
    auto names = getSceneNames();
    while ((int)names.size() <= sceneN) names.add("");
    names.set(sceneN, newName.trim());
    setSceneNames(names);
}

//==============================================================================

ActionResult Sequencer::processMessageFromController (const juce::String action, juce::StringArray parameters)
{
    JUCE_ASSERT_MESSAGE_THREAD
    const juce::ScopedLock engineLock (ShepherdHelpers::getEngineLock());

    if (action.startsWith(ACTION_ADDRESS_CLIP)) {
        return processClipAction(action, parameters);
        
    } else if (action.startsWith(ACTION_ADDRESS_TRACK)) {
        if (parameters.size() < 1){
            return ActionResult::fail("Missing the track");
        }
        juce::String trackUUID = parameters[0];
        auto* track = getTrackWithUUID(trackUUID);
        if (track == nullptr){
            return ActionResult::fail("No track with uuid " + trackUUID);
        }
        if (action == ACTION_ADDRESS_TRACK_SET_INPUT_MONITORING){
            if (parameters.size() < 2) return ActionResult::fail("Missing the value");
            bool trueFalse = parameters[1].getIntValue() == 1;
            track->setInputMonitoring(trueFalse);
        } else if (action == ACTION_ADDRESS_TRACK_SET_ACTIVE_UI_NOTES_MONITORING_TRACK){
            activeUiNotesMonitoringTrack = trackUUID;
        } else if (action == ACTION_ADDRESS_TRACK_SET_HARDWARE_DEVICE){
            if (parameters.size() < 2) return ActionResult::fail("Missing the device");
            juce::String deviceName = parameters[1];
            if (deviceName.isNotEmpty() && getHardwareDeviceByName(deviceName, HardwareDeviceType::output) == nullptr){
                return ActionResult::fail("No output hardware device named " + deviceName);
            }
            track->setOutputHardwareDeviceByName(deviceName);
        } else if (action == ACTION_ADDRESS_TRACK_SET_NAME){
            if (parameters.size() < 2 || parameters[1].trim().isEmpty()) return ActionResult::fail("Missing the name");
            track->state.setProperty(ShepherdIDs::name, parameters[1].trim(), nullptr);
        } else if (action == ACTION_ADDRESS_TRACK_SET_KEYBOARD_LAYOUT){
            // "" (none: the last one used), "keys", "4x4" or "grid"
            const auto layout = parameters.size() > 1 ? parameters[1] : juce::String();
            if (layout.isNotEmpty() && !juce::StringArray{"keys", "4x4", "grid"}.contains(layout)){
                return ActionResult::fail("Unknown keyboard layout: " + layout + " (keys, 4x4, grid or empty)");
            }
            if (layout.isEmpty()) track->state.removeProperty(ShepherdIDs::keyboardLayout, nullptr);
            else track->state.setProperty(ShepherdIDs::keyboardLayout, layout, nullptr);
        } else {
            return ActionResult::fail("Unknown action: " + action);
        }
        return ActionResult::ok();
               
    } else if (action.startsWith(ACTION_ADDRESS_DEVICE)) {
        // JSON parameters may have been split at their ; characters (the separator of an API message's parameters)
        auto jsonFrom = [&parameters] (int first) { return juce::JSON::parse (juce::StringArray (parameters.begin() + first, juce::jmax (0, parameters.size() - first)).joinIntoString (";")); };
        if (action == ACTION_ADDRESS_DEVICE_SET_HARDWARE_DEVICES){
            // The whole list of hardwareDevices.json (an array of objects), or {"devices": [...], "renamed": {old short name: new}}
            const auto json = jsonFrom(0);
            const auto devices = json.isArray() ? json : json["devices"];
            if (!devices.isArray()) return ActionResult::fail("Missing the devices (a JSON array)");
            for (const auto& device: *devices.getArray()){
                if (!device.isObject() || device.getProperty("name", "").toString().isEmpty())
                    return ActionResult::fail("Each device needs a name: " + juce::JSON::toString(device, true));
                const auto type = device.getProperty("type", "output").toString();
                if (type != "output" && type != "input")
                    return ActionResult::fail("Unknown device type: " + type + " (output or input)");
            }
            std::map<juce::String, juce::String> renamed;
            if (auto* object = json["renamed"].getDynamicObject())
                for (const auto& property: object->getProperties())
                    renamed[property.name.toString()] = property.value.toString();
            if (!setHardwareDeviceDefinitions(devices, renamed)) return ActionResult::fail("Could not save the hardware devices");
            return ActionResult::ok();
        }
        if (action == ACTION_ADDRESS_DEVICE_SAVE_DEFINITION){
            // Name, definition JSON (the file's format: {"midi_cc": [{"section", "controls": [[name, cc]...]}]...}, or
            // {"controls": [{"name", "section", "cc"}], "originalName"} as the definition editor sends it)
            if (parameters.size() < 2) return ActionResult::fail("Missing the name and the definition");
            const auto json = jsonFrom(1);
            if (!json.isObject()) return ActionResult::fail("The definition is not a JSON object");
            const auto saved = deviceDefinitions->saveDefinitionJson(parameters[0], json);
            if (saved.isEmpty()) return ActionResult::fail("Could not save the definition");
            return ActionResult::ok(ActionResult::object("definition", saved));
        }
        if (parameters.size() < 1){
            return ActionResult::fail("Missing the device");
        }
        juce::String deviceName = parameters[0];
        auto noDevice = [&deviceName] { return ActionResult::fail("No hardware device named " + deviceName); };
        if (action == ACTION_ADDRESS_DEVICE_SEND_ALL_NOTES_OFF_TO_DEVICE){
            auto device = getHardwareDeviceByName(deviceName, HardwareDeviceType::output);
            if (device == nullptr) return noDevice();
            device->sendAllNotesOff();
        } else if (action == ACTION_ADDRESS_DEVICE_LOAD_DEVICE_PRESET){
            if (parameters.size() < 3) return ActionResult::fail("Missing the bank and the preset");
            auto device = getHardwareDeviceByName(deviceName, HardwareDeviceType::output);
            if (device == nullptr) return noDevice();
            int bank = parameters[1].getIntValue();
            int preset = parameters[2].getIntValue();
            device->loadPreset(bank, preset);
        } else if (action == ACTION_ADDRESS_DEVICE_SEND_MIDI){
            if (parameters.size() < 4) return ActionResult::fail("Missing the MIDI bytes");
            auto device = getHardwareDeviceByName(deviceName, HardwareDeviceType::output);
            if (device == nullptr) return noDevice();
            juce::MidiMessage msg = juce::MidiMessage(parameters[1].getIntValue(), parameters[2].getIntValue(), parameters[3].getIntValue());
            device->sendMidi(msg);
        } else if (action == ACTION_ADDRESS_DEVICE_SET_NOTES_MAPPING){
            if (parameters.size() < 2) return ActionResult::fail("Missing the mapping");
            auto device = getHardwareDeviceByName(deviceName, HardwareDeviceType::input);
            if (device == nullptr) return noDevice();
            juce::String serializedMapping = parameters[1];  // 128 ints serialized into string, separated by comas
            device->setNotesMapping(serializedMapping);
        } else if (action == ACTION_ADDRESS_DEVICE_SET_CC_MAPPING){
            if (parameters.size() < 2) return ActionResult::fail("Missing the mapping");
            auto device = getHardwareDeviceByName(deviceName, HardwareDeviceType::input);
            if (device == nullptr) return noDevice();
            juce::String serializedMapping = parameters[1];  // 128 ints serialized into string, separated by comas
            device->setControlChangeMapping(serializedMapping);
        } else if (action == ACTION_ADDRESS_DEVICE_SET_MPE){
            if (parameters.size() < 2 || (parameters[1] != "0" && parameters[1] != "1")) return ActionResult::fail("Missing 0 or 1");
            if (getHardwareDeviceByName(deviceName, HardwareDeviceType::output) == nullptr) return noDevice();
            if (!setOutputDeviceMpe(deviceName, parameters[1] == "1")) return ActionResult::fail("Could not save the hardware devices");
        } else if (action == ACTION_ADDRESS_DEVICE_SET_DEFINITION_CHOICE){
            // The definition a device uses: a name, "" (automatic: the one named as its short name) or "-" (the
            // generic CCs); optionally the device's old name, if it was just renamed
            const auto choice = parameters.size() > 1 ? parameters[1] : juce::String();
            if (parameters.size() > 2 && parameters[2].isNotEmpty()) deviceDefinitions->deviceRenamed(parameters[2], deviceName);
            else if (getHardwareDeviceByName(deviceName, HardwareDeviceType::output) == nullptr) return noDevice();
            if (choice.isNotEmpty() && choice != "-"){
                bool exists = false;
                for (const auto& definition: deviceDefinitions->getAll()) exists = exists || definition.name == choice;
                if (!exists) return ActionResult::fail("No device definition named " + choice);
            }
            if (choice.isEmpty()) deviceDefinitions->clearAssignment(deviceName);
            else deviceDefinitions->assign(deviceName, choice == "-" ? juce::String() : choice);
        } else {
            return ActionResult::fail("Unknown action: " + action);
        }
        return ActionResult::ok();
    
    } else if (action == ACTION_ADDRESS_SCENE_ADD) {
        const int position = parameters.size() > 0 && parameters[0].isNotEmpty() ? parameters[0].getIntValue() : getNumScenes();
        if (position < 0 || position > getNumScenes()){
            return ActionResult::fail("No position " + parameters[0]);
        }
        return addScene(position);

    } else if (action.startsWith(ACTION_ADDRESS_SCENE)) {
        if (parameters.size() < 1){
            return ActionResult::fail("Missing the scene");
        }
        int sceneNum = parameters[0].getIntValue();
        const int numScenes = tracks != nullptr && tracks->objects.size() > 0 ? tracks->objects[0]->getNumberOfClips() : 0;
        if (!juce::isPositiveAndBelow(sceneNum, numScenes)){
            return ActionResult::fail("No scene " + parameters[0]);
        }
        if (action == ACTION_ADDRESS_SCENE_PLAY){
            playScene(sceneNum);
        } else if (action == ACTION_ADDRESS_SCENE_DUPLICATE){
            return duplicateScene(sceneNum);
        } else if (action == ACTION_ADDRESS_SCENE_SET_NAME){
            // "" for the default name ("Scene <n>")
            setSceneName(sceneNum, parameters.size() > 1 ? parameters[1] : juce::String());
        } else if (action == ACTION_ADDRESS_SCENE_REMOVE){
            return removeScene(sceneNum);
        } else if (action == ACTION_ADDRESS_SCENE_MOVE){
            if (parameters.size() < 2) return ActionResult::fail("Missing the new position");
            return moveScene(sceneNum, parameters[1].getIntValue());
        } else if (action == ACTION_ADDRESS_SCENE_SET_LENGTH){
            if (parameters.size() < 2) return ActionResult::fail("Missing the length");
            const double beats = parameters[1].getDoubleValue();
            if (!(beats >= 0.0) || beats > 100000.0) return ActionResult::fail("The length must be 0 (none) or more beats");
            setSceneLength(sceneNum, beats);
        } else if (action == ACTION_ADDRESS_SCENE_COPY){
            copySceneClips(sceneNum);
        } else if (action == ACTION_ADDRESS_SCENE_PASTE){
            if (!hasCopiedSceneClips()) return ActionResult::fail("No scene was copied");
            const auto result = pasteSceneClips(sceneNum);
            if (result.isError()) return result;
        } else {
            return ActionResult::fail("Unknown action: " + action);
        }
        return ActionResult::ok();
         
    } else if (action.startsWith(ACTION_ADDRESS_TRANSPORT)) {
        if (action == ACTION_ADDRESS_TRANSPORT_PLAY_STOP || action == ACTION_ADDRESS_TRANSPORT_PLAY){
            if (musicalContext->playheadIsPlaying()){
                // If it is playing, stop it (play: do nothing)
                if (action == ACTION_ADDRESS_TRANSPORT_PLAY_STOP){
                    shouldToggleIsPlaying = true;
                }
            } else{
                // If it is not playing, check if there are record-armed clips and, if so, do count-in before playing
                bool recordCuedClipsFound = false;
                for (auto track: tracks->objects){
                    if (track->hasClipsCuedToRecord()){
                        recordCuedClipsFound = true;
                        break;
                    }
                }
                if (recordCuedClipsFound){
                    musicalContext->setPlayheadIsDoingCountIn(true);
                } else {
                    shouldToggleIsPlaying = true;
                }
            }
        } else if (action == ACTION_ADDRESS_TRANSPORT_STOP){
            if (musicalContext->playheadIsPlaying()){
                // If it is playing, stop it
                shouldToggleIsPlaying = true;
            }
        } else if (action == ACTION_ADDRESS_TRANSPORT_SET_BPM){
            if (parameters.size() < 1) return ActionResult::fail("Missing the tempo");
            float newBpm = parameters[0].getFloatValue();
            if (!(newBpm > 0.0 && newBpm < 400.0)){
                return ActionResult::fail("The tempo must be between 0 and 400");
            }
            // Applied here (between two slices, as the engine lock is held) so that the state is not modified
            // on the audio thread
            musicalContext->setBpm((double)newBpm);
            shouldStartSendingPushMidiClockBurst = true;
        } else if (action == ACTION_ADDRESS_TRANSPORT_SET_METER){
            if (parameters.size() < 1) return ActionResult::fail("Missing the meter");
            int newMeter = parameters[0].getIntValue();
            if (newMeter <= 0){
                return ActionResult::fail("The meter must be positive");
            }
            if (musicalContext->playheadIsDoingCountIn()){
                // Don't allow chaning meter while doing count in, this could lead to severe disaster
                return ActionResult::fail("The meter can't change during the count in");
            }
            musicalContext->setMeter(newMeter);
        } else {
            return ActionResult::fail("Unknown action: " + action);
        }
        return ActionResult::ok();
        
    } else if (action.startsWith(ACTION_ADDRESS_METRONOME)) {
        if (action == ACTION_ADDRESS_METRONOME_ON){
            musicalContext->setMetronome(true);
        } else if (action == ACTION_ADDRESS_METRONOME_OFF){
            musicalContext->setMetronome(false);
        } else if (action == ACTION_ADDRESS_METRONOME_ON_OFF){
            musicalContext->toggleMetronome();
        } else {
            return ActionResult::fail("Unknown action: " + action);
        }
        return ActionResult::ok();
        
    } else if (action.startsWith(ACTION_ADDRESS_SESSION)) {
        return processSessionAction(action, parameters);

    } else if (action.startsWith(ACTION_ADDRESS_SETTINGS)) {
        if (action == ACTION_ADDRESS_SETTINGS_LOAD_SESSION) {
            return processSessionAction(ACTION_ADDRESS_SESSION_LOAD, parameters);
        } else if (action == ACTION_ADDRESS_SETTINGS_SAVE_SESSION){
            return processSessionAction(ACTION_ADDRESS_SESSION_SAVE, parameters);
        } else if (action == ACTION_ADDRESS_SETTINGS_NEW_SESSION){
            return processSessionAction(ACTION_ADDRESS_SESSION_NEW, parameters);
        } else if (action == ACTION_ADDRESS_SETTINGS_FIXED_VELOCITY){
            if (parameters.size() < 1) return ActionResult::fail("Missing the velocity");
            fixedVelocity = parameters[0].getIntValue();
        } else if (action == ACTION_ADDRESS_SETTINGS_FIXED_LENGTH){
            if (parameters.size() < 1) return ActionResult::fail("Missing the length");
            fixedLengthRecordingBars = parameters[0].getIntValue();
            
            // If there are empty clips cued to record and playhead is stopped, also update their length
            for (int track_num=0; track_num<tracks->objects.size(); track_num++){
                auto track = tracks->objects[track_num];
                for (int clip_num=0; clip_num<track->getNumberOfClips(); clip_num++){
                    auto clip = track->getClipAt(clip_num);
                    if (!clip->hasSequenceEvents() && clip->isCuedToStartRecording() && !clip->isRecording() && !clip->isPlaying()){
                        clip->setClipLengthToGlobalFixedLength();
                    }
                }
            }
            
        } else if (action == ACTION_ADDRESS_TRANSPORT_RECORD_AUTOMATION){
            recordAutomationEnabled = !recordAutomationEnabled;
        
        } else if (action == ACTION_ADDRESS_SETTINGS_TOGGLE_DEBUG_SYNTH){
            renderWithInternalSynth = !renderWithInternalSynth;
        } else {
            return ActionResult::fail("Unknown action: " + action);
        }
        return ActionResult::ok();
        
    } else if (action == ACTION_ADDRESS_GET_STATE) {
        juce::String stateType = parameters[0];
        if (stateType == "full"){
            juce::OSCMessage returnMessage = juce::OSCMessage(ACTION_ADDRESS_FULL_STATE);
            returnMessage.addInt32(stateUpdateID);
            returnMessage.addString(state.toXmlString(juce::XmlElement::TextFormat().singleLine()));
            sendMessageToController(returnMessage);
        }
        return ActionResult::ok();
    } else if (action == ACTION_ADDRESS_SHEPHERD_CONTROLLER_READY) {
        // Set midi in connection to false so the method to initialize midi in is retrieggered at next timer call
        // This is to prevent issues caused by the order in which frontend and backend are started (if using virtual midi
        // devices in the contorller app that should be connected here, these will need reconnection after controller
        // restarts)
        shouldTryInitializeMidiInputs = true;
        
        // Also in dev mode trigger reload ui
        #if JUCE_DEBUG
        juce::Time::waitForMillisecondCounter(juce::Time::getMillisecondCounter() + 2000);
        sendActionMessage(ACTION_UPDATE_DEVUI_RELOAD_BROWSER);
        #endif
        return ActionResult::ok();
    }
    return ActionResult::fail("Unknown action: " + action);
}

ActionResult Sequencer::processSessionAction (const juce::String& action, const juce::StringArray& parameters)
{
    auto sessionResult = [this] { return ActionResult::ok(ActionResult::object("session", state.getChildWithName(ShepherdIDs::SESSION)[ShepherdIDs::uuid])); };
    if (action == ACTION_ADDRESS_SESSION_LOAD) {
        if (parameters.size() < 1 || parameters[0].trim().isEmpty()) return ActionResult::fail("Missing the session's name");
        const auto file = sessionFileFor(parameters[0]);
        if (!file.existsAsFile()) return ActionResult::fail("No session named " + parameters[0]);
        loadSessionFromFile(file);
        return sessionResult();
    } else if (action == ACTION_ADDRESS_SESSION_SAVE){
        if (parameters.size() < 1 || parameters[0].trim().isEmpty()) return ActionResult::fail("Missing the session's name");
        juce::String error;
        if (! saveSessionTo(sessionFileFor(parameters[0]), error)) return ActionResult::fail(error);
        return ActionResult::ok(ActionResult::object("file", sessionFile.getFullPathName()));
    } else if (action == ACTION_ADDRESS_SESSION_NEW){
        if (parameters.size() < 2) return ActionResult::fail("Missing the number of tracks and scenes");
        int numTracks = parameters[0].getIntValue();
        int numScenes = parameters[1].getIntValue();
        if (numTracks < 1 || numScenes < 1){
            return ActionResult::fail("A session needs a track and a scene at least");
        }
        loadNewEmptySession(numTracks, numScenes);
        return sessionResult();
    } else if (action == ACTION_ADDRESS_SESSION_UNDO || action == ACTION_ADDRESS_SESSION_REDO){
        const bool done = action == ACTION_ADDRESS_SESSION_UNDO ? undo() : redo();
        return ActionResult::ok(ActionResult::object("done", done));
    }
    return ActionResult::fail("Unknown action: " + action);
}

const char* const Sequencer::clipPropertiesAllowed[] = { "editorView", "stepRows", "stepBaseNote", "stepSize", "stepDrumNames", "stepRowNames", "stepPluginNames", "generatorAutoApply", "polymeter", "maxClipLengthInBeats",
                                                         "audioGain", "audioSpeed", "audioStretch", "audioPitch", "audioStart", "audioBpm", "audioFollowTempo", nullptr };

std::optional<juce::var> Sequencer::clipPropertyValue (const juce::String& name, const juce::String& text)
{
    // The clip settings that /clip/setProperty may change (others have their own actions), with their values' types
    auto number = [&text] () -> std::optional<double> {
        if (text.trim().isEmpty() || !text.trim().containsOnly("0123456789.-+eE")) return std::nullopt;
        return text.getDoubleValue();
    };
    if (name == "editorView"){
        if (text != "roll" && text != "steps") return std::nullopt;
        return juce::var(text);
    }
    if (name == "audioBpm"){
        if (!number() || *number() < 10.0 || *number() > 999.0) return std::nullopt;
        return juce::var(*number());
    }
    if (name == "maxClipLengthInBeats"){
        if (!number() || *number() <= 0.0) return std::nullopt;  // Polymeter clips always have one
        return juce::var(*number());
    }
    if (name == "stepRowNames"){
        if (text != "notes" && text != "numbers" && text != "drums") return std::nullopt;
        return juce::var(text);
    }
    if (name == "stepDrumNames" || name == "stepPluginNames" || name == "generatorAutoApply" || name == "audioFollowTempo" || name == "polymeter"){
        if (text != "0" && text != "1") return std::nullopt;
        return juce::var(text == "1");
    }
    if (name == "stepRows" || name == "stepBaseNote"){
        auto n = number();
        if (!n) return std::nullopt;
        const int value = juce::roundToInt(*n);
        if (name == "stepRows" ? !juce::isPositiveAndBelow(value - 1, 64) : !juce::isPositiveAndBelow(value, 128)) return std::nullopt;
        return juce::var(value);
    }
    for (auto* allowed = clipPropertiesAllowed; *allowed != nullptr; ++allowed){
        if (name == *allowed){
            auto n = number();
            if (!n) return std::nullopt;
            return juce::var(*n);
        }
    }
    return std::nullopt;
}

ActionResult Sequencer::processClipAction (const juce::String& action, const juce::StringArray& parameters)
{
    if (parameters.size() < 2){
        return ActionResult::fail("Missing the track and the clip");
    }
    juce::String trackUUID = parameters[0];
    juce::String clipUUID = parameters[1];
    auto* track = getTrackWithUUID(trackUUID);
    if (track == nullptr){
        return ActionResult::fail("No track with uuid " + trackUUID);
    }
    auto* clip = track->getClipWithUUID(clipUUID);
    if (clip == nullptr){
        return ActionResult::fail("No clip with uuid " + clipUUID);
    }
    auto needs = [&parameters] (int count) { return parameters.size() >= count; };
    // A frozen clip plays its audio: what would need it rendered again can't be changed (clearing it unfreezes it)
    if (clip->isFrozen()){
        static const juce::StringArray needRendering { ACTION_ADDRESS_CLIP_RECORD_ON_OFF, ACTION_ADDRESS_CLIP_DOUBLE, ACTION_ADDRESS_CLIP_QUANTIZE,
            ACTION_ADDRESS_CLIP_UNDO, ACTION_ADDRESS_CLIP_SET_LENGTH, ACTION_ADDRESS_CLIP_SET_SEQUENCE, ACTION_ADDRESS_CLIP_EDIT_SEQUENCE,
            ACTION_ADDRESS_CLIP_SET_STEP_ROW_LENGTH };
        if (needRendering.contains(action)){
            return ActionResult::fail("The clip is frozen: unfreeze it to change it");
        }
        // And what changes how a polymeter clip plays
        if (action == ACTION_ADDRESS_CLIP_SET_PROPERTY && parameters.size() >= 3
            && (parameters[2] == "polymeter" || parameters[2] == "maxClipLengthInBeats"
                || (clip->isPolymeter() && (parameters[2] == "stepSize" || parameters[2] == "stepRows" || parameters[2] == "stepBaseNote")))){
            return ActionResult::fail("The clip is frozen: unfreeze it to change it");
        }
    }
    if (action == ACTION_ADDRESS_CLIP_DOUBLE && clip->isPolymeter()){
        return ActionResult::fail("Polymeter clips can't be doubled");
    }
    juce::var result;
    if (action == ACTION_ADDRESS_CLIP_PLAY){
        if (!clip->isPlaying()){
            track->stopAllPlayingClipsExceptFor(clipUUID, false, true, false);
            clip->togglePlayStop();
        }
    } else if (action == ACTION_ADDRESS_CLIP_PLAY_FROM){
        // Now, from that position of the clip (the transport starts if it is stopped)
        if (!needs(3)) return ActionResult::fail("Missing the position");
        track->stopAllPlayingClipsExceptFor(clipUUID, true, true, false);
        const bool transportPlaying = musicalContext->playheadIsPlaying();
        clip->playFrom(parameters[2].getDoubleValue(), transportPlaying ? musicalContext->getPlayheadPositionInBeats() : 0.0);
        if (!transportPlaying && !musicalContext->playheadIsDoingCountIn()){
            shouldToggleIsPlaying = true;
        }
    } else if (action == ACTION_ADDRESS_CLIP_STOP){
        if (clip->isPlaying()){
            clip->togglePlayStop();
        }
    } else if (action == ACTION_ADDRESS_CLIP_PLAY_STOP){
        if (!clip->isPlaying()){
            track->stopAllPlayingClipsExceptFor(clipUUID, false, true, false);
        }
        clip->togglePlayStop();
    } else if (action == ACTION_ADDRESS_CLIP_RECORD_ON_OFF){
        if (!clip->isPlaying()){
            track->stopAllPlayingClipsExceptFor(clipUUID, false, true, false);
        }
        clip->toggleRecord();
    } else if (action == ACTION_ADDRESS_CLIP_CLEAR){
        clip->clearClip();
    } else if (action == ACTION_ADDRESS_CLIP_DOUBLE){
        clip->doubleSequence();
    } else if (action == ACTION_ADDRESS_CLIP_UNDO){
        clip->undo();
    } else if (action == ACTION_ADDRESS_CLIP_SET_PROPERTY){
        if (!needs(4)) return ActionResult::fail("Missing the property and its value");
        auto value = clipPropertyValue(parameters[2], parameters[3]);
        if (!value) return ActionResult::fail("Can't set " + parameters[2] + " to " + parameters[3] + " (" + juce::StringArray(clipPropertiesAllowed).joinIntoString(", ") + ")");
        // An audio clip whose audio starts or stops following the tempo, or gets another tempo: its length changes, so
        // that it plays the same part of the audio (a bar of a loop is still a bar, at any tempo)
        const bool tempoOfAudio = parameters[2] == "audioFollowTempo" || parameters[2] == "audioBpm";
        const double tempo = clip->getClipBpm();
        auto beatsPerSecond = [&clip, tempo] {
            const double audioBpm = clip->state.getProperty(AudioClipIDs::audioBpm, 0.0);
            const bool follows = clip->state.getProperty(AudioClipIDs::audioFollowTempo, false);
            return (follows && audioBpm > 0.0 ? audioBpm : tempo) / 60.0;
        };
        const double before = beatsPerSecond();
        clip->state.setProperty(juce::Identifier(parameters[2]), *value, nullptr);
        const double length = clip->getLengthInBeats();
        if (tempoOfAudio && clip->state.getProperty(AudioClipIDs::audioFile).toString().isNotEmpty() && length > 0.0 && before > 0.0){
            const double newLength = juce::jmax(1.0, std::round(length / before * beatsPerSecond()));  // Whole beats
            if (newLength != length){
                clip->setClipLength(newLength);
            }
        }
    } else if (action == ACTION_ADDRESS_CLIP_COPY){
        copyClip(getTrackIndexWithUUID(trackUUID), getClipIndexWithUUID(getTrackIndexWithUUID(trackUUID), clipUUID));
    } else if (action == ACTION_ADDRESS_CLIP_PASTE){
        if (!hasCopiedClip()) return ActionResult::fail("No clip was copied");
        if (clip->isRecording() || clip->isCuedToStartRecording()) return ActionResult::fail("Can't paste into a clip that records");
        const int t = getTrackIndexWithUUID(trackUUID);
        const auto result = pasteClip(t, getClipIndexWithUUID(t, clipUUID));
        if (result.isError()) return result;
    } else if (action == ACTION_ADDRESS_CLIP_COPY_TO){
        if (!needs(4)) return ActionResult::fail("Missing the target track and clip");
        const int toTrack = getTrackIndexWithUUID(parameters[2]);
        const int toClip = getClipIndexWithUUID(toTrack, parameters[3]);
        if (toTrack < 0) return ActionResult::fail("No track with uuid " + parameters[2]);
        if (toClip < 0) return ActionResult::fail("No clip with uuid " + parameters[3]);
        auto* target = getClipAt(toTrack, toClip);
        if (target->isRecording() || target->isCuedToStartRecording()) return ActionResult::fail("Can't copy into a clip that records");
        const int t = getTrackIndexWithUUID(trackUUID);
        const auto result = copyClipTo(t, getClipIndexWithUUID(t, clipUUID), toTrack, toClip);
        if (result.isError()) return result;
    } else if (action == ACTION_ADDRESS_CLIP_QUANTIZE){
        if (!needs(3)) return ActionResult::fail("Missing the quantization step");
        double quantizationStep = (double)parameters[2].getFloatValue();
        clip->quantizeSequence(quantizationStep);
    } else if (action == ACTION_ADDRESS_CLIP_SET_STEP_ROW_LENGTH){
        // Polymeter: a row's length in steps (0: the default length)
        if (!needs(4)) return ActionResult::fail("Missing the note and the steps");
        const int note = parameters[2].getIntValue(), steps = parameters[3].getIntValue();
        if (!parameters[2].trim().containsOnly("0123456789") || !juce::isPositiveAndBelow(note, 128)) return ActionResult::fail("The note must be 0 to 127");
        if (!parameters[3].trim().containsOnly("0123456789") || steps > 1024) return ActionResult::fail("The steps must be 0 (no length of its own) to 1024");
        clip->setStepRowLength(note, steps);
    } else if (action == ACTION_ADDRESS_CLIP_SET_LENGTH){
        if (!needs(3)) return ActionResult::fail("Missing the length");
        double newLength = (double)parameters[2].getFloatValue();
        clip->setClipLength(newLength);
    } else if (action == ACTION_ADDRESS_CLIP_SET_BPM_MULTIPLIER){
        if (!needs(3)) return ActionResult::fail("Missing the bpm multiplier");
        double newBpmMultiplier = (double)parameters[2].getFloatValue();
        clip->setBpmMultiplier(newBpmMultiplier);
    } else if (action == ACTION_ADDRESS_CLIP_SET_SEQUENCE) {
        if (!needs(3)) return ActionResult::fail("Missing the sequence");
        // New sequence data is passed in JSON format, eg:
        /*{
           "clipLength": 6,
           "sequenceEvents": [
             {"type": 1, "midiNote": 79, "midiVelocity": 1.0, "timestamp": 0.29, "duration": 0.65},  // type 1 = note event
             {"type": 1, "midiNote": 73, "midiVelocity": 1.0, "timestamp": 2.99, "duration": 1.42},
             {"type": 0, "eventMidiBytes": "73,21,56", "timestamp": 2.99},  // type 0 = generic midi message
             {"type": 1, "midiNote": 60, ..., "pressure": "0:0.2 0.5:0.9", "glide": "0:0 0.4:2"},  // optional expression curves (see Expression.h)
             {"type": 2, "controller": "cc74", "points": "0:0.5 2:1"},  // type 2 = automation lane of a controller
             ...
           ]
        }*/
        juce::var sequenceData = juce::JSON::parse(parameters[2]);
        if (sequenceData["sequenceEvents"].getArray() == nullptr){
            return ActionResult::fail("The sequence has no sequenceEvents");
        }
        // Remove all existing notes from sequence and set length to new clip length
        clip->clearClipSequence();
        clip->setClipLength((double)sequenceData["clipLength"]);
        // Add new sequence events to the sequence
        juce::Array<juce::var>* sequenceEvents = sequenceData["sequenceEvents"].getArray();
        for (juce::var eventData: *sequenceEvents){
            if ((int)eventData["type"] == SequenceEventType::note){
                double timestamp = (double)eventData["timestamp"];
                int midiNote = (int)eventData["midiNote"];
                float midiVelocity = (float)eventData["midiVelocity"];
                double duration = (double)eventData["duration"];
                auto event = ShepherdHelpers::createSequenceEventOfTypeNote(timestamp, midiNote, midiVelocity, duration);
                setExpressionProperties(event, eventData);
                clip->state.addChild(event, -1, nullptr);
            } else if ((int)eventData["type"] == SequenceEventType::midi){
                double timestamp = (double)eventData["timestamp"];
                juce::String eventMidiBytes = eventData["eventMidiBytes"].toString();
                clip->state.addChild(ShepherdHelpers::createSequenceEventFromMidiBytesString(timestamp, eventMidiBytes), -1, nullptr);
            } else if ((int)eventData["type"] == SequenceEventType::automation){
                clip->state.addChild(createAutomationEvent(eventData), -1, nullptr);
            }
        }
    } else if (action == ACTION_ADDRESS_CLIP_EDIT_SEQUENCE) {
        if (!needs(3)) return ActionResult::fail("Missing the edit");
        // New sequence data is passed in JSON format, eg:
        /*{
           "action": "removeEvent" | "editEvent" | "addEvent" | "removeEvents",  // One of these options
           "eventUUIDs": ["356cbbdjgf...", ...],  // Used by "removeEvents" only (several at once)
           "eventUUID":  "356cbbdjgf...", // Used by "removeEvent" and "editEvent" only
           "eventData": {
                "type": 1,
                "midiNote": 79,
                "midiVelocity": 1.0,
                ... // All the event properties that should be updated or "added" (in case of a new event)
            }
        }*/
        juce::var editSequenceData = juce::JSON::parse(parameters[2]);
        juce::String editAction = editSequenceData["action"].toString();
        if (editAction == "removeEvent"){
            clip->removeSequenceEventWithUUID(editSequenceData["eventUUID"]);
        } else if (editAction == "removeEvents"){
            if (auto* uuids = editSequenceData["eventUUIDs"].getArray()){
                for (const auto& uuid : *uuids){
                    clip->removeSequenceEventWithUUID(uuid.toString());
                }
            }
        } else if (editAction == "editEvent"){
            juce::ValueTree sequenceEvent = clip->getSequenceEventWithUUID(editSequenceData["eventUUID"]);
            if (!sequenceEvent.isValid()){
                return ActionResult::fail("No event with uuid " + editSequenceData["eventUUID"].toString());
            }
            if ((int)sequenceEvent.getProperty(ShepherdIDs::type) == SequenceEventType::note){
                juce::var eventData = editSequenceData["eventData"];
                if (eventData.hasProperty("midiNote")) {
                    sequenceEvent.setProperty(ShepherdIDs::midiNote, (int)eventData["midiNote"], nullptr);
                }
                if (eventData.hasProperty("midiVelocity")) {
                    sequenceEvent.setProperty(ShepherdIDs::midiVelocity, (float)eventData["midiVelocity"], nullptr);
                }
                if (eventData.hasProperty("chance")) {
                    sequenceEvent.setProperty(ShepherdIDs::chance, (float)eventData["chance"], nullptr);
                }
                if (eventData.hasProperty("timestamp")) {
                    sequenceEvent.setProperty(ShepherdIDs::timestamp, (double)eventData["timestamp"], nullptr);
                }
                if (eventData.hasProperty("utime")) {
                    sequenceEvent.setProperty(ShepherdIDs::uTime, (double)eventData["utime"], nullptr);
                }
                if (eventData.hasProperty("duration")) {
                    sequenceEvent.setProperty(ShepherdIDs::duration, (double)eventData["duration"], nullptr);
                }
                setExpressionProperties(sequenceEvent, eventData);
            } else if ((int)sequenceEvent.getProperty(ShepherdIDs::type) == SequenceEventType::automation){
                setExpressionProperties(sequenceEvent, editSequenceData["eventData"]);
            } else if ((int)sequenceEvent.getProperty(ShepherdIDs::type) == SequenceEventType::midi){
                juce::var eventData = editSequenceData["eventData"];
                if (eventData.hasProperty("timestamp")) {
                    sequenceEvent.setProperty(ShepherdIDs::timestamp, (double)eventData["timestamp"], nullptr);
                }
                if (eventData.hasProperty("utime")) {
                    sequenceEvent.setProperty(ShepherdIDs::uTime, (double)eventData["utime"], nullptr);
                }
                if (eventData.hasProperty("eventMidiBytes")) {
                    sequenceEvent.setProperty(ShepherdIDs::eventMidiBytes, eventData["eventMidiBytes"].toString(), nullptr);
                }
            }
        } else if (editAction == "addEvent") {
            // Create new sequence event
            juce::var eventData = editSequenceData["eventData"];
            if ((int)eventData["type"] == SequenceEventType::note){
                double timestamp = (double)eventData["timestamp"];
                int midiNote = (int)eventData["midiNote"];
                float midiVelocity = (float)eventData["midiVelocity"];
                double duration = (double)eventData["duration"];
                double utime = (double)eventData["utime"];
                float chance = eventData.hasProperty("chance") ? (float)eventData["chance"] : 1.0f;
                auto event = ShepherdHelpers::createSequenceEventOfTypeNote(timestamp, midiNote, midiVelocity, duration, utime, chance);
                setExpressionProperties(event, eventData);
                clip->state.addChild(event, -1, nullptr);
                result = ActionResult::object("event", event[ShepherdIDs::uuid]);
            } else if ((int)eventData["type"] == SequenceEventType::midi){
                double timestamp = (double)eventData["timestamp"];
                juce::String eventMidiBytes = eventData["eventMidiBytes"].toString();
                double utime = (double)eventData["utime"];
                auto event = ShepherdHelpers::createSequenceEventFromMidiBytesString(timestamp, eventMidiBytes, utime);
                clip->state.addChild(event, -1, nullptr);
                result = ActionResult::object("event", event[ShepherdIDs::uuid]);
            } else if ((int)eventData["type"] == SequenceEventType::automation){
                auto event = createAutomationEvent(eventData);
                clip->state.addChild(event, -1, nullptr);
                result = ActionResult::object("event", event[ShepherdIDs::uuid]);
            } else {
                return ActionResult::fail("Unknown event type");
            }
        } else {
            return ActionResult::fail("Unknown editSequence action: " + editAction);
        }
    } else {
        return ActionResult::fail("Unknown action: " + action);
    }
    return ActionResult::ok(result);
}

//==============================================================================

void Sequencer::valueTreePropertyChanged (juce::ValueTree& treeWhosePropertyHasChanged, const juce::Identifier& property)
{
    // We should never call this function from the realtime thread because editing VT might not be RT safe...
    // jassert(juce::MessageManager::getInstance()->isThisTheMessageThread());
    
    if (! isVolatileProperty(property))
        noteSessionTreeChanged(treeWhosePropertyHasChanged);

    // Send state update to UI
    juce::OSCMessage message = juce::OSCMessage(ACTION_ADDRESS_STATE_UPDATE);
    message.addString("propertyChanged");
    message.addInt32(stateUpdateID);
    message.addString(uuidForStateUpdate(treeWhosePropertyHasChanged, treeWhosePropertyHasChanged.getParent()));
    message.addString(treeWhosePropertyHasChanged.getType().toString());
    message.addString(property.toString());
    message.addString(treeWhosePropertyHasChanged[property].toString());
    sendMessageToController(message);
    stateUpdateID += 1;
}

void Sequencer::valueTreeChildAdded (juce::ValueTree& parentTree, juce::ValueTree& childWhichHasBeenAdded)
{
    // We should never call this function from the realtime thread because editing VT might not be RT safe...
    // jassert(juce::MessageManager::getInstance()->isThisTheMessageThread());
    
    noteSessionTreeChanged(parentTree);

    // Send state update to UI
    juce::OSCMessage message = juce::OSCMessage(ACTION_ADDRESS_STATE_UPDATE);
    message.addString("addedChild");
    message.addInt32(stateUpdateID);
    message.addString(uuidForStateUpdate(parentTree, parentTree.getParent()));
    message.addString(parentTree.getType().toString());
    message.addInt32(parentTree.indexOf(childWhichHasBeenAdded));
    message.addString(childWhichHasBeenAdded.toXmlString(juce::XmlElement::TextFormat().singleLine()));
    sendMessageToController(message);
    stateUpdateID += 1;
}

void Sequencer::valueTreeChildRemoved (juce::ValueTree& parentTree, juce::ValueTree& childWhichHasBeenRemoved, int indexFromWhichChildWasRemoved)
{
    // We should never call this function from the realtime thread because editing VT might not be RT safe...
    // jassert(juce::MessageManager::getInstance()->isThisTheMessageThread());
    
    noteSessionTreeChanged(parentTree);

    // Send state update to UI
    juce::OSCMessage message = juce::OSCMessage(ACTION_ADDRESS_STATE_UPDATE);
    message.addString("removedChild");
    message.addInt32(stateUpdateID);
    message.addString(uuidForStateUpdate(childWhichHasBeenRemoved, parentTree));
    message.addString(childWhichHasBeenRemoved.getType().toString());
    sendMessageToController(message);
    stateUpdateID += 1;
}

void Sequencer::valueTreeChildOrderChanged (juce::ValueTree& parentTree, int oldIndex, int newIndex)
{
    // A child moved (e.g. an effect of a track): movedChild with the parent and the old and new index of the child
    noteSessionTreeChanged(parentTree);

    juce::OSCMessage message = juce::OSCMessage(ACTION_ADDRESS_STATE_UPDATE);
    message.addString("movedChild");
    message.addInt32(stateUpdateID);
    message.addString(uuidForStateUpdate(parentTree, parentTree.getParent()));
    message.addString(parentTree.getType().toString());
    message.addInt32(oldIndex);
    message.addInt32(newIndex);
    sendMessageToController(message);
    stateUpdateID += 1;
}

void Sequencer::valueTreeParentChanged (juce::ValueTree& treeWhoseParentHasChanged)
{
    // We should never call this function from the realtime thread because editing VT might not be RT safe...
    // jassert(juce::MessageManager::getInstance()->isThisTheMessageThread());
}

//==============================================================================

void Sequencer::debugState() {
    DBG(state.toXmlString());
}
