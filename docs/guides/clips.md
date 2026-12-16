# Clips and notes

A clip is a slot of a track at a scene: `session.tracks[t].clips[s]`. It plays a sequence of events looped at its
length, or, in an audio track, an audio file. Times are in beats from the start of the clip.

## Playing

```python
clip.play()        # At the next bar if the transport plays (the track's other clips stop)
clip.stop()
clip.play_stop()   # Plays it, or stops it if it plays
clip.play_from(2)  # Now, from beat 2 (restarts it if it plays, starts the transport if it is stopped)
session.play()     # The transport: clips cued to play start
```

While it plays, `clip.playing` is true and `clip.playhead_position_in_beats` follows it. `will_play_at` and
`will_stop_at` are the times (in beats of the session) at which a cued clip starts or stops, -1 if none.
`clip.get_status()` sums it up in a short text (see the [Python API](../reference/python.md)).

## Notes

```python
clip.clear()
clip.set_length(4.0)
kick = clip.add_sequence_note_event(36, 1.0, 0.0, 0.25)   # Note, velocity (0..1), start, duration (beats)
snare = clip.add_sequence_note_event(38, 0.8, 1.0, 0.25, chance=0.5)  # Plays half of the times
kick.set_timestamp(0.5)
snare.set_midi_velocity(0.6)
clip.remove_sequence_event(kick.uuid)
```

`clip.sequence_events` lists the events. Notes are `type` 1 (`event.is_type_note()`), with `midi_note`,
`midi_velocity` (0..1), `timestamp`, `duration`, `chance` (0..1) and `utime`, a small offset from the timestamp to play
it off the grid.

To replace all the events at once, `set_sequence` takes the whole sequence:

```python
clip.set_sequence({
    'clipLength': 4,
    'sequenceEvents': [
        {'type': 1, 'midiNote': 60, 'midiVelocity': 0.9, 'timestamp': 0.0, 'duration': 0.5},
        {'type': 1, 'midiNote': 67, 'midiVelocity': 0.7, 'timestamp': 2.0, 'duration': 1.0},
        {'type': 0, 'eventMidiBytes': '176,74,100', 'timestamp': 2.0},  # A MIDI message
    ],
})
```

`remove_sequence_events([uuids])` removes several events in one step (undone at once).

### MIDI messages

Events of `type` 0 send a MIDI message: `clip.add_sequence_midi_event('176,74,100', 1.5)` (the bytes as a text). Their
bytes are `event.midi_bytes`.

## Expression

Notes can have curves of expression, as with an MPE controller: `pressure` (0..1), `slide` (0..1, 0.5 is neutral) and
`glide` (semitones). Points are `(beats from the note's start, value)`; between points the value is interpolated.

```python
note = clip.add_sequence_note_event(60, 0.8, 0.0, 2.0)
note.set_expression('pressure', [(0, 0.2), (1.0, 0.9), (2.0, 0.3)])
note.set_expression('glide', [(0, 0), (0.5, 2)])  # Bends up a whole tone
note.get_points('pressure')                       # [(0.0, 0.2), (1.0, 0.9), (2.0, 0.3)]
note.set_expression('glide', None)                # Removes it
```

Devices and plugins set to MPE get the three curves; the others get the pressure as polyphonic aftertouch.

## Automation lanes

A lane (`type` 2) is a curve of a controller over the clip: `'cc<number>'` (0..1), `'pitchBend'` (-1..1),
`'channelPressure'` (0..1), or a parameter of the track's instrument or effects (e.g. `'param:1'`, see
[tracks](tracks.md#parameters)). Points are `(beats from the clip's start, value)`.

```python
lane = clip.add_automation_lane('cc74', [(0, 0.2), (2, 1.0), (4, 0.2)])
lane.set_points([(0, 0.5), (4, 0.5)])
```

With `session.set_record_automation_on_off()` turned on, parameters changed while a clip records are recorded into
its lanes.

## Recording

`clip.record_on_off()` starts recording into the clip from the inputs (or, in an audio track, the audio input), and
stops it. A clip recorded from empty gets the session's fixed length (`session.set_fix_length_recording_bars`), or
the length played until it is stopped. `clip.undo()` undoes the clip's last recording or change of its notes.

## Quantizing, doubling, copying

```python
clip.quantize(0.25)   # Plays the notes on sixteenths (0: as recorded; the notes keep their times)
clip.double()         # Twice as long, its notes repeated
clip.set_bpm_multiplier(2.0)  # Plays twice as fast as the session
clip.copy()
other_clip.paste()    # Or, in one step: clip.copy_to(other_clip)
```

A note clip can only be pasted into a note track, and an audio clip into an audio track (empty clips anywhere),
except a frozen clip, whose frozen audio is pasted into an audio track as an audio clip.

## The step sequencer and polymeter

The clip editor can show a clip as a step sequencer: rows of notes and columns of steps.

```python
clip.set_step_view(True)    # The step sequencer (False: the piano roll)
clip.set_step_rows(8)
clip.set_step_base_note(36) # The lowest row's note
clip.set_step_size(0.25)    # A step is a sixteenth
clip.set_step_row_names('drums')    # Or 'notes' (C1...) or 'numbers' (36...)
clip.set_step_plugin_names(True)    # The instrument's names first (Macro Drums: its pads' models)
```

The rows are named by their notes, numbers or General MIDI drums (Row names, in the rows menu). With "Use plugin
names when available" (on by default), the instrument's own names come first: Macro Drums names each pad by its
model (Kick, Snare, Hi-hat...).

With polymeter on, each row loops at its own length (in steps). The clip loops when all the rows line up again
(`cycle_length_in_beats`), or at `max_clip_length_in_beats` if that is shorter. The max length is always on: a
clip gets 64 bars when polymeter is turned on, and it can be changed but not removed.

```python
clip.set_polymeter(True)
clip.set_step_row_length(36, 3)   # The kick's row loops every 3 steps
clip.set_step_row_length(38, 5)
clip.set_max_clip_length(32)      # At most 8 bars (default: 64)
clip.get_length_played()          # The length the clip loops at
```

Polymeter clips can't be doubled.

## Freezing

Freezing records a clip's instrument as audio, which the clip plays from then on (to save processing, or to keep a
plugin's sound):

```python
clip.freeze()      # Plays the clip if needed, records one cycle, and returns when it is frozen
clip.is_frozen()   # True: clip.frozen_audio_file is its audio, clip.frozen_bpm the tempo then
clip.unfreeze()    # Plays its MIDI again
```

When the tempo changes, the frozen audio is stretched to it. While a clip is frozen, what would need it frozen again
(its notes, length, quantization, double, record) fails with `ShepherdActionError`; clearing it unfreezes it.

## Audio clips

In a track whose source is `'audio'` (see [tracks](tracks.md)), clips play audio files:

```python
track.set_source('audio')
clip = track.clips[0]
clip.load_audio_file('/Users/me/Music/loop.wav', attribution={'bpm': 120})  # A file on the machine that runs Shepherd
clip.set_audio_follow_tempo(True)   # Stretched by audio_bpm / the session's tempo
clip.set_property('audioPitch', -2) # Semitones
```

Their settings are `set_property` names: `audioGain` (dB), `audioSpeed`, `audioStretch` (2: twice as long),
`audioPitch` (semitones), `audioStart` (seconds), `audioBpm` (the tempo of the audio) and `audioFollowTempo`.
Recording into a clip of an audio track records its audio input (`track.set_audio_input('1-2')`), or another track
(`track.set_audio_input(session.tracks[0])`): what it plays after its effects, before its volume, pan and mute (so it
can be muted while it is recorded). The input of an audio track is never heard, so a track can't feed back into what it
records.

With Spectral Stretch enabled, choose **Spectral Stretch** in the audio clip editor. Use the factor to set the
output duration and the window size to shape the texture. Shepherd renders one cycle into an empty slot on the
same track. The original clip stays available.

```python
result = clip.spectral_stretch(8, window_seconds=0.25)
new_clip_uuid = result['clip']
```
