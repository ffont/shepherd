# Tracks, instruments and effects

Each track has its clips (one per scene), and its audio settings in `track.audio` (a `TrackAudio`): what it plays,
its gain, pan, mute and solo, the 8 knobs at the top, and its effects.

## What a track plays

```python
track.set_instrument('Macro Oscillator')   # A bundled instrument (the source becomes 'plugin')
```

| Source | What the track plays |
| --- | --- |
| `'none'` | Nothing (new sessions start so). |
| `'device'` | Its MIDI goes to an output hardware device: `track.set_output_hardware_device('Minilogue')` (its short name). |
| `'plugin'` | A bundled instrument or an instrument plugin: `track.set_instrument(...)`. |
| `'audio'` | Audio clips: clips that play audio files and record the audio input (see [audio clips](clips.md#audio-clips)). |

`track.audio.source` is the current one.

### Instrument plugins

```python
plugin = app.state.find_plugin('Diva')   # A dict: name, manufacturer, format, identifier, is_instrument
track.set_instrument(plugin)             # Or its identifier, or its name; returns when it has loaded
track.set_instrument_mpe(True)           # It gets the notes as MPE (with their expression)
```

Plugins are Audio Units on macOS and iPad, VST3 on Windows, and VST3 and LV2 on Linux. `state.get_plugins()` lists
the installed ones. A plugin's state is saved with the session.

With `SHEPHERD_CA72` enabled, **Ladder Synth** appears in **Source → Plugin** in the app and on Push. It is based on
Idle Foundry's open-source CA-72 circuit model (not an Idle Foundry product) and has the controls of its front panel: three
oscillators (range, waveform, frequency), the mixer with their switches and white or pink noise, the ladder filter
(cutoff, emphasis, contour amount, poles, low, band or high pass, filter modulation, keyboard control), the filter and
loudness contours, tune, glide, decay, modulation mix, oscillator modulation, osc 3 control, key priority and
retrigger. The mod wheel (CC 1) sets the modulation amount. Its voice controls play it **Mono**, **Poly** or **Unison**
with up to eight voices, each a little off its tuning with **Entropy**, the unison voices spread by **Detune**, all of
them across the stereo field by **Width**; **Drive** pushes the filter's input and **Quality** chooses the circuit
model's accuracy (Lo, Hi, Ultra: each costs more CPU per voice). Python can select it with
`track.set_instrument('Ladder Synth')` (`'Circuit Mono'`, its old name, works too).

With the corresponding build flags enabled, **Source → Plugin** also offers:

- **Macro Oscillator**, an eight-voice Plaits instrument with all 24 oscillator models of Plaits 1.2 and a triggered
  envelope: harmonics, timbre, morph, the envelope's amount on frequency, timbre and morph (the module's
  attenuverters), octave and fine tune, the low-pass gate's decay and colour, and the mix of its OUT and AUX signals.
- **FM Six**, a 12-voice instrument based on the Plaits six-operator FM core, a DX7 emulation. Its controls are a
  whole DX7 voice: the algorithm (32), feedback, transpose and oscillator sync, the LFO and its pitch and amp
  modulation, the pitch envelope, and for each of the six operators its frequency (ratio or fixed, coarse, fine,
  detune), level, velocity and amp modulation sensitivity, rate scaling, envelope (4 rates and 4 levels) and keyboard
  scaling. Brightness and contour (Plaits' macros: 50% plays the voice as written) change the whole voice. Its
  presets are ten Shepherd voices and the 96 DX7 voices that come with Plaits (E.PIANO 1, SOLID BASS, *Hammond 1...).
- **Macro Drums**, a kit of 16 pads on MIDI notes 36 to 51 (the Push's 4×4 drum pads). Each pad is a voice of the
  same engine as Macro Oscillator, with its own model (any of the 24, among them kick, snare, hi-hat, modal and
  string), harmonics, timbre, morph, decay, colour, tune and level. Four kits: Standard, Electro, Metal & Wood and
  Found Sounds.
- **SoundFont Player**. Its first presets are three sampled instruments that come with Shepherd, from the
  [FreePats](https://freepats.zenvoid.org) project (CC0): Upright Piano (a Kawai upright), Finger Bass (a Yamaha
  electric bass, E1 to about E3) and Classical Guitar. Open its plugin editor to import an SF2 file: its presets follow
  those. Shepherd saves the imported bank's local path and the selected patch with the session. A session moved to
  another device needs the bank imported there too.

In the desktop track panel, select **Show plugin UI** to open the instrument editor. Ladder Synth, FM Six,
Macro Oscillator, and Macro Drums (a tab a pad) have dedicated Shepherd panels with all their controls (FM Six: a Voice
tab, and a tab for each operator). SoundFont Player opens its bank chooser.

The bundled instruments and the built-in effects have presets. Choose one from the **Preset** menu in the instrument
or effect card of the track panel (plugins with several programs have it too), with **Presets** on the Push device
page, or with `set_plugin_program(index)`. The preset chosen stays shown, with a `*` once a control is changed (saved with the
session; `preset_modified` in pyshepherd).

**Save as new preset...** in the same menu saves your own preset, in `presets` in Shepherd's data folder, so every
session can use it; the menu also renames, deletes and overwrites them (`save_preset(name)`, `load_preset(name)`,
`list_presets()`...). A built-in effect's preset holds its values, a plugin's its state. A session opened where its
user preset is missing shows no preset, with its sound unchanged (the session keeps the values).

[Ladder Synth editor](../app/ladder-synth-editor.png) · [FM Six editor](../app/fm-six-editor.png) ·
[Macro Oscillator editor](../app/macro-oscillator-editor.png) · [Macro Drums editor](../app/macro-drums-editor.png)

## Mixer

```python
track.set_gain(-6.0)   # dB
track.set_pan(-0.5)    # -1 (left) to 1 (right)
track.set_mute(True)
track.set_solo(True)   # Only the soloed tracks are heard
session.set_master_gain(-3.0)
```

`track.audio.gain`, `pan`, `mute` and `solo` follow them.

## Parameters

Parameters are named by a *controller* text and set with a value from 0 to 1 (the whole range of the parameter):

| Controller | Parameter |
| --- | --- |
| `'param:<index>'` | A parameter of the instrument plugin, by its index. |
| `'fx:<effect uuid>:<index or id>'` | A parameter of an effect (see below). |
| `'fx:<effect uuid>:on'` | An effect's on/off (below 0.5: off). |
| `'mod:<slot>:<parameter id>'` | A parameter of a modulator (see below); a target's depth: `'mod:<slot>:target:<n>'`. |
| `'cc:<number>'` | A control change sent to the track's output device. |

```python
track.set_parameter('param:1', 0.3)
track.set_parameter('param:12', 0.75)
```

While a clip of the track records with automation recording on, the changes are recorded into its lanes.

### The 8 knobs

The knobs at the top of the interface control 8 parameters of the selected track:

```python
track.set_master_knob(0, 'param:1')
track.set_master_knob_name(0, 'Bright')
track.reset_master_knobs()                         # The first 8 parameters again
track.reset_master_knobs(['param:4', 'param:5'])
track.audio.get_master_knobs()                     # ['param:4', 'param:5', '', ...]
```

In the app, a long press (or right click) on one of these knobs has *Assign parameter* (the track's parameters, by
the instrument or device and each effect), *Rename*, *Clear assignment* and *Reset all knobs*. A long press on a
parameter's knob in the track panel has *Assign to macro* too (see below).

## Modulators

Each track has 4 modulator slots (1 to 4), each empty or a modulator that moves the track's parameters while it plays:

- **LFO**: a shape (sine, triangle, saw up and down, square, random) at a rate that follows the tempo or in Hz, free
  (on the beat) or restarted by each note (or one cycle from each note), with a fade in and a polarity.
- **Envelope**: attack, decay, sustain and release, started by the track's notes.
- **Steps**: a sequence of 1 to 16 values (0 to 100 %), a step at each rate (on the beat, or from each note), played
  forward, backward, ping-pong or in random order, each with a chance (a step that doesn't play keeps the value before
  it), with a glide from the value before.
- **Random**: a random value at each step of the rate (tempo or Hz), smoothed into the next; with Loop (1 to 8 bars)
  the same values repeat (Seed picks another sequence).
- **Notes**: the velocity or the pitch (between Low and High) of the last note, or how many notes are held (8 is all),
  smoothed, held after the notes end or back to 0.
- **Audio follower**: follows the audio of this track (the default) or another chosen in its Track list, after its effects. Its algorithm is Envelope (for
  now): the level, from -48 dB (0) to 0 dB (1), with attack, release and gain.

Each moves up to 8 parameters, by a depth from -1 to 1 of the parameter's range, around the parameter's own value. Their
parameters are set in their own units:

```python
track.set_modulator_type(1, 'lfo')
cutoff = 'fx:{}:cutoff'.format(track.audio.effects[0].uuid)
track.set_modulation(1, cutoff, 0.4)               # Adds a target (or changes its depth)
track.set_modulator_parameter(1, 'rate', 7)        # 1/8 (see set_modulator_parameter)
track.set_modulator_parameter(1, 'shape', 1)       # Triangle
track.set_modulator_type(2, 'steps')
track.set_modulator_parameter(2, 'steps', 4)
track.set_modulator_parameter(2, 'step3', 0)
track.set_modulation(2, 'param:3', -0.25)
track.set_modulation(2, 'fx:{}:on'.format(track.audio.effects[1].uuid), -1)  # Off on the high steps
track.audio.get_modulations(1)                     # {'fx:...:cutoff': 0.4}
track.remove_modulation(2, 'param:3')
track.set_modulator_type(2, 'none')                # Clears the slot
```

A modulator can also move the parameters of other tracks: their targets are `track:<uuid>/<controller>` (the
controller as that track names it). The modulators of several tracks that move a parameter add up. If that track is
removed, the target stays (shown as missing) and does nothing.

```python
bass, lead = session.tracks[0], session.tracks[1]
bass.set_modulator_type(1, 'audio')                # Follows the bass
bass.set_modulation(1, 'fx:{}:cutoff'.format(lead.audio.effects[0].uuid), -0.5, track=lead)  # Ducks the lead's filter
bass.audio.get_modulations(1)                      # {'track:<lead uuid>/fx:...:cutoff': -0.5}
```

The modulation is not saved in the parameters: a parameter keeps its own value (set as usual, by its knob, automation
or the plugin's own interface), and the modulators move it from there. An effect's on/off (`fx:<uuid>:on`) is on while
its own state (on: 1, off: 0) plus the modulation is 0.5 or more. A `cc:` target sends the modulated control changes to
the track's device. The modulators' parameters can be assigned to the 8 knobs and automated (`mod:<slot>:<parameter>`,
e.g. `mod:1:rate`; a target's depth is `mod:<slot>:target:<n>`).

In the app, the track panel has the 4 slots on its left, each drawn as its modulator's shape: a tap on an empty one
chooses its type, on another opens its card (its type, shape and value, its parameters and its targets; the steps are
drawn on the shape), and a long press changes its type or clears it. A long press (or right click) on a parameter's
knob, or on an effect's On button, has two submenus: *Assign to macro* (the track's 8 knobs at the top) and *Modulate
with* (the track's 4 modulators, *Mod 1 (LFO)*..., then *Other tracks*, a submenu each with their 4). An empty
modulator chosen there becomes an LFO; a ticked one modulates the parameter already, and choosing it stops it. *Clear
macro assignments* and *Clear modulation sources* show when the parameter has them. Modulated knobs show the range
they move in, and a dot where they are now. On the Push: hold Shift and touch a knob (in the Device view), or hold
Shift and press an effect's button (its on/off), for the same menu; the **Mod** button, first in the chain, has the 4
slots on the lower row, and the slot's parameters, steps and targets' depths on the encoders (Page left and right).

## Effects

Each track has a chain of effects, built in or plugins:

```python
delay = track.add_effect('delay')                    # Returns the new AudioEffect
comp = track.add_effect('plugin', app.state.find_plugin('Compressor', instruments=False))
delay.set_parameter('mix', 0.4)                      # A built-in effect's parameter by its id (0..1)
comp.set_parameter(3, 0.5)                           # A plugin's parameter by its index
delay.move(1)                                        # One place later in the chain
delay.set_bypassed(True)
delay.remove()
```

`track.audio.effects` lists them in order. The built-in effects and their parameter ids:

| Effect | Parameters |
| --- | --- |
| `filter` | `mode` (low-pass, high-pass, band-pass), `cutoff`, `resonance` |
| `eq` | `lowFreq`, `lowGain`, `lowQ`, `mid1Freq`, `mid1Gain`, `mid1Q`, `mid2Freq`, `mid2Gain`, `mid2Q`, `highFreq`, `highGain`, `highQ` |
| `delay` | `time`, `feedback`, `mix`, `sync` (Off, Tempo: `rate` instead of `time`), `rate` (1/32 to 1 bar, with triplets and dotted) |
| `reverb` | `size`, `damping`, `width`, `mix` |
| `drive` | `drive`, `tone`, `mix` |
| `compressor` | `threshold`, `ratio`, `attack`, `release`, `makeup` |
| `tape` | `slam`, `bump` (0–100%) |
| `stonefirecomp` | `fireThreshold`, `fireAttack`, `fireRelease`, `fireGain`, `stoneThreshold`, `stoneAttack`, `stoneRelease`, `stoneGain`, `range`, `ratio` (0–100%) |
| `baxandall` | `treble`, `bass`, `output` (−15 to +15 dB) |
| `capacitor2` | `lowpass`, `highpass`, `nonlinear`, `mix` |
| `channel9` | `console` (five models), `drive`, `output` |
| `debess` | `intensity`, `sharpness`, `depth`, `filter`, `sense` (monitor mode) |
| `galactic` | `replace`, `brightness`, `detune`, `bigness`, `mix` |
| `pressure5` | `pressure`, `speed`, `mewiness`, `pawClaw`, `output`, `mix` |
| `srsly2` | `center`, `space`, `level`, `q`, `mix` |
| `verbity` | `bigness`, `longness`, `darkness`, `wetness` |

### MIDI effects

MIDI effects change the track's notes (its clips' and what is played into it) before its instrument or its MIDI
device. They are added, moved, bypassed and changed as the other effects, and go before the audio effects. What is
recorded into clips is what was played, not what the effects made of it. In the desktop track panel, **+ Note
effect** (left of the source) and **+ Audio effect** (after the effects) add one from a menu; a tap on a card's
title collapses it to a narrow bar (and expands it again). With an audio source, the MIDI effects do nothing and
their controls are disabled.

```python
arp = track.add_effect('arpeggiator')
arp.set_parameter('rate', 3 / 6)                     # Choices: 0..1 over them (1/16 of 1/4, 1/8, 1/8T, 1/16...)
track.add_effect('harmonizer')                       # Thirds of C major, by default
```

| Effect | Parameters |
| --- | --- |
| `arpeggiator` | `rate` (1/4, 1/8, 1/8T, 1/16, 1/16T, 1/32, 1/8.), `mode` (up, down, up & down, played, random, chord), `octaves` (1–4), `gate`, `swing`, `latch` |
| `harmonizer` | `mode` (intervals or scale), `harmony` (3rd, 3rd + 5th, 3rd + 5th + 7th, 5th, 6th, octave, 3rd below), `key`, `scale`, `interval1`, `interval2`, `interval3` (−24 to +24 semitones) |
| `chord` | `chord` (major, minor, sus2, sus4, dim, aug, 7, maj7, min7, power, octaves), `inversion`, `spread` (close or open), `velocity` (of the added notes) |
| `scale` | `key`, `scale`, `direction` (nearest, up, down) |
| `echo` | `time` (as the arpeggiator's rate), `repeats` (1–8), `feedback` (velocity of each repeat), `pitch` (semitones per repeat), `length` |
| `velocity` | `curve`, `minimum`, `maximum` (1–127), `random` |
| `randomizer` | `chance` (of playing each note), `pitchChance`, `range` (semitones), `velocity` (random amount) |

The arpeggiator and the note echo follow the tempo (the playhead's position while the transport plays). In the clip
editor, **FX notes** shows the notes the track plays while the clip plays (after its MIDI effects), outlined over the
clip's notes where they played, fading out after a few seconds. A Velocity effect with its minimum and maximum at 127
plays every note at 127 (what the old track option "fixed velocity" did; sessions that had it get one).

All ten Airwindows effects are available when Shepherd is built with `SHEPHERD_AIRWINDOWS`.
The eight additions come from the [Airwindows Starter Kit 2022](https://www.airwindows.com/airwindows-starter-kit-2022/).
They cover independent track effects for EQ, filtering, console color, dynamics, stereo and reverb.

**Tape** adds Airwindows tape saturation. Slam controls how hard the signal hits the tape, and Bump controls the low-end head bump.

**StoneFire Comp** uses Airwindows' adaptive split to compress Fire and Stone separately. Lower either threshold to hear the compression in that band. Range adjusts the split, and Ratio controls the amount of compression applied to both bands.

A built-in effect's values are properties of the `AudioEffect`, named by their ids, in the parameter's units
(after `delay.set_parameter('mix', 0.4)`, `delay.mix` is `40.0`, in %).

## Other track settings

```python
track.set_name('Bass')
track.set_input_monitoring(True)       # The inputs play the track's instrument
track.set_keyboard_layout('4x4')       # The on-screen keyboard: 'keys', '4x4', 'grid'
track.set_audio_input('1-2')           # Audio tracks: the input they record ('' for the device's, 'none', '1', '1-2',
                                       # or another track: session.tracks[0], after its effects)
track.set_audio_record_mode('overdub') # Or 'replace'
```
