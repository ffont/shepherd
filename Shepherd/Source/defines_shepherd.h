/*
  ==============================================================================

    defines.h
    Created: 3 Jun 2021 5:49:48pm
    Author:  Frederic Font Corbera

  ==============================================================================
*/

#pragma once

#ifndef WEBSOCKETS_SERVER_PORT
#define WEBSOCKETS_SERVER_PORT 8126
#endif

#ifndef USE_WS_SERVER
#define USE_WS_SERVER 1
#endif

#ifndef SHEPHERD_DATA_DIRECTORY_NAME
#define SHEPHERD_DATA_DIRECTORY_NAME "Shepherd"
#endif

#ifndef CREATE_INTERNAL_HW_OUTPUT_DEVICES
#define CREATE_INTERNAL_HW_OUTPUT_DEVICES 0
#endif

#define INTERNAL_OUTPUT_MIDI_DEVICE_NAME "ShpInternalOutput"
#define ON_SCREEN_KEYBOARD_MIDI_DEVICE_NAME "ShpOnScreenKeyboard"  // Input device of the native UI's keyboard (no real MIDI device)

#define ACTION_ADDRESS_TRANSPORT "/transport"
#define ACTION_ADDRESS_TRANSPORT_PLAY_STOP "/transport/playStop"
#define ACTION_ADDRESS_TRANSPORT_PLAY "/transport/play"
#define ACTION_ADDRESS_TRANSPORT_STOP "/transport/stop"
#define ACTION_ADDRESS_TRANSPORT_SET_BPM "/transport/setBpm"
#define ACTION_ADDRESS_TRANSPORT_SET_METER "/transport/setMeter"

#define ACTION_ADDRESS_CLIP "/clip"
#define ACTION_ADDRESS_CLIP_PLAY "/clip/play"
#define ACTION_ADDRESS_CLIP_STOP "/clip/stop"
#define ACTION_ADDRESS_CLIP_PLAY_STOP "/clip/playStop"
#define ACTION_ADDRESS_CLIP_PLAY_FROM "/clip/playFrom"  // A position in the clip (beats): plays from there now (restarts it if playing)
#define ACTION_ADDRESS_CLIP_RECORD_ON_OFF "/clip/recordOnOff"
#define ACTION_ADDRESS_CLIP_CLEAR "/clip/clear"
#define ACTION_ADDRESS_CLIP_DOUBLE "/clip/double"
#define ACTION_ADDRESS_CLIP_QUANTIZE "/clip/quantize"
#define ACTION_ADDRESS_CLIP_UNDO "/clip/undo"
#define ACTION_ADDRESS_CLIP_SET_LENGTH "/clip/setLength"
#define ACTION_ADDRESS_CLIP_SET_BPM_MULTIPLIER "/clip/setBpmMultiplier"
#define ACTION_ADDRESS_CLIP_SET_SEQUENCE "/clip/setSequence"
#define ACTION_ADDRESS_CLIP_EDIT_SEQUENCE "/clip/editSequence"
#define ACTION_ADDRESS_CLIP_FREEZE "/clip/freeze"                // Long: replies started, then ok when frozen
#define ACTION_ADDRESS_CLIP_UNFREEZE "/clip/unfreeze"
#define ACTION_ADDRESS_CLIP_CANCEL_FREEZE "/clip/cancelFreeze"
#define ACTION_ADDRESS_CLIP_LOAD_AUDIO_FILE "/clip/loadAudioFile"   // A path on this machine, attribution JSON (optional)
#define ACTION_ADDRESS_CLIP_SPECTRAL_STRETCH "/clip/spectralStretch"   // Factor and window size in seconds
#define ACTION_ADDRESS_CLIP_SET_PROPERTY "/clip/setProperty"        // Name (see Sequencer's clipPropertiesAllowed), value
#define ACTION_ADDRESS_CLIP_SET_STEP_ROW_LENGTH "/clip/setStepRowLength"  // MIDI note, steps (0: the row has no length of its own)
#define ACTION_ADDRESS_CLIP_COPY "/clip/copy"
#define ACTION_ADDRESS_CLIP_PASTE "/clip/paste"
#define ACTION_ADDRESS_CLIP_COPY_TO "/clip/copyTo"                  // Target track uuid, target clip uuid

#define ACTION_ADDRESS_TRACK "/track"
#define ACTION_ADDRESS_TRACK_SET_INPUT_MONITORING "/track/setInputMonitoring"
#define ACTION_ADDRESS_TRACK_SET_ACTIVE_UI_NOTES_MONITORING_TRACK "/track/setActiveUiNotesMonitoringTrack"
#define ACTION_ADDRESS_TRACK_SET_HARDWARE_DEVICE "/track/setOutputHardwareDevice"
#define ACTION_ADDRESS_TRACK_SET_NAME "/track/setName"
#define ACTION_ADDRESS_TRACK_SET_KEYBOARD_LAYOUT "/track/setKeyboardLayout"
// The track's audio (handled by the audio engine, see TrackAudioEngine::performAction)
#define ACTION_ADDRESS_TRACK_SET_SOURCE "/track/setSource"                    // none, device, plugin or audio
#define ACTION_ADDRESS_TRACK_SET_INSTRUMENT "/track/setInstrument"            // Plugin identifier; long
#define ACTION_ADDRESS_TRACK_SET_INSTRUMENT_MPE "/track/setInstrumentMpe"
#define ACTION_ADDRESS_TRACK_SET_GAIN "/track/setGain"                        // dB
#define ACTION_ADDRESS_TRACK_SET_PAN "/track/setPan"                          // -1..1
#define ACTION_ADDRESS_TRACK_SET_MUTE "/track/setMute"
#define ACTION_ADDRESS_TRACK_SET_SOLO "/track/setSolo"
#define ACTION_ADDRESS_TRACK_SET_PARAMETER "/track/setParameter"              // Controller (param:, fx:), 0..1
#define ACTION_ADDRESS_TRACK_SET_PARAMETER_PAGE "/track/setParameterPage"     // Effect uuid ("" for the instrument), page
#define ACTION_ADDRESS_TRACK_SET_PLUGIN_PROGRAM "/track/setPluginProgram"   // Effect uuid ("" for the instrument), zero-based program
#define ACTION_ADDRESS_TRACK_LIST_PRESETS "/track/listPresets"            // Effect uuid ("" for the instrument); result: presets (user presets)
#define ACTION_ADDRESS_TRACK_SAVE_PRESET "/track/savePreset"              // Effect uuid ("" for the instrument), name (replaces one of that name)
#define ACTION_ADDRESS_TRACK_LOAD_PRESET "/track/loadPreset"              // Effect uuid ("" for the instrument), name
#define ACTION_ADDRESS_TRACK_RENAME_PRESET "/track/renamePreset"          // Effect uuid ("" for the instrument), name, new name
#define ACTION_ADDRESS_TRACK_DELETE_PRESET "/track/deletePreset"          // Effect uuid ("" for the instrument), name
#define ACTION_ADDRESS_TRACK_ADD_EFFECT "/track/addEffect"                    // Type, plugin identifier (plugin); result: effect
#define ACTION_ADDRESS_TRACK_REMOVE_EFFECT "/track/removeEffect"
#define ACTION_ADDRESS_TRACK_SET_MODULATOR_TYPE "/track/setModulatorType"  // Slot (1 to 4), lfo, envelope, steps, random, notes, audio or none
#define ACTION_ADDRESS_TRACK_SET_MODULATOR_PARAMETER "/track/setModulatorParameter"  // Slot, parameter id, value
#define ACTION_ADDRESS_TRACK_SET_MODULATION "/track/setModulation"        // Slot, controller, depth (-1..1): adds or changes a target
#define ACTION_ADDRESS_TRACK_REMOVE_MODULATION "/track/removeModulation"  // Slot, controller
#define ACTION_ADDRESS_TRACK_MOVE_EFFECT "/track/moveEffect"                  // Effect uuid, delta
#define ACTION_ADDRESS_TRACK_SET_EFFECT_BYPASSED "/track/setEffectBypassed"
#define ACTION_ADDRESS_TRACK_SET_MASTER_KNOB "/track/setMasterKnob"           // Knob 0..7, controller ("" for none)
#define ACTION_ADDRESS_TRACK_SET_MASTER_KNOB_NAME "/track/setMasterKnobName"
#define ACTION_ADDRESS_TRACK_RESET_MASTER_KNOBS "/track/resetMasterKnobs"     // Controllers ("|"-separated; none: defaults)
#define ACTION_ADDRESS_TRACK_SET_AUDIO_INPUT "/track/setAudioInput"           // "", "none", "1", "1-2"..., "track:<uuid>"
#define ACTION_ADDRESS_TRACK_SET_AUDIO_RECORD_MODE "/track/setAudioRecordMode" // replace or overdub

#define ACTION_ADDRESS_DEVICE "/device"
#define ACTION_ADDRESS_DEVICE_SEND_ALL_NOTES_OFF_TO_DEVICE "/device/sendAllNotesOff"
#define ACTION_ADDRESS_DEVICE_LOAD_DEVICE_PRESET "/device/loadDevicePreset"
#define ACTION_ADDRESS_DEVICE_SEND_MIDI "/device/sendMidi"
#define ACTION_ADDRESS_DEVICE_SET_NOTES_MAPPING "/device/setNotesMapping"
#define ACTION_ADDRESS_DEVICE_SET_CC_MAPPING "/device/setCCMapping"
#define ACTION_ADDRESS_DEVICE_SET_HARDWARE_DEVICES "/device/setHardwareDevices"   // {"devices": [...], "renamed": {old: new}} (or the list)
#define ACTION_ADDRESS_DEVICE_SET_MPE "/device/setMpe"
#define ACTION_ADDRESS_DEVICE_SET_DEFINITION_CHOICE "/device/setDefinitionChoice" // Device, definition ("" for none)
#define ACTION_ADDRESS_DEVICE_SAVE_DEFINITION "/device/saveDefinition"           // Name, definition JSON; result: definition

#define ACTION_ADDRESS_RECORDING "/recording"
#define ACTION_ADDRESS_RECORDING_ARM "/recording/arm"                      // 1 or 0 (see SessionRecorder)
#define ACTION_ADDRESS_RECORDING_SET_FOLDER "/recording/setFolder"         // Path ("": the default folder)
#define ACTION_ADDRESS_RECORDING_SET_MULTITRACK "/recording/setMultitrack" // 1 or 0

#define ACTION_ADDRESS_AUDIO "/audio"
#define ACTION_ADDRESS_AUDIO_SET_DEVICE "/audio/setDevice"  // Setup JSON (see TrackAudioEngine::setAudioDevice); long

#define ACTION_ADDRESS_SCENE "/scene"
#define ACTION_ADDRESS_SCENE_DUPLICATE "/scene/duplicate"
#define ACTION_ADDRESS_SCENE_PLAY "/scene/play"
#define ACTION_ADDRESS_SCENE_SET_NAME "/scene/setName"
#define ACTION_ADDRESS_SCENE_COPY "/scene/copy"
#define ACTION_ADDRESS_SCENE_PASTE "/scene/paste"
#define ACTION_ADDRESS_SCENE_ADD "/scene/add"                // Position (optional, default: at the end); result: scene
#define ACTION_ADDRESS_SCENE_REMOVE "/scene/remove"          // Scene (not the last one left)
#define ACTION_ADDRESS_SCENE_MOVE "/scene/move"              // Scene, new position
#define ACTION_ADDRESS_SCENE_SET_LENGTH "/scene/setLength"   // Scene, beats (0: none, it plays until another scene plays)

#define ACTION_ADDRESS_SESSION "/session"
#define ACTION_ADDRESS_SESSION_NEW "/session/new"            // Tracks, scenes; result: session
#define ACTION_ADDRESS_SESSION_LOAD "/session/load"          // Name; result: session
#define ACTION_ADDRESS_SESSION_SAVE "/session/save"          // Name
#define ACTION_ADDRESS_SESSION_UNDO "/session/undo"          // Result: done (false if there was nothing to undo)
#define ACTION_ADDRESS_SESSION_REDO "/session/redo"
#define ACTION_ADDRESS_SESSION_SET_MASTER_GAIN "/session/setMasterGain"  // dB
#define ACTION_ADDRESS_SESSION_SET_MASTER_EFFECT "/session/setMasterEffect"  // eq or limiter, parameter ("on" or one of its own), value

#define ACTION_ADDRESS_METRONOME "/metronome"
#define ACTION_ADDRESS_METRONOME_ON "/metronome/on"
#define ACTION_ADDRESS_METRONOME_OFF "/metronome/off"
#define ACTION_ADDRESS_METRONOME_ON_OFF "/metronome/onOff"
#define ACTION_ADDRESS_METRONOME_SET_VOLUME "/metronome/setVolume"  // dB (-60: silent, up to +6)

#define ACTION_ADDRESS_SETTINGS "/settings"
#define ACTION_ADDRESS_SETTINGS_LOAD_SESSION "/settings/load"   // Aliases of /session/load, save and new
#define ACTION_ADDRESS_SETTINGS_SAVE_SESSION "/settings/save"
#define ACTION_ADDRESS_SETTINGS_NEW_SESSION "/settings/new"
#define ACTION_ADDRESS_SETTINGS_FIXED_VELOCITY "/settings/fixedVelocity"
#define ACTION_ADDRESS_SETTINGS_FIXED_LENGTH "/settings/fixedLength"
#define ACTION_ADDRESS_TRANSPORT_RECORD_AUTOMATION "/settings/toggleRecordAutomation"
#define ACTION_ADDRESS_SETTINGS_TOGGLE_DEBUG_SYNTH "/settings/debugSynthOnOff"

#define ACTION_ADDRESS_GET_STATE "/get_state"
#define ACTION_ADDRESS_FULL_STATE "/full_state"
#define ACTION_ADDRESS_STATE_UPDATE "/state_update"
#define ACTION_ADDRESS_ACTION_RESULT "/actionResult"  // To the client that numbered an action: id;status;error;result JSON

#define ACTION_ADDRESS_SHEPHERD_CONTROLLER_READY "/shepherdControllerReady"
#define ACTION_ADDRESS_ALIVE_MESSAGE "/alive"
#define ACTION_ADDRESS_STARTED_MESSAGE "/app_started"

#define SERIALIZATION_SEPARATOR ";"

#define ACTION_UPDATE_DEVUI_RELOAD_BROWSER "ACTION_UPDATE_DEVUI_RELOAD_BROWSER"

#define DEV_UI_SIMULATOR_URL "http://localhost:6128/"

#define DEFAULT_NUM_SCENES 8
#define DEFAULT_NUM_TRACKS 8
#define MAX_NUM_TRACKS 16
#define MAX_NUM_SCENES 64

#define MIDI_SUSTAIN_PEDAL_CC 64
#define MIDI_BANK_CHANGE_CC 0

#define MIDI_BUFFER_MIN_BYTES 512

#define SHEPHERD_NOTES_MONITORING_MIDI_DEVICE_NAME "ShepherdBackendNotesMonitoring"

#define PUSH_MIDI_CLOCK_BURST_DURATION_MILLISECONDS 500


namespace ShepherdDefaults
{
inline juce::String emptyString = "";
inline double playheadPosition = 0.0;
inline bool doingCountIn = false;
inline int fixedLengthRecordingBars = 0;
inline int polymeterMaxLengthBars = 64;  // A polymeter clip's max length when it has none (maxClipLengthInBeats)
inline bool recordAutomationEnabled = true;
inline int fixedVelocity = -1;
inline double bpm = 120.0;
inline double bpmMultiplier = 1.0;
inline int meter = 4;
inline int barCount = 0;
inline bool metronomeOn = true;
inline bool inputMonitoring = false;
inline double clipLengthInBeats = 0.0;
inline bool wrapEventsAcrossClipLoop = true;
inline double currentQuantizationStep = 0.0;
inline double willStartRecordingAt = -1.0;
inline double willStopRecordingAt = -1.0;
inline bool recording = false;
inline double willPlayAt = -1.0;
inline double willStopAt = -1.0;
inline bool playing = false;
inline double timestamp = 0.0;
inline double uTime = 0.0;
inline juce::String eventType = "midi";
inline juce::String eventMidiBytes = "128,64,64";
inline float chance = 1.0;
inline bool renderWithInternalSynth = true;
inline int allowedMidiInputChannel = 0; // 0 = all
inline bool allowNoteMessages = true;
inline bool allowControllerMessages = true;
inline bool allowPitchBendMessages = true;
inline bool allowAftertouchMessages = true;
inline bool allowChannelPressureMessages = true;
inline bool controlChangeMessagesAreRelative = false;
}

namespace ShepherdIDs
{
#define DECLARE_ID(name) const juce::Identifier name (#name);

DECLARE_ID (STATE)
DECLARE_ID (SESSION)
DECLARE_ID (DEVICE)
DECLARE_ID (TRACK)
DECLARE_ID (CLIP)
DECLARE_ID (SEQUENCE_EVENT)
DECLARE_ID (HARDWARE_DEVICES)
DECLARE_ID (HARDWARE_DEVICE)
// Read-only nodes of the state, outside the session (not saved with it, not undone): what the API clients can choose
// from. Their properties are JSON (see Sequencer::setInfoNodeProperty).
DECLARE_ID (AUDIO_DEVICE)        // current (the setup), types (device types and their devices), sampleRates, bufferSizes, inputChannelNames, outputChannelNames
DECLARE_ID (MIDI_PORTS)          // inputs, outputs: [{name, identifier, used}]
DECLARE_ID (DEVICE_DEFINITIONS)  // names, assignments ({device: definition})
DECLARE_ID (PLUGINS)             // instruments, effects: [{name, manufacturer, format, identifier}]
DECLARE_ID (RECORDING)           // The session recording: status ("off", "armed", "recording"), folder, multitrack, lastFiles

DECLARE_ID (notesMonitoringDeviceName)
DECLARE_ID (version)
DECLARE_ID (name)
DECLARE_ID (shortName)
DECLARE_ID (uuid)
DECLARE_ID (type)
DECLARE_ID (length)
DECLARE_ID (playheadPositionInBeats)
DECLARE_ID (shouldToggleIsPlaying)
DECLARE_ID (doingCountIn)
DECLARE_ID (countInPlayheadPositionInBeats)
DECLARE_ID (fixedLengthRecordingBars)
DECLARE_ID (recordAutomationEnabled)
DECLARE_ID (fixedVelocity)
DECLARE_ID (bpm)
DECLARE_ID (bpmMultiplier)
DECLARE_ID (meter)
DECLARE_ID (barCount)
DECLARE_ID (metronomeOn)
DECLARE_ID (metronomeVolume)  // dB (a property of the SESSION; 0 by default)
DECLARE_ID (inputMonitoring)
DECLARE_ID (outputHardwareDeviceName)
DECLARE_ID (clipLengthInBeats)
DECLARE_ID (currentQuantizationStep)
DECLARE_ID (wrapEventsAcrossClipLoop)
DECLARE_ID (playing)
DECLARE_ID (willPlayAt)
DECLARE_ID (willStopAt)
DECLARE_ID (recording)
DECLARE_ID (willStartRecordingAt)
DECLARE_ID (willStopRecordingAt)
DECLARE_ID (timestamp)
DECLARE_ID (uTime)
DECLARE_ID (eventMidiBytes)
DECLARE_ID (midiNote)
DECLARE_ID (midiVelocity)
DECLARE_ID (duration)
DECLARE_ID (renderedStartTimestamp)
DECLARE_ID (renderedEndTimestamp)
DECLARE_ID (chance)
DECLARE_ID (dataLocation)
DECLARE_ID (sessionFile)  // The current session's file ("" if it was never saved; read-only)
DECLARE_ID (midiOutputDeviceName)
DECLARE_ID (midiInputDeviceName)
DECLARE_ID (midiChannel)
DECLARE_ID (audioInputChannels)
DECLARE_ID (mpe)
DECLARE_ID (mpeMemberChannels)
DECLARE_ID (renderWithInternalSynth)
DECLARE_ID (midiCCParameterValuesList)
DECLARE_ID (allowedMidiInputChannel)
DECLARE_ID (allowNoteMessages)
DECLARE_ID (allowControllerMessages)
DECLARE_ID (allowPitchBendMessages)
DECLARE_ID (allowAftertouchMessages)
DECLARE_ID (allowChannelPressureMessages)
DECLARE_ID (controlChangeMapping)
DECLARE_ID (notesMapping)
DECLARE_ID (controlChangeMessagesAreRelative)
DECLARE_ID (pressure)
DECLARE_ID (slide)
DECLARE_ID (glide)
DECLARE_ID (controller)
DECLARE_ID (points)
DECLARE_ID (sceneNames)
DECLARE_ID (sceneLengths)  // Session: JSON list of the scenes' lengths in beats (0: none)
DECLARE_ID (frozenAudioFile)
DECLARE_ID (frozenBpm)        // The clip's tempo when it was frozen: its audio is stretched to the clip's tempo now
DECLARE_ID (freezing)
DECLARE_ID (keyboardLayout)
// The step sequencer's settings (clip properties; see ClipEditor) and polymeter: each row loops at its own length
DECLARE_ID (editorView)
DECLARE_ID (stepRows)
DECLARE_ID (stepBaseNote)
DECLARE_ID (stepSize)
DECLARE_ID (stepDrumNames)
DECLARE_ID (stepRowNames)
DECLARE_ID (stepPluginNames)
DECLARE_ID (generatorAutoApply)      // The clip editor's generator makes a new sequence as soon as a parameter changes
DECLARE_ID (polymeter)               // On: each row loops at its length (STEP_ROW_LENGTH children, else clipLengthInBeats)
DECLARE_ID (maxClipLengthInBeats)    // Polymeter: the clip's length is the cycle cropped to this (none: 64 bars)
DECLARE_ID (cycleLengthInBeats)      // Read-only: polymeter, when all rows line up again (LCM of the row lengths)
DECLARE_ID (polymeterLengthInBeats)  // Read-only: polymeter, the length that the clip plays (the cycle, or the maximum)
DECLARE_ID (STEP_ROW_LENGTH)         // A row's length in steps (child of the clip): note, steps
DECLARE_ID (note)
DECLARE_ID (steps)

#undef DECLARE_ID
}

enum SequenceEventType { midi, note, automation };  // automation: a lane of a controller (see Expression.h)

enum HardwareDeviceType { input, output };

struct MidiOutputDeviceData {
    juce::String identifier;
    juce::String name;
    std::unique_ptr<juce::MidiOutput> device;
    juce::MidiBuffer buffer;
};

struct MidiInputDeviceData {
    juce::String identifier;
    juce::String name;
    std::unique_ptr<juce::MidiInput> device;
    juce::MidiMessageCollector collector;
    juce::MidiBuffer buffer; // to store results of removeNextBlockOfMessages
};

struct GlobalSettingsStruct {
    double sampleRate;
    int samplesPerSlice;
    int fixedLengthRecordingBars;
    double playheadPositionInBeats;
    double countInPlayheadPositionInBeats;
    bool isPlaying;
    bool doingCountIn;
    bool recordAutomationEnabled;
};


// NOTE: TrackSettingsStruct is defined in Clip.h to avoid circular import depedency issues as it requires HardwareDevice class
