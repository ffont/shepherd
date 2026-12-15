# Sessions and scenes

## The transport

```python
session.play()
session.stop()
session.play_stop()
session.set_bpm(120)
session.set_meter(3)          # Beats per bar
session.metronome_on_off()
session.set_metronome_volume(-12)  # dB (-60: silent, up to +6)
```

`session.playing`, `session.bpm`, `session.meter`, `session.bar_count`, `session.metronome_on` and
`session.metronome_volume` follow them.
`doing_count_in` is true during the count in before recording.

## Scenes

A scene is the row of clips at the same index in every track: scene 0 is `track.clips[0]` of every track. Scenes are
numbered from 0.

```python
session.get_num_scenes()
session.scene_play(1)            # Plays scene 1's clips (at the next bar if the transport plays)
session.scene_set_name(1, 'Verse')
session.get_scene_names()        # ['Intro', 'Verse', ''] ('' for the default name; it may be shorter)
```

Scenes can be added, removed, moved and duplicated:

```python
new = session.scene_add()        # At the end; returns its number (scene_add(2): before scene 2)
session.scene_remove(new)        # Not the last scene left
session.scene_move(3, 0)         # Scene 3 becomes the first
session.scene_duplicate(0)       # A copy (clips, name and length) after it
session.scene_copy(0)
session.scene_paste(4)           # Its clips into scene 4
```

Sessions have up to 64 scenes. Moving a scene that plays keeps it playing.

### Scene lengths

A scene with a length plays for that long from when it starts, then the next scene plays. After the last scene, its
clips stop.

```python
session.scene_set_length(0, 4 * session.meter)  # 4 bars
session.scene_set_length(1, 8 * session.meter)
session.scene_play(0)                           # Intro for 4 bars, then the verse for 8, then the next scene...
session.get_scene_lengths()                     # [16.0, 32.0] (beats; 0, or not in the list: none)
session.scene_set_length(0, 0)                  # Plays until another scene plays
```

## Saving and loading

A session is a folder with its name. It has the session (`My song/My song.xml`) and the audio files it uses: those of
its frozen clips (`freeze`), of its audio clips (imported, downloaded from Freesound or recorded; `audio_clips`), and
its session recordings (`recordings`). The session's name is its folder's: saving it with another name (Save as) makes
a new folder, with copies of its audio files. Saving also deletes the audio files in its folder that the session doesn't
use anymore (unless undo or a copied clip still needs them).

Sessions saved by name go to the `sessions` folder of Shepherd's data folder (`~/Documents/Shepherd` on macOS, the
app's Documents folder on the iPad, also in the Files app). On macOS they can be anywhere (Open... and Save as... in
Setup), and Setup lists the ones opened last; on the iPad Setup lists the sessions in the `sessions` folder (to open a
session made on a Mac, copy its folder there).

```python
session.save('My song')                         # In the sessions folder: sessions/My song/My song.xml
session.save('/Users/me/Music/My song')         # Or an absolute path: that folder (or its .xml file)
state.session_file                              # '/Users/me/Music/My song/My song.xml' ('' if never saved)
session = session.load('Another song')          # A name, or a path (its folder or its .xml); returns the new session
session = session.new(8, 8)                     # 8 tracks, 8 scenes
```

A new session saves its audio files in a working folder until it is saved (deleted if it isn't). Sessions saved by
older versions of Shepherd (`<name>.xml` in the data folder) are moved to the sessions folder the first time Shepherd
starts, with the audio files they use (the old files are kept in `old sessions`).

After `load` and `new`, the objects of the previous session are stale: take them again from the session returned (see
[the state](state.md#loading-another-session)).

## Undo

```python
session.undo()   # True if there was something to undo
session.redo()
```

Consecutive changes of the same thing (a knob turned, a note dragged) are one step.

## Recording settings

```python
session.set_fix_length_recording_bars(4)   # Clips recorded from empty are 4 bars long (0: until stopped)
session.set_fixed_velocity(100)            # Notes from the inputs at velocity 100 (-1: their own)
session.set_record_automation_on_off()     # Record parameter changes into the clips that record
session.set_master_gain(-3.0)              # The master volume (dB)
session.set_master_effect('eq', 'on', 1)   # The master EQ (the track EQ's parameters) and limiter, both off at first
session.set_master_effect('eq', 'lowGain', 3)
session.set_master_effect('limiter', 'on', 1)
session.set_master_effect('limiter', 'threshold', -1.0)   # dB; and 'release' (ms)
```

The master bus has an EQ (before the master volume) and a limiter (after it), on the tracks' mix (not the
metronome or the preview). In the mixer, the master strip shows the EQ's curve and the limiter's threshold: tap them
to edit them. The limiter's gain reduction is the orange bar next to the master meter.

## Recording the session

Shepherd can record what the session plays to WAV files: the main mix and, with multitrack, each track. Armed, it
records each time the transport plays, until it stops, in a new file named with the date, time and session name
(`20261209-1304 My song.wav`; `-2`, `-3`... for another in the same minute). The tracks' files add the track's name
(`20261209-1304 My song-Bass.wav`); tracks that were completely silent are not saved.

```python
state = app.state
state.set_session_recording_folder('/Users/me/Recordings')  # '' for the default: the session's recordings folder
state.set_session_recording_multitrack(True)
state.set_session_recording_armed(True)
session.play()
# ... later
session.stop()
state.get_session_recording()
# {'status': 'armed', 'folder': '/Users/me/Recordings', 'multitrack': True,
#  'last_files': ['/Users/me/Recordings/20261209-1304 My song.wav', '/Users/me/Recordings/20261209-1304 My song-Bass.wav', ...]}
state.set_session_recording_armed(False)  # Disarming stops a recording too
```

The status is `'off'`, `'armed'` or `'recording'`. The mix is recorded after the master bus (EQ, volume, limiter), without the
metronome; each track after its gain and pan. The folder and multitrack are kept for the next launches.
