# Tracks, instruments and effects

Each track has its clips (one per scene), and its audio settings in `track.audio` (a `TrackAudio`): what it plays,
its gain, pan, mute and solo, the 8 knobs at the top, and its effects.

## What a track plays

```python
track.set_source('synth')   # The built-in test synth
```

| Source | What the track plays |
| --- | --- |
| `'none'` | Nothing (new sessions start so). |
| `'device'` | Its MIDI goes to an output hardware device: `track.set_output_hardware_device('Minilogue')` (its short name). |
| `'plugin'` | An instrument plugin: `track.set_instrument(...)`. |
| `'synth'` | The built-in test synth. |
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

With `SHEPHERD_CA72` enabled, **Circuit Mono** appears in **Source → Plugin** in the app and on Push.
It uses one monophonic CA-72 circuit voice and exposes cutoff, resonance, filter contour, amp attack, decay
and sustain, oscillator 2 mix, and oscillator 1 waveform. Python can select it with
`track.set_instrument('Circuit Mono')`.

With the corresponding build flags enabled, **Source → Plugin** also offers:

- **Macro Oscillator**, an eight-voice Plaits instrument with sixteen oscillator models and a triggered envelope.
- **FM Six**, a 12-voice instrument based on the Plaits six-operator FM core. It offers 32 algorithms and
  six original presets. Adjust brightness, contour, feedback and level from its device page.
- **Daisy Drums**, with kick on MIDI notes 35 and 36, snare on 38 and 40, and hi-hat on 42, 44 and 46.
- **SoundFont Player**. Open its plugin editor to import an SF2 file, then choose a patch with **Presets** on Push.
  Shepherd saves the imported bank's local path and the selected patch with the session. A session moved to another device
  needs the bank imported there too.

In the desktop track panel, select **Show plugin UI** to open the instrument editor. Circuit Mono, FM Six,
Macro Oscillator, and Daisy Drums have dedicated Shepherd panels. SoundFont Player opens its bank chooser.

[Circuit Mono editor](../app/circuit-mono-editor.png) · [FM Six editor](../app/fm-six-editor.png) ·
[Macro Oscillator editor](../app/macro-oscillator-editor.png) · [Daisy Drums editor](../app/daisy-drums-editor.png)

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
| `'synth:<id>'` | A parameter of the test synth: `attack`, `decay`, `sustain`, `release`, `waveform`, `cutoff`, `resonance`, `mpe`. |
| `'fx:<effect uuid>:<index or id>'` | A parameter of an effect (see below). |
| `'cc:<number>'` | A control change sent to the track's output device. |

```python
track.set_parameter('synth:cutoff', 0.3)
track.set_parameter('param:12', 0.75)
```

While a clip of the track records with automation recording on, the changes are recorded into its lanes. The test
synth's values are in `track.audio` as `synth_<id>` (e.g. `track.audio.synth_cutoff`, in Hz).

### The 8 knobs

The knobs at the top of the interface control 8 parameters of the selected track:

```python
track.set_master_knob(0, 'synth:cutoff')
track.set_master_knob_name(0, 'Bright')
track.reset_master_knobs()                         # The first 8 parameters again
track.reset_master_knobs(['synth:attack', 'synth:release'])
track.audio.get_master_knobs()                     # ['synth:attack', 'synth:release', '', ...]
```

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
| `delay` | `time`, `feedback`, `mix` |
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

All ten Airwindows effects are available when Shepherd is built with `SHEPHERD_AIRWINDOWS`.
The eight additions come from the [Airwindows Starter Kit 2022](https://www.airwindows.com/airwindows-starter-kit-2022/).
They cover independent track effects for EQ, filtering, console color, dynamics, stereo and reverb.

**Tape** adds Airwindows tape saturation. Slam controls how hard the signal hits the tape, and Bump controls the low-end head bump.

**StoneFire Comp** uses Airwindows' adaptive split to compress Fire and Stone separately. Lower either threshold to hear the compression in that band. Range adjusts the split, and Ratio controls the amount of compression applied to both bands.

A built-in effect's values are properties of the `AudioEffect`, named by their ids, in the parameter's units
(after `delay.set_parameter('mix', 0.4)`, `delay.mix` is `40.0`, in %). The same goes for the test synth's
`synth_<id>` values.

## Other track settings

```python
track.set_name('Bass')
track.set_input_monitoring(True)       # The inputs play the track's instrument
track.set_keyboard_layout('4x4')       # The on-screen keyboard: 'keys', '4x4', 'grid'
track.set_fixed_velocity(True)         # All its notes at velocity 127
track.set_audio_input('1-2')           # Audio tracks: the input they record ('' for the device's, 'none', '1', '1-2',
                                       # or another track: session.tracks[0], after its effects)
track.set_audio_record_mode('overdub') # Or 'replace'
```
