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
| Display, encoders and upper row | The active view: Session, Mix, Track, Clip or Settings |
| Lower row | Opens Track view for a track, or triggers the actions labelled on a panel |
| Pads | Launch clips, play notes or edit a clip |
| Scene buttons | Launch the scene on that row, or trigger note repeat with note pads |
| Shift | Opens settings panels and changes controls where shown below |
| Back | Upper row button 1 in a nested panel. On a Push 3, tilt the jog wheel left |

A session opens in Track view on track 1. **Note** gives the pads to the selected track without changing the view.
Press **Session** for clip launch pads or **Clip** for clip editing pads. Mix, Track and Settings use the last
clip-launch or note layout. A plugin that uses the pads takes them while its page is open.

## Session view

<img src="push/session.png" width="720"/>

Each track's column on the display shows the clip playing (or about to play) in that track: its name as track-scene
("2-1"), its notes or, for audio clips and frozen clips, its waveform, a white playhead and its position and length.

| On the Push | Does |
|---|---|
| A pad | Plays the clip, or stops it |
| A pad, held | Opens Clip view wherever the pads show clips |
| A scene button | Plays the scene (the clips of that row) |
| Up / Down | Scrolls the scenes (Shift: a page) |
| A lower row button | Opens Track view for that track |
| An upper row button | Plays or stops the clip of that track in the selected scene |

**Layout** (or, on a Push 3, the session display button) switches the display between the clips playing and the
**grid of clips**: 8 scenes, the same as the pads, a rectangle per clip in its track's colour, lit up to its position
while it plays and blinking while it waits to start or stop. The selected scene is framed: the jog wheel of a Push 3
selects it and its press plays it; Up / Down scroll the scenes and the scene buttons play them on both models.

<img src="push/session-grid.png" width="720"/>

Tap **Session** to enter Session view or reclaim the clip launch pads. Tap again to switch between playing clips
and the clip grid. Hold **Session** to launch clips or scenes temporarily, then release it to return to the
previous view and pad layout.

### Buttons held with a pad, a scene or a track

| Hold | Then press | Does |
|---|---|---|
| Shift | A pad | Opens Clip view, including empty clips |
| Shift | A scene button | Opens scene settings |
| Shift | A track button (lower row) | Opens track settings |
| Duplicate | A pad, then another pad | Copies the first clip to the second |
| Duplicate | A scene button | Duplicates the scene (a tap on Duplicate alone: the selected scene) |
| Record or Quantize | A pad | Records into or quantizes that clip |
| Double or Delete | A pad | Doubles or clears that clip |
| Undo | A pad | Undoes the clip's last change (Undo alone: undoes the last change; Shift + Undo: redo) |
| Stop | A track or scene button | Stops those clips (Shift + Stop: all the clips) |
| Mute or Solo | A track button | Mutes or solos the track |
| Delete | A scene button | Clears the scene's clips (asks first) |

New adds a scene after the selected one.

<img src="push/track-settings.png" width="720"/>

## Playing notes

**Note** shows the selected track's notes on the pads, and each press moves to the next layout: melodic, rhythmic
(drums), slices (an audio clip's slices). From the session view it goes back to the last one used.

| On the Push | Does |
|---|---|
| Octave up / down | The pads an octave higher or lower (Shift: a semitone) |
| Scale | The next scale (Shift: the previous one), in the melodic layout |
| Accent | Fixed velocity: every note at 127, on or off (Accent blinks while it is on) |
| A scene button, held | Note repeat (below) |

The view stays in control of the encoders. Use Track view to change the instrument while playing notes.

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
| Record (+ pad) | Records into a clip. Outside Session view, Record toggles recording for the selected clip |
| Shift + Record | Arms the session recording, or disarms it: it records the mix to a WAV file each time the transport plays |
| Metronome | Toggles the metronome. Hold it to open the Metronome section in Settings |
| Tap tempo | Taps the tempo |
| Fixed length | New clips' length: 1 to 8 bars, then off |

## Views and panels

Views can open nested panels, such as a device, the clip generator or an audio browser. Press **Back** in the
first upper-row slot to return to the parent panel. The Push 3 jog wheel's left tilt also goes Back.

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

Menu items are the upper row, 7 at a time (Page left / right for more), with their full names under the buttons. A
submenu replaces the items, with "< Back" first. Checked items are green, unavailable ones gray. Choosing an item
closes the menu and does it.

A confirmation shows Back and the action. Clearing or removing a scene, deleting a device or a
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
| Upper row | Back, then suggestions (the current name, common names, a date...) |
| Lower row | Cancel, Add (the selected character), Space, Delete, Clear, Done |

Names of tracks, scenes, devices and master knobs, the Freesound search and Save as are typed this way. A session's
name has only letters, digits and spaces, as it is the name of its folder.

## Scenes

Shift + a scene button opens scene settings in Session view. The display shows that scene's clips.

<img src="push/scene.png" width="720"/>

| On the Push | Does |
|---|---|
| Encoder 1: SCENE | Another scene |
| Encoder 2: LENGTH | The scene's length in bars (None: it plays until another scene starts). A scene with a length plays the next scene when it ends |
| Encoder 3: POSITION | Moves the scene up or down |
| Upper row | Back, Copy clips, Paste clips, Rename, Remove |

## Instruments and effects

Press a track button to open **Track** view. The encoders control its macro knobs. The upper row shows **Mod**
(the modulators, marked with a wave), the MIDI effects (they play first), the instrument (marked with a keyboard) and
the effects, followed by **+ Add effect**, whose list starts
with the MIDI effects (arpeggiator, harmonizer, chord, scale, note echo, velocity, randomizer). On the main Track page, Page left and right cycle through macro and parameter pages. Audio tracks start on the input and recording page.

<img src="push/track.png" width="720"/>

Press a device's upper-row button to open its controls. Built-in effects draw their curve next to the knobs.
**+ Add effect** opens a list. Turn any encoder or the Push 3 jog wheel to highlight an effect, then press
**Select** or the jog wheel to add it. Long lists wrap into columns. All columns in a list use the same width,
one or two upper-row button slots depending on the labels.

<img src="push/device.png" width="720"/>

| On the Push | Does |
|---|---|
| Encoders | Edit the selected device's parameters |
| Page left / right | Shows the next or previous 8 parameters |
| Shift + Left / Right | Moves the selected effect |
| Delete + effect button | Removes the effect |
| Mute + effect button | Toggles bypass |
| Shift + effect button | Assign to macro, Modulate with, for the effect's on/off |
| Shift + touch an encoder | Assign to macro, Modulate with (submenus); clears those; renames its macro |
| Add Device (Push 3 swap button) | Opens the source menu |

**Shift + track button** opens track settings for naming, colour, monitoring and source. **Source** offers
**None**, **Ext Device**, **Plugin** and **Audio**. Accept Ext Device or Plugin to open a second column.
Choose a configured MIDI output under Ext Device, or a bundled instrument or plugin under Plugin.
Back from the source selector or the name editor returns to track settings.

<img src="push/source.png" width="720"/>

### Modulators

Each track has 4 modulator slots, each empty or an LFO, an envelope (started by the track's notes), steps (a
sequence of 1 to 16 values), random values, the notes' values or an audio follower (the level of a track's audio), that move its parameters while it plays. Press **Mod**, first in the chain: the lower row
has the 4 slots (in their colours; an empty one is **+**). Press an empty slot to choose its type; press another to
show it; press the one shown again, or **Type**, to change its type, and **Clear** to empty it. The encoders have the
slot's pages (Page left / right): its parameters (an LFO's shape, rate, phase, mode, fade and polarity; the envelope's
attack, decay, sustain, release and mode; the steps' number, rate, mode, order, glide and polarity; and the other types'), with its shape
and value, then the steps' values and their chances (8 a page), then its targets: an encoder for each one's depth (lit from the middle: negative
depths move it down). Shift + touch a depth's encoder to remove that target.

To modulate a parameter, hold Shift, touch its encoder and choose **Modulate with**: the track's 4 modulators (an
empty one becomes an LFO; a checked one modulates it already, and choosing it stops it), then those of the other
tracks (a submenu each). **Assign to macro** puts it on one of the track's macro knobs; **Clear macro assignments** and
**Clear modulation sources** show when it has them. Hold Shift and press an effect's button to modulate its on/off (it is off
while the modulation takes it below the middle). Modulated parameters show a dot where they are now.

<img src="push/modulators.png" width="720"/>

### Device pages

Pressing a plugin in the Track chain opens its **device page**. Upper row button 1 is Back (to the chain; Device does the same). The
second upper-row button is **Presets** for plugins, bundled instruments and built-in effects, including plugins with a custom page. Turn an encoder or the Push 3 jog wheel to browse,
then press **Select** or the jog wheel to load the highlighted preset. The list shows the presets exposed by the plugin.
On the generic page, the remaining upper buttons and the lower row select parameter groups or pages of 8 parameters. The encoders edit
the selected group (Page left / right: more groups,
Shift + touch an encoder: assign a macro knob). Plugins can have their own page instead, which can use the
display, the encoders, the buttons and, if they ask, the pads and the jog wheel (see
[Plugin pages on the Push](guides/push-plugin-pages.md)); until the plugin answers, its generic page is shown. The page
closes if the plugin is removed or replaced.

The bundled instruments have dedicated pages: their controls are split into pages of eight encoders, chosen with the
upper-row buttons after Presets (or Page left / right). Each page groups its controls and draws a graph of them.

**Ladder Synth** (based on Idle Foundry's CA-72) has the controls of its front panel on five pages: Oscillators
(range, waveform and frequency of the three oscillators), Mixer (each oscillator's and the noise's volume and switch),
Filter (cutoff, emphasis, contour amount, poles, mode and the filter contour), Loudness (the loudness contour, filter
modulation, keyboard control, white or pink noise) and Controllers (tune, glide, decay, modulation mix,
oscillator modulation, osc 3 control, key priority and retrigger), and a sixth, Voices: mono, poly or unison, the
number of voices, entropy, unison detune, stereo width, volume, drive and quality. The mod wheel (CC 1) sets the
modulation amount.

<img src="push/ladder-synth.png" width="720"/>
<img src="push/ladder-synth-voices.png" width="720"/>

With the Airwindows effects enabled, select **Tape** in the chain for Slam, Bump, and an input meter.
**StoneFire Comp** groups Fire and Stone controls by color. Press **Page Right** for Range and Ratio.
The curves illustrate the control settings.

<img src="push/airwindows-tape.png" width="720"/>
<img src="push/airwindows-stonefire.png" width="720"/>
<img src="push/airwindows-stonefire-split.png" width="720"/>

The collection also includes Baxandall, Capacitor2, Channel9, DeBess, Galactic, Pressure5, Srsly2, and Verbity.
Each has a control diagram and an input meter. [See the eight displays](push/airwindows-collection.png).

**Macro Oscillator** has two pages: Oscillator (model, harmonics, timbre, morph and the amp contour) and Modulation
(the envelope's amount on frequency, timbre and morph, octave, fine tune and the OUT / AUX mix).
**Macro Drums** has a page a pad (16): its model, harmonics, timbre, morph, decay, colour, tune and level. The upper row
shows six of them; **Page left / right** go to the previous and next pad.
**SoundFont Player** shows the current patch. **Open SF2** opens the bank panel on the host. **Presets** selects a patch:
the bundled piano, bass and guitar, then the opened bank's.

<img src="push/macro-oscillator.png" width="720"/>
<img src="push/macro-drums.png" width="720"/>
<img src="push/soundfont-player.png" width="720"/>

**FM Six** shows its six operators and their routing for the selected algorithm. Press **Presets** to select a
factory patch (Shepherd's, then the 96 DX7 voices). The pages: Voice (algorithm, feedback, brightness, contour,
transpose, oscillator sync, level), Levels (the six operators' levels), LFO, Pitch Env, then three for each operator:
Op N (mode, coarse, fine, detune, level, velocity, amp mod, rate scaling), Op N Env (4 rates and 4 levels) and Op N
Kbd (keyboard scaling). The upper row shows six pages at a time; **Page left / right** go through them all.

<img src="push/fm-six.png" width="720"/>
<img src="push/fm-six-operators.png" width="720"/>

For a MIDI device with a definition file, the encoders are its controls and Page left / right go through its pages,
then on to the next section's: the line under the knobs names the section and the page.

<img src="push/midi-device-page.png" width="720"/>

## Mixer

Tap **Mix** to stay in Mix view, or hold it to see the mix temporarily. Turn the encoders to set track volume,
or hold Shift while turning to set pan. The upper row mutes tracks (hold Solo to solo them), and the display
shows stereo track and master levels. Shift + tap an encoder to centre pan, or Delete + tap to reset volume to 0 dB.
Shift + Mix opens the mixer in the window.

<img src="push/mixer.png" width="720"/>

## Clip view

Press **Clip** to open the selected track and scene's clip. Hold a pad wherever the pads show clips, or use
**Shift + pad** in Session view, to edit that clip. Encoder 1 chooses the clip. **Copy** and **Paste** are on the
upper row. You can open an empty clip and paste into it.

<img src="push/empty-clip.png" width="720"/>

**Undo** reverts the last change (Shift + Undo: redo). **Double** doubles the clip when supported by the clip.
**Delete** deletes the selected notes, or clears the clip when no notes are selected. **Record** toggles recording.
For MIDI clips, **Freeze** renders the clip to audio or unfreezes it.

### MIDI Notes

<img src="push/midi-clip.png" width="720"/>

The pads show eight pitches by eight grid steps. Tap a pad to add or remove a note. Hold a pad with a note to
edit it, or use **Shift + pad** to add it to or remove it from the selection. Selected notes are white.
The display shows the clip and a frame around the part covered by the pads.

| On the Push | Does |
|---|---|
| Notes / Steps (upper row), or Layout | Switches between the piano roll and the step sequencer. Use Back first if a note is selected |
| Quantize (hardware button) or the Quantization encoder | Cycles the clip's quantization settings |
| Grid, Scroll H, Scroll V | Sets the piano-roll grid and moves the pad rectangle by time or pitch |
| Up / Down, Left / Right | Scrolls the pad window by pitch or time |
| Page left / right | Selects and previews the previous or next note. The pads follow it |
| Select all (upper row) | Selects the clip's notes for group editing |
| Trim start (upper row, with notes selected) | Moves the starts of the selected notes while keeping their ends fixed |
| Page 2 > / < Page 1 (upper row) | Shows the clip's other actions: Play from, Generate and, in the step sequencer, Clear row and Row length |
| Shift + the upper-row Play button | Lets you pick a playback position by pressing a pad. Use the encoder to scroll through the clip |
| Back | Leaves the current panel or clears the note selection |

With notes selected, the encoders change pitch, start, duration, microtiming, chance, and velocity. Moving notes
past the end of the clip extends it to a whole bar.

<img src="push/midi-edit.png" width="720"/>

**Automate** switches the pads between notes and curves. With a note selected, the **Expression** encoder chooses
pressure, slide, or glide. **Shift + Automate** opens the expression menu, including actions to clear the current
curve or all expression on the primary note. With no note selected, **Shift + Automate** opens the automation-lane
menu to show, add, hide, or delete a lane. A pad tap sets the column's point and a long press removes it.

### MIDI Steps

<img src="push/midi-steps.png" width="720"/>

**Step size** sets the clip's stored step size. Each column and new note use that size. **Scroll H** moves by steps
and **Scroll V** moves through the configured rows. With polymeter on, the display and the pads show one cycle (up to
the longest row); each row's steps stop at its length and the display shows row boundaries and playheads.

<img src="push/step-page.png" width="720"/>

**Page 2 >** shows the step settings on the encoders: rows, base note, row names (note names, numbers or drums, each with or without the instrument's names: Macro Drums names its pads by their models), polymeter, max length (caps the cycle
in beats), the row (also chosen by pressing a pad) and its length in steps. **Row: clip length** makes the row use the
clip's length again and **Clear row** removes its notes.

### Generate

**Generate** opens the generator and keeps the clip notes visible below the encoders. Choose an algorithm and
length. The other encoders set the algorithm's parameters:

- **Rnd** and **Rnd+**: random notes, by **Density** (Rnd+ also has a maximum note duration).
- **Melody**, **Arpeggio**, **Chords** and **Bassline**: notes in a key, over a chord progression with one chord per
  bar. **Root** sets the key and the octave, **Scale** the scale (as the pads' scales) and **Chords** the progression,
  written as degrees of the scale (1 5 6 4 is I V vi IV in a major key). Melody moves mostly by steps and lands on the
  chords' notes on the beats; Arpeggio plays the chords over two octaves at a **Rate**, up, down, up and down, random
  or broken; Chords holds them, plays them in halves or as offbeat stabs; Bassline plays their roots with fifths,
  octaves and notes that lead to the next chord. **Sevenths** adds the seventh to the chords.
- In Steps mode, **Pattern** offers named drum patterns: classic four-sound grooves, and full-kit patterns of two
  bars, with accents, ghost notes and fills, that use the 16 pads of a drum kit (36 to 51, as Macro Drums), such as
  Rock with a tom fill, Samba, Songo, Afrobeat, Jungle and Electro (all 16 pads). Turn the Pattern encoder or open the
  **Patterns** list. **Euclidean** spreads each row's hits evenly over its steps, rotated, on up to 8 rows.

Press **Generate** to replace the sequence and see the result immediately. With **Auto apply** on (a setting of
the clip, off by default), any change of the algorithm or a parameter generates a new sequence right away. **Back** returns to the clip.

<img src="push/generator.png" width="720"/>

### Audio clips

With Spectral Stretch enabled, open an audio clip's **Waveform** panel and press **Spectral Stretch**. Choose a factor
and a window size with the first two encoders, then press **Render Copy**. Shepherd renders into an empty slot on the same track.

<img src="push/spectral-stretch.png" width="720"/>

<img src="push/audio-clip.png" width="720"/>

| On the Push | Does |
|---|---|
| Encoders | Selects the clip and edits length, start, gain, speed, stretch, pitch, and source BPM |
| Upper row | Play, Record, Load audio, Freesound, Follow tempo, Waveform, Copy, Paste |
| Pads | Show 64 positions across the clip. Tap to play from there or hold to set the clip start |
| Browse | Opens the audio file browser |

**Waveform** opens a closer view of the source. **Zoom** changes the visible span and **Scroll** pans it.
**Start** moves the clip through the source and **End** changes the clip length. Pads map to the visible range.
Tap an in-clip position to play from it or hold a position to set the start. **Fit** restores the whole waveform.
The panel shows the file name or attribution, source duration, and clip duration.

<img src="push/audio-waveform.png" width="720"/>

Push shows the input meter while recording is armed or active, with live take or overdub peaks while it records.
Audio loading, stretching, and Freesound downloads also show their status.

<img src="push/audio-recording.png" width="720"/>

**Audio files.** The browser starts at the places: the session's audio, the recordings, Music, Downloads, Desktop,
Documents (on iPad: Documents). The upper row lists the folders and audio files, 7 at a time (encoder 1 scrolls). A
folder opens; a file is selected and previewed. Lower row: Up, Preview, Stop, Cancel, Load.

<img src="push/browse.png" width="720"/>

**Freesound.** Import from Freesound asks for a search first. The results are the upper row (encoder 1 scrolls;
pressing one previews it); encoders 2 to 4 are the sort, the license and the longest length; Page left / right shows
the next page of results. Lower row: Search, Preview, Stop, Random, Cancel, Load (downloads the sound into the clip).

<img src="push/freesound.png" width="720"/>

## Settings

**Setup** opens Settings with tabs in the upper row (Page left / right moves between them). The settings are on the
encoders and the actions on the lower row. Press **Setup** again to return to the previous view. Shift + Setup opens setup in the window.

| Tab | Encoders | Lower row |
|---|---|---|
| General | Tempo, meter, fixed length and fixed velocity | |
| Metronome | On or off and volume. Hold the Metronome button to open this tab | |
| Sessions | The session (the open one is marked), when it was saved | New, Save, Save as, Load, Delete |
| Recording | | Arm or disarm, Multitrack, Default folder |
| Devices | The MIDI device, its type, port, channel, MIDI or MPE, short name, controls or CC mode | + Output, + Input, Rename, Delete |
| Audio | Device type, output, input, sample rate, buffer size | |
| Push | Pad expression, velocity curve, pressure curve | |
| About | | Allow other devices to connect |

Changes to devices and to the audio setup are applied a moment after the last turn, so turning through a list does
not restart them at each step.

<img src="push/setup-general.png" width="720"/>

<img src="push/settings-metronome.png" width="720"/>

<img src="push/setup-sessions.png" width="720"/>

<img src="push/setup-audio.png" width="720"/>

<img src="push/setup-push.png" width="720"/>

## Push 3 extras

Shepherd tells a Push 3 by its MIDI port's name. Its extra controls are shortcuts:

| On a Push 3 | Does | On a Push 2 |
|---|---|---|
| Jog wheel, turned | Moves through a list: a menu's items (an orange frame), the scenes (on the scene page, or the selected scene in the session view), a track's devices, the setup's sessions and devices, the Freesound results, the audio files, the characters when typing, the notes of a MIDI clip | Encoder 1, Page left / right, Left / Right |
| Jog wheel, pressed | Chooses: the menu item, plays the scene, loads the session (asks first), previews a sound (Shift: loads it), adds the character, selects a note or none | The upper or lower row buttons |
| Jog wheel, tilted | Left / Right, or Back when tilted left in a panel | Left / Right or upper row button 1 |
| Session display button | The session view (as Session); in the session view, the grid of clips or the clips playing | Session; Layout |
| Document | Opens Settings > Sessions. Press again there to return to the previous view | Setup, then the Sessions tab |
| Save | Saves the session (a name first if it has none; Shift + Save: Save as) | Setup > Sessions > Save |
| Tempo knob, pressed | Tap tempo | Tap tempo |
| Add, Browse, New | As a Push 2's Add Device, Browse and New | |
