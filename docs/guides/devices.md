# Devices and audio setup

## The audio device

```python
audio = app.state.get_audio_devices()
audio['current']   # {'type': 'CoreAudio', 'outputDevice': ..., 'inputDevice': ..., 'sampleRate': 48000.0,
                   #  'bufferSize': 128, 'outputChannels': [0, 1], 'inputChannels': [0, 1]}
audio['types']     # [{'name': 'CoreAudio', 'outputs': [...], 'inputs': [...]}, ...]
audio['sampleRates'], audio['bufferSizes']   # Of the current device

app.state.set_audio_device(output_device='Scarlett 6i6 USB', input_device='Scarlett 6i6 USB',
                           sample_rate=48000, buffer_size=128,
                           output_channels=[0, 1], input_channels=[0, 1])
```

`set_audio_device` changes only what it is given, returns when the device has restarted, and the setup is kept for
the next launches. Channels are numbered from 0. `input_device=''` uses no input.

## MIDI ports

```python
ports = app.state.get_midi_ports()
ports['outputs']   # [{'name': 'Minilogue', 'identifier': ..., 'used': True}, ...]
ports['inputs']
```

`used` says whether a hardware device uses the port.

## Hardware devices

Hardware devices are the MIDI devices Shepherd plays and listens to, with a name, a short name and their settings.
Output devices (`type` 1) get the MIDI of the tracks that use them; input devices (`type` 0) play the tracks. The list
is saved in `hardwareDevices.json` in the data folder, and is set as a whole:

```python
app.state.set_hardware_devices([
    {'type': 'output', 'name': 'Minilogue', 'shortName': 'MLG',
     'midiOutputDeviceName': 'minilogue SOUND', 'midiChannel': 1},
    {'type': 'output', 'name': 'TR-8S', 'shortName': 'TR8',
     'midiOutputDeviceName': 'TR-8S', 'midiChannel': 10},
    {'type': 'input', 'name': 'Keys', 'shortName': 'Keys',
     'midiInputDeviceName': 'iCON iKEY', 'allowedMidiInputChannel': 0,   # 0: any channel
     'allowNoteMessages': True, 'allowControllerMessages': True,
     'allowPitchBendMessages': True, 'allowChannelPressureMessages': True},
], renamed={'Old': 'MLG'})   # Tracks that used the short name "Old" now use "MLG"
```

`app.state.hardware_devices` lists them as `HardwareDevice` objects. Tracks choose an output device by its short name
(`track.set_output_hardware_device('MLG')`).

```python
synth = app.state.get_output_hardware_device_by_name('Minilogue')
synth.set_mpe(True)          # It gets the notes with their expression as MPE
synth.load_preset(0, 12)     # Bank 0, preset 12
synth.all_notes_off()

import mido
synth.send_midi(mido.Message('control_change', control=43, value=64))  # Now, outside the clips
```

## Device definitions

A device definition names the controls (control changes) of an output device, so that the knobs and the Push 2 show
them:

```python
app.state.save_device_definition({
    'default_layout': 'lmelodic',
    'midi_cc': [
        {'section': 'Filter', 'controls': [['Cutoff', 43], ['Reso', 44], ['EG Int', 45]]},
        {'section': 'Amp EG', 'controls': [['Attack', 16], ['Decay', 17], ['Sustain', 18], ['Release', 19]]},
    ],
}, name='Minilogue')
app.state.set_device_definition('Minilogue', 'Minilogue')   # '' automatic (the one named as its short name), '-' generic CCs
app.state.get_device_definition_names()
app.state.get_device_definition_assignments()                # {'Minilogue': 'Minilogue'}
```

Definitions are saved in `device_definitions/<name>.json` in the data folder.
