"""Building pyshepherd's objects from the backend's full state."""
import pytest

from conftest import RecordingApp
from pyshepherd import pyshepherd as ps


def test_full_state_builds_the_whole_tree(app):
    state = app.state
    assert isinstance(state, ps.State)
    assert state.version == '1.0.0'
    assert state.render_with_internal_synth is True
    assert state.data_location == '/tmp/Shepherd'

    session = app.session
    assert session.name == 'Test session'
    assert session.bpm == 120.0
    assert session.meter == 4
    assert session.metronome_on is True
    assert session.fixed_velocity == -1
    assert session.master_gain == -1.5
    assert session.scene_names == 'Intro|Verse'
    assert [track.name for track in session.tracks] == ['Track 1', 'Track 2', 'Track 3; with a semicolon']
    assert [len(track.clips) for track in session.tracks] == [2, 2, 1]
    assert session.state is state
    assert session.tracks[0].session is session
    assert session.tracks[0].clips[0].track is session.tracks[0]


def test_sequence_events(app):
    clip = app.session.tracks[0].clips[0]
    assert len(clip.sequence_events) == 4
    note, expressive_note, midi, automation = clip.sequence_events
    assert note.is_type_note() and note.midi_note == 36 and note.midi_velocity == pytest.approx(0.8)
    assert note.duration == 0.25 and note.chance == 1.0 and note.utime == 0.0
    assert expressive_note.chance == 0.75 and expressive_note.utime == 0.01
    assert expressive_note.pressure == '0.0:0.2 0.25:0.9'
    assert midi.is_type_midi() and midi.midi_bytes == '176,7,100'
    assert automation.is_type_automation() and automation.controller == 'cc74'
    assert automation.points == '0.0:0.1 2.0:0.9'
    assert note.clip is clip


def test_clip_properties_and_status(app):
    playing, empty = app.session.tracks[0].clips
    assert playing.get_status() == 'pne|4.000|0.0'
    assert not playing.is_empty()
    assert playing.playhead_position_in_beats == 1.5
    assert playing.wrap_events_across_clip_loop is True
    assert playing.editor_view == 'steps' and playing.step_rows == '36|38|42' and playing.step_base_note == 36
    assert empty.get_status() == 'snE|0.000|0.0'
    assert empty.is_empty()
    cued_to_play, cued_to_record = app.session.tracks[1].clips
    assert cued_to_play.get_status().startswith('cn')
    assert cued_to_record.get_status().startswith('sw')


def test_audio_clips(app):
    clip = app.session.tracks[1].clips[0]
    assert clip.is_audio_clip()
    assert clip.audio_file == '/tmp/Shepherd/Audio/loop.wav'
    assert clip.audio_freesound_id == 12345
    assert clip.audio_attribution == 'loop by someone (CC0)'
    assert clip.audio_gain == -2.0 and clip.audio_pitch == 1.5 and clip.audio_speed == 1.0
    assert clip.audio_start == 0.125 and clip.audio_stretch == 1.5
    assert clip.audio_bpm == 96.0 and clip.audio_follow_tempo is True
    assert not clip.is_frozen()
    assert not app.session.tracks[0].clips[0].is_audio_clip()


def test_track_audio_settings(app):
    track1, track2, track3 = app.session.tracks
    audio = track1.audio
    assert isinstance(audio, ps.TrackAudio) and audio.track is track1
    assert audio.uuid is None
    assert audio.source == 'plugin' and audio.gain == -3.0 and audio.pan == 0.25
    assert audio.mute is False and audio.solo is True
    assert audio.get_master_knobs() == ['param:0', 'param:1', '', 'param:3']
    # Properties not in parameters_data (e.g. newer than pyshepherd): kept under their own names, as strings
    assert audio.future_attack == '0.01' and audio.future_release == '0.3'
    assert audio.effects == []

    audio = track2.audio
    assert audio.source == 'audio' and audio.audio_input == '1-2' and audio.audio_record_mode == 'overdub'
    assert [effect.effect_type for effect in audio.effects] == ['filter', 'reverb']
    filter_effect, reverb = audio.effects
    assert filter_effect.bypassed is False and reverb.bypassed is True
    assert filter_effect.cutoff == '1200.0' and filter_effect.track_audio is audio
    assert app.shepherd_interface.get_element_with_uuid(reverb.uuid) is reverb

    assert track3.audio is None  # Not created yet in the backend


def test_hardware_devices(app):
    keys, synth = app.state.hardware_devices
    assert keys.is_type_input() and not keys.is_type_output()
    assert keys.mpe is True and keys.mpe_member_channels == 15
    assert keys.allow_note_messages is True and keys.allowed_midi_input_channel == 0
    assert synth.is_type_output() and synth.midi_channel == 1 and synth.audio_input_channels == '1-2'
    assert synth.get_current_midi_cc_parameter_value(5) == 5
    assert app.state.get_output_hardware_device_by_name('S1') is synth
    assert app.state.get_input_hardware_device_by_name('Keys') is keys
    assert app.state.get_available_output_hardware_device_names() == ['S1']
    assert app.session.tracks[0].get_output_hardware_device() is synth


def test_every_object_with_a_uuid_is_in_the_map(app, state_xml):
    import re
    uuids = set(re.findall(r'uuid="([^"]+)"', state_xml))
    assert set(app.shepherd_interface.elements_uuids_map) == uuids


def test_render(app):
    text = app.state.render(include_attributes=True)
    assert 'TRACK Track 2' in text
    assert 'TRACK_AUDIO audio' in text
    assert 'AUDIO_EFFECT reverb (effect000000000000000000000002)' in text
    assert 'HARDWARE_DEVICE Synth 1' in text


def test_sync_notifications_and_controller_ready(state_xml):
    app = RecordingApp()
    app.feed('/full_state:1;' + state_xml)
    assert app.events == [('full_state',), ('first_synced',), ('new_session',)]
    # The backend is told that the controller is ready
    assert app.connection.last() == '/shepherdControllerReady:'
    # The same state again: no new session, not the first sync
    app.events.clear()
    app.feed('/full_state:2;' + state_xml)
    assert app.events == [('full_state',)]
    # Another session
    app.events.clear()
    app.feed('/full_state:3;' + state_xml.replace('session000000000000000000000001', 'session000000000000000000000002'))
    assert app.events == [('full_state',), ('new_session',)]


def test_unknown_properties_and_nodes_are_kept_or_ignored(state_xml):
    state_xml = state_xml.replace('<CLIP uuid="clip00000000000000000000000031"',
                                  '<CLIP someNewProperty="x" uuid="clip00000000000000000000000031"')
    state_xml = state_xml.replace('</SESSION>', '<SOMETHING_NEW uuid="new00000000000000000000000001"/></SESSION>')
    app = RecordingApp()
    app.feed('/full_state:1;' + state_xml)
    assert app.session.tracks[2].clips[0].some_new_property == 'x'


@pytest.mark.parametrize('raw,python', [
    ('audioGain', 'audio_gain'), ('synth_attack', 'synth_attack'), ('someNewProperty', 'some_new_property'),
    ('eventMidiBytes', 'midi_bytes'), ('uTime', 'utime'), ('midiCCParameterValuesList', 'midi_cc_parameter_values_list'),
])
def test_property_names(raw, python):
    assert ps.modified_prop_name(raw) == python


def test_values_that_do_not_parse_are_kept_as_strings():
    assert ps.backend_value_to_python_value('bpm', 'not a number') == 'not a number'
    assert ps.backend_value_to_python_value('meter', '4.0') == 4
