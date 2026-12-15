"""pyshepherd against a running Shepherd: it is skipped if none is reachable at ws://localhost:$SHEPHERD_WS_PORT
(default 8126; each running instance has its own port, shown in its About panel).

The tests change the session (they add notes to an empty clip, change the tempo...) and put it back as it was, but
they leave steps in its undo history: run them with a session you don't mind (e.g. a new one).

They need websocket-client (pip install websocket-client)."""
import os
import socket
import time

import pytest

from conftest import RecordingApp

PORT = int(os.environ.get('SHEPHERD_WS_PORT', '8126'))
TIMEOUT = 5.0


def backend_reachable():
    try:
        with socket.create_connection(('localhost', PORT), timeout=0.5):
            return True
    except OSError:
        return False


websocket = pytest.importorskip('websocket', reason='needs websocket-client')
pytestmark = pytest.mark.skipif(not backend_reachable(), reason='no Shepherd running at port {}'.format(PORT))


class LiveApp(RecordingApp):
    """A RecordingApp connected to the backend (in this thread: messages are read by wait_for)."""

    def __init__(self):
        super().__init__()
        self.ws = websocket.create_connection('ws://localhost:{}/shepherd_coms/'.format(PORT), timeout=TIMEOUT)
        self.shepherd_interface.ws_connection = self.ws

    def feed(self, message):
        if message.startswith('/full_state:'):
            self.last_full_state = message[message.index(';') + 1:]
        super().feed(message)

    def close(self):
        self.ws.close()

    def wait_for(self, condition, timeout=TIMEOUT, what=''):
        """Reads the backend's messages until condition() is true."""
        end = time.time() + timeout
        while not condition():
            if time.time() > end:
                raise AssertionError('Timed out waiting for {}'.format(what or condition))
            self.ws.settimeout(max(0.05, end - time.time()))
            try:
                message = self.ws.recv()
            except websocket.WebSocketTimeoutException:
                continue
            if isinstance(message, bytes):
                message = message.decode('utf-8')
            self.feed(message)

    def sync(self):
        """Asks for the full state and waits for it."""
        self.events.clear()
        self.shepherd_interface.send_msg_to_app('/get_state', ['full'])
        self.wait_for(lambda: ('full_state',) in self.events, what='the full state')


@pytest.fixture
def live():
    app = LiveApp()
    app.sync()
    yield app
    app.close()


def snapshot(state):
    """The state as plain data (every object's properties), minus what changes while playing."""
    volatile = {'playhead_position_in_beats', 'count_in_playhead_position_in_beats', 'bar_count', 'playing',
                'will_play_at', 'will_stop_at', 'rendered_start_timestamp', 'rendered_end_timestamp',
                'midi_cc_parameter_values_list', 'master_knobs', 'master_knob_names', 'master_knobs_source'}

    def properties(element):
        return {name: value for name, value in vars(element).items()
                if not name.startswith('_') and name not in volatile and name != 'shepherd_interface'
                and name != 'shepherd_backend_interface' and not isinstance(value, list)
                and name not in ('audio', 'session', 'info_nodes')}

    def track_data(track):
        return {'properties': properties(track),
                'audio': None if track.audio is None else {
                    'properties': properties(track.audio),
                    'effects': [properties(effect) for effect in track.audio.effects]},
                'clips': [{'properties': properties(clip),
                           'events': [properties(event) for event in clip.sequence_events]}
                          for clip in track.clips]}

    return {'state': properties(state),
            'info_nodes': {name: node._raw for name, node in state.info_nodes.items()},
            'devices': [properties(device) for device in state.hardware_devices],
            'session': properties(state.session),
            'tracks': [track_data(track) for track in state.session.tracks]}


def find_empty_midi_clip(app):
    for track in app.session.tracks:
        if track.audio is not None and track.audio.source == 'audio':
            continue
        for clip in track.clips:
            if clip.is_empty() and not clip.sequence_events and not clip.playing and not clip.recording:
                return clip
    pytest.skip('the session has no empty MIDI clip')


def test_connection_of_pyshepherd(live):
    """pyshepherd's own connection (its threads), as an app uses it: it syncs, sends and receives updates."""
    import threading
    from pyshepherd.pyshepherd import ShepherdBackendControllerApp

    class App(ShepherdBackendControllerApp):
        def __init__(self):
            self.synced = threading.Event()
            self.metronome_changes = []
            super().__init__(ws_port=PORT, verbose_level=0)

        def on_state_first_synced(self):
            self.synced.set()

        def on_state_update_received(self, update):
            if update is not None and update.get('propertyName') == 'metronome_on':
                self.metronome_changes.append(update['affectedElement'].metronome_on)

    app = App()
    try:
        assert app.synced.wait(TIMEOUT), 'no full state'
        assert app.session.uuid == live.session.uuid
        metronome = app.session.metronome_on
        app.session.metronome_on_off()
        app.session.metronome_on_off()
        end = time.time() + TIMEOUT
        while len(app.metronome_changes) < 2 and time.time() < end:
            time.sleep(0.05)
        assert app.metronome_changes == [not metronome, metronome]
    finally:
        app.disconnect()


def test_full_state(live):
    state, session = live.state, live.session
    assert state.version and session.uuid and session.tracks
    assert all(clip.get_status() for track in session.tracks for clip in track.clips)
    assert all(track.uuid and track.name is not None for track in session.tracks)
    assert ('first_synced',) in live.events
    # Every node of the backend's state has its object
    import xml.etree.ElementTree as ElementTree
    root = ElementTree.fromstring(live.last_full_state[live.last_full_state.find('<STATE'):])
    tracks = session.tracks
    assert len(root.findall('SESSION/TRACK')) == len(tracks)
    assert len(root.findall('HARDWARE_DEVICES/HARDWARE_DEVICE')) == len(state.hardware_devices)
    assert len(root.findall('SESSION/TRACK/CLIP')) == sum(len(track.clips) for track in tracks)
    assert len(root.findall('SESSION/TRACK/CLIP/SEQUENCE_EVENT')) == \
        sum(len(clip.sequence_events) for track in tracks for clip in track.clips)
    assert len(root.findall('SESSION/TRACK/TRACK_AUDIO')) == sum(track.audio is not None for track in tracks)
    assert len(root.findall('SESSION/TRACK/TRACK_AUDIO/AUDIO_EFFECT')) == \
        sum(len(track.audio.effects) for track in tracks if track.audio is not None)
    # The node types pyshepherd represents are all there are
    node_types = {element.tag for element in root.iter()}
    assert node_types <= set(live.shepherd_interface.modelled_node_types), node_types


def test_notes_added_edited_and_removed(live):
    clip = find_empty_midi_clip(live)
    length = clip.clip_length_in_beats
    try:
        clip.add_sequence_note_event(60, 0.8, 0.0, 0.5)
        clip.add_sequence_note_event(64, 0.8, 1.0, 0.5)
        live.wait_for(lambda: len(clip.sequence_events) == 2, what='the notes to be added')
        assert sorted(event.midi_note for event in clip.sequence_events) == [60, 64]
        added = [event for event in live.events if event[0] == 'update' and event[1]['updateType'] == 'addedChild']
        assert [event[1]['parentElement'] for event in added] == [clip, clip]

        note = [event for event in clip.sequence_events if event.midi_note == 64][0]
        note.set_midi_note(67)
        note.set_duration(0.25)
        live.wait_for(lambda: note.midi_note == 67 and note.duration == 0.25, what='the note to be edited')

        clip.remove_sequence_events([event.uuid for event in clip.sequence_events])
        live.wait_for(lambda: not clip.sequence_events, what='the notes to be removed')
    finally:
        if clip.sequence_events:
            clip.remove_sequence_events([event.uuid for event in clip.sequence_events])
        if clip.clip_length_in_beats != length:
            clip.set_length(length)
        live.wait_for(lambda: not clip.sequence_events and clip.clip_length_in_beats == length,
                      what='the clip to be as it was')


def test_polymeter(live):
    # Rows of 3 and 16 steps (the clip's length, 4 beats at 1/16) loop every 48 steps (12 beats), or the maximum
    clip = find_empty_midi_clip(live)
    length = clip.clip_length_in_beats
    try:
        clip.set_length(4)
        clip.set_step_size(0.25)
        clip.set_step_row_length(36, 3)
        live.wait_for(lambda: clip.get_step_row_length(36) == 3, what='the row length')
        assert [row.note for row in clip.step_row_lengths] == [36]
        had_max = getattr(clip, 'max_clip_length_in_beats', 0) > 0  # Left by an earlier run (it can't be removed)
        if had_max:
            clip.set_max_clip_length(1000)
        clip.set_polymeter(True)
        live.wait_for(lambda: getattr(clip, 'polymeter', False) and getattr(clip, 'polymeter_length_in_beats', 0) == 12.0,
                      what='the polymeter length')
        assert clip.polymeter is True and clip.cycle_length_in_beats == 12.0 and clip.get_length_played() == 12.0
        if not had_max:
            assert clip.max_clip_length_in_beats == 64 * live.session.meter  # Always on: 64 bars by default
        clip.set_max_clip_length(8)
        live.wait_for(lambda: clip.polymeter_length_in_beats == 8.0, what='the maximum length')
        assert clip.cycle_length_in_beats == 12.0
        clip.set_polymeter(False)
        live.wait_for(lambda: clip.get_length_played() == 4.0, what='polymeter off')
        assert clip.get_step_row_length(36) == 3  # Kept
    finally:
        clip.set_polymeter(False)  # Its max length stays (it is only used with polymeter on)
        clip.set_step_row_length(36, 0)
        clip.set_length(length)
        live.wait_for(lambda: not clip.step_row_lengths and clip.clip_length_in_beats == length and not clip.polymeter,
                      what='the clip to be as it was')


def test_scenes(live):
    # A scene added, named, given a length, moved to the top and back, removed; the removal undone and redone
    session = live.session
    count, names, lengths = session.get_num_scenes(), session.get_scene_names(), session.get_scene_lengths()
    uuids = [clip.uuid for clip in session.tracks[0].clips]
    added = None
    try:
        session.scene_add()
        live.wait_for(lambda: session.get_num_scenes() == count + 1, what='the new scene')
        added = session.tracks[0].clips[count].uuid
        session.scene_set_name(count, 'Added')
        session.scene_set_length(count, 8)
        live.wait_for(lambda: session.get_scene_length(count) == 8.0 and session.get_scene_names()[count:] == ['Added'],
                      what='the name and length')
        session.scene_move(count, 0)
        live.wait_for(lambda: session.tracks[0].clips[0].uuid == added and session.get_scene_names()[0] == 'Added'
                      and session.get_scene_length(0) == 8.0, what='the scene moved')
        assert all(len(track.clips) == count + 1 for track in session.tracks)
        session.scene_move(0, count)
        live.wait_for(lambda: session.tracks[0].clips[count].uuid == added, what='the scene moved back')
        time.sleep(0.6)  # A step of its own in the session's history
        session.scene_remove(count)
        live.wait_for(lambda: session.get_num_scenes() == count, what='the scene removed')
        time.sleep(0.6)
        session.undo()
        live.wait_for(lambda: session.get_num_scenes() == count + 1 and session.tracks[0].clips[count].uuid == added
                      and session.get_scene_names()[count:] == ['Added'] and session.get_scene_length(count) == 8.0,
                      what='the removal undone')
        session.redo()
        live.wait_for(lambda: session.get_num_scenes() == count, what='the removal redone')
    finally:
        # The scene added, wherever it is
        uuids = [clip.uuid for clip in session.tracks[0].clips]
        if session.get_num_scenes() > count and added in uuids:
            session.scene_remove(uuids.index(added))
            live.wait_for(lambda: session.get_num_scenes() == count, what='the scene removed')
    assert session.get_scene_names() == names and session.get_scene_lengths() == lengths
    assert [clip.uuid for clip in session.tracks[0].clips] == uuids


def test_scene_follow(live):
    # A scene with a length of a bar: the next scene plays after it
    session = live.session
    first, second = session.tracks[0].clips[0], session.tracks[0].clips[1]
    if not first.sequence_events or not second.sequence_events:
        pytest.skip('Needs clips in the first two scenes of track 1 (e.g. SHEPHERD_DEBUG_DEMO=1)')
    was_playing = session.playing
    try:
        session.scene_set_length(0, session.meter)
        session.scene_play(0)
        if not session.playing:
            session.play()
        live.wait_for(lambda: first.playing, timeout=15, what='the first scene to play')
        live.wait_for(lambda: second.playing and not first.playing, timeout=15, what='the next scene to play')
    finally:
        session.scene_set_length(0, 0)
        session.scene_play(0)
        if not was_playing:
            session.stop()
        live.wait_for(lambda: session.get_scene_length(0) == 0.0, what='no length')


def test_last_scene_stops(live):
    # The last scene with a length of a bar (a copy of the first, moved to the end): its clips stop after it
    session = live.session
    if not session.tracks[0].clips[0].sequence_events:
        pytest.skip('Needs a clip in the first scene of track 1 (e.g. SHEPHERD_DEBUG_DEMO=1)')
    count, was_playing = session.get_num_scenes(), session.playing
    session.scene_duplicate(0)
    live.wait_for(lambda: session.get_num_scenes() == count + 1, what='the copy')
    copy = session.tracks[0].clips[1]
    try:
        session.scene_move(1, count)
        live.wait_for(lambda: session.tracks[0].clips[count] is copy, what='the copy at the end')
        session.scene_set_length(count, session.meter)
        session.scene_play(count)
        if not session.playing:
            session.play()
        live.wait_for(lambda: copy.playing, timeout=15, what='the last scene to play')
        live.wait_for(lambda: not copy.playing and not any(track.clips[count].playing for track in session.tracks),
                      timeout=15, what='the last scene to stop')
    finally:
        uuids = [clip.uuid for clip in session.tracks[0].clips]
        if copy.uuid in uuids:
            session.scene_remove(uuids.index(copy.uuid))
            live.wait_for(lambda: session.get_num_scenes() == count, what='the copy removed')
        session.scene_play(0)
        if not was_playing:
            session.stop()


def test_session_recording(live, tmp_path):
    # Armed, in a temporary folder with multitrack: playing records the mix and each track that makes a sound (a note
    # on Macro Oscillator); stopping saves them, and silent tracks are not saved
    import wave
    state, session = live.state, live.session
    before = state.get_session_recording()
    was_playing = session.playing
    clip = find_empty_midi_clip(live)
    track = clip.track
    old_source = track.audio.source
    length = clip.clip_length_in_beats
    try:
        if was_playing:
            session.stop()
            live.wait_for(lambda: not session.playing, what='stopped')
        track.set_instrument('Macro Oscillator')
        clip.set_length(4)  # An empty clip has no length (it wouldn't play)
        clip.add_sequence_note_event(60, 1.0, 0.0, 3.5)
        live.wait_for(lambda: track.audio.source == 'plugin' and len(clip.sequence_events) == 1 and clip.clip_length_in_beats == 4,
                      what='the synth and the note')
        clip.play()
        state.set_session_recording_folder(str(tmp_path))
        state.set_session_recording_multitrack(True)
        state.set_session_recording_armed(True)
        live.wait_for(lambda: state.get_session_recording()['status'] == 'armed', what='armed')
        session.play()
        live.wait_for(lambda: state.get_session_recording()['status'] == 'recording', timeout=10, what='recording')
        started = time.time()
        live.wait_for(lambda: time.time() > started + 1.5, what='a moment of recording')
        session.stop()
        live.wait_for(lambda: state.get_session_recording()['status'] == 'armed', timeout=10, what='armed again')
        live.wait_for(lambda: state.get_session_recording()['last_files'] != before['last_files'], timeout=10,
                      what='the files')
        files = state.get_session_recording()['last_files']
        for f in files:
            assert os.path.dirname(f) == str(tmp_path) and f.endswith('.wav') and os.path.getsize(f) > 1000, (f, str(tmp_path))
        mix_name = os.path.basename(files[0])[:-4]
        track_files = files[1:]
        assert any(os.path.basename(f) == '{}-{}.wav'.format(mix_name, track.name) for f in track_files), track_files
        assert len(track_files) <= len(session.tracks)

        def silent(path):
            with wave.open(path) as w:
                return not any(w.readframes(w.getnframes()))
        assert not any(silent(f) for f in track_files), 'a silent track was saved'
        # Disarmed: the files made ready for the next recording are gone
        state.set_session_recording_armed(False)
        live.wait_for(lambda: state.get_session_recording()['status'] == 'off', what='off')
        assert sorted(os.listdir(tmp_path)) == sorted(os.path.basename(f) for f in files)
    finally:
        state.set_session_recording_armed(False)
        state.set_session_recording_multitrack(before['multitrack'])
        state.set_session_recording_folder(before['folder'])
        clip.stop()
        if clip.sequence_events:
            clip.remove_sequence_events([event.uuid for event in clip.sequence_events])
        clip.set_length(length)
        track.set_source(old_source)
        live.wait_for(lambda: not clip.sequence_events and track.audio.source == old_source and clip.clip_length_in_beats == length,
                      what='the track as it was')
        if was_playing:
            session.play()


def test_session_properties(live):
    session = live.session
    bpm = session.bpm
    try:
        session.set_bpm(bpm + 1.0)
        live.wait_for(lambda: session.bpm == bpm + 1.0, what='the new tempo')
        updates = [e[1] for e in live.events if e[0] == 'update' and e[1].get('propertyName') == 'bpm']
        assert updates and updates[-1]['affectedElement'] is session
    finally:
        session.set_bpm(bpm)
        live.wait_for(lambda: session.bpm == bpm, what='the tempo to be as it was')

    metronome = session.metronome_on
    session.metronome_on_off()
    live.wait_for(lambda: session.metronome_on != metronome, what='the metronome to change')
    session.metronome_on_off()
    live.wait_for(lambda: session.metronome_on == metronome, what='the metronome to be as it was')


def test_updates_keep_the_state_in_sync(live):
    """The state built from the updates (after some changes) is the one the backend has (its full state)."""
    clip = find_empty_midi_clip(live)
    length = clip.clip_length_in_beats
    try:
        clip.add_sequence_note_event(62, 0.7, 0.5, 0.5, chance=0.5)
        live.wait_for(lambda: len(clip.sequence_events) == 1, what='the note to be added')
        clip.sequence_events[0].set_timestamp(1.5)
        live.wait_for(lambda: clip.sequence_events[0].timestamp == 1.5, what='the note to move')
        assert not live.shepherd_interface.should_request_full_state, 'an update could not be applied'
        from_updates = snapshot(live.state)
        live.sync()
        assert snapshot(live.state) == from_updates
    finally:
        clip = live.shepherd_interface.get_element_with_uuid(clip.uuid)  # The full state makes new objects
        if clip.sequence_events:
            clip.remove_sequence_events([event.uuid for event in clip.sequence_events])
        if clip.clip_length_in_beats != length:
            clip.set_length(length)
        live.wait_for(lambda: not clip.sequence_events and clip.clip_length_in_beats == length,
                      what='the clip to be as it was')


# With a connected app, whose methods wait for Shepherd's replies

@pytest.fixture
def connected():
    from pyshepherd import pyshepherd as ps
    app = ps.ShepherdBackendControllerApp(ws_port=PORT, verbose_level=0)
    try:
        app.wait_for_state(timeout=TIMEOUT)
        yield app
    finally:
        app.disconnect()


def test_errors_of_actions(connected):
    from pyshepherd import pyshepherd as ps
    track = connected.session.tracks[0]
    with pytest.raises(ps.ShepherdActionError, match='Unknown effect type'):
        track.add_effect('not-an-effect')
    with pytest.raises(ps.ShepherdActionError, match='No instrument plugin'):
        track.set_instrument('No such plugin')
    with pytest.raises(ps.ShepherdActionError, match='No session named'):
        connected.session.load('No such session 1234')
    with pytest.raises(ps.ShepherdActionError, match="Can't set polymeterLengthInBeats"):
        track.clips[0].set_property('polymeterLengthInBeats', 4)  # Read-only (computed)
    with pytest.raises(ps.ShepherdActionError, match="Can't set maxClipLengthInBeats"):
        track.clips[0].set_max_clip_length(0)  # Polymeter clips always have one
    with pytest.raises(ps.ShepherdActionError, match='The note must be'):
        track.clips[0].set_step_row_length(200, 3)
    with pytest.raises(ps.ShepherdActionError, match='No scene 999'):
        connected.session.scene_move(0, 999)
    with pytest.raises(ps.ShepherdActionError, match='The length must be'):
        connected.session.scene_set_length(0, -4)


def test_track_mixer_and_effects(connected):
    track = connected.session.tracks[0]
    audio = track.audio
    old_gain, old_pan, old_source = getattr(audio, 'gain', 0.0), getattr(audio, 'pan', 0.0), audio.source
    try:
        track.set_gain(-7.5)
        assert track.audio.gain == -7.5
        track.set_pan(0.5)
        assert track.audio.pan == 0.5
        delay = track.add_effect('delay')
        assert delay is track.audio.effects[-1] and delay.effect_type == 'delay'
        delay.set_bypassed(True)
        assert delay.bypassed is True
        reverb = track.add_effect('reverb')
        reverb.move(-1)
        assert track.audio.effects.index(reverb) == track.audio.effects.index(delay) - 1
        reverb.set_parameter('mix', 1.0)
        assert float(getattr(reverb, 'mix')) == pytest.approx(100.0, abs=0.5)  # 0..1 is the whole range (%)
        delay.remove()
        reverb.remove()
        assert delay not in track.audio.effects and reverb not in track.audio.effects
        track.set_instrument('Macro Oscillator')
        track.set_parameter('param:1', 0.25)
        assert track.audio.preset_modified is True
    finally:
        track.set_gain(old_gain)
        track.set_pan(old_pan)
        track.set_source(old_source)


def test_midi_effects(connected):
    track = connected.session.tracks[0]
    delay = track.add_effect('delay')
    arpeggiator = track.add_effect('arpeggiator')
    harmonizer = track.add_effect('harmonizer')
    try:
        effects = track.audio.effects
        # MIDI effects before the audio effects, in the order added
        assert effects.index(arpeggiator) < effects.index(harmonizer) < effects.index(delay)
        arpeggiator.set_parameter('mode', 1.0)  # The last choice (Chord)
        assert float(getattr(arpeggiator, 'mode')) == 5.0
        harmonizer.set_bypassed(True)
        assert harmonizer.bypassed is True
    finally:
        for effect in (delay, arpeggiator, harmonizer):
            effect.remove()
    assert not any(e in track.audio.effects for e in (delay, arpeggiator, harmonizer))


def test_read_only_nodes_and_device_errors(connected):
    """Reads what can be chosen; the device actions are only checked with errors (they change the machine's setup)."""
    from pyshepherd import pyshepherd as ps
    state = connected.state
    audio = state.get_audio_devices()
    assert audio['current'].get('type') in [t['name'] for t in audio['types']]
    assert set(state.get_midi_ports()) == {'inputs', 'outputs'}
    assert isinstance(state.get_device_definition_names(), list)
    for plugin in state.get_plugins()[:3]:
        assert state.find_plugin(plugin['name']) is not None
    with pytest.raises(ps.ShepherdActionError, match='Unknown audio device type'):
        state.set_audio_device(type='No such type')
    with pytest.raises(ps.ShepherdActionError, match='No hardware device'):
        state.set_device_definition('No such device', '-')


@pytest.mark.skipif(os.environ.get('SHEPHERD_LIVE_SESSION_FILES') != '1',
                    reason='loads the session again (unsaved changes are lost); SHEPHERD_LIVE_SESSION_FILES=1 runs it')
def test_session_folders(connected, tmp_path):
    # Saved in a folder with its name, with the audio files it uses; loaded from its folder or its file
    import glob
    from pyshepherd import pyshepherd as ps
    state = connected.state
    original = state.session_file
    folder = tmp_path / 'Live test'
    try:
        result = connected.session.save(str(folder))
        assert result['file'] == str(folder / 'Live test.xml') and (folder / 'Live test.xml').is_file()
        end = time.time() + TIMEOUT
        while not (connected.state.session_file == result['file'] and connected.session.name == 'Live test'):
            assert time.time() < end, 'Timed out waiting for the session file'
            time.sleep(0.05)
        for subfolder in ('freeze', 'audio_clips'):
            for f in glob.glob(str(folder / subfolder / '*')):
                assert os.path.getsize(f) > 0
        session = connected.session.load(str(folder))
        assert session.name == 'Live test' and connected.state.session_file == result['file']
        with pytest.raises(ps.ShepherdActionError):
            session.load(str(tmp_path / 'Nothing here'))
    finally:
        if original:
            connected.session.load(original)
        else:
            connected.session.new(8, 8)
