"""Fixtures of pyshepherd's tests (see "pyshepherd tests" in the README)."""
import os
import sys

import pytest

REPO_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
FIXTURES = os.path.join(os.path.dirname(__file__), 'fixtures')
if REPO_ROOT not in sys.path:
    sys.path.insert(0, REPO_ROOT)

from pyshepherd import pyshepherd as ps  # noqa: E402


class FakeConnection(object):
    """Stands for the WebSocket connection: keeps the messages sent to the backend."""

    def __init__(self):
        self.sent = []

    def send(self, message):
        self.sent.append(message)

    def close(self):
        pass

    def last(self):
        return self.sent[-1] if self.sent else None


class RecordingApp(ps.ShepherdBackendControllerApp):
    """An app that keeps the notifications it gets, not connected to a backend (messages are fed to it with
    feed())."""

    def __init__(self):
        self.events = []
        super().__init__(verbose_level=0, connect=False)
        self.connection = FakeConnection()
        self.shepherd_interface.ws_connection = self.connection
        self.shepherd_interface.ws_connection_ok = True

    def feed(self, message):
        self.shepherd_interface.handle_ws_message(message)

    def on_full_state_received(self):
        self.events.append(('full_state',))

    def on_state_update_received(self, update_data):
        self.events.append(('update', update_data))

    def on_state_first_synced(self):
        self.events.append(('first_synced',))

    def on_new_session_loaded(self):
        self.events.append(('new_session',))


def read_fixture(name):
    with open(os.path.join(FIXTURES, name)) as f:
        return f.read()


@pytest.fixture
def state_xml():
    return read_fixture('state.xml')


@pytest.fixture
def app(state_xml):
    """An app synced with the fixture state (as if the backend had sent it)."""
    app = RecordingApp()
    app.feed('/full_state:7;' + state_xml)
    app.connection.sent.clear()
    app.events.clear()
    return app
