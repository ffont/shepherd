/*
  ==============================================================================

    Sequencer.h
    Created: 10 Jun 2022 12:07:14pm
    Author:  Frederic Font Corbera

  ==============================================================================
*/

#pragma once

#include "NoteRepeat.h"
#include <JuceHeader.h>
#include "helpers_shepherd.h"
#include "MusicalContext.h"
#include "HardwareDevice.h"
#include "SynthAudioSource.h"
#include "Playhead.h"
#include "Clip.h"
#include "Track.h"
#include "ActionResult.h"
#include "common/Fifo.h"
#if USE_WS_SERVER
#include "WebSocketCrypto.h"  // Before server_ws.hpp (instead of OpenSSL)
#include "server_ws.hpp"
#include <mutex>
#endif


class Sequencer; // Forward declaration

/** The time of a slice for the MIDI effects (see MidiEffects.h): its start and length in beats (the playhead's while
    the transport plays, else a clock that keeps going) and in samples. */
struct MidiEffectContext
{
    double beat = 0.0, sliceBeats = 0.0;
    int numSamples = 0;
    bool playing = false;
};
class DeviceDefinitions;

/** The WebSocket server for external controllers (pyshepherd): ws://localhost:<port>/shepherd_coms/. It listens on
    this machine only (127.0.0.1) or, if other devices are allowed (setAllowOtherDevices), on all its network interfaces
    (0.0.0.0), on the first free port from WEBSOCKETS_SERVER_PORT (8126), so that each running instance has its own
    (see getPort). Messages received are passed to the sequencer (wsMessageReceived), which handles them on the message
    thread, with the connection they came from (to reply to it only, see sendTo). */
class ShepherdWebSocketsServer: public juce::Thread
{
public:
    static constexpr int firstPort = WEBSOCKETS_SERVER_PORT, numPorts = 20;

    /** A connected controller (empty when it disconnects). */
    using Connection = std::weak_ptr<void>;

    ShepherdWebSocketsServer(): juce::Thread ("ShepherdWebsocketsServer") {}
    ~ShepherdWebSocketsServer() override { stop(); }

    void setSequencerPointer (Sequencer* _sequencer) { sequencerPtr = _sequencer; }

    /** The port it listens on (-1 while it isn't listening). */
    int getPort() const { return port.load(); }

    bool getAllowOtherDevices() const { return allowOtherDevices.load(); }

    /** Whether other devices can connect (listening on all the network interfaces) or only this machine. Restarts the
        server if it is running (on the same port if it is still free). Message thread. */
    void setAllowOtherDevices (bool shouldAllow)
    {
        if (allowOtherDevices.exchange (shouldAllow) == shouldAllow)
            return;
        if (isThreadRunning())
        {
            stop();
            start();
        }
    }

    /** Starts the server (its thread). */
    void start()
    {
        #if USE_WS_SERVER
        {
            const std::lock_guard<std::mutex> lock (serverMutex);
            stopping = false;
        }
        #endif
        startThread (juce::Thread::Priority::low);
    }

    /** Sends a message to every connected controller (any thread); makeMessage is only called if there is one. */
    template <typename MakeMessage>
    void sendToAll (MakeMessage&& makeMessage)
    {
        #if USE_WS_SERVER
        const std::lock_guard<std::mutex> lock (serverMutex);
        if (server == nullptr)
            return;
        const auto connections = server->get_connections();
        if (connections.empty())
            return;
        const std::string message = makeMessage();
        for (auto& connection : connections)
            connection->send (message);
        #else
        juce::ignoreUnused (makeMessage);
        #endif
    }

    /** Sends a message to one controller, if it is still connected (any thread). */
    void sendTo (const Connection& connection, const std::string& message)
    {
        #if USE_WS_SERVER
        const std::lock_guard<std::mutex> lock (serverMutex);
        if (server == nullptr)
            return;
        if (auto target = std::static_pointer_cast<WsServer::Connection> (connection.lock()))
            target->send (message);
        #else
        juce::ignoreUnused (connection, message);
        #endif
    }

    /** Stops the server and its thread. */
    void stop()
    {
        #if USE_WS_SERVER
        {
            const std::lock_guard<std::mutex> lock (serverMutex);
            stopping = true;
        }
        // Again until it is stopped (it may be stopped before it runs)
        for (int i = 0; i < 100 && isThreadRunning(); ++i)
        {
            {
                const std::lock_guard<std::mutex> lock (serverMutex);
                if (server != nullptr)
                    server->stop();
            }
            juce::Thread::sleep (20);
        }
        #endif
        stopThread (1000);
    }

    inline void run() override;  // Implemented after Sequencer is defined

private:
    static bool isSomethingListening (int portToCheck)
    {
        juce::StreamingSocket socket;
        return socket.connect ("127.0.0.1", portToCheck, 200);
    }

    Sequencer* sequencerPtr = nullptr;
    std::atomic<int> port { -1 };
    std::atomic<bool> allowOtherDevices { false };
    int lastPort = -1;  // The port it listened on (to keep it when restarted; server thread)
    #if USE_WS_SERVER
    using WsServer = SimpleWeb::SocketServer<SimpleWeb::WS>;
    std::mutex serverMutex;
    WsServer* server = nullptr;  // The one running (serverMutex)
    bool stopping = false;       // serverMutex
    #endif
};


class Sequencer: private juce::Timer,
                 protected juce::ValueTree::Listener,
                 public juce::ActionBroadcaster

{
public:
    Sequencer();
    ~Sequencer();
    
    void prepareSequencer (int samplesPerBlockExpected, double sampleRate);
    /** Renders the MIDI of a slice (audio thread). The caller must hold ShepherdHelpers::getEngineLock() while it
        calls this and reads the device buffers it fills. */
    void getNextMIDISlice (int sliceNumSamples);
    
    // Some public functions used for testing
    void debugState();
    
    /** A message from a controller (WebSocket server thread): "<address>:<parameters separated by ;>", or with a request
        id first, "#<id> <address>:...". It is performed on the message thread; with an id, the controller that sent it
        gets the result as "/actionResult:<id>;<ok|error|started>;<error text>;<result JSON>" after the state updates
        the action caused (and a second one when a started action finishes). */
    void wsMessageReceived (const juce::String& serializedMessage, ShepherdWebSocketsServer::Connection connection = {});
    /** The port of the WebSocket server for external controllers (ws://localhost:<port>/shepherd_coms/), -1 if it
        isn't listening. */
    int getWebSocketsPort() const { return wsServer.getPort(); }
    /** Whether other devices can connect to the WebSocket server (or only this machine); saved in the settings file
        (backendSettings.json, "allowOtherDevicesToConnect"). */
    bool getWebSocketsAllowOtherDevices() const { return wsServer.getAllowOtherDevices(); }
    void setWebSocketsAllowOtherDevices (bool shouldAllow);
    /** The MIDI output of the Push that controls the app (Setup > Push): it gets bursts of MIDI clock when the
        transport starts, so that its LED animations follow the tempo. "": none (then the pushClockDeviceName of
        the settings file, if any). Message thread. */
    void setPushClockOutput (const juce::String& deviceName);
    /** A property of backendSettings.json (its other properties as they are). Message thread. */
    void setSettingsFileProperty (const juce::String& name, const juce::var& value);
    juce::String getStringPropertyFromSettingsFile(juce::String propertyName);
    int getIntPropertyFromSettingsFile(juce::String propertyName);
    /** Whether the transport plays (not counting in). Audio thread, holding the engine lock. */
    bool isTransportPlaying() { return musicalContext != nullptr && musicalContext->playheadIsPlaying() && ! musicalContext->playheadIsDoingCountIn(); }
    
    // Direct access for a UI running in the same app (native UI). Both must be used from the message thread: the
    // state is modified there (the audio thread never reads or writes it directly).
    /** The whole state (STATE root with the SESSION, its TRACKs, CLIPs and SEQUENCE_EVENTs, and HARDWARE_DEVICES). */
    juce::ValueTree getState() const { return state; }
    /** Performs an action, with the same names and parameters as the actions received from controllers
        (see defines_shepherd.h, e.g. ACTION_ADDRESS_CLIP_PLAY_STOP with the track and clip UUIDs). The UI changes the
        session only this way, so that controllers can do all it does. Long actions return started and call
        onFinished when they finish. */
    ActionResult performAction (const juce::String& action, const juce::StringArray& parameters, ActionCompletion onFinished = {});

    /** Handles the actions of the audio engine (the track's audio, freezing, audio files, the audio device...): it
        returns nothing for an action that isn't its own. The engine sets it when it is created and clears it when it
        is deleted; the sequencer works without one. Called on the message thread, without the engine lock. */
    using ActionHandler = std::function<std::optional<ActionResult> (const juce::String& action, const juce::StringArray& parameters, ActionCompletion onFinished)>;
    void setAudioActionHandler (ActionHandler handler) { audioActionHandler = std::move (handler); }
    /** The index of a track by its uuid, and of a clip of it (-1 if there is none). */
    /** The clip settings /clip/setProperty may change (null-terminated), and a value for one of them from text. */
    static const char* const clipPropertiesAllowed[];
    static std::optional<juce::var> clipPropertyValue (const juce::String& name, const juce::String& text);

    int getTrackIndexWithUUID (const juce::String& trackUUID);
    int getClipIndexWithUUID (int trackIndex, const juce::String& clipUUID);
    
    /** For the audio engine of the native app (audio thread, holding the engine lock): the MIDI that the track with
        this index rendered in the last slice (nullptr if there is no such track). */
    juce::MidiBuffer* getTrackLastSliceMidiBuffer (int trackIndex);
    /** Audio thread: processes a track's MIDI of the slice with its MIDI effects (set by TrackAudioEngine; called after
        the clips and the input played, before the MIDI goes to the output devices and the instruments). */
    std::function<void (int trackIndex, juce::MidiBuffer& midi, const MidiEffectContext& context)> processMidiEffects;
    /** Audio thread: after all the tracks' MIDI effects of the slice (set by TrackAudioEngine: the modulators move their
        targets, on any track). */
    std::function<void()> afterMidiEffects;

    /** The notes a clip's track plays (after its MIDI effects) while the clip plays, at their position in the clip (for
        the clip editor, which shows them; see watchPlayedNotes). */
    struct PlayedNote { int note = 0; float velocity = 0.0f; double beat = 0.0; bool on = false; };
    /** Message thread: the clip whose track's notes are reported (-1: none). */
    void watchPlayedNotes (int trackIndex, int clipIndex) { watchedClip = clipIndex; watchedTrack = trackIndex; }
    /** Message thread: the next note reported (false if none). */
    bool pullPlayedNote (PlayedNote& note) { return playedNotes.pull (note); }
private:
    std::atomic<int> watchedTrack { -1 }, watchedClip { -1 };
    Fifo<PlayedNote, 1024> playedNotes;
    void reportPlayedNotes (int trackIndex, const juce::MidiBuffer& midi, int numSamples);  // Audio thread
    double freeRunningBeat = 0.0;  // The beats of the MIDI effects while the transport is stopped (audio thread)
public:
    /** For the audio engine of the native app (audio thread, holding the engine lock): the clip that the track with
        this index played in the last slice (nullptr if none). */
    Clip* getTrackPlayingClip (int trackIndex);
    /** The clip of a track (message thread; nullptr if there is none). */
    Clip* getClipAt (int trackIndex, int clipIndex);
    /** Copy and paste of clips (message thread). The copied clip (a copy of it as it was) replaces the one where it is
        pasted; its frozen audio is pasted only in the same track (in another track it is pasted as a normal clip). A
        note clip can't be pasted in an audio track, nor an audio clip in another track (they fail, changing nothing),
        except a frozen note clip: its frozen audio is pasted in the audio track as an audio clip (that follows the
        tempo). The clips of a scene are copied and pasted the same way, each in its track (not the scene's name; those
        that can't be pasted are left as they are, and it fails saying so). */
    void copyClip (int trackIndex, int clipIndex);
    bool hasCopiedClip() const { return copiedClip.state.isValid(); }
    ActionResult pasteClip (int trackIndex, int clipIndex);
    /** A copy of a clip in another (as copy and paste, without changing what is copied). */
    ActionResult copyClipTo (int fromTrackIndex, int fromClipIndex, int toTrackIndex, int toClipIndex);
    void copySceneClips (int sceneIndex);
    bool hasCopiedSceneClips() const { return ! copiedSceneClips.empty(); }
    ActionResult pasteSceneClips (int sceneIndex);
    /** For the audio engine of the native app (audio thread, holding the engine lock): the metronome ticks of the last
        slice (note ons, the high note on the first beat of the bar), also during the count in. */
    const juce::MidiBuffer& getLastSliceMetronomeMidiBuffer() const { return midiMetronomeMessages; }
    /** Whether an output hardware device (by name or short name) receives MPE (see MpeConverter). Setting it also
        saves it in hardwareDevices.json (returns false if it couldn't). Message thread. */
    bool isOutputDeviceMpe (const juce::String& deviceName);
    bool setOutputDeviceMpe (const juce::String& deviceName, bool shouldBeMpe);
    /** The device definitions (the controls of the hardware devices). Message thread. */
    DeviceDefinitions& getDeviceDefinitions() { return *deviceDefinitions; }
    /** Sets a property of a read-only node of the state (AUDIO_DEVICE, MIDI_PORTS...; created if needed) to a value as
        JSON, if it changed. Message thread. */
    void setInfoNodeProperty (const juce::Identifier& nodeType, const juce::Identifier& property, const juce::var& value);
    /** The MIDI ports (MIDI_PORTS node). */
    void updateMidiPortsNode();
    /** The hardware devices' definitions (the array of hardwareDevices.json; empty if there is none). */
    juce::var getHardwareDeviceDefinitions();
    /** Saves the definitions in hardwareDevices.json and creates the hardware devices again from them (also opening
        their MIDI ports). The tracks keep their output device (by short name; renamedShortNames: old -> new), or have
        none if it was deleted. Returns false if the file couldn't be written. Message thread. */
    bool setHardwareDeviceDefinitions (const juce::var& definitions, const std::map<juce::String, juce::String>& renamedShortNames = {});
    /** Whether a track's MIDI goes to its output hardware device (message thread). */
    void setTrackSendsMidiToOutputDevice (int trackIndex, bool shouldSend);
    /** The MIDI channel of a track's output device (1 if it has none). */
    int getTrackMidiOutputChannel (int trackIndex);
    /** Audio tracks (whose source is "audio"): their clips record their audio input, not MIDI (message thread). */
    void setTrackIsAudio (int trackIndex, bool isAudio);
    /** Whether a track monitors its input (audio thread too). */
    bool trackMonitorsInput (int trackIndex);
    /** MIDI from the native UI's on-screen keyboard (message thread). It comes in as the MIDI of the "On-screen
        keyboard" input device: the tracks monitoring their input play it, and clips recording record it. */
    void addOnScreenKeyboardMessage (const juce::MidiMessage& message);
    /** Plays a note on a track for a while (beats, at the current tempo), as its clips do (not recorded): the clip
        editor's preview of the notes added or moved (message thread). */
    void previewNote (int trackIndex, int note, float velocity, double durationInBeats);
    /** Note repeat of the notes played on the UI's keyboard and the Push's pads: the step in beats (0: off). */
    void setNoteRepeat (double stepInBeats) { noteRepeatStep = stepInBeats; }

    /** The notes the track monitored by the UI (the selected one) is playing now (its clips and its input), as the
        notes monitoring MIDI output. Any thread. */
    bool isMonitoredNoteOn (int note) const
    {
        return juce::isPositiveAndBelow (note, 128) && (monitoredNotes[(size_t) (note / 32)].load (std::memory_order_relaxed) & (1u << (note % 32))) != 0;
    }

    // Session history (message thread). The edits of the session (clips, notes, track names, audio settings, tempo...)
    // are grouped (a change and the ones that follow it within a short time, or a whole recording) into steps that
    // can be undone and redone, whoever made them (the native UI, a controller). Playback state, input monitoring and
    // settings that are not part of the session's content are not edits.
    bool canUndo() const { return ! undoStack.empty() || sessionEditPending; }
    bool canRedo() const { return ! redoStack.empty(); }
    bool undo();
    bool redo();
    /** Whether the session has changed since it was loaded or saved. */
    bool isSessionModified() const { return sessionModified; }
    // Session files (message thread). A saved session is a folder with the session's name, which has the session
    // ("<name>.xml"), the audio of its frozen clips ("freeze"), of its audio clips ("audio_clips") and its session
    // recordings ("recordings"). The session's files are named by their file names only, so the folder can be moved.
    // A session not saved yet has a working folder (in ".unsaved" in the data location, deleted when another session
    // is loaded and at the next start). Saving in another folder (Save as, or the first time) copies the files to it.
    /** The name of the session (its folder's name; "" for a new session that was never saved). */
    juce::String getCurrentSessionName() const { return sessionFile != juce::File() ? sessionFile.getFileNameWithoutExtension() : juce::String(); }
    /** The session's file ("<folder>/<name>.xml"), or an invalid file if it was never saved. */
    juce::File getSessionFile() const { return sessionFile; }
    /** The session's folder (its working folder if it was never saved). */
    juce::File getSessionFolder();
    juce::File getSessionAudioClipsFolder() { return getSessionFolder().getChildFile ("audio_clips"); }
    juce::File getSessionFreezeFolder() { return getSessionFolder().getChildFile ("freeze"); }
    juce::File getSessionRecordingsFolder() { return getSessionFolder().getChildFile ("recordings"); }
    /** Where a file of the session is (an audio clip's or a frozen clip's): in the session's folder, else where sessions
        made before session folders kept them ("audio" and "frozen" in the data location). */
    juce::File findSessionAudioFile (const juce::String& name, bool frozen);
    /** Where sessions are saved by name ("sessions" in the data location). */
    juce::File getSessionsFolder() { return getDataLocation().getChildFile ("sessions"); }
    /** A session's file from a name (a session in the sessions folder) or an absolute path (of its folder or its
        file; a folder that doesn't exist yet when saving). */
    juce::File sessionFileFor (const juce::String& nameOrPath);
    /** The sessions opened or saved last (their files, the last one first). */
    juce::Array<juce::File> getRecentSessions();
    void forgetRecentSession (const juce::File& file);
    /** Called when the session's file changes (loaded, saved somewhere else, a new session). */
    std::function<void()> onSessionFileChanged;
    /** Called after undo/redo restored parts of the session (e.g. for the audio engine to apply its settings). */
    std::function<void()> onSessionRestored;

    /** The names of the scenes (stored in the session; empty: none). Message thread. */
    juce::String getSceneName(int sceneN);
    void setSceneName(int sceneN, const juce::String& newName);
    /** The number of scenes (the clips of each track). Message thread. */
    int getNumScenes();
    /** A scene's length in beats (stored in the session; 0: none). A scene with a length, played with /scene/play,
        plays for that long from when it starts, and then the next scene plays (after the last one, the clips stop). */
    double getSceneLength(int sceneN);
    /** The scene that played last by itself, at the end of the one before (and how many times that happened, to
        notice it). Message thread. */
    int getLastAdvancedScene() const { return lastAdvancedScene; }
    /** The scene played with a length (-1: none), and where it started in the global playhead. */
    int getFollowedScene (double& start) const { start = sceneFollow.start; return sceneFollow.scene; }
    int getSceneAdvanceCount() const { return sceneAdvanceCount; }

    // Other useful public functions
    juce::File getDataLocation();
    bool shouldRenderWithInternalSynth() { return renderWithInternalSynth;}
    juce::OwnedArray<MidiOutputDeviceData>* getMidiOutDevices() {return &midiOutDevices;}
    //std::unique_ptr<HardwareDeviceList>& getHardwareDevices() {return hardwareDevices;}
    
protected:
    juce::ValueTree state;
    void bindState();
    
    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;
    void valueTreeChildAdded (juce::ValueTree& parentTree, juce::ValueTree&) override;
    void valueTreeChildRemoved (juce::ValueTree& parentTree, juce::ValueTree&, int) override;
    void valueTreeChildOrderChanged (juce::ValueTree& parentTree, int, int) override;
    void valueTreeParentChanged (juce::ValueTree&) override;

private:
    GlobalSettingsStruct getGlobalSettings();
    
    bool sequencerInitialized = false;
    
    // Save/load
    void loadSession(juce::ValueTree& stateToLoad);
    void loadNewEmptySession(int numTracks, int numScenes);
    void loadSessionFromFile(const juce::File& file);
    bool validateAndUpdateStateToLoad(juce::ValueTree& state);

    // Settings file
    std::vector<juce::String> getListStringPropertyFromSettingsFile(juce::String propertyName);
    
    // Communication with controller
    ShepherdWebSocketsServer wsServer;
    void initializeWS();
    
    juce::String serliaizeOSCMessage(const juce::OSCMessage& message);
    void sendMessageToController(const juce::OSCMessage& message);
    void sendWSMessage(const juce::OSCMessage& message);
    // wsMessageReceived is defined in the public API
    ActionResult processMessageFromController (const juce::String action, juce::StringArray parameters);
    ActionResult processClipAction (const juce::String& action, const juce::StringArray& parameters);
    ActionResult processSessionAction (const juce::String& action, const juce::StringArray& parameters);
    void sendActionResult (ShepherdWebSocketsServer::Connection connection, const juce::String& requestId, const ActionResult& result);
    ActionHandler audioActionHandler;
    int stateUpdateID = 0;
    
    // Midi devices and other midi stuff
    bool midiOutputDeviceAlreadyInitialized(const juce::String& deviceName);
    bool midiInputDeviceAlreadyInitialized(const juce::String& deviceName);
    
    void initializeMIDIInputs();
    bool shouldTryInitializeMidiInputs = false;
    juce::int64 lastTimeMidiInputInitializationAttempted = 0;
    juce::OwnedArray<MidiInputDeviceData> midiInDevices = {};
    MidiInputDeviceData* initializeMidiInputDevice(juce::String deviceName);
    MidiInputDeviceData* getMidiInputDeviceData(juce::String deviceName);
    void clearMidiDeviceInputBuffers();
    void collectorsRetrieveLatestBlockOfMessages(int sliceNumSamples);
    void resetMidiInCollectors(double sampleRate);
    
    void initializeMIDIOutputs();
    bool shouldTryInitializeMidiOutputs = false;
    juce::int64 lastTimeMidiOutputInitializationAttempted = 0;
    juce::OwnedArray<MidiOutputDeviceData> midiOutDevices = {};
    // MIDI ports connected or disconnected (USB, Bluetooth, network): the devices whose port went away or changed are
    // opened again (a Bluetooth controller that sleeps and wakes up comes back as a new port)
    std::atomic<bool> midiDeviceListChanged { false };
    juce::MidiDeviceListConnection midiDeviceListConnection;
    std::unique_ptr<DeviceDefinitions> deviceDefinitions;
    void reopenChangedMidiDevices();
    MidiOutputDeviceData* initializeMidiOutputDevice(juce::String deviceName);
    MidiOutputDeviceData* getMidiOutputDeviceData(juce::String deviceName);
    void clearMidiDeviceOutputBuffers();
    void clearMidiTrackBuffers();
    void sendMidiDeviceOutputBuffers();
    void writeMidiToDevicesMidiBuffer(juce::MidiBuffer& buffer, std::vector<juce::String> midiOutDeviceNames);
    std::unique_ptr<juce::MidiOutput> notesMonitoringMidiOutput;
        
    // Aux MIDI buffers
    // We call .ensure_size for these buffers to make sure we don't to allocations in the RT thread
    juce::MidiBuffer midiClockMessages;
    juce::MidiBuffer midiMetronomeMessages;
    juce::MidiBuffer pushMidiClockMessages;
    juce::MidiBuffer monitoringNotesMidiBuffer;
    
    // Hardware devices
    std::unique_ptr<HardwareDeviceList> hardwareDevices;
    void initializeHardwareDevices();
    HardwareDevice* getHardwareDeviceByName(juce::String name, HardwareDeviceType type);
    
    // Transport and basic settings
    double sampleRate = 0.0;
    int samplesPerSlice = 0;
    bool shouldToggleIsPlaying = false;
    juce::CachedValue<juce::String> name;
    juce::CachedValue<int> fixedLengthRecordingBars;
    juce::CachedValue<bool> recordAutomationEnabled;
    juce::CachedValue<int> fixedVelocity;
    std::atomic<double> noteRepeatStep { 0.0 };  // Set on the message thread, read on the audio thread
    NoteRepeat noteRepeat;                        // Audio thread only
    juce::MidiBuffer inputScratch;                // Audio thread only (fixed velocity, note repeat)
    
    // Musical context
    std::unique_ptr<MusicalContext> musicalContext;
    bool sendMidiClock = true;
    bool sendPushLikeMidiClockBursts = false;
    bool shouldStartSendingPushMidiClockBurst = true;
    double lastTimePushMidiClockBurstStarted = -1.0;
    int metronomeMidiChannel = 0;
    juce::String sendMetronomeMidiDeviceName = "";
    std::vector<juce::String> sendMidiClockMidiDeviceNames = {};
    std::vector<juce::String> sendPushMidiClockDeviceNames = {};
    juce::String pushClockOutputName;  // See setPushClockOutput

    // Tracks
    std::unique_ptr<TrackList> tracks;
    juce::String activeUiNotesMonitoringTrack = "";
    std::array<std::atomic<juce::uint32>, 4> monitoredNotes {};
    /** The notes previewNote plays (written by the message thread and the audio thread, holding the engine lock). */
    struct PreviewNote
    {
        int note = -1, channel = 1;           // Playing or to play (-1: none)
        float velocity = 0.0f;
        bool started = false;
        juce::int64 samplesLeft = 0;
        int noteToStop = -1, channelToStop = 1;  // The one it replaced, still on
    };
    std::array<PreviewNote, MAX_NUM_TRACKS> previewNotes {};  // By track
    void renderPreviewNotes (int sliceNumSamples);  // 128 bits: the notes on (see isMonitoredNoteOn)
    juce::String lastMonitoredTrack;
    Track* getTrackWithUUID(juce::String trackUUID);
    
    // Session history (see canUndo)
    juce::ValueTree createSessionSnapshot();
    void restoreSessionSnapshot (const juce::ValueTree& snapshot);
    void resetSessionHistory();
    void commitSessionEdit (bool evenIfRecording);
    void noteSessionTreeChanged (const juce::ValueTree& tree);
    std::vector<juce::ValueTree> undoStack, redoStack;
    juce::ValueTree currentSnapshot, savedSnapshot;
    bool sessionEditPending = false, restoringSession = false, sessionModified = false;
    double lastSessionEditTime = 0.0;
    juce::String lastActionKey;  // The last action and its target (see performAction)
    static constexpr int maxUndoSteps = 100, maxRecentSessions = 20;
    juce::File sessionFile, workingFolder;
    void addRecentSession (const juce::File& file);
    juce::File readLastSessionFile();
    void deleteWorkingFolder();
    void setSessionFile (const juce::File& file);
    void moveOldSessionsToSessionFolders();
    bool saveSessionTo (const juce::File& file, juce::String& error);
    void deleteUnusedSessionFiles();

    // Copied clips (see copyClip)
    struct CopiedClip { juce::ValueTree state; juce::String trackUuid; bool fromAudioTrack = false; juce::File sessionFolder; };
    CopiedClip copiedClip;
    std::vector<CopiedClip> copiedSceneClips;  // By track index
    CopiedClip copyOfClip (int trackIndex, int clipIndex);
    ActionResult pasteClipCopy (const CopiedClip& copied, int trackIndex, int clipIndex);

    // Scenes
    void playScene(int sceneN);
    ActionResult duplicateScene(int sceneN);  // Into a new scene after it
    juce::StringArray getSceneNames();
    void setSceneNames(const juce::StringArray& names);
    // A list of the session with a value per scene, as JSON (names, lengths): read, written (without the empty
    // values at the end), and kept in step when scenes are added, removed or moved
    juce::Array<juce::var> getSceneList(const juce::Identifier& id);
    void setSceneList(const juce::Identifier& id, juce::Array<juce::var> values);
    void insertSceneListEntries(int sceneN);
    void removeSceneListEntries(int sceneN);
    void moveSceneListEntries(int fromSceneN, int toSceneN);
    void setSceneLength(int sceneN, double beats);
    ActionResult addScene(int position);
    ActionResult removeScene(int sceneN);
    ActionResult moveScene(int sceneN, int newPosition);
    /** Plays a scene at a position of the global playhead (stopping the other clips there). */
    void playSceneAt(int sceneN, double positionInGlobalPlayhead);
    void stopClipsAt(double positionInGlobalPlayhead);  // Those playing (not recording), and uncues the others
    // The scene played with a length: when it starts, and whether the next one is cued (at its end)
    struct SceneFollow { int scene = -1; double start = 0.0; bool nextCued = false; };
    SceneFollow sceneFollow;
    bool sceneFollowWasPlaying = false;
    int lastAdvancedScene = -1, sceneAdvanceCount = 0;
    void updateSceneFollow();
    /** The clips cued by the scene that follows: their cues cleared (another scene plays). */
    void clearSceneFollowCues();

    // Recurring tasks
    void timerCallback() override;  // Callback used to update UI components

    // Other testing/debugging stuff
    juce::CachedValue<bool> renderWithInternalSynth;
    
    // Lets callbacks posted to the message thread (WebSocket messages) know whether the sequencer still exists
    std::shared_ptr<bool> aliveFlag = std::make_shared<bool> (true);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Sequencer)
};

void ShepherdWebSocketsServer::run()
{
    #if USE_WS_SERVER
    // The port it had (if restarted), then the others
    std::vector<int> candidates;
    if (lastPort > 0)
        candidates.push_back (lastPort);
    for (int candidatePort = firstPort; candidatePort < firstPort + numPorts; ++candidatePort)
        if (candidatePort != lastPort)
            candidates.push_back (candidatePort);
    for (const int candidate : candidates)
    {
        if (threadShouldExit())
            break;
        WsServer ws;
        ws.config.address = allowOtherDevices ? "0.0.0.0" : "127.0.0.1";  // All the network interfaces, or this machine
        ws.config.port = (unsigned short) candidate;
        // A port another instance listens on is skipped. One that only closed connections hold for a while (TIME_WAIT,
        // e.g. after the app quit or the server restarted) is reused (reuse_address).
        if (isSomethingListening (candidate))
            continue;
        ws.config.reuse_address = true;
        auto& endpoint = ws.endpoint["^/shepherd_coms/?$"];
        endpoint.on_message = [this] (std::shared_ptr<WsServer::Connection> connection, std::shared_ptr<WsServer::InMessage> in_message) {
            if (sequencerPtr != nullptr)
                sequencerPtr->wsMessageReceived (juce::String (in_message->string()), Connection (connection));
        };
        {
            const std::lock_guard<std::mutex> lock (serverMutex);
            if (stopping)
                return;
            server = &ws;
        }
        bool started = false;
        try
        {
            // Runs until the server is stopped
            ws.start ([this, &started] (unsigned short listeningPort) {
                started = true;
                port = (int) listeningPort;
                lastPort = (int) listeningPort;
                DBG ("- WebSocket server listening at ws://localhost:" << (int) listeningPort << "/shepherd_coms/");
            });
        }
        catch (const std::exception& e)
        {
            DBG ("- WebSocket server: port " << candidate << " not available (" << e.what() << ")");
        }
        port = -1;
        {
            const std::lock_guard<std::mutex> lock (serverMutex);
            server = nullptr;
            if (started || stopping)
                return;
        }
    }
    DBG ("- WebSocket server: no port available");
    #endif
}
