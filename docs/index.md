# Shepherd API

[Shepherd](https://github.com/ffont/shepherd) is a clip sequencer for MIDI and audio (macOS, Windows, Linux and
iPad). Everything you can do in its interface, you can also do from a script: play clips and scenes, write notes,
change the tempo, set up instruments and effects, record the session, and follow what happens as it plays.

![Shepherd's session view](app/session.png)

There are two ways to control it:

<div class="grid cards" markdown>

-   **pyshepherd (Python)**

    A Python package that keeps a copy of Shepherd's state in sync and gives you objects (`Session`, `Track`,
    `Clip`...) whose methods change it. Each method waits for Shepherd's reply and raises an error if the action
    fails.

    [Getting started](getting-started.md){ .md-button .md-button--primary }

-   **WebSocket (any language)**

    pyshepherd is built on a small text protocol over WebSocket: send an action such as
    `/clip/play:<track>;<clip>`, receive every change of the state as it happens.

    [The protocol](reference/protocol.md){ .md-button }

</div>

## A first script

```python
from pyshepherd.pyshepherd import ShepherdBackendControllerApp


class App(ShepherdBackendControllerApp):

    def main(self):
        clip = self.session.tracks[0].clips[0]
        clip.clear()
        for i, note in enumerate([60, 64, 67, 72]):
            clip.add_sequence_note_event(note, 0.8, i * 0.5, 0.4)  # Note, velocity, start, duration (beats)
        clip.set_length(2.0)
        clip.play()
        self.session.play()


App().run()
```

## What is in these docs

- [Getting started](getting-started.md): install pyshepherd, connect to Shepherd, and how scripts run.
- Guides: [the state](guides/state.md) and how it stays in sync, [clips and notes](guides/clips.md),
  [sessions and scenes](guides/sessions.md), [tracks, instruments and effects](guides/tracks.md), and
  [devices and the audio setup](guides/devices.md).
- Reference: the [Python API](reference/python.md), every [action](reference/actions.md) Shepherd understands, the
  [WebSocket protocol](reference/protocol.md) and the [state tree](reference/state.md).
