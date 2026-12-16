"""The messages pyshepherd sends to the backend: their format, and that the backend knows their addresses (read from
its source code, Shepherd/Source/defines_shepherd.h)."""
import json
import os
import re

import pytest

from conftest import REPO_ROOT

BACKEND_DEFINES = os.path.join(REPO_ROOT, 'Shepherd', 'Source', 'defines_shepherd.h')
BACKEND_SEQUENCER = os.path.join(REPO_ROOT, 'Shepherd', 'Source', 'Sequencer.cpp')


def backend_action_addresses():
    with open(BACKEND_DEFINES) as f:
        return set(re.findall(r'#define ACTION_ADDRESS_\w+ "([^"]+)"', f.read()))


def sent(app):
    return app.connection.sent


class FakeMidoMessage(object):
    def bytes(self):
        return [144, 60, 100]


def all_commands(app):
    """Calls every command of pyshepherd's objects (with the fixture state); returns the messages sent."""
    session = app.session
    track = session.tracks[0]
    clip = track.clips[0]
    event = clip.sequence_events[0]
    device = app.state.hardware_devices[1]
    app.connection.sent.clear()
    calls = [
        lambda: session.save('My session'), lambda: session.load('My session'), lambda: session.new(4, 8),
        lambda: session.scene_play(2), lambda: session.scene_duplicate(3), session.play_stop, session.play,
        session.stop, session.metronome_on_off, lambda: session.set_bpm(100.0), lambda: session.set_meter(3),
        lambda: session.set_fix_length_recording_bars(2), lambda: session.set_fixed_velocity(90),
        session.set_record_automation_on_off,
        lambda: track.set_input_monitoring(True), track.set_active_ui_notes_monitoring,
        lambda: track.set_output_hardware_device('S1'),
        clip.play_stop, clip.play, clip.stop, clip.record_on_off, clip.clear, clip.double,
        lambda: clip.quantize(0.25), clip.undo, lambda: clip.set_length(8.0), lambda: clip.set_bpm_multiplier(2.0),
        lambda: clip.set_sequence({'clipLength': 4, 'sequenceEvents': []}),
        lambda: clip.remove_sequence_event(event.uuid), lambda: clip.remove_sequence_events([event.uuid]),
        lambda: clip.add_sequence_note_event(60, 1.0, 0.0, 0.5), lambda: clip.add_sequence_midi_event('176,1,2', 1.0),
        lambda: event.set_timestamp(0.5), lambda: event.set_midi_note(61), lambda: event.set_midi_velocity(0.5),
        lambda: event.set_duration(1.0), lambda: event.set_chance(0.5), lambda: event.set_utime(0.01),
        lambda: device.send_midi(FakeMidoMessage()), device.all_notes_off, lambda: device.load_preset(1, 2),
        lambda: device.set_notes_mapping([0, 1, 2]), lambda: device.set_control_change_mapping([3, 4]),
        app.state.toggle_shepherd_backend_debug_synth, app.state.send_controller_ready_message_to_backend,
    ] + [lambda call=call: call(app) for call, _ in TRACK_AUDIO_COMMANDS + CLIP_SCENE_SESSION_COMMANDS + DEVICE_COMMANDS]
    for call in calls:
        call()
    assert len(sent(app)) == len(calls), 'every command sends one message'
    return list(sent(app))


def test_every_address_is_one_the_backend_knows(app):
    addresses = backend_action_addresses()
    assert '/clip/editSequence' in addresses  # The header was read
    for message in all_commands(app):
        address = message[:message.index(':')]
        assert address in addresses, message


def test_edit_sequence_actions_are_ones_the_backend_knows(app):
    with open(BACKEND_SEQUENCER) as f:
        backend_actions = set(re.findall(r'editAction == "(\w+)"', f.read()))
    for message in all_commands(app):
        if message.startswith('/clip/editSequence:'):
            data = json.loads(message.split(';', 2)[2])
            assert data['action'] in backend_actions, message


T1 = 'track0000000000000000000000001'
T2 = 'track0000000000000000000000002'
FX1 = 'effect000000000000000000000001'

# The track audio actions (instrument, mixer, parameters, effects), with the messages they send
TRACK_AUDIO_COMMANDS = [
    (lambda app: app.session.tracks[0].set_source('plugin'), '/track/setSource:{};plugin'.format(T1)),
    (lambda app: app.session.tracks[0].set_instrument('AudioUnit:Synths/aumu,abcd,ABCD'),
     '/track/setInstrument:{};AudioUnit:Synths/aumu,abcd,ABCD'.format(T1)),
    (lambda app: app.session.tracks[0].set_instrument({'name': 'S', 'identifier': 'id1', 'is_instrument': True}),
     '/track/setInstrument:{};id1'.format(T1)),
    (lambda app: app.session.tracks[0].set_instrument_mpe(True), '/track/setInstrumentMpe:{};1'.format(T1)),
    (lambda app: app.session.tracks[0].set_gain(-6.0), '/track/setGain:{};-6.0'.format(T1)),
    (lambda app: app.session.tracks[0].set_pan(-0.5), '/track/setPan:{};-0.5'.format(T1)),
    (lambda app: app.session.tracks[0].set_mute(True), '/track/setMute:{};1'.format(T1)),
    (lambda app: app.session.tracks[0].set_solo(False), '/track/setSolo:{};0'.format(T1)),
    (lambda app: app.session.tracks[0].set_parameter('param:1', 0.5),
     '/track/setParameter:{};param:1;0.5'.format(T1)),
    (lambda app: app.session.tracks[0].set_parameter_page(2), '/track/setParameterPage:{};;2'.format(T1)),
    (lambda app: app.session.tracks[0].set_modulator_type(2, 'steps'),
     '/track/setModulatorType:{};2;steps'.format(T1)),
    (lambda app: app.session.tracks[0].set_modulator_parameter(1, 'rate', 7),
     '/track/setModulatorParameter:{};1;rate;7'.format(T1)),
    (lambda app: app.session.tracks[0].set_modulation(3, 'param:3', -0.25),
     '/track/setModulation:{};3;param:3;-0.25'.format(T1)),
    (lambda app: app.session.tracks[0].remove_modulation(4, 'cc:74'),
     '/track/removeModulation:{};4;cc:74'.format(T1)),
    (lambda app: app.session.tracks[0].set_modulation(1, 'param:2', 0.5, track=app.session.tracks[1]),
     '/track/setModulation:{};1;track:{}/param:2;0.5'.format(T1, T2)),
    (lambda app: app.session.tracks[0].remove_modulation(1, 'param:2', track=T2),
     '/track/removeModulation:{};1;track:{}/param:2'.format(T1, T2)),
    (lambda app: app.session.tracks[0].add_effect('delay'), '/track/addEffect:{};delay'.format(T1)),
    (lambda app: app.session.tracks[0].add_effect('plugin', 'id2'), '/track/addEffect:{};plugin;id2'.format(T1)),
    (lambda app: app.session.tracks[0].set_master_knob(3, 'param:5'),
     '/track/setMasterKnob:{};3;param:5'.format(T1)),
    (lambda app: app.session.tracks[0].set_master_knob(3, None), '/track/setMasterKnob:{};3;'.format(T1)),
    (lambda app: app.session.tracks[0].set_master_knob_name(0, 'Att'), '/track/setMasterKnobName:{};0;Att'.format(T1)),
    (lambda app: app.session.tracks[0].reset_master_knobs(), '/track/resetMasterKnobs:{};'.format(T1)),
    (lambda app: app.session.tracks[0].reset_master_knobs(['param:4', 'param:5']),
     '/track/resetMasterKnobs:{};param:4|param:5'.format(T1)),
    (lambda app: app.session.tracks[1].set_audio_input('1-2'), '/track/setAudioInput:{};1-2'.format(T2)),
    (lambda app: app.session.tracks[1].set_audio_record_mode('overdub'),
     '/track/setAudioRecordMode:{};overdub'.format(T2)),
    (lambda app: app.session.tracks[1].audio.effects[0].remove(), '/track/removeEffect:{};{}'.format(T2, FX1)),
    (lambda app: app.session.tracks[1].audio.effects[0].move(1), '/track/moveEffect:{};{};1'.format(T2, FX1)),
    (lambda app: app.session.tracks[1].audio.effects[0].set_bypassed(True),
     '/track/setEffectBypassed:{};{};1'.format(T2, FX1)),
    (lambda app: app.session.tracks[1].audio.effects[0].set_parameter('cutoff', 0.25),
     '/track/setParameter:{};fx:{}:cutoff;0.25'.format(T2, FX1)),
    (lambda app: app.session.tracks[1].audio.effects[0].set_parameter_page(1),
     '/track/setParameterPage:{};{};1'.format(T2, FX1)),
    (lambda app: app.session.set_master_gain(-2.5), '/session/setMasterGain:-2.5'),
    (lambda app: app.session.set_master_effect('eq', 'lowGain', 3), '/session/setMasterEffect:eq;lowGain;3'),
    (lambda app: app.session.set_metronome_volume(-12), '/metronome/setVolume:-12'),
]


C11 = 'clip00000000000000000000000011'
C12 = 'clip00000000000000000000000012'
EV1 = 'event00000000000000000000000001'


def json_message(address, values, data):
    return '{}:{}'.format(address, ';'.join(values + [json.dumps(data)]))


# The clip, scene, session and track settings actions, with the messages they send
CLIP_SCENE_SESSION_COMMANDS = [
    (lambda app: app.session.tracks[0].clips[0].freeze(), '/clip/freeze:{};{}'.format(T1, C11)),
    (lambda app: app.session.tracks[0].clips[0].unfreeze(), '/clip/unfreeze:{};{}'.format(T1, C11)),
    (lambda app: app.session.tracks[0].clips[0].cancel_freeze(), '/clip/cancelFreeze:{};{}'.format(T1, C11)),
    (lambda app: app.session.tracks[0].clips[0].load_audio_file('/tmp/a.wav'), '/clip/loadAudioFile:{};{};/tmp/a.wav'.format(T1, C11)),
    (lambda app: app.session.tracks[0].clips[0].load_audio_file('/tmp/a.wav', attribution={'audioAttribution': 'me'}),
     json_message('/clip/loadAudioFile', [T1, C11, '/tmp/a.wav'], {'attribution': 'me'})),
    (lambda app: app.session.tracks[0].clips[0].set_property('audioSpeed', 0.9),
     '/clip/setProperty:{};{};audioSpeed;0.9'.format(T1, C11)),
    (lambda app: app.session.tracks[0].clips[0].set_step_view(True), '/clip/setProperty:{};{};editorView;steps'.format(T1, C11)),
    (lambda app: app.session.tracks[0].clips[0].set_step_rows(8), '/clip/setProperty:{};{};stepRows;8'.format(T1, C11)),
    (lambda app: app.session.tracks[0].clips[0].set_step_base_note(36), '/clip/setProperty:{};{};stepBaseNote;36'.format(T1, C11)),
    (lambda app: app.session.tracks[0].clips[0].set_step_size(0.25), '/clip/setProperty:{};{};stepSize;0.25'.format(T1, C11)),
    (lambda app: app.session.tracks[0].clips[0].set_step_drum_names(False), '/clip/setProperty:{};{};stepRowNames;notes'.format(T1, C11)),
    (lambda app: app.session.tracks[0].clips[0].set_step_row_names('numbers'), '/clip/setProperty:{};{};stepRowNames;numbers'.format(T1, C11)),
    (lambda app: app.session.tracks[0].clips[0].set_step_plugin_names(False), '/clip/setProperty:{};{};stepPluginNames;0'.format(T1, C11)),
    (lambda app: app.session.tracks[0].clips[0].set_generator_auto_apply(True), '/clip/setProperty:{};{};generatorAutoApply;1'.format(T1, C11)),
    (lambda app: app.session.tracks[0].clips[0].set_polymeter(True), '/clip/setProperty:{};{};polymeter;1'.format(T1, C11)),
    (lambda app: app.session.tracks[0].clips[0].set_max_clip_length(32), '/clip/setProperty:{};{};maxClipLengthInBeats;32'.format(T1, C11)),
    (lambda app: app.session.tracks[0].clips[0].set_step_row_length(38, 3), '/clip/setStepRowLength:{};{};38;3'.format(T1, C11)),
    (lambda app: app.session.tracks[0].clips[0].set_audio_bpm(96.5), '/clip/setProperty:{};{};audioBpm;96.5'.format(T1, C11)),
    (lambda app: app.session.tracks[0].clips[0].set_audio_follow_tempo(True), '/clip/setProperty:{};{};audioFollowTempo;1'.format(T1, C11)),
    (lambda app: app.session.tracks[0].clips[0].copy(), '/clip/copy:{};{}'.format(T1, C11)),
    (lambda app: app.session.tracks[0].clips[0].paste(), '/clip/paste:{};{}'.format(T1, C11)),
    (lambda app: app.session.tracks[0].clips[0].copy_to(app.session.tracks[0].clips[1]),
     '/clip/copyTo:{};{};{};{}'.format(T1, C11, T1, C12)),
    (lambda app: app.session.tracks[0].clips[0].add_automation_lane('cc74', [(0, 0.5), (2, 1)]),
     json_message('/clip/editSequence', [T1, C11], {'action': 'addEvent', 'eventData': {
         'type': 2, 'timestamp': 0.0, 'controller': 'cc74', 'points': '0.0:0.5 2.0:1.0'}})),
    (lambda app: app.session.tracks[0].clips[0].sequence_events[0].set_expression('pressure', [(0, 0.2), (1.5, 0.9)]),
     json_message('/clip/editSequence', [T1, C11], {'action': 'editEvent', 'eventUUID': EV1,
                                                    'eventData': {'pressure': '0.0:0.2 1.5:0.9'}})),
    (lambda app: app.session.tracks[0].clips[0].sequence_events[0].set_points([(0, 1)]),
     json_message('/clip/editSequence', [T1, C11], {'action': 'editEvent', 'eventUUID': EV1,
                                                    'eventData': {'points': '0.0:1.0'}})),
    (lambda app: app.session.undo(), '/session/undo:'),
    (lambda app: app.session.redo(), '/session/redo:'),
    (lambda app: app.session.save('Demo'), '/session/save:Demo'),
    (lambda app: app.session.load('Demo'), '/session/load:Demo'),
    (lambda app: app.session.scene_set_name(1, 'Verse'), '/scene/setName:1;Verse'),
    (lambda app: app.session.scene_copy(0), '/scene/copy:0'),
    (lambda app: app.session.scene_paste(1), '/scene/paste:1'),
    (lambda app: app.session.scene_add(), '/scene/add:'),
    (lambda app: app.session.scene_add(2), '/scene/add:2'),
    (lambda app: app.session.scene_remove(1), '/scene/remove:1'),
    (lambda app: app.session.scene_move(0, 1), '/scene/move:0;1'),
    (lambda app: app.session.scene_set_length(1, 16), '/scene/setLength:1;16'),
    (lambda app: app.session.tracks[0].set_name('Bass'), '/track/setName:{};Bass'.format(T1)),
    (lambda app: app.session.tracks[0].set_keyboard_layout('4x4'), '/track/setKeyboardLayout:{};4x4'.format(T1)),
]


# The device and audio device actions
DEVICE_COMMANDS = [
    (lambda app: app.state.hardware_devices[1].set_mpe(True), '/device/setMpe:Synth 1;1'),
    (lambda app: app.state.set_device_definition('Synth 1', 'Minilogue'), '/device/setDefinitionChoice:Synth 1;Minilogue'),
    (lambda app: app.state.set_hardware_devices([{'type': 'output', 'name': 'A', 'shortName': 'A'}], {'S1': 'A'}),
     '/device/setHardwareDevices:' + json.dumps({'devices': [{'type': 'output', 'name': 'A', 'shortName': 'A'}],
                                                 'renamed': {'S1': 'A'}})),
    (lambda app: app.state.save_device_definition({'midi_cc': []}, name='Mini'),
     '/device/saveDefinition:Mini;' + json.dumps({'midi_cc': []})),
    (lambda app: app.state.set_audio_device(sample_rate=48000, output_channels=[0, 1]),
     '/audio/setDevice:' + json.dumps({'sampleRate': 48000, 'outputChannels': [0, 1]})),
    (lambda app: app.state.set_session_recording_armed(), '/recording/arm:1'),
    (lambda app: app.state.set_session_recording_armed(False), '/recording/arm:0'),
    (lambda app: app.state.set_session_recording_folder('/tmp/rec'), '/recording/setFolder:/tmp/rec'),
    (lambda app: app.state.set_session_recording_folder(), '/recording/setFolder:'),
    (lambda app: app.state.set_session_recording_multitrack(True), '/recording/setMultitrack:1'),
]


@pytest.mark.parametrize('command,expected', DEVICE_COMMANDS)
def test_device_messages(app, command, expected):
    command(app)
    assert sent(app) == [expected]


def test_unknown_audio_settings_raise(app):
    with pytest.raises(TypeError):
        app.state.set_audio_device(sample_rat=48000)


@pytest.mark.parametrize('command,expected', CLIP_SCENE_SESSION_COMMANDS)
def test_clip_scene_and_session_messages(app, command, expected):
    command(app)
    assert sent(app) == [expected]


def test_scene_names(app):
    app.session.scene_names = '["Intro","","Chorus"]'
    assert app.session.get_scene_names() == ['Intro', '', 'Chorus']


def test_scene_lengths(app):
    assert app.session.get_scene_lengths() == [] and app.session.get_scene_length(0) == 0.0
    app.session.scene_lengths = '[8.0, 0.0, 6]'
    assert app.session.get_scene_lengths() == [8.0, 0.0, 6.0]
    assert app.session.get_scene_length(2) == 6.0 and app.session.get_scene_length(5) == 0.0
    assert app.session.get_num_scenes() == len(app.session.tracks[0].clips)


def test_curves(app):
    event = app.session.tracks[0].clips[0].sequence_events[0]
    event.pressure = '0:0.2 1.5:0.9'
    assert event.get_points('pressure') == [(0.0, 0.2), (1.5, 0.9)]


@pytest.mark.parametrize('command,expected', TRACK_AUDIO_COMMANDS)
def test_track_audio_messages(app, command, expected):
    command(app)
    assert sent(app) == [expected]


@pytest.mark.parametrize('command,expected', [
    (lambda app: app.session.set_bpm(100.0), '/transport/setBpm:100.0'),
    (lambda app: app.session.new(4, 8), '/session/new:4;8'),
    (lambda app: app.session.scene_play(2), '/scene/play:2'),
    (lambda app: app.session.tracks[0].set_input_monitoring(False),
     '/track/setInputMonitoring:track0000000000000000000000001;0'),
    (lambda app: app.session.tracks[0].clips[0].play_stop(),
     '/clip/playStop:track0000000000000000000000001;clip00000000000000000000000011'),
    (lambda app: app.session.tracks[0].clips[0].set_length(8.0),
     '/clip/setLength:track0000000000000000000000001;clip00000000000000000000000011;8.0'),
    (lambda app: app.state.hardware_devices[1].send_midi(FakeMidoMessage()), '/device/sendMidi:Synth 1;144;60;100'),
    (lambda app: app.state.hardware_devices[1].set_notes_mapping([0, 1, 2]), '/device/setNotesMapping:Synth 1;0,1,2'),
])
def test_message_format(app, command, expected):
    command(app)
    assert sent(app) == [expected]


def edit_sequence_data(message):
    address, values = message.split(':', 1)
    track_uuid, clip_uuid, data = values.split(';', 2)
    assert address == '/clip/editSequence'
    assert (track_uuid, clip_uuid) == ('track0000000000000000000000001', 'clip00000000000000000000000011')
    return json.loads(data)


def test_edit_sequence_messages(app):
    clip = app.session.tracks[0].clips[0]
    clip.add_sequence_note_event(60, 0.9, 1.0, 0.5, utime=0.01, chance=0.5)
    assert edit_sequence_data(sent(app)[-1]) == {
        'action': 'addEvent',
        'eventData': {'type': 1, 'midiNote': 60, 'midiVelocity': 0.9, 'timestamp': 1.0, 'duration': 0.5,
                      'chance': 0.5, 'utime': 0.01}}
    clip.sequence_events[1].set_midi_note(40)
    assert edit_sequence_data(sent(app)[-1]) == {
        'action': 'editEvent', 'eventUUID': 'event00000000000000000000000002', 'eventData': {'midiNote': 40}}
    clip.remove_sequence_events(['a', 'b'])
    assert edit_sequence_data(sent(app)[-1]) == {'action': 'removeEvents', 'eventUUIDs': ['a', 'b']}


def test_note_setters_do_nothing_for_other_event_types(app):
    midi_event = app.session.tracks[0].clips[0].sequence_events[2]
    midi_event.set_midi_note(60)
    midi_event.set_duration(1.0)
    assert sent(app) == []
    midi_event.set_midibytes('176,1,1')
    assert edit_sequence_data(sent(app)[-1])['eventData'] == {'eventMidiBytes': '176,1,1'}


def test_nothing_is_sent_without_a_connection(app):
    app.shepherd_interface.ws_connection_ok = False
    app.session.play()
    assert sent(app) == []
