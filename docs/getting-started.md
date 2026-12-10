# Getting started

## Install

pyshepherd is the `pyshepherd` folder of the [Shepherd repository](https://github.com/ffont/shepherd). It needs
Python 3.8 or later and [websocket-client](https://pypi.org/project/websocket-client/):

```bash
git clone https://github.com/ffont/shepherd.git
cd shepherd
pip install websocket-client
```

Run your scripts from the repository's root folder (or add it to `PYTHONPATH`), so that `import pyshepherd` finds the
package. [mido](https://pypi.org/project/mido/) is optional: `HardwareDevice.send_midi` takes its messages.

## Connect

Start Shepherd. Each running Shepherd listens for WebSocket connections on its own port: 8126, or the next free one
if another instance uses it. The About panel (tap the logo at the top left) shows the address, e.g.
`ws://localhost:8126/shepherd_coms/`.

Only scripts on the same machine can connect, unless you allow other devices in the About panel (Allow connections
from external devices: on). The address then has the machine's IP address, so you can control Shepherd, on a Mac or an iPad, from a
computer in the same network:

```python
App(ws_host='192.168.1.20', ws_port=8126).run()
```

## How a script runs

A script is a subclass of `ShepherdBackendControllerApp` with a `main()` method:

```python
from pyshepherd.pyshepherd import ShepherdBackendControllerApp, ShepherdActionError


class App(ShepherdBackendControllerApp):

    def main(self):
        session = self.session
        print('Connected to "{}" ({} tracks)'.format(session.name, len(session.tracks)))
        clip = session.tracks[0].clips[0]
        clip.clear()
        for i, note in enumerate([60, 64, 67, 72]):
            event = clip.add_sequence_note_event(note, 0.8, i * 0.5, 0.4)
            print('Added', event.uuid)
        clip.set_length(2.0)
        clip.play()
        session.play()
        session.set_bpm(100)
        try:
            session.load('A session that does not exist')
        except ShepherdActionError as e:
            print(e)


App(ws_host='localhost', ws_port=8126).run()
```

`run()` connects, waits until it has Shepherd's state (a `TimeoutError` after `timeout` seconds, 10 by default),
calls `main()` and disconnects when it returns. Pass `disconnect=False` to keep the connection open, e.g. to keep
following the state.

### Actions wait for their result

Every method that changes something sends an *action* to Shepherd and waits for its reply:

- When it returns, the local state already shows the change: after `clip.set_length(2.0)`,
  `clip.clip_length_in_beats` is `2.0`.
- Methods that create something return it: `add_sequence_note_event` returns the new `SequenceEvent`,
  `Track.add_effect` the new `AudioEffect`, `Session.load` the new `Session`.
- A failed action raises `ShepherdActionError`, with Shepherd's explanation (`/session/load: No session named ...`).
  `ShepherdConnectionError`, a subclass, means the connection was lost while waiting.
- No reply in time (5 seconds; 60 for long actions such as freezing a clip or loading a plugin) raises
  `TimeoutError`.

Pass `wait=False` to send an action without waiting (the method returns `None`). That is useful for something sent
many times a second, such as a parameter moved with a knob:

```python
for i in range(100):
    track.set_parameter('synth:cutoff', i / 100, wait=False)
```

### Following the state

The objects are updated as Shepherd's state changes, whoever changes it (your script, the interface, a Push 2...).
To react to changes, override the `on_...` methods of the app:

```python
class Monitor(ShepherdBackendControllerApp):

    def on_state_update_received(self, update):
        if update['updateType'] == 'propertyChanged' and update['propertyName'] == 'playing':
            element = update['affectedElement']
            print(type(element).__name__, getattr(element, 'name', ''), 'playing' if update['newValue'] else 'stopped')


app = Monitor()
app.run(disconnect=False)  # Keeps following the state until the script is stopped
```

These methods are called in the connection's thread: actions called from them are sent without waiting for their
result (a warning says so). Do the work that needs results in `main()`.

See [the state](guides/state.md) for what the objects are and how they are kept in sync.

## Examples

[api_examples.py](https://github.com/ffont/shepherd/blob/main/pyshepherd/examples/api_examples.py) has longer
examples: setting up the devices, a session with instruments and effects, and clips. Run them from the repository's
root folder, with Shepherd running:

```bash
python -m pyshepherd.examples.api_examples clips
```
