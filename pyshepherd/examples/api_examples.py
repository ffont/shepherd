"""
Examples of the Shepherd API: devices, a session with tracks, instruments and effects, and clips.

Every method waits for Shepherd's reply to its action before it returns: when it returns, the change is already in
the local state, and methods that create something return it (the new effect, note, session...). A failed action
raises ShepherdActionError. Waiting needs pyshepherd's WebSocket thread to be free, so scripts do their work in
main(), which app.run() calls once the state is synced; app.run() returns when main() does.

Run from the repository's root folder, with Shepherd running:

    python -m pyshepherd.examples.api_examples devices
    python -m pyshepherd.examples.api_examples session
    python -m pyshepherd.examples.api_examples clips
    python -m pyshepherd.examples.api_examples all
"""

import sys
import time

from pyshepherd.pyshepherd import ShepherdBackendControllerApp, ShepherdActionError


# --------------------------------------------------------------------------------------------------------------------
# 1. Devices: choose the audio interface, list MIDI ports, define the hardware devices and their controls

def setup_devices(app):
    state = app.state

    # Audio devices: the AUDIO_DEVICE node of the state (read-only)
    audio = state.get_audio_devices()
    print('Current audio setup:', audio['current'])
    for device_type in audio['types']:
        print(' {}: outputs {}, inputs {}'.format(device_type['name'], device_type['outputs'], device_type['inputs']))

    # Use the first interface whose name mentions "Scarlett" (or keep the current one), at 48 kHz and 128 samples.
    # Returns when the device has restarted with the new setup.
    interface = next((name for t in audio['types'] for name in t['outputs'] if 'Scarlett' in name), None)
    if interface is not None:
        state.set_audio_device(output_device=interface,
                               input_device=interface,
                               sample_rate=48000,
                               buffer_size=128,
                               output_channels=[0, 1],
                               input_channels=[0, 1])
        print('Audio device:', state.get_audio_devices()['current'])

    # MIDI ports: the MIDI_PORTS node of the state (read-only)
    ports = state.get_midi_ports()
    print('MIDI outputs:', [p['name'] for p in ports['outputs']])
    print('MIDI inputs:', [p['name'] for p in ports['inputs']])
    synth_port = next((p['name'] for p in ports['outputs'] if 'Minilogue' in p['name']), None)
    drums_port = next((p['name'] for p in ports['outputs'] if 'TR-8S' in p['name']), None)
    push_port = next((p['name'] for p in ports['inputs'] if 'Ableton Push 2' in p['name']), None)

    # The hardware devices list (hardwareDevices.json): the whole list is sent at once
    devices = []
    if synth_port:
        devices.append({'type': 'output', 'name': 'Minilogue', 'shortName': 'MLG',
                        'midiOutputDeviceName': synth_port, 'midiChannel': 1})
    if drums_port:
        devices.append({'type': 'output', 'name': 'TR-8S', 'shortName': 'TR8',
                        'midiOutputDeviceName': drums_port, 'midiChannel': 10})
    if push_port:
        devices.append({'type': 'input', 'name': 'Push', 'shortName': 'Push',
                        'midiInputDeviceName': push_port, 'allowedMidiInputChannel': 0,
                        'allowNoteMessages': True, 'allowControllerMessages': True,
                        'allowPitchBendMessages': True, 'allowChannelPressureMessages': True})
    state.set_hardware_devices(devices)

    # A device definition: the names and CCs of the Minilogue's controls (shown on the knobs and the Push 2)
    if synth_port:
        state.save_device_definition({
            'default_layout': 'lmelodic',
            'midi_cc': [
                {'section': 'Filter', 'controls': [['Cutoff', 43], ['Reso', 44], ['EG Int', 45]]},
                {'section': 'Amp EG', 'controls': [['Attack', 16], ['Decay', 17], ['Sustain', 18], ['Release', 19]]},
            ],
        }, name='Minilogue')
        state.set_device_definition('Minilogue', 'Minilogue')

        # The Minilogue doesn't take MPE; a device that does would get notes with their expression as MPE
        state.get_output_hardware_device_by_name('Minilogue').set_mpe(False)

    print('Hardware devices:', [d.name for d in state.hardware_devices])
    print('Device definitions:', state.get_device_definition_names())


# --------------------------------------------------------------------------------------------------------------------
# 2. A new session: tracks with a hardware synth, a bundled synth with effects, a plugin, and an audio track

def create_session(app):
    # A new session with 5 tracks and 8 scenes. It returns the new Session: objects of the old one are stale now.
    session = app.session.new(num_tracks=5, num_scenes=8)

    session.set_bpm(118)
    session.set_meter(4)
    session.set_master_gain(-3.0)
    for scene, name in enumerate(['Intro', 'Verse', 'Chorus', 'Break']):
        session.scene_set_name(scene, name)

    bass, lead, pad, drums, vocals = session.tracks

    # Track 1: the hardware synth
    bass.set_name('Bass')
    bass.set_source('device')
    bass.set_output_hardware_device('Minilogue')
    bass.set_keyboard_layout('keys')

    # Track 2: Macro Oscillator (a bundled instrument), a filter, a delay and a reverb
    lead.set_name('Lead')
    lead.set_instrument('Macro Oscillator')
    lead.set_parameter('param:1', 0.45)            # Harmonics (values are normalised 0..1)
    lead.set_parameter('param:2', 0.3)             # Timbre

    lpf = lead.add_effect('filter')                 # Each returns the new AudioEffect
    delay = lead.add_effect('delay')
    reverb = lead.add_effect('reverb')
    lpf.set_parameter('cutoff', 0.6)                # The effect's own parameter ids (fx:<uuid>:<id> controllers)
    delay.set_parameter('time', 0.18)
    delay.set_parameter('mix', 0.25)
    reverb.set_parameter('size', 0.7)
    reverb.move(-1)                                  # Reverb before the delay
    delay.set_bypassed(True)                         # Off for now

    # The 8 knobs at the top: the filter's cutoff and the reverb's mix on the first two, with names
    lead.set_master_knob(0, 'fx:{}:cutoff'.format(lpf.uuid))
    lead.set_master_knob_name(0, 'Tone')
    lead.set_master_knob(1, 'fx:{}:mix'.format(reverb.uuid))
    lead.set_master_knob_name(1, 'Space')

    # Track 3: an instrument plugin and an effect plugin, chosen by name from the scanned plugins (the PLUGINS node)
    pad.set_name('Pad')
    print('Instruments:', [p['name'] for p in app.state.get_plugins(effects=False)])
    instrument = app.state.find_plugin('Surge')
    if instrument is not None:
        pad.set_source('plugin')
        pad.set_instrument(instrument['identifier'])    # Returns when the plugin has loaded
    chorus = app.state.find_plugin('Chorus')
    if chorus is not None and not chorus['is_instrument']:
        pad.add_effect('plugin', plugin_identifier=chorus['identifier'])

    # Track 4: drums on the TR-8S, every note at velocity 127 (a Velocity MIDI effect)
    drums.set_name('Drums')
    drums.set_output_hardware_device('TR-8S')
    drums.set_keyboard_layout('4x4')
    velocity = drums.add_effect('velocity')
    velocity.set_parameter('minimum', 1.0)
    velocity.set_parameter('maximum', 1.0)

    # Track 5: an audio track that records the first two inputs (overdubbing)
    vocals.set_name('Vocals')
    vocals.set_source('audio')
    vocals.set_audio_input('1-2')
    vocals.set_audio_record_mode('overdub')

    # Mixer
    bass.set_gain(-4.0)
    lead.set_gain(-6.0)
    lead.set_pan(-0.2)
    pad.set_gain(-9.0)
    drums.set_pan(0.1)
    vocals.set_mute(True)

    # A parameter swept by hand, many times a second: wait=False sends without waiting for each reply
    for i in range(50):
        lead.set_parameter('param:2', 0.2 + i * 0.01, wait=False)
        time.sleep(0.02)

    session.save('API demo')
    print('Session "API demo" created and saved')


# --------------------------------------------------------------------------------------------------------------------
# 3. Clips: notes with expression, automation, the step sequencer, an audio file, freeze, copy and paste

def write_clips(app):
    session = app.session
    bass, lead, pad, drums, vocals = session.tracks[:5]

    # A bass line in scene 0
    clip = bass.clips[0]
    clip.clear()
    for i, note in enumerate([36, 36, 43, 41, 36, 36, 46, 43]):
        clip.add_sequence_note_event(note, 0.9, i * 0.5, 0.4)
    clip.set_length(4.0)

    # A lead note with per-note expression: pressure swells, then the note glides up two semitones
    lead_clip = lead.clips[0]
    lead_clip.clear()
    note = lead_clip.add_sequence_note_event(72, 0.8, 0.0, 3.5)    # Returns the new SequenceEvent
    note.set_expression('pressure', [(0.0, 0.2), (1.5, 0.9), (3.5, 0.4)])
    note.set_expression('glide', [(0.0, 0.0), (2.0, 0.0), (2.5, 2.0)])
    lead_clip.set_length(4.0)

    # An automation lane: Macro Oscillator's timbre opens over the clip (times in beats from the clip's start)
    lane = lead_clip.add_automation_lane('param:2', [(0.0, 0.2), (4.0, 0.8)])
    lane.set_points([(0.0, 0.2), (2.0, 0.9), (4.0, 0.5)])         # Changed later

    # Drums with the step sequencer: its view and settings are clip properties
    beat = drums.clips[0]
    beat.clear()
    beat.set_step_view(True)          # editorView = "steps"
    beat.set_step_rows(8)
    beat.set_step_base_note(36)
    beat.set_step_size(0.25)          # 16th notes
    beat.set_step_drum_names(True)
    kick, snare, hat = 36, 38, 42
    for step in range(16):
        if step % 4 == 0:
            beat.add_sequence_note_event(kick, 1.0, step * 0.25, 0.25)
        if step % 8 == 4:
            beat.add_sequence_note_event(snare, 0.9, step * 0.25, 0.25)
        beat.add_sequence_note_event(hat, 0.6 if step % 2 else 0.8, step * 0.25, 0.25, chance=0.85)
    beat.set_length(4.0)

    # An audio clip from a file on the machine running Shepherd, with attribution, a bit slower and lower.
    # Returns when the file has loaded; a missing file raises ShepherdActionError.
    take = vocals.clips[0]
    try:
        take.load_audio_file('/Users/frederic/Music/samples/vox_phrase.wav',
                             attribution={'audioAttribution': '"vox phrase" by me'})
        take.set_property('audioSpeed', 0.9)
        take.set_property('audioPitch', -2.0)
        vocals.set_mute(False)
    except ShepherdActionError as error:
        print('Could not load the vocals:', error)

    # Freeze the lead clip (records one cycle of the instrument); returns when the frozen audio is ready
    lead_clip.freeze()
    print('Frozen:', lead_clip.frozen_audio_file)

    # Copy scene 0 to scene 1, then copy the beat alone to scene 2 of the same track
    session.scene_copy(0)
    session.scene_paste(1)
    beat.copy_to(drums.clips[2])

    # Changed our mind about the last copy: undo it (session undo)
    session.undo()

    # Play the verse for a few seconds
    session.scene_play(1)
    session.play()
    print('Playing "{}"'.format(session.get_scene_names()[1]))
    time.sleep(8)
    session.stop()
    session.save('API demo')


# --------------------------------------------------------------------------------------------------------------------

SCRIPTS = {'devices': setup_devices, 'session': create_session, 'clips': write_clips}


class ExamplesApp(ShepherdBackendControllerApp):

    def __init__(self, scripts, **kwargs):
        self.scripts = scripts
        super().__init__(**kwargs)

    def main(self):
        # Runs once the state is synced: methods called here wait for their results
        for script in self.scripts:
            script(self)


if __name__ == '__main__':
    which = sys.argv[1] if len(sys.argv) > 1 else 'all'
    scripts = list(SCRIPTS.values()) if which == 'all' else [SCRIPTS[which]]
    ExamplesApp(scripts, ws_host='localhost', ws_port=8126).run()    # Returns (and disconnects) when main() does
