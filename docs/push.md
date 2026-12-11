# Push user manual

Shepherd can be played and edited from an Ableton **Push 2** or **Push 3** alone: the pads launch and edit clips and
play notes, the encoders are the knobs, and pages on the Push's display give you the menus, scenes, devices, mixer,
setup, names, audio files and Freesound. The app's window shows the same session, and stays the faster place for
long edits.

Everything here works on both models. The Push 3's extra controls (the jog wheel, Files, Save...) are shortcuts for
things a Push 2 also does with its buttons and encoders (see [Push 3 extras](#push-3-extras)).

## Setting up

1. Connect the Push with USB.
2. In Shepherd, turn on **Setup > Push > Use Push as controller** (the window's Setup page).

Shepherd finds the Push's User port by itself (also when the Push is connected later) and puts the Push in User mode,
so Ableton Live can run at the same time on its own port. The display is drawn by Shepherd over USB; while Live is
open it uses the display too, so quit Live to see Shepherd's.

- **iPad** (M-series chip, iPadOS 16 or later): turn on Shepherd's driver once, in Shepherd's page of the iPad's
  Settings (Drivers), then connect the Push.
- **Linux**: your user needs access to the Push's USB device, e.g. with a udev rule (see the
  [README](https://github.com/ffont/shepherd#using-a-push-2-or-push-3-as-a-controller)).
- **macOS**: View > Push 2 Simulator shows a Push 2 on the screen, with or without a real one.

## The Push at a glance

| Control | In Shepherd |
|---|---|
| Display | What is open: the clips playing, a page, the clip editor... |
| 8 encoders (top) | The 8 knobs shown on the display, under their names. Touching an encoder can do something too (shown in each section) |
| Upper row (8 buttons above the display) | The choices of what is open: a clip's play button, menu items, tabs, a track's devices |
| Lower row (8 buttons under the display) | The tracks (selects one), or the actions of pages that use it |
| Pads (8 x 8) | The clips (8 tracks by 8 scenes), the notes of the selected track, or the clip editor's steps |
| Scene buttons (right of the pads) | Play the scene of their row |
| Shift | Finer steps, other directions (Shift + Undo: redo) |
| Select | Held with a pad or button: its menu or page. Alone: closes the page on top |
| Session | The session view. Held: the session view only while you hold it |

## Session view

<img src="push/session.png" width="720"/>

Each track's column on the display shows the clip playing (or about to play) in that track: its name as track-scene
("2-1"), its notes or, for audio clips and frozen clips, its waveform, a white playhead and its position and length.

| On the Push | Does |
|---|---|
| A pad | Plays the clip, or stops it |
| A pad, held | Opens the clip editor |
| A scene button | Plays the scene (the clips of that row) |
| Up / Down | Scrolls the scenes (Shift: a page) |
| A lower row button | Selects the track |
| An upper row button | Plays or stops the clip of that track in the selected scene |

**Layout** (or, on a Push 3, the session display button) switches the display between the clips playing and the
**grid of clips**: 8 scenes, the same as the pads, a rectangle per clip in its track's colour, lit up to its position
while it plays and blinking while it waits to start or stop. The selected scene is framed: the jog wheel of a Push 3
selects it and its press plays it; Up / Down scroll the scenes and the scene buttons play them on both models.

<img src="push/session-grid.png" width="720"/>

**Session** goes back to the session view from anywhere: it closes the pages and the open panel (the clip editor,
the mixer...) and shows the clips on the pads. Pressed in the session view, it shows the note pads (as Note).

**Holding Session** shows the session view only while you hold it: launch clips or scenes, then let go and the Push
goes back to what it showed before (the notes you were playing, the clip editor, a page). A quick tap stays in the
session view as before. This works the same on a Push 2 and a Push 3.

### Buttons held with a pad, a scene or a track

| Hold | Then press | Does |
|---|---|---|
| Select | A pad | The clip's menu |
| Select | A scene button | The scene page |
| Select | A track button (lower row) | The track's menu |
| Duplicate | A pad, then another pad | Copies the first clip to the second |
| Duplicate | A scene button | Duplicates the scene (a tap on Duplicate alone: the selected scene) |
| Record, Delete, Double, Quantize | A pad | Records, clears, doubles or quantizes that clip (a quick tap on the button alone keeps it on for the next pad) |
| Convert | A pad | Freezes the clip, or unfreezes it |
| Undo | A pad | Undoes the clip's last change (Undo alone: undoes the last change; Shift + Undo: redo) |
| Stop | A track or scene button | Stops those clips (Shift + Stop: all the clips) |
| Mute or Solo | A track button | Mutes or solos the track |
| Delete | A scene button | Clears the scene's clips (asks first) |

New adds a scene after the selected one.

<img src="push/clip-menu.png" width="720"/>

<img src="push/track-menu.png" width="720"/>

## Playing notes

**Note** shows the selected track's notes on the pads, and each press moves to the next layout: melodic, rhythmic
(drums), slices (an audio clip's slices). From the session view it goes back to the last one used.

| On the Push | Does |
|---|---|
| Octave up / down | The pads an octave higher or lower (Shift: a semitone) |
| Scale | The next scale (Shift: the previous one), in the melodic layout |
| Accent | Fixed velocity: every note at 127, on or off (Accent blinks while it is on) |
| A scene button, held | Note repeat (below) |
| The encoders | The instrument's knobs (below) |
| Page left / right | The instrument's next or previous 8 parameters |

While the notes are on the pads, the display shows the selected track's instrument as round knobs: the test synth's
envelope and filter, a plugin's parameters (8 at a time), or a MIDI device's controls (its sections in the upper
row).

<img src="push/instrument.png" width="720"/>

A MIDI device with a definition file (its controls in sections and pages, edited in the window's
definition editor) shows its sections in the upper row, the one shown lit: press one to show it. Page left / right
show its other pages, and the bottom line says which (CH I (1/4): section CH I, page 1 of 4).

<img src="push/midi-device.png" width="720"/>

### Note repeat

While the pads play notes, the scene buttons are note repeat, as printed on them: hold one and the pads you hold
play again and again, from 1/4 notes (top button) to 1/32 triplets (bottom): 1/4, 1/4t, 1/8, 1/8t, 1/16, 1/16t, 1/32,
1/32t. The repeats follow the beat while the transport plays; otherwise they start when you press the button. Let go
of the scene button to stop. They are recorded like any other notes. (To launch scenes meanwhile, hold Session.)

### Expressive pads

The pads send their pressure (and, on a Push 3, the slide and glide of the finger) to the track. **Setup > Push**
chooses how:

| Pad expression | To an MPE instrument or device | To the others |
|---|---|---|
| Off | Velocity only | Velocity only |
| Pressure | Per-note pressure | Polyphonic aftertouch |
| MPE (default) | Per-note pressure, pitch (glide) and timbre (slide) | Polyphonic aftertouch |

The velocity curve and the pressure curve are each Linear, Soft (more for a light touch) or Hard.

## Transport and recording

| On the Push | Does |
|---|---|
| Play | Starts or stops the transport |
| Record (+ pad) | Records into a clip (see the table above) |
| Shift + Record | Arms the session recording, or disarms it: it records the mix to a WAV file each time the transport plays |
| Metronome | The metronome on or off (Select + Metronome: its volume, the 6th knob of Setup > General) |
| Tap tempo | Taps the tempo |
| Fixed length | New clips' length: 1 to 8 bars, then off |

## Pages

A page opens on the display over the clips, for example the clip's menu (Select + pad) or the mixer (Mix). Pages
stack: a menu opened from the device page goes over it, and closing it goes back to the device page. **Select**
closes the page on top; **Session** closes them all.

On a page:

- **Encoders**: its settings, under their names.
- **Upper row**: its choices (menu items, tabs, devices, results). A lit button is the one selected or on.
- **Lower row**: its actions, on pages that use it (setup, names, Freesound, audio files). Otherwise it still selects
  tracks.
- **Page left / right**: the next 8 items, parameters or results. **Left / Right** move a selection (the devices,
  the text cursor).

A menu or a question asked while you use the Push opens on the Push; the same thing started in the window opens on
the screen.

### Menus and confirmations

Menu items are the upper row, 8 at a time (Page left / right for more), with their full names under the buttons. A
submenu replaces the items, with "< Back" first. Checked items are green, unavailable ones gray. Choosing an item
closes the menu and does it.

A confirmation is a menu with two items: Cancel and the action. Clearing or removing a scene, deleting a device or a
session, and starting or loading a session ask first.

<img src="push/confirm.png" width="720"/>

### Typing names

<img src="push/text.png" width="720"/>

The display shows the name with its cursor (orange) and all the characters: a to z, A to Z, then digits, symbols and
the space (SP). One character is selected.

| On the Push | Does |
|---|---|
| Encoders 1 to 7 | Select a character (Shift + turn, or Up / Down: a row at a time) |
| Encoder 8, Left / Right | Move the cursor |
| Page left / right | The cursor to the start or the end |
| Delete | Removes the character before the cursor |
| Upper row | Suggestions (the current name, common names, a date...) |
| Lower row | Cancel, Add (the selected character), Space, Delete, Clear, Done |

Names of tracks, scenes, devices and master knobs, the Freesound search and Save as are typed this way. A session's
name has only letters, digits and spaces, as it is the name of its folder.

## Scenes

Select + a scene button opens the scene page. The display shows that scene's clips.

<img src="push/scene.png" width="720"/>

| On the Push | Does |
|---|---|
| Encoder 1: SCENE | Another scene |
| Encoder 2: LENGTH | The scene's length in bars (None: it plays until another scene starts). A scene with a length plays the next scene when it ends |
| Encoder 3: POSITION | Moves the scene up or down |
| Upper row | Play, Stop clips, Duplicate, Copy clips, Paste clips, Clear clips, Rename, Remove |

## Instruments and effects

**Device** opens the selected track's devices: the upper row is its chain, the instrument first (in the track's
colour), then each effect, then "+ Add". The encoders are the selected device's parameters, drawn as round knobs,
and built-in effects draw their curve (filter, EQ, delay, reverb, drive, compressor) next to them.

<img src="push/device.png" width="720"/>

| On the Push | Does |
|---|---|
| Upper row | Selects a device (a plugin again: its device page; another instrument again: choose another instrument; + Add: add an effect) |
| Encoders | The device's parameters, 8 at a time (a master knob assigned to one is shown in brackets) |
| Page left / right | The next or previous 8 parameters |
| Left / Right | The previous or next device |
| Shift + Left / Right | Moves the selected effect |
| Delete + an effect | Removes it |
| Mute + an effect | Bypasses it, or turns it on |
| Select + touch an encoder | Assigns that parameter to a master knob, or renames its master knob |
| Browse | Choose the instrument: None, Test synth, a MIDI device, a plugin |
| Add Device | Add an effect: the built-in ones and the effect plugins |

The page follows the selected track: a track button shows that track's devices.

### Device pages

Pressing a plugin (the instrument or an effect) that is already selected opens its **device page**, and so does
Show plugin UI in the track menu on the Push. Upper row button 1 is Back (to the chain; Device does the same). The
other buttons and the lower row are the plugin's: the generic page shows the plugin's parameter groups (or pages of
8 parameters) on them, and the encoders are the parameters of the one selected (Page left / right: more groups,
Select + touch an encoder: assign a master knob). Plugins can have their own page instead, which can use the
display, the encoders, the buttons and, if they ask, the pads and the jog wheel (see
[Plugin pages on the Push](guides/push-plugin-pages.md)); until the plugin answers, its generic page is shown. The page
closes if the plugin is removed or replaced.

For a MIDI device with a definition file, the encoders are its controls and Page left / right go through its pages,
then on to the next section's: the line under the knobs names the section and the page.

<img src="push/midi-device-page.png" width="720"/>

## Mixer

**Mix** opens the mixer: the encoders are each track's volume (Mix again: pan), the upper row mutes a track (Solo +
the button: solo), and the display draws each track's level and the master's. Shift + touch an encoder resets the
volume to 0 dB or the pan to the centre. Shift + Mix shows the mixer in the window instead.

<img src="push/mixer.png" width="720"/>

## Clip editor

Hold a clip's pad to open its editor. The upper row has the editor's buttons (play, record, quantize, double...), and
Double, Quantize, Delete, Record, Automate and Layout do the same as those buttons.

### MIDI clips

<img src="push/midi-clip.png" width="720"/>

The pads show 8 notes by 8 steps of the clip: tap a pad to add or remove a note. The encoders edit the selected notes
(or, with none, the clip). The display draws the whole clip under the knobs: its notes (brighter when louder, the
selected ones white), its beats, the playhead, and a white frame around the part the pads show.

| On the Push | Does |
|---|---|
| A pad with a note, held | Selects the note: the encoders then edit it (a tap unselects it) |
| Select + pad | Adds the note to the selection, or takes it out |
| Up / Down, Left / Right | Move the part the pads show: 7 notes (Shift: 1), a step |
| Page left / right | Selects the previous or next note (by time, then pitch) and plays it; the pads follow it |
| Shift + touch VIEW SCALE | Fit: the pads and the display show the clip's notes |
| Layout | Piano roll or step sequencer |
| Automate | The pads edit a curve (below); again: the notes |

**Automate** turns the pads into a curve editor. With a note selected, it edits the note's expression: pressure,
slide or glide (the EXPRESSION encoder picks which), 8 points along the note. With no note selected, it edits an
automation lane at the pads' 8 steps (a menu to add one if the clip has none). The rows are the values from the bottom:
a tap sets the column's point, a long press removes it. The display draws the curve.

### Audio clips

<img src="push/audio-clip.png" width="720"/>

The display draws the file's waveform, stretched to the clip's tempo, with the clip's part lit, the bars, the start
and end and the playhead.

| On the Push | Does |
|---|---|
| Encoders | Start, length, gain, speed, stretch, pitch, the file's BPM, follow tempo (a touch resets one) |
| Upper row | Play, Record, Load audio file, Import from Freesound, Follow tempo, Undo, Clear |
| Pads | 64 points of the clip, brighter where it is louder. A tap plays from there; a long press sets the start there |
| Browse | The audio file browser |

**Audio files.** The browser starts at the places: the session's audio, the recordings, Music, Downloads, Desktop,
Documents (on iPad: Documents). The upper row lists the folders and audio files, 8 at a time (encoder 1 scrolls). A
folder opens; a file is selected and previewed. Lower row: Up, Preview, Stop, Cancel, Load.

<img src="push/browse.png" width="720"/>

**Freesound.** Import from Freesound asks for a search first. The results are the upper row (encoder 1 scrolls;
pressing one previews it); encoders 2 to 4 are the sort, the license and the longest length; Page left / right shows
the next page of results. Lower row: Search, Preview, Stop, Random, Cancel, Load (downloads the sound into the clip).

<img src="push/freesound.png" width="720"/>

## Setup

**Setup** opens the setup's tabs in the upper row (Page left / right moves between them). The settings are on the
encoders and the actions on the lower row. Shift + Setup shows the setup in the window instead.

| Tab | Encoders | Lower row |
|---|---|---|
| General | Tempo, meter, fixed length, fixed velocity, metronome (and its volume) | |
| Sessions | The session (the open one is marked), when it was saved | New, Save, Save as, Load, Delete |
| Recording | | Arm or disarm, Multitrack, Default folder |
| Devices | The MIDI device, its type, port, channel, MIDI or MPE, short name, controls or CC mode | + Output, + Input, Rename, Delete |
| Audio | Device type, output, input, sample rate, buffer size | |
| Network | | Allow other devices to connect |
| Push | Pad expression, velocity curve, pressure curve | |
| About | | |

Changes to devices and to the audio setup are applied a moment after the last turn, so turning through a list does
not restart them at each step.

<img src="push/setup-general.png" width="720"/>

<img src="push/setup-sessions.png" width="720"/>

<img src="push/setup-audio.png" width="720"/>

<img src="push/setup-push.png" width="720"/>

## Push 3 extras

Shepherd tells a Push 3 by its MIDI port's name. Its extra controls are shortcuts:

| On a Push 3 | Does | On a Push 2 |
|---|---|---|
| Jog wheel, turned | Moves through a list: a menu's items (an orange frame), the scenes (on the scene page, or the selected scene in the session view), a track's devices, the setup's sessions and devices, the Freesound results, the audio files, the characters when typing, the notes of a MIDI clip | Encoder 1, Page left / right, Left / Right |
| Jog wheel, pressed | Chooses: the menu item, plays the scene, loads the session (asks first), previews a sound (Shift: loads it), adds the character, selects a note or none | The upper or lower row buttons |
| Jog wheel, tilted | Left / Right | Left / Right |
| Session display button | The session view (as Session); in the session view, the grid of clips or the clips playing | Session; Layout |
| Files | Setup > Sessions (again: closes it) | Setup, then the Sessions tab |
| Save | Saves the session (a name first if it has none; Shift + Save: Save as) | Setup > Sessions > Save |
| Tempo knob, pressed | Tap tempo | Tap tempo |
| Add, Browse, New | As a Push 2's Add Device, Browse and New | |
