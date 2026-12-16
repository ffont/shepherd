# Actions

Every change to Shepherd is an action: an address and its parameters, sent as `/address:param1;param2`
(see [the protocol](protocol.md)). The interface, the Push 2 and API clients all use the same actions.

In the tables, *track* and *clip* are uuids, *scene* is a scene's number (from 0), *device* is a hardware device's
name or short name, and booleans are `1` or `0`. The last column is the [pyshepherd](python.md) method that sends the
action. Actions marked *long* reply `started` before they finish.

## Transport

| Address | Parameters | pyshepherd |
| --- | --- | --- |
| `/transport/play` | | `Session.play` |
| `/transport/stop` | | `Session.stop` |
| `/transport/playStop` | | `Session.play_stop` |
| `/transport/setBpm` | beats per minute | `Session.set_bpm` |
| `/transport/setMeter` | beats per bar (not during the count in) | `Session.set_meter` |
| `/metronome/on` | | |
| `/metronome/off` | | |
| `/metronome/onOff` | | `Session.metronome_on_off` |
| `/metronome/setVolume` | dB (-60: silent, up to +6) | `Session.set_metronome_volume` |

## Session

| Address | Parameters | pyshepherd |
| --- | --- | --- |
| `/session/new` | number of tracks (up to 16), number of scenes; result `{"session": uuid}` | `Session.new` |
| `/session/load` | name of a session in the sessions folder, or the absolute path of its folder or its file; result `{"session": uuid}` | `Session.load` |
| `/session/save` | name (in the sessions folder), or the absolute path of its folder; result `{"file": path}` | `Session.save` |
| `/session/undo` | result `{"done": bool}` (false if there was nothing to undo) | `Session.undo` |
| `/session/redo` | result `{"done": bool}` | `Session.redo` |
| `/session/setMasterGain` | dB | `Session.set_master_gain` |
| `/session/setMasterEffect` | `eq` or `limiter`, parameter (`on`, or the EQ's `lowFreq`, `lowGain`, `lowQ`, `mid1Freq`... or the limiter's `threshold`, `release`), value | `Session.set_master_effect` |

`/settings/new`, `/settings/load` and `/settings/save` are the same as `/session/new`, `/session/load` and
`/session/save`.

### Settings

| Address | Parameters | pyshepherd |
| --- | --- | --- |
| `/settings/fixedLength` | bars of the clips recorded from empty (0: until stopped) | `Session.set_fix_length_recording_bars` |
| `/settings/fixedVelocity` | velocity of the notes from the inputs (1-127; -1: their own) | `Session.set_fixed_velocity` |
| `/settings/toggleRecordAutomation` | | `Session.set_record_automation_on_off` |
| `/settings/debugSynthOnOff` | (builds without the native UI) | `State.toggle_shepherd_backend_debug_synth` |
| `/settings/load` | see `/session/load` | |
| `/settings/save` | see `/session/save` | |
| `/settings/new` | see `/session/new` | |

## Scenes

| Address | Parameters | pyshepherd |
| --- | --- | --- |
| `/scene/play` | scene | `Session.scene_play` |
| `/scene/add` | position (optional; default: at the end); result `{"scene": n}` | `Session.scene_add` |
| `/scene/remove` | scene (not the last one left) | `Session.scene_remove` |
| `/scene/move` | scene, new position | `Session.scene_move` |
| `/scene/duplicate` | scene (a copy is inserted after it) | `Session.scene_duplicate` |
| `/scene/setName` | scene, name (`""` for the default) | `Session.scene_set_name` |
| `/scene/setLength` | scene, beats (0: none, it plays until another scene plays) | `Session.scene_set_length` |
| `/scene/copy` | scene | `Session.scene_copy` |
| `/scene/paste` | scene | `Session.scene_paste` |

## Clips

All take the track and the clip first.

| Address | Parameters | pyshepherd |
| --- | --- | --- |
| `/clip/play` | | `Clip.play` |
| `/clip/stop` | | `Clip.stop` |
| `/clip/playStop` | | `Clip.play_stop` |
| `/clip/playFrom` | position (beats) | `Clip.play_from` |
| `/clip/recordOnOff` | | `Clip.record_on_off` |
| `/clip/clear` | | `Clip.clear` |
| `/clip/double` | (not polymeter clips) | `Clip.double` |
| `/clip/quantize` | step (beats; 0: none) | `Clip.quantize` |
| `/clip/undo` | | `Clip.undo` |
| `/clip/setLength` | beats | `Clip.set_length` |
| `/clip/setBpmMultiplier` | multiplier | `Clip.set_bpm_multiplier` |
| `/clip/setSequence` | sequence JSON (see below) | `Clip.set_sequence` |
| `/clip/editSequence` | edit JSON (see below); result `{"event": uuid}` when it adds one | `Clip.edit_sequence` and the event methods |
| `/clip/setProperty` | name, value (see below) | `Clip.set_property` and its shortcuts |
| `/clip/setStepRowLength` | MIDI note, steps (0: none of its own) | `Clip.set_step_row_length` |
| `/clip/freeze` | *long* | `Clip.freeze` |
| `/clip/unfreeze` | | `Clip.unfreeze` |
| `/clip/cancelFreeze` | | `Clip.cancel_freeze` |
| `/clip/loadAudioFile` | path on the machine that runs Shepherd, attribution JSON (optional: `attribution`, `freesoundId`, `bpm`); *long* | `Clip.load_audio_file` |
| `/clip/spectralStretch` | factor (2–128), window seconds (0.02–1); renders to an empty slot on the same track; result `{"clip": uuid}`; *long* | `Clip.spectral_stretch` |
| `/clip/copy` | | `Clip.copy` |
| `/clip/paste` | | `Clip.paste` |
| `/clip/copyTo` | target track, target clip | `Clip.copy_to` |

A frozen clip refuses the actions that would need it frozen again: `recordOnOff`, `double`, `quantize`, `undo`,
`setLength`, `setSequence`, `editSequence`, `setStepRowLength`, and `setProperty` of `polymeter` and
`maxClipLengthInBeats`.

### The sequence JSON

`/clip/setSequence` replaces the clip's events and length:

```json
{
  "clipLength": 4,
  "sequenceEvents": [
    {"type": 1, "midiNote": 60, "midiVelocity": 0.9, "timestamp": 0.0, "duration": 0.5, "chance": 1.0, "utime": 0.0,
     "pressure": "0:0.2 0.5:0.9"},
    {"type": 0, "eventMidiBytes": "176,74,100", "timestamp": 2.0},
    {"type": 2, "controller": "cc74", "points": "0:0.5 2:1"}
  ]
}
```

| Type | Fields |
| --- | --- |
| 1, note | `midiNote`, `midiVelocity` (0..1), `timestamp`, `duration` (beats), `chance` (0..1, default 1), `utime` (offset, beats), and the optional curves `pressure`, `slide`, `glide` |
| 0, MIDI message | `eventMidiBytes` (bytes separated by commas), `timestamp` |
| 2, automation lane | `controller` (`cc<n>`, `pitchBend`, `channelPressure`, or a track parameter), `points` |

A curve is a text of points `time:value` separated by spaces, sorted by time (times in beats from the note's start, or
the clip's for a lane).

### The edit JSON

`/clip/editSequence` changes one event, or removes several:

```json
{"action": "addEvent", "eventData": {"type": 1, "midiNote": 60, "midiVelocity": 0.8, "timestamp": 0, "duration": 1}}
{"action": "editEvent", "eventUUID": "<uuid>", "eventData": {"timestamp": 0.5, "glide": "0:0 0.5:2"}}
{"action": "removeEvent", "eventUUID": "<uuid>"}
{"action": "removeEvents", "eventUUIDs": ["<uuid>", "<uuid>"]}
```

`editEvent` changes only the fields given (a curve given as `""` is removed).

### Clip properties

`/clip/setProperty` sets one of these (other settings have their own actions):

| Name | Value |
| --- | --- |
| `editorView` | `roll` or `steps` |
| `stepRows`, `stepBaseNote`, `stepSize` (beats), `stepRowNames` (`notes`, `numbers` or `drums`), `stepPluginNames` (0/1: the instrument's names of its notes first, when it has them), `stepDrumNames` (0/1, older: drums or notes) | the step sequencer |
| `generatorAutoApply` (0/1) | the clip editor's generator makes a new sequence as soon as a parameter changes |
| `polymeter` (0/1), `maxClipLengthInBeats` (above 0; 64 bars when polymeter is turned on without one) | polymeter |
| `audioGain` (dB), `audioSpeed`, `audioStretch`, `audioPitch` (semitones), `audioStart` (seconds), `audioBpm`, `audioFollowTempo` (0/1) | audio clips |

## Tracks

All take the track first.

| Address | Parameters | pyshepherd |
| --- | --- | --- |
| `/track/setName` | name | `Track.set_name` |
| `/track/setInputMonitoring` | bool | `Track.set_input_monitoring` |
| `/track/setActiveUiNotesMonitoringTrack` | | `Track.set_active_ui_notes_monitoring` |
| `/track/setOutputHardwareDevice` | device short name (`""` for none) | `Track.set_output_hardware_device` |
| `/track/setKeyboardLayout` | `keys`, `4x4`, `grid` or `""` | `Track.set_keyboard_layout` |
| `/track/setSource` | `none`, `device`, `plugin`, `synth` or `audio` | `Track.set_source` |
| `/track/setInstrument` | plugin identifier; *long* | `Track.set_instrument` |
| `/track/setInstrumentMpe` | bool | `Track.set_instrument_mpe` |
| `/track/setGain` | dB | `Track.set_gain` |
| `/track/setPan` | -1..1 | `Track.set_pan` |
| `/track/setMute` | bool | `Track.set_mute` |
| `/track/setSolo` | bool | `Track.set_solo` |
| `/track/setParameter` | controller, value 0..1 (see [parameters](../guides/tracks.md#parameters)) | `Track.set_parameter`, `AudioEffect.set_parameter` |
| `/track/setParameterPage` | effect uuid (`""` for the instrument), page | `Track.set_parameter_page`, `AudioEffect.set_parameter_page` |
| `/track/setPluginProgram` | effect uuid (`""` for the instrument), zero-based preset index (plugin programs, bundled instrument and built-in effect presets) | `Track.set_plugin_program`, `AudioEffect.set_plugin_program` |
| `/track/listPresets` | effect uuid (`""` for the instrument); result: `presets` (the user presets' names) | `Track.list_presets`, `AudioEffect.list_presets` |
| `/track/savePreset` | effect uuid (`""` for the instrument), name: saves a user preset (in the data folder's `presets`, for every session) | `Track.save_preset`, `AudioEffect.save_preset` |
| `/track/loadPreset` | effect uuid (`""` for the instrument), name | `Track.load_preset`, `AudioEffect.load_preset` |
| `/track/renamePreset` | effect uuid (`""` for the instrument), name, new name | `Track.rename_preset`, `AudioEffect.rename_preset` |
| `/track/deletePreset` | effect uuid (`""` for the instrument), name | `Track.delete_preset`, `AudioEffect.delete_preset` |
| `/track/addEffect` | type (`filter`, `eq`, `delay`, `reverb`, `drive`, `compressor`, `tape`, `stonefirecomp`, `baxandall`, `capacitor2`, `channel9`, `debess`, `galactic`, `pressure5`, `srsly2`, `verbity`; MIDI effects `arpeggiator`, `harmonizer`, `chord`, `scale`, `echo`, `velocity`, `randomizer`; `plugin`), plugin identifier (with `plugin`); result `{"effect": uuid}`; *long* for plugins | `Track.add_effect` |
| `/track/removeEffect` | effect uuid | `AudioEffect.remove` |
| `/track/moveEffect` | effect uuid, places (-1: one earlier) | `AudioEffect.move` |
| `/track/setEffectBypassed` | effect uuid, bool | `AudioEffect.set_bypassed` |
| `/track/setMasterKnob` | knob 0..7, controller (`""` for none) | `Track.set_master_knob` |
| `/track/setMasterKnobName` | knob 0..7, name (`""` for the parameter's) | `Track.set_master_knob_name` |
| `/track/setModulatorType` | slot (1 to 4), type (`lfo`, `envelope`, `steps`, `random`, `notes`, `audio`, or `none` to clear it): another type starts from its defaults and keeps the slot's targets | `Track.set_modulator_type` |
| `/track/setModulatorParameter` | slot, parameter id, value in its units (see [Modulators](../guides/tracks.md#modulators)) | `Track.set_modulator_parameter` |
| `/track/setModulation` | slot, controller (`param:`, `fx:` or `cc:`; an effect's on/off: `fx:<uuid>:on`; another track's: `track:<uuid>/<controller>`), depth -1..1 (of the parameter's range): adds a target (up to 8 a modulator) or changes its depth | `Track.set_modulation` |
| `/track/removeModulation` | slot, controller (as in `/track/setModulation`) | `Track.remove_modulation` |
| `/track/resetMasterKnobs` | controllers separated by &#124; (none: the first 8 parameters) | `Track.reset_master_knobs` |
| `/track/setAudioInput` | `""` (the device's), `none`, `1`, `1-2`... (channels from 1), or `track:<uuid>` (audio tracks: another track, after its effects) | `Track.set_audio_input` |
| `/track/setAudioRecordMode` | `replace` or `overdub` | `Track.set_audio_record_mode` |

## Hardware devices

All except `setHardwareDevices` and `saveDefinition` take the device first.

| Address | Parameters | pyshepherd |
| --- | --- | --- |
| `/device/setHardwareDevices` | `{"devices": [...], "renamed": {old short name: new}}` | `State.set_hardware_devices` |
| `/device/setMpe` | bool (output devices) | `HardwareDevice.set_mpe` |
| `/device/sendMidi` | the message's 3 bytes (output devices) | `HardwareDevice.send_midi` |
| `/device/sendAllNotesOff` | (output devices) | `HardwareDevice.all_notes_off` |
| `/device/loadDevicePreset` | bank, preset (output devices) | `HardwareDevice.load_preset` |
| `/device/setNotesMapping` | 128 notes separated by commas (input devices) | `HardwareDevice.set_notes_mapping` |
| `/device/setCCMapping` | 128 control change numbers separated by commas (input devices) | `HardwareDevice.set_control_change_mapping` |
| `/device/setDefinitionChoice` | definition name (`""` automatic, `-` generic CCs) | `State.set_device_definition` |
| `/device/saveDefinition` | name, definition JSON; result `{"definition": name}` | `State.save_device_definition` |

## Audio device

| Address | Parameters | pyshepherd |
| --- | --- | --- |
| `/audio/setDevice` | setup JSON: `type`, `outputDevice`, `inputDevice`, `sampleRate`, `bufferSize`, `outputChannels`, `inputChannels` (what is left out stays); *long* | `State.set_audio_device` |

## Session recording

| Address | Parameters | pyshepherd |
| --- | --- | --- |
| `/recording/arm` | bool (disarming stops a recording) | `State.set_session_recording_armed` |
| `/recording/setFolder` | absolute path (`""` for the default folder) | `State.set_session_recording_folder` |
| `/recording/setMultitrack` | bool | `State.set_session_recording_multitrack` |

## The state and controllers

| Address | Parameters | |
| --- | --- | --- |
| `/get_state` | `full` | Shepherd replies with `/full_state` (see [the protocol](protocol.md#the-full-state)). |
| `/shepherdControllerReady` | | A controller started: Shepherd connects to the MIDI inputs again. `State.send_controller_ready_message_to_backend` |
