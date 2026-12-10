# WebSocket protocol

pyshepherd is a client of a small text protocol, which any WebSocket client can use. This page describes it, for
clients in other languages.

## Connecting

Shepherd's WebSocket server listens at `ws://<host>:<port>/shepherd_coms/`: on 127.0.0.1, or on all interfaces if
other devices are allowed (About panel > Allow connections from external devices), on port 8126 or the next free one (each running Shepherd has
its own; the About panel shows the address).

Every message is a text: an address, a colon, and the parameters separated by `;`.

```text
/address:parameter1;parameter2;...
```

A parameter that is JSON (e.g. a sequence) is sent as it is, even if it has `;` characters: Shepherd joins the
parameters again where it expects JSON. Other parameters can't have `;`.

## Sending actions

Send an [action](actions.md) as its address and parameters:

```text
/transport/setBpm:120
/clip/play:<track uuid>;<clip uuid>
/clip/editSequence:<track uuid>;<clip uuid>;{"action": "addEvent", "eventData": {"type": 1, "midiNote": 60, ...}}
```

Actions are done in the order they arrive. Without more, Shepherd doesn't reply: the client sees the result in the
state updates.

### Getting the result of an action

To know whether an action worked (and what it created), number it: `#<id>`, a space, then the message. The id is any
text without spaces, chosen by the client:

```text
#42 /clip/editSequence:<track uuid>;<clip uuid>;{"action": "addEvent", ...}
```

Shepherd replies, to this connection only, after the state updates the action caused:

```text
/actionResult:<id>;<status>;<error>;<result JSON>
```

| Field | |
| --- | --- |
| `id` | The id the client sent. |
| `status` | `ok`, `error`, or `started` for a long action. |
| `error` | Why it failed (empty if it didn't; it has no `;`). |
| `result` | A JSON object: `{}`, or what the action created, e.g. `{"event": "<uuid>"}`, `{"effect": "<uuid>"}`, `{"scene": 3}`. The rest of the message, so it may have `;`. |

Long actions (freezing a clip, loading a plugin or an audio file, changing the audio device) reply `started` first,
then again with the same id, `ok` or `error`, when they finish.

```text
#7 /clip/freeze:<track uuid>;<clip uuid>
/actionResult:7;started;;{}
...
/actionResult:7;ok;;{}
```

## The state

### The full state

```text
/get_state:full
```

Shepherd replies with the whole state as XML (on one line), after the id of the last update:

```text
/full_state:<update id>;<?xml version="1.0" encoding="UTF-8"?><STATE ...><SESSION ...>...</SESSION>...</STATE>
```

Its elements and their attributes are the nodes of the [state tree](state.md) and their properties.

### State updates

Every change of the state is sent to every connected client:

```text
/state_update:<type>;<update id>;<fields>
```

Update ids increase by one: a client that sees a gap has missed one, and should ask for the full state again.

| Type | Fields |
| --- | --- |
| `propertyChanged` | `<uuid>;<node type>;<property>;<new value>` |
| `addedChild` | `<parent uuid>;<parent type>;<index>;<the child as XML>` |
| `removedChild` | `<uuid>;<node type>` |
| `movedChild` | `<parent uuid>;<parent type>;<old index>;<new index>` |

The uuid names the node. A node without a uuid of its own is named by its parent's uuid and its type: `TRACK_AUDIO`
by its track's, and the read-only nodes (`AUDIO_DEVICE`, `MIDI_PORTS`, `DEVICE_DEFINITIONS`, `PLUGINS`, `RECORDING`)
by the `STATE`'s. A property's value is the rest of the message, so it may have `;` (a JSON list, for example). The child's XML
in `addedChild` may have `;` too.

```text
/state_update:propertyChanged;1532;8b1e...;CLIP;playing;1
/state_update:addedChild;1533;8b1e...;CLIP;4;<SEQUENCE_EVENT uuid="c90f..." type="1" midiNote="60" .../>
/state_update:removedChild;1534;c90f...;SEQUENCE_EVENT
/state_update:movedChild;1535;77aa...;TRACK_AUDIO;0;2
```

Properties that change while playing (`playheadPositionInBeats`, `barCount`...) are sent several times a second.

### Other messages

`/app_started:` is sent when Shepherd loads a session (when it starts, and when another session is loaded or a new
one started): the whole state changed, so ask for the full state again.

## A minimal client

In JavaScript, in a browser or Node.js:

```javascript
const ws = new WebSocket('ws://localhost:8126/shepherd_coms/');
const pending = new Map();
let nextId = 1;

function perform(address, ...parameters) {
  const id = String(nextId++);
  ws.send(`#${id} ${address}:${parameters.join(';')}`);
  return new Promise((resolve, reject) => pending.set(id, { resolve, reject }));
}

ws.onmessage = ({ data }) => {
  const address = data.slice(0, data.indexOf(':'));
  const body = data.slice(data.indexOf(':') + 1);
  if (address === '/actionResult') {
    const [id, status, error, ...json] = body.split(';');
    if (status === 'started') return;
    const action = pending.get(id);
    pending.delete(id);
    status === 'ok' ? action.resolve(JSON.parse(json.join(';') || '{}')) : action.reject(new Error(error));
  } else if (address === '/full_state') {
    const xml = body.slice(body.indexOf(';') + 1);
    console.log('State received', xml.length, 'characters');
  } else if (address === '/state_update') {
    console.log(body);
  }
};

ws.onopen = async () => {
  ws.send('/get_state:full');
  await perform('/transport/setBpm', 120);
  await perform('/scene/play', 0);
  await perform('/transport/play');
};
```
