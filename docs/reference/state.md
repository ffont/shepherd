# State tree

Shepherd's state is a tree of nodes with properties. This is what `/get_state:full` returns (as XML: node types are
elements, properties are attributes), what the [state updates](protocol.md#state-updates) change, and what
pyshepherd's objects mirror (the Python attribute names are in the second column).

```text
STATE
├── HARDWARE_DEVICES
│   └── HARDWARE_DEVICE         HardwareDevice
├── SESSION                     Session
│   └── TRACK                   Track
│       ├── TRACK_AUDIO         TrackAudio (no uuid of its own)
│       │   └── AUDIO_EFFECT    AudioEffect
│       └── CLIP                Clip (one per scene)
│           ├── SEQUENCE_EVENT  SequenceEvent
│           └── STEP_ROW_LENGTH StepRowLength
├── AUDIO_DEVICE                read-only (see below)
├── MIDI_PORTS
├── DEVICE_DEFINITIONS
├── PLUGINS
└── RECORDING
```

Properties marked *playback* change as the session plays: they are not saved with the session nor undone. A property
that has never been set may be missing from its node (pyshepherd then has no attribute, or the class's default).

## STATE

| Property | Python | |
| --- | --- | --- |
| `uuid` | `uuid` | |
| `version` | `version` | Shepherd's version. |
| `dataLocation` | `data_location` | The data folder (sessions, settings). |
| `sessionFile` | `session_file` | The session's file (`<folder>/<name>.xml`; `""` if it was never saved). |
| `notesMonitoringDeviceName` | `notes_monitoring_device_name` | |
| `renderWithInternalSynth` | `render_with_internal_synth` | |

## SESSION

| Property | Python | |
| --- | --- | --- |
| `uuid`, `version` | | |
| `name` | `name` | The session's name: its folder's (`""` if it was never saved). |
| `bpm` | `bpm` | Tempo. |
| `meter` | `meter` | Beats per bar. |
| `playing` | `playing` | *Playback*: the transport plays. |
| `playheadPositionInBeats` | `playhead_position_in_beats` | *Playback*. |
| `barCount` | `bar_count` | *Playback*. |
| `doingCountIn`, `countInPlayheadPositionInBeats` | `doing_count_in`, `count_in_playhead_position_in_beats` | *Playback*: the count in before recording. |
| `metronomeOn` | `metronome_on` | |
| `masterGain` | `master_gain` | dB. |
| `masterEffects` | `master_effects` | The master EQ and limiter, JSON: `{"eq": {"on": 1, "lowGain": 3}, "limiter": {...}}` (missing: the defaults; `Session.master_effect`). |
| `fixedLengthRecordingBars` | `fixed_length_recording_bars` | 0: clips record until stopped. |
| `fixedVelocity` | `fixed_velocity` | -1: off. |
| `recordAutomationEnabled` | `record_automation_enabled` | |
| `sceneNames` | `scene_names` | JSON list of the scenes' names (`""`: the default name). `Session.get_scene_names()` |
| `sceneLengths` | `scene_lengths` | JSON list of the scenes' lengths in beats (0: none). `Session.get_scene_lengths()` |

## TRACK

| Property | Python | |
| --- | --- | --- |
| `uuid`, `name` | | |
| `outputHardwareDeviceName` | `output_hardware_device_name` | The short name of its output device. |
| `inputMonitoring` | `input_monitoring` | |
| `keyboardLayout` | `keyboard_layout` | `keys`, `4x4` or `grid`. |

### TRACK_AUDIO

The track's audio settings. It has no uuid: updates name it by its track's.

| Property | Python | |
| --- | --- | --- |
| `source` | `source` | `none`, `device`, `plugin`, `synth` or `audio`. |
| `gain` | `gain` | dB. |
| `pan` | `pan` | -1 to 1. |
| `mute`, `solo` | `mute`, `solo` | |
| `instrumentMpe` | `instrument_mpe` | The instrument plugin gets MPE. |
| `pluginDescription`, `pluginState` | `plugin_description`, `plugin_state` | The instrument plugin (XML) and its state (base64, stored when the session is saved). |
| `parameterPage` | `parameter_page` | |
| `masterKnobs`, `masterKnobNames`, `masterKnobsSource` | `master_knobs`, ... | The 8 knobs' controllers and names, separated by &#124;. |
| `audioInput`, `audioRecordMode` | `audio_input`, `audio_record_mode` | Audio tracks. |
| `modulators` | `modulators` | The modulators by slot (`1` to `4`; empty slots are missing): their type, parameters (the ones set) and targets, JSON: `{"1": {"type": "lfo", "rate": 7, "targets": {"fx:<uuid>:cutoff": 0.4}}}` (`TrackAudio.get_modulators`). |

### AUDIO_EFFECT

| Property | Python | |
| --- | --- | --- |
| `uuid` | | |
| `effectType` | `effect_type` | `filter`, `eq`, `delay`, `reverb`, `drive`, `compressor`, `tape`, `stonefirecomp`, `baxandall`, `capacitor2`, `channel9`, `debess`, `galactic`, `pressure5`, `srsly2`, `verbity`, the MIDI effects (`arpeggiator`, `harmonizer`, `chord`, `scale`, `echo`, `velocity`, `randomizer`) or `plugin`. |
| `bypassed` | `bypassed` | |
| `pluginDescription`, `pluginState`, `parameterPage` | | Plugin effects. |
| `<parameter id>` | | A built-in effect's parameters (e.g. `cutoff`, `mix`). |

## CLIP

| Property | Python | |
| --- | --- | --- |
| `uuid`, `name` | | |
| `clipLengthInBeats` | `clip_length_in_beats` | 0: empty. |
| `bpmMultiplier` | `bpm_multiplier` | |
| `currentQuantizationStep` | `current_quantization_step` | Beats (0: none). |
| `wrapEventsAcrossClipLoop` | `wrap_events_across_clip_loop` | |
| `playing`, `recording` | `playing`, `recording` | *Playback*. |
| `playheadPositionInBeats` | `playhead_position_in_beats` | *Playback*. |
| `willPlayAt`, `willStopAt`, `willStartRecordingAt`, `willStopRecordingAt` | `will_play_at`, ... | *Playback*: when a cued change happens (beats of the session; -1: none). |
| `editorView` | `editor_view` | `roll` or `steps`. |
| `stepRows`, `stepBaseNote`, `stepSize`, `stepRowNames`, `stepPluginNames`, `stepDrumNames` | `step_rows`, ... | The step sequencer. |
| `generatorAutoApply` | `generator_auto_apply` | The generator applies a parameter change right away (off by default). |
| `polymeter`, `maxClipLengthInBeats` | `polymeter`, `max_clip_length_in_beats` | Polymeter, and the clip's length at most (always set with polymeter: 64 bars by default). |
| `cycleLengthInBeats`, `polymeterLengthInBeats` | `cycle_length_in_beats`, `polymeter_length_in_beats` | Polymeter, read-only: when the rows line up again, and the length it loops at. |
| `frozenAudioFile`, `frozenBpm` | `frozen_audio_file`, `frozen_bpm` | Frozen clips: their audio, and the tempo when they were frozen. |
| `freezing` | `freezing` | *Playback*. |
| `audioFile`, `audioBpm`, `audioFollowTempo`, `audioGain`, `audioSpeed`, `audioStretch`, `audioPitch`, `audioStart`, `audioAttribution`, `audioFreesoundId` | `audio_file`, ... | Audio clips. |

### SEQUENCE_EVENT

| Property | Python | |
| --- | --- | --- |
| `uuid` | | |
| `type` | `type` | 0: MIDI message, 1: note, 2: automation lane. |
| `timestamp` | `timestamp` | Beats from the start of the clip. |
| `uTime` | `utime` | Offset from the timestamp (beats). |
| `midiNote`, `midiVelocity`, `duration`, `chance` | `midi_note`, `midi_velocity`, `duration`, `chance` | Notes (velocity and chance 0..1). |
| `pressure`, `slide`, `glide` | | Notes: expression curves (`time:value ...`). |
| `eventMidiBytes` | `midi_bytes` | MIDI messages. |
| `controller`, `points` | `controller`, `points` | Automation lanes. |
| `renderedStartTimestamp`, `renderedEndTimestamp` | | *Playback*: where the event plays now (quantization, chance). |

### STEP_ROW_LENGTH

| Property | Python | |
| --- | --- | --- |
| `note` | `note` | The row's MIDI note. |
| `steps` | `steps` | Its length in steps. |

## HARDWARE_DEVICE

| Property | Python | |
| --- | --- | --- |
| `uuid`, `name`, `shortName` | `uuid`, `name`, `short_name` | |
| `type` | `type` | 0: input, 1: output. |
| `midiOutputDeviceName`, `midiChannel` | | Outputs: the MIDI port and channel. |
| `mpe`, `mpeMemberChannels` | | Outputs: MPE. |
| `midiCCParameterValuesList` | `midi_cc_parameter_values_list` | Outputs: the last value sent of each control change. |
| `midiInputDeviceName`, `allowedMidiInputChannel` | | Inputs: the MIDI port and channel (0: any). |
| `allowNoteMessages`, `allowControllerMessages`, `allowPitchBendMessages`, `allowAftertouchMessages`, `allowChannelPressureMessages` | | Inputs: what they let through. |
| `notesMapping`, `controlChangeMapping`, `controlChangeMessagesAreRelative` | | Inputs. |

## Read-only nodes

These nodes are not part of the session (not saved or undone). Their properties are JSON texts.

| Node | Properties | pyshepherd |
| --- | --- | --- |
| `AUDIO_DEVICE` | `current`, `types`, `sampleRates`, `bufferSizes`, `inputChannelNames`, `outputChannelNames` | `State.get_audio_devices()` |
| `MIDI_PORTS` | `inputs`, `outputs`: `[{name, identifier, used}]` | `State.get_midi_ports()` |
| `DEVICE_DEFINITIONS` | `names`, `assignments` (`{device: definition}`) | `State.get_device_definition_names()`, `get_device_definition_assignments()` |
| `PLUGINS` | `instruments`, `effects`: `[{name, manufacturer, format, identifier}]` | `State.get_plugins()` |
| `RECORDING` | `status` (`off`, `armed`, `recording`), `folder`, `multitrack`, `lastFiles` | `State.get_session_recording()` |
