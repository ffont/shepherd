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
    ]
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


@pytest.mark.parametrize('command,expected', [
    (lambda app: app.session.set_bpm(100.0), '/transport/setBpm:100.0'),
    (lambda app: app.session.new(4, 8), '/settings/new:4;8'),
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
