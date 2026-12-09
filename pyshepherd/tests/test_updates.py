"""Applying the backend's state updates (as they arrive by the WebSocket connection: see
Sequencer::valueTreePropertyChanged, valueTreeChildAdded and valueTreeChildRemoved in the backend)."""
from pyshepherd import pyshepherd as ps

CLIP_1_1 = 'clip00000000000000000000000011'
TRACK_1 = 'track0000000000000000000000001'
TRACK_2 = 'track0000000000000000000000002'
TRACK_3 = 'track0000000000000000000000003'


def property_changed(update_id, uuid, node_type, name, value):
    return '/state_update:propertyChanged;{};{};{};{};{}'.format(update_id, uuid, node_type, name, value)


def added_child(update_id, parent_uuid, parent_type, index, xml):
    return '/state_update:addedChild;{};{};{};{};{}'.format(update_id, parent_uuid, parent_type, index, xml)


def removed_child(update_id, uuid, node_type):
    return '/state_update:removedChild;{};{};{}'.format(update_id, uuid, node_type)


def updates(app):
    return [event[1] for event in app.events if event[0] == 'update']


def test_property_changed(app):
    clip = app.session.tracks[0].clips[0]
    app.feed(property_changed(8, CLIP_1_1, 'CLIP', 'playing', '0'))
    assert clip.playing is False
    app.feed(property_changed(9, CLIP_1_1, 'CLIP', 'clipLengthInBeats', '6.5'))
    assert clip.clip_length_in_beats == 6.5
    [first, second] = updates(app)
    assert first == {'updateType': 'propertyChanged', 'affectedElement': clip, 'propertyName': 'playing',
                     'oldValue': True, 'newValue': '0'}
    assert second['oldValue'] == 4.0
    assert not app.shepherd_interface.should_request_full_state


def test_values_with_semicolons(app):
    app.feed(property_changed(8, CLIP_1_1, 'CLIP', 'name', 'a;b;c'))
    assert app.session.tracks[0].clips[0].name == 'a;b;c'


def test_session_state_and_device_properties(app):
    app.feed(property_changed(8, 'session000000000000000000000001', 'SESSION', 'bpm', '96.5'))
    app.feed(property_changed(9, 'state0000000000000000000000000001', 'STATE', 'renderWithInternalSynth', '0'))
    app.feed(property_changed(10, 'device00000000000000000000000002', 'HARDWARE_DEVICE', 'midiCCParameterValuesList',
                              '9,9,9'))
    assert app.session.bpm == 96.5
    assert app.state.render_with_internal_synth is False
    assert app.state.hardware_devices[1].get_current_midi_cc_parameter_value(2) == 9


def test_unknown_properties_are_kept(app):
    clip = app.session.tracks[0].clips[0]
    app.feed(property_changed(8, CLIP_1_1, 'CLIP', 'someNewProperty', 'hello'))
    assert clip.some_new_property == 'hello'
    assert updates(app)[0]['propertyName'] == 'some_new_property'


def test_track_audio_properties(app):
    # A track's audio settings have no uuid: the backend names them by their track's
    audio = app.session.tracks[0].audio
    app.feed(property_changed(8, TRACK_1, 'TRACK_AUDIO', 'gain', '-6.0'))
    app.feed(property_changed(9, TRACK_1, 'TRACK_AUDIO', 'synth_attack', '0.5'))
    app.feed(property_changed(10, TRACK_1, 'TRACK_AUDIO', 'pluginState', 'QUJD+/=='))
    assert audio.gain == -6.0
    assert audio.synth_attack == '0.5'
    assert audio.plugin_state == 'QUJD+/=='
    # The track itself is unchanged
    assert app.session.tracks[0].name == 'Track 1' and not hasattr(app.session.tracks[0], 'gain')
    assert [update['affectedElement'] for update in updates(app)] == [audio] * 3


def test_effect_properties(app):
    reverb = app.session.tracks[1].audio.effects[1]
    app.feed(property_changed(8, reverb.uuid, 'AUDIO_EFFECT', 'bypassed', '0'))
    app.feed(property_changed(9, reverb.uuid, 'AUDIO_EFFECT', 'mix', '0.8'))
    assert reverb.bypassed is False and reverb.mix == '0.8'


def test_added_sequence_event(app):
    clip = app.session.tracks[0].clips[1]
    xml = '<SEQUENCE_EVENT uuid="event00000000000000000000000099" type="1" timestamp="0.5" uTime="0.0" ' \
          'midiNote="60" midiVelocity="1.0" duration="0.25" chance="1.0"/>'
    app.feed(added_child(8, clip.uuid, 'CLIP', 0, xml))
    [event] = clip.sequence_events
    assert event.midi_note == 60 and event.timestamp == 0.5 and event.clip is clip
    assert app.shepherd_interface.get_element_with_uuid(event.uuid) is event
    assert updates(app)[0] == {'updateType': 'addedChild', 'parentElement': clip, 'addedElement': event}
    # Inserted at its index
    xml = xml.replace('99', '98').replace('midiNote="60"', 'midiNote="62"')
    app.feed(added_child(9, clip.uuid, 'CLIP', 0, xml))
    assert [e.midi_note for e in clip.sequence_events] == [62, 60]


def test_added_track_audio_and_effects(app):
    track = app.session.tracks[2]
    app.feed(added_child(8, TRACK_3, 'TRACK', 1, '<TRACK_AUDIO source="plugin" gain="0.0"/>'))
    assert track.audio.source == 'plugin' and track.audio.track is track
    # Then an effect, in it (named by the track's uuid, as the track audio has none)
    effect_xml = '<AUDIO_EFFECT uuid="effect000000000000000000000003" effectType="delay" bypassed="0" ' \
                 'pluginDescription="&lt;PLUGIN name=&quot;a;b&quot;/&gt;"/>'
    app.feed(added_child(9, TRACK_3, 'TRACK_AUDIO', 0, effect_xml))
    [effect] = track.audio.effects
    assert effect.effect_type == 'delay' and effect.plugin_description == '<PLUGIN name="a;b"/>'
    app.feed(property_changed(10, effect.uuid, 'AUDIO_EFFECT', 'bypassed', '1'))
    assert effect.bypassed is True
    assert not app.shepherd_interface.should_request_full_state


def test_added_clip_with_events(app):
    track = app.session.tracks[2]
    xml = '<CLIP uuid="clip00000000000000000000000032" name="Clip 3-2" clipLengthInBeats="2.0" playing="0" ' \
          'recording="0" willPlayAt="-1.0" willStopAt="-1.0" willStartRecordingAt="-1.0" willStopRecordingAt="-1.0" ' \
          'currentQuantizationStep="0.0"><SEQUENCE_EVENT uuid="event00000000000000000000000097" type="1" ' \
          'timestamp="0.0" midiNote="40"/></CLIP>'
    app.feed(added_child(8, TRACK_3, 'TRACK', 1, xml))
    assert [clip.name for clip in track.clips] == ['Clip 3-1', 'Clip 3-2']
    assert track.clips[1].sequence_events[0].midi_note == 40
    assert app.shepherd_interface.get_element_with_uuid('event00000000000000000000000097').clip is track.clips[1]


def test_moved_clips(app):
    # A scene moved: the clip moves in each track (indexes in the track's tree, where the clips come first)
    track = app.session.tracks[0]
    names = [clip.name for clip in track.clips]
    app.feed('/state_update:movedChild;8;{};TRACK;0;1'.format(TRACK_1))
    assert [clip.name for clip in track.clips] == names[::-1]
    assert updates(app)[0]['movedElement'] is track.clips[1]
    assert not app.shepherd_interface.should_request_full_state


def test_removed_children(app):
    clip = app.session.tracks[0].clips[0]
    event_uuid = clip.sequence_events[1].uuid
    app.feed(removed_child(8, event_uuid, 'SEQUENCE_EVENT'))
    assert event_uuid not in [e.uuid for e in clip.sequence_events] and len(clip.sequence_events) == 3
    assert event_uuid not in app.shepherd_interface.elements_uuids_map
    assert updates(app)[0] == {'updateType': 'removedChild', 'parentElement': clip,
                               'removedElementType': ps.SequenceEvent, 'removedElementUUID': event_uuid}

    audio = app.session.tracks[1].audio
    effect_uuid = audio.effects[0].uuid
    app.feed(removed_child(9, effect_uuid, 'AUDIO_EFFECT'))
    assert [effect.effect_type for effect in audio.effects] == ['reverb']

    # A track's audio settings (named by the track's uuid), with their effects
    app.feed(removed_child(10, TRACK_2, 'TRACK_AUDIO'))
    assert app.session.tracks[1].audio is None
    assert 'effect000000000000000000000002' not in app.shepherd_interface.elements_uuids_map
    assert len(app.session.tracks) == 3  # Not the track

    # A clip, with its events
    app.feed(removed_child(11, CLIP_1_1, 'CLIP'))
    assert [c.name for c in app.session.tracks[0].clips] == ['Clip 1-2']
    assert 'event00000000000000000000000001' not in app.shepherd_interface.elements_uuids_map
    assert not app.shepherd_interface.should_request_full_state


def test_updates_of_missing_objects_ask_for_the_full_state(app):
    interface = app.shepherd_interface
    app.feed(property_changed(8, 'doesnotexist', 'CLIP', 'playing', '1'))
    assert interface.should_request_full_state
    interface.should_request_full_state = False
    app.feed(removed_child(9, 'doesnotexist', 'SEQUENCE_EVENT'))
    assert interface.should_request_full_state
    interface.should_request_full_state = False
    app.feed(added_child(10, 'doesnotexist', 'CLIP', 0, '<SEQUENCE_EVENT uuid="x" type="1"/>'))
    assert interface.should_request_full_state
    interface.should_request_full_state = False
    # Track audio settings that we don't have
    app.feed(property_changed(11, TRACK_3, 'TRACK_AUDIO', 'gain', '1.0'))
    assert interface.should_request_full_state
    assert updates(app) == []


def test_updates_of_nodes_pyshepherd_does_not_represent_are_ignored(app):
    interface = app.shepherd_interface
    app.feed(property_changed(8, TRACK_1, 'SOMETHING_NEW', 'value', '1'))
    app.feed(added_child(9, TRACK_1, 'TRACK', 2, '<SOMETHING_NEW value="1"/>'))
    app.feed(removed_child(10, TRACK_1, 'SOMETHING_NEW'))
    assert not interface.should_request_full_state
    assert not hasattr(app.session.tracks[0], 'value')
    assert app.session.tracks[0].audio is not None and len(app.session.tracks) == 3


def test_a_gap_in_the_update_ids_asks_for_the_full_state(app):
    interface = app.shepherd_interface
    app.feed(property_changed(8, CLIP_1_1, 'CLIP', 'playing', '0'))
    app.feed(property_changed(9, CLIP_1_1, 'CLIP', 'playing', '1'))
    assert not interface.should_request_full_state
    app.feed(property_changed(11, CLIP_1_1, 'CLIP', 'playing', '0'))
    assert interface.should_request_full_state


def test_updates_before_the_full_state_ask_for_it():
    from conftest import RecordingApp
    app = RecordingApp()
    app.shepherd_interface.should_request_full_state = False
    app.feed(property_changed(1, CLIP_1_1, 'CLIP', 'playing', '0'))
    assert app.shepherd_interface.should_request_full_state
    assert app.events == []


def test_request_full_state_message(app):
    interface = app.shepherd_interface
    interface.last_time_full_state_requested = 0
    interface.full_state_requested = False
    interface.request_full_state()
    assert app.connection.last() == '/get_state:full'


def test_read_only_nodes(app):
    state = app.state
    assert state.get_plugins() == [] and state.get_audio_devices()['types'] == []
    xml = '<PLUGINS instruments="[{&quot;name&quot;: &quot;Surge XT&quot;, &quot;identifier&quot;: &quot;AU:Surge&quot;}]" ' \
          'effects="[]"/>'
    app.feed(added_child(8, state.uuid, 'STATE', 3, xml))
    assert state.get_plugins() == [{'name': 'Surge XT', 'identifier': 'AU:Surge', 'is_instrument': True}]
    assert state.find_plugin('surge')['identifier'] == 'AU:Surge'
    assert state.find_plugin('surge', instruments=False) is None
    app.feed(property_changed(9, state.uuid, 'PLUGINS', 'effects', '[{"name": "Chorus", "identifier": "AU:Ch"}]'))
    assert state.find_plugin('Chorus') == {'name': 'Chorus', 'identifier': 'AU:Ch', 'is_instrument': False}
    app.feed(added_child(10, state.uuid, 'STATE', 4, '<MIDI_PORTS inputs="[]" outputs="[]"/>'))
    app.feed(property_changed(11, state.uuid, 'MIDI_PORTS', 'outputs', '[{"name": "IAC", "identifier": "x", "used": true}]'))
    assert state.get_midi_ports() == {'outputs': [{'name': 'IAC', 'identifier': 'x', 'used': True}], 'inputs': []}
    assert not app.shepherd_interface.should_request_full_state


def test_read_only_nodes_in_the_full_state(state_xml):
    from conftest import RecordingApp
    app = RecordingApp()
    xml = state_xml.replace('</STATE>', '<DEVICE_DEFINITIONS names="[&quot;Mini&quot;]" assignments="{}"/></STATE>')
    app.feed('/full_state:1;' + xml)
    assert app.state.get_device_definition_names() == ['Mini']


def test_polymeter(app):
    # Polymeter: the clip's settings and computed lengths, and its rows' lengths (STEP_ROW_LENGTH children)
    clip = app.session.tracks[0].clips[0]
    num_events = len(clip.sequence_events)
    app.feed(property_changed(8, CLIP_1_1, 'CLIP', 'polymeter', '1'))
    app.feed(property_changed(9, CLIP_1_1, 'CLIP', 'polymeterLengthInBeats', '12'))
    app.feed(added_child(10, CLIP_1_1, 'CLIP', 3, '<STEP_ROW_LENGTH uuid="row1" note="38" steps="3"/>'))
    assert clip.polymeter is True
    assert clip.polymeter_length_in_beats == 12.0
    assert clip.get_length_played() == 12.0
    assert clip.get_step_row_length(38) == 3 and clip.get_step_row_length(36) == 0
    assert len(clip.sequence_events) == num_events
    app.feed(property_changed(11, 'row1', 'STEP_ROW_LENGTH', 'steps', '5'))
    assert clip.get_step_row_length(38) == 5
    app.feed(removed_child(12, 'row1', 'STEP_ROW_LENGTH'))
    assert clip.step_row_lengths == []
    assert not app.shepherd_interface.should_request_full_state
