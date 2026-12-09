# The state

Shepherd keeps everything in one tree: the hardware devices, the loaded session with its tracks, clips and events,
and some read-only lists of what can be chosen (audio devices, MIDI ports, plugins...). pyshepherd receives this tree
when it connects, builds Python objects from it, and keeps them up to date as Shepherd sends every change.

```text
State                         app.state
├── hardware_devices          HardwareDevice (MIDI outputs and inputs)
├── session                   Session (tempo, meter, scenes, transport)
│   └── tracks                Track
│       ├── audio             TrackAudio (instrument, gain, pan, knobs)
│       │   └── effects       AudioEffect
│       └── clips             Clip (one per scene)
│           ├── sequence_events   SequenceEvent (notes, MIDI messages, automation lanes)
│           └── step_row_lengths  StepRowLength (polymeter)
└── info_nodes                audio devices, MIDI ports, device definitions, plugins, session recording
```

`app.session` is a shortcut for `app.state.session`.

## Properties

Each object has the properties of its node as attributes, with Python names and types: the backend's `bpm` is
`session.bpm` (a float), `clipLengthInBeats` is `clip.clip_length_in_beats`, `playing` is a bool. The
[state tree](../reference/state.md) lists them all.

```python
session = app.session
print(session.bpm, session.meter, session.playing)
for track in session.tracks:
    for clip in track.clips:
        if clip.playing:
            print(track.name, clip.name, clip.playhead_position_in_beats)
```

Every object has a `uuid` (except `TrackAudio`, which belongs to its track), and its parent: `clip.track`,
`track.session`, `event.clip`, `effect.track`. `app.shepherd_interface.get_element_with_uuid(uuid)` finds any object
by its uuid.

Don't set the attributes to change the state: they are overwritten by the next update. Use the methods, which send
actions to Shepherd (`session.set_bpm(100)`).

## Read-only lists

What can be chosen is in read-only nodes of the state, outside the session (they are not saved or undone):

| Method | What it returns |
| --- | --- |
| `state.get_audio_devices()` | The audio device in use and the ones available, with their sample rates, buffer sizes and channels. |
| `state.get_midi_ports()` | The MIDI inputs and outputs, and whether a hardware device uses them. |
| `state.get_device_definition_names()`, `get_device_definition_assignments()` | The saved device definitions (the controls of a MIDI device) and which device uses which. |
| `state.get_plugins()`, `find_plugin(name)` | The installed instrument and effect plugins. |
| `state.get_session_recording()` | The session recording: its status, folder, multitrack and last files. |

## Keeping in sync

Each change of the state arrives as an update (a property changed, a child added, removed or moved). pyshepherd
applies them in order; if one is missed, it asks for the full state again and rebuilds the objects. Your app gets
`on_state_update_received(update)` after each update and `on_full_state_received()` after a full state.

When an action waits for its result, the reply arrives after the updates the action caused, so the objects already
show the change when the method returns.

## Loading another session

`Session.new` and `Session.load` return the new session. The objects of the previous one become *stale*: their
methods raise `StaleObjectError`. Take the objects again from the new session:

```python
session = app.session.load('My song')
clip = session.tracks[0].clips[0]
```

`on_new_session_loaded()` is called when another session is loaded, by the script or in the interface.

## Undo

Edits of the session (notes, clips, tracks, effects...) can be undone, as in the interface: `session.undo()` and
`session.redo()` return whether there was something to undo or redo. Playback (playing, recording, the playhead) is
not part of the history.
