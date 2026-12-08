"""Waiting for the results of actions: the request ids pyshepherd sends (#<id> /address:...), the /actionResult replies
(see Sequencer::wsMessageReceived in the backend), errors, long actions, stale objects and run()."""
import re
import threading

import pytest

from conftest import RecordingApp, read_fixture
from pyshepherd import pyshepherd as ps
from pyshepherd import state_synchronizer

NEW_SESSION = 'session000000000000000000000002'


class RespondingConnection(object):
    """Stands for the WebSocket connection of a backend that answers: respond(address, values) gives the messages to
    send back (state updates, without the /actionResult), and the reply's (status, error, result JSON); None for no
    reply. Replies arrive on another thread, as they do from the connection's."""

    def __init__(self, app, respond):
        self.app = app
        self.respond = respond
        self.sent = []

    def send(self, message):
        self.sent.append(message)
        match = re.match(r'#(\d+) ([^:]*):(.*)', message, re.S)
        if match is None:
            return
        request_id, address, values = match.group(1), match.group(2), match.group(3).split(';')
        response = self.respond(address, values)
        if response is None:
            return
        updates, replies = response

        def reply():
            for update in updates:
                self.app.feed(update)
            for status, error, result in replies:
                self.app.feed('/actionResult:{};{};{};{}'.format(request_id, status, error, result))
        threading.Thread(target=reply).start()


def waiting_app(respond):
    app = RecordingApp()
    app.feed('/full_state:7;' + read_fixture('state.xml'))
    app.events.clear()
    app.connection = RespondingConnection(app, respond)
    app.shepherd_interface.ws_connection = app.connection
    app.shepherd_interface.waits_for_results = True
    return app


def ok(result='{}', updates=()):
    return list(updates), [('ok', '', result)]


def test_actions_send_a_request_id_and_return_the_result():
    app = waiting_app(lambda address, values: ok('{"a": 1}'))
    assert app.session.set_bpm(100.0) == {'a': 1}
    assert app.connection.sent == ['#1 /transport/setBpm:100.0']
    app.session.play()
    assert app.connection.sent[-1] == '#2 /transport/play:'


def test_a_new_event_is_returned_after_its_update():
    xml = '<SEQUENCE_EVENT uuid="event00000000000000000000000099" type="1" timestamp="0.5" midiNote="60"/>'

    def respond(address, values):
        assert address == '/clip/editSequence'
        update = '/state_update:addedChild;8;{};CLIP;0;{}'.format(values[1], xml)
        return ok('{"event": "event00000000000000000000000099"}', [update])
    app = waiting_app(respond)
    clip = app.session.tracks[0].clips[1]
    event = app.session.tracks[0].clips[1].add_sequence_note_event(60, 1.0, 0.5, 0.25)
    assert isinstance(event, ps.SequenceEvent) and event.midi_note == 60 and event.clip is clip


def test_errors_raise():
    app = waiting_app(lambda address, values: ([], [('error', 'No clip with uuid x', '{}')]))
    with pytest.raises(ps.ShepherdActionError, match='No clip with uuid x'):
        app.session.tracks[0].clips[0].play()


def test_no_reply_in_time_raises(monkeypatch):
    monkeypatch.setattr(state_synchronizer, 'default_timeout', 0.1)
    app = waiting_app(lambda address, values: None)
    with pytest.raises(TimeoutError):
        app.session.play()
    assert not app.shepherd_interface._pending_actions


def test_long_actions_reply_started_and_then_when_they_finish():
    app = waiting_app(lambda address, values: ([], [('started', '', '{}'), ('ok', '', '{"done": true}')]))
    assert app.session.play() == {'done': True}
    app = waiting_app(lambda address, values: ([], [('started', '', '{}'), ('error', 'Could not load', '{}')]))
    with pytest.raises(ps.ShepherdActionError, match='Could not load'):
        app.session.play()


def test_wait_false_sends_without_a_request_id():
    app = waiting_app(lambda address, values: pytest.fail('no reply expected'))
    assert app.session.set_bpm(90.0, wait=False) is None
    assert app.connection.sent == ['/transport/setBpm:90.0']


def test_actions_from_callbacks_do_not_wait():
    app = waiting_app(lambda address, values: pytest.fail('no reply expected'))
    app.shepherd_interface.ws_thread_ident = threading.get_ident()  # As if this were the connection's thread
    with pytest.warns(UserWarning):
        assert app.session.play() is None
    assert app.connection.sent == ['/transport/play:']


def test_a_lost_connection_raises():
    app = waiting_app(lambda address, values: None)
    threading.Timer(0.05, lambda: state_synchronizer.ws_on_close(None, 1006, '', ss=app.shepherd_interface)).start()
    with pytest.raises(ps.ShepherdConnectionError):
        app.session.play()


def test_new_session_returns_it_and_old_objects_become_stale():
    new_state = read_fixture('state.xml').replace('session000000000000000000000001', NEW_SESSION)

    def respond(address, values):
        assert (address, values) == ('/session/new', ['2', '3'])
        # The reply arrives first; the full state after the client asks for it (on /app_started)
        threading.Timer(0.05, lambda: app.feed('/full_state:20;' + new_state)).start()
        return ok('{"session": "%s"}' % NEW_SESSION)
    app = waiting_app(respond)
    old_session, old_track = app.session, app.session.tracks[0]
    old_clip = old_track.clips[0]
    new_session = old_session.new(2, 3)
    assert new_session is app.session and new_session.uuid == NEW_SESSION
    for stale in (old_session, old_track, old_clip, old_track.audio):
        assert stale is None or stale._stale
    with pytest.raises(ps.StaleObjectError):
        old_clip.play()
    assert not app.session.tracks[0]._stale


def test_moved_children_are_reordered(app):
    track = app.session.tracks[0]
    first, second = track.clips[0], track.clips[1]
    app.feed('/state_update:movedChild;8;{};TRACK;0;1'.format(track.uuid))
    assert track.clips[:2] == [second, first]
    assert app.events[-1][1] == {'updateType': 'movedChild', 'parentElement': track, 'movedElement': first,
                                 'oldIndex': 0, 'newIndex': 1}
    app.feed('/state_update:movedChild;9;{};TRACK;0;99'.format(track.uuid))  # Out of range: out of sync
    assert app.shepherd_interface.should_request_full_state


def test_run_waits_for_the_state_calls_main_and_disconnects():
    calls = []

    class App(RecordingApp):
        def main(self):
            calls.append(self.session.name)
            return 'done'

    app = App()
    threading.Timer(0.05, lambda: app.feed('/full_state:7;' + read_fixture('state.xml'))).start()
    assert app.run(timeout=5) == 'done'
    assert calls == ['Test session'] and app.shepherd_interface.disconnected
