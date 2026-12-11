# Shepherd

Shepherd is an **open source MIDI and audio sequencer** for **desktop computers (macOS, Windows and Linux) and
iPad**. I built it to learn how sequencers
work and to have an open, hackable environment to experiment with music sequencing. It works in an Ableton Live-like
style: a session is a grid of clips (tracks in columns, scenes in rows) that you trigger, record, edit and play
together, sending MIDI to your hardware synths or playing instrument plugins, and its interface follows the one
I designed for **Ableton's Push 2**. Shepherd works with a **Push 2 or Push 3 as a controller** (pads, buttons,
encoders and its display), both from the desktop app and from the iPad.

Shepherd started as a backend running on a Raspberry Pi with a Python controller for the Push 2. It is now a native
app with its own UI, which also drives the Push directly (see [legacy](#legacy)).

Shepherd is work in progress and will most likely never be finished. It is developed by
[Rita & Aurora](https://ritaandaurora.github.io/) and released under the **MIT** license (see [License](#license)).
I can't really provide support for it, but if anyone is trying to reuse it I'll be happy to help.

<p align="center">
<img src="docs/app/session.png" width="800"/>
</p>


## Features

- **Session grid** of 8 tracks by 8 scenes (more can be added, and scrolled), with Live-like clip and scene launching,
  scene lengths (a scene plays for its length, then the next one), fixed length recording, count in and metronome.
- **MIDI clips**: record from MIDI controllers or the on-screen keyboard, overdub, quantize, double, undo/redo, copy
  and paste clips and scenes.
- **Clip editor**: piano roll, step sequencer (with drum rows and polymeter: each row loops at its own length),
  per-note chance and micro timing, pattern and random generators.
- **Expression**: MPE input and output, per-note pressure, slide and glide curves, and automation lanes (CCs, pitch
  bend, plugin and effect parameters).
- **Instruments**: external MIDI devices (with definitions of their controls), plugins (Audio Units on macOS, AUv3 on
  iPad, VST3 on Windows and Linux) and a built-in test synth.
- **Audio tracks**: clips that record and play audio (with time stretching and pitch, optionally following the
  tempo), and sounds from [Freesound](https://freesound.org) (with their tempo).
- **Effects** per track (filter, EQ, delay, reverb, drive, compressor and plugins), a mixer (with the metronome's volume), and freezing clips to
  audio (stretched when the tempo changes).
- **Session recording** to WAV files while the session plays: the main mix and, optionally, each track (except
  the silent ones).
- **On-screen keyboard and pads**: piano, 4x4 drum pads and a melodic grid with scales, playable with expression.
- **8 knobs** at the top that follow what you are doing (clip settings, instrument parameters, assignable per track).
- **Ableton Push 2 or Push 3** as a controller, on desktop and iPad: pads, buttons, encoders and its display (see
  [below](#using-a-push-2-or-push-3-as-a-controller)). Plugins can have their own pages on it
  ([guide for plugin developers](https://ffont.github.io/shepherd/guides/push-plugin-pages/)).


## Screenshots

| | |
|---|---|
| <img src="docs/app/clip_editor.png"/> Clip editor (piano roll) | <img src="docs/app/step_sequencer.png"/> Clip editor (step sequencer) |
| <img src="docs/app/track_panel.png"/> Track panel: instrument and effects | <img src="docs/app/mixer.png"/> Mixer |
| <img src="docs/app/keyboard.png"/> On-screen pads (melodic grid) | |


## Installing

Download the zip for your system from the [releases](https://github.com/ffont/shepherd/releases) (the latest one is at
the top, under *Assets*):

- **macOS** (Apple Silicon and Intel, macOS 10.15 or newer): unzip `Shepherd.app` and move it to `/Applications`. The
  app is not notarized by Apple, so the first time macOS won't open it: open it, then allow it in *System Settings >
  Privacy & Security* (*Open Anyway*), or remove the quarantine attribute from a terminal:
  `xattr -dr com.apple.quarantine /Applications/Shepherd.app`.
- **Windows** (x64): unzip `Shepherd.exe` anywhere and run it. It is not signed, so Windows SmartScreen may warn the
  first time: click *More info > Run anyway*.
- **Linux** (x86_64 and arm64, built on Ubuntu 22.04: glibc 2.35 or newer): unzip `Shepherd` anywhere and run it. It
  needs a few libraries, on Ubuntu and Debian: `sudo apt install libasound2 libcurl4 libfreetype6 libfontconfig1`.

**iPad**: for now the only way is to build it yourself and install it from your Mac with Xcode (see
[Building](#building)). The plan is to have it in the App Store at some point.


## Building

You'll need CMake and Ninja, and Xcode on macOS (Visual Studio 2022 on Windows). Clone the repository with its submodules (JUCE, and Simple-WebSocket-Server and
asio for the WebSocket server):

```bash
git clone https://github.com/ffont/shepherd.git
cd shepherd
git submodule update --init Shepherd/3rdParty/JUCE Shepherd/3rdParty/Simple-WebSocket-Server Shepherd/3rdParty/asio
```

**macOS**:

```bash
cd Shepherd
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --target Shepherd
open build/Shepherd_artefacts/Release/Shepherd.app
```

**Windows and Linux**: the same commands (`Shepherd_artefacts/Release/Shepherd.exe` or `Shepherd`), or the scripts in
`Shepherd/windows` and `Shepherd/linux` (`linux/dependencies.txt` lists the packages Linux needs, and
`linux/build_in_docker.sh` builds it in an Ubuntu container).

**iPad** (the script generates the Xcode project, `build-ios/Shepherd.xcodeproj`, and can build and install the app):

```bash
cd Shepherd
TEAM_ID=<your Apple team id> ./build_ios.sh --device --install   # A connected iPad
./build_ios.sh --simulator --install                              # The iPad simulator
```

To find third-party AUv3 plugins the iPad app needs the Inter-App Audio entitlement, which free developer accounts
and wildcard provisioning profiles don't allow: with those, build with `CMAKE_ARGS=-DSHEPHERD_IOS_INTER_APP_AUDIO=OFF`
(only Apple's Audio Units are found then).

**Freesound**: to search and download sounds from Freesound, copy `Shepherd/Source/freesound/FreesoundApiKey.example.h`
to `FreesoundApiKey.h` and put the credentials of your [Freesound API application](https://freesound.org/apiv2/apply/)
in it. Without it, Shepherd builds without Freesound.


## Getting started

Shepherd keeps its settings in a `Shepherd` folder in your Documents folder (`~/Documents/Shepherd` on macOS), and in
the app's Documents folder on the iPad (visible in the Files app). Each session is a folder with its name and the audio
files it uses (frozen clips, audio clips, recordings), in its `sessions` folder (on macOS, anywhere you save it). New sessions have 8 tracks and 8 scenes; without any hardware, tracks can play
instrument plugins or the test synth.

Your MIDI devices are set up in **Setup** (the gear button): each output device is a synth that tracks can play
(its MIDI port and channel, standard MIDI or MPE, the audio inputs where its sound comes back in), and each input
device a controller to play and record with. Setup also has the audio device settings, the saved sessions and the
Freesound login.

A few things that help:

- Tap a clip to play it, tap a scene to play its clips. Long press a clip (or right click) for its menu.
- Long press a scene for its menu: its length (then the next scene plays after it, or the clips
  stop after the last one), move, duplicate, remove. "+ Add
  scene" adds one at the end; drag the scene buttons (or an empty pad), or scroll, to see the others.
- Tap the selected track's button to open its track panel (instrument, effects, gain).
- Delete, ×2, Quantize, Rec and Duplicate work while held: hold one and tap a clip (or a scene, for Duplicate).
- A tap on Rec records in the selected track's clip (another tap stops); Fix len sets the length of new recordings.
  An audio track records an audio input or another track (after its effects): choose it in its track panel.
- The small record button next to Save records the session: tapped, it blinks (armed), and each time the session
  plays it records until it stops, in a new file named with the date, time and session name (`20261209-1304 My
  session.wav`). Tap it again to stop. Long press it (or right click) to choose the folder (by default `recordings` in
  the Shepherd folder) and to include multitrack (also a file per track, `...-<track name>.wav`).


## Using a Push 2 or Push 3 as a controller

Shepherd's interface follows the Python controller I wrote for Ableton's Push 2, and the app speaks the Push 2 protocol
itself: its pads trigger and edit clips and play notes (melodic, rhythmic and slices modes), its encoders are the 8
knobs, the buttons do what the app's buttons do, and the clip editor turns the pads into a step sequencer. Its display
shows the clips playing (or the grid of clips, with Layout) and, in the clip editor, the notes and the knobs:

<p align="center">
<img src="docs/push/session.png" width="720"/><br/>
<img src="docs/push/session-grid.png" width="720"/><br/>
<img src="docs/push/midi-clip.png" width="720"/>
</p>

**The [Push user manual](docs/push.md)** explains every button, page and combination, with pictures of the display.

Almost everything the app's window does can be done from the Push alone. Pages open on its display over the clips
(Select closes one): their settings on the encoders, their choices in the upper row and, on some, their actions in the
lower row. **Session** always goes back to the session view: it closes the pages and the open panel (e.g. the clip
editor) and shows the clips on the pads (pressed again: the note pads, as Note). Held, it shows the session view only
while held: launch clips or scenes while playing notes, let go and the notes (or the page) come back. On a Push 3, the jog wheel picks
from lists: turn it to move through a menu's items, the scenes (in the session view: the selected scene; press to
play it), the devices of a track, the setup's sessions and devices, the Freesound results or the audio files, and
press it to choose (in the browsers: preview; Shift + press: load). It is a shortcut: on a Push 2 the same is done
with the buttons and encoders.

| On the Push | What it does |
|---|---|
| Select + Metronome | The setup's General tab: the 6th knob is the metronome's volume |
| Select + pad, scene button or track button | The clip's menu, the scene's page (length, position, play, duplicate, copy, paste, clear, rename, remove) or the track's menu, on the display |
| Duplicate + pad, then pad | Copies the clip there (Duplicate + scene button: duplicates the scene; a tap: the selected scene) |
| Convert + pad / Undo + pad | Freezes (or unfreezes) the clip / undoes the clip's last change |
| Stop + track or scene button, Shift + Stop | Stops their clips, all the clips |
| Mute or Solo + track button | Mutes or solos the track |
| Delete + scene button, New | Clears the scene (asks first), adds a scene after the selected one |
| Shift + Record | Arms the session recording |
| Layout (session view) | The display shows the grid of clips (8 scenes, their progress) or the clips playing; a Push 3's session display button too |
| Accent; a scene button held while the pads play notes | Fixed velocity (every note at 127; Accent blinks); note repeat at the rate printed on it (1/4 to 1/32t) |
| Device, Add Device, Browse | The track's instrument and effects (parameters on the encoders, a page at a time; Delete or Mute + effect removes or bypasses it, Shift + Left/Right moves it, Select + touch a knob assigns it to a master knob), add an effect, choose the instrument |
| Mix | Volume of each track (Mix again: pan), mute in the upper row, levels |
| Setup | General, Sessions (new, save, save as, load, delete), Recording, Devices, Audio, Network, Push (pad expression and curves), About |
| Files, Save (Push 3) | Setup > Sessions (again: closes it); saves the session (a name first if it has none; Shift + Save: save as) |
| Session display button, tempo knob press (Push 3) | Back to the session view (in it: the grid of clips or the clips playing); Tap tempo |
| Clip editor | The display shows all the notes under the knobs, with the pads' area; Page left/right (or the jog wheel): the previous or next note, the pads follow it; Shift + touch VIEW SCALE: fits the pads and the piano roll to the notes; Layout: steps or notes; Automate: the pads edit the selected note's expression (the EXPRESSION knob picks pressure, slide or glide) or an automation lane, and the display draws that curve; Select + pad: adds the note to the selection; Browse or Import from Freesound in audio clips |

Names are typed on the display, which shows the text and all the characters (a-z, A-Z, digits and symbols): turn
any of the first 7 encoders (or a Push 3's jog wheel) to select a character (Shift or Up/Down: a row at a time), then
Add (or press the jog wheel) to type it at the cursor. The 8th encoder and Left/Right (the jog wheel tilted) move
the cursor, Delete removes the character before it, and the upper row has suggestions. A session's name (Save as)
has only letters, digits and spaces, as it names the session's folder. Confirmations and menus asked from the Push
appear on its display, the ones asked from the window on the screen. The pads send their pressure (and slide and
glide, on a Push 3) as MPE to MPE instruments and as polyphonic aftertouch to the others (Setup > Push on the Push).

To use a **Push 2 or Push 3**, connect it with USB and turn on **Setup > Push > Use Push as controller**. Shepherd
finds the Push's User port by itself (also when the Push is connected later), and puts the Push in User mode, so Ableton Live can run at the same time
with its own port. The display is sent over USB at 60 frames per second on macOS, Linux,
Windows (not tested yet) and iPad. Ableton Live uses the display too while it is open: quit Live to use it in
Shepherd.

On **iPad** (with an M-series chip, iPadOS 16 or later), the display goes through a driver that comes with the app:
turn it on once in Shepherd's page of the iPad's Settings (Drivers), then connect the Push.
Builds of your own need development signing with your team (`build_ios.sh --device`); the driver's entitlements are
available for development, but distributing the app needs Apple's approval for them.

On **Linux**, your user needs access to the Push's USB device, e.g. with a udev rule
(`/etc/udev/rules.d/50-push.rules`, then unplug and plug it again):

```
SUBSYSTEM=="usb", ATTR{idVendor}=="2982", ATTR{idProduct}=="1967|1969", MODE="0666"
```

There is also a **Push 2 simulator** (View > Push 2 Simulator, on macOS), which works with or without a real Push. A
headless build of the app could also control a Push from a Raspberry Pi, as the earlier versions did. These are
screenshots of the earlier Python controller with a real Push 2, which the app's Push mode follows:

| | |
|---|---|
| <img src="docs/ss_session_mode_playing.png"/> Session mode | <img src="docs/ss_melodic_mode.png"/> Melodic mode |
| <img src="docs/ss_clip_edit.png"/> Clip edit mode | <img src="docs/ss_generator.png"/> Generator mode |


## Controlling Shepherd from Python

[pyshepherd](pyshepherd) is a Python package to write scripts that control Shepherd (play clips, edit their notes,
follow its state) through a WebSocket connection. **The [API documentation](https://ffont.github.io/shepherd/)** has
guides, the Python reference, every action, and the WebSocket protocol (for clients in other languages). Each running Shepherd listens for these connections on its own port
(8126, or the next free one if another instance uses it). The About panel (tap the logo) shows its address, e.g.
`ws://localhost:8126/shepherd_coms/`. Only scripts on the same machine can connect, unless you allow other devices
there (Allow connections from external devices: on): then the address has the machine's IP address, to control Shepherd (on a Mac or an
iPad) from a computer in the same network.

pyshepherd needs `websocket-client` (`pip install websocket-client`). This script, run from the repository's root
folder, writes an arpeggio in the first clip and plays it:

```python
from pyshepherd.pyshepherd import ShepherdBackendControllerApp, ShepherdActionError


class App(ShepherdBackendControllerApp):

    def main(self):
        session = self.session
        print('Connected to "{}" ({} tracks)'.format(session.name, len(session.tracks)))
        # Write an arpeggio in the first clip of the first track and play it
        clip = session.tracks[0].clips[0]
        clip.clear()
        for i, note in enumerate([60, 64, 67, 72]):
            event = clip.add_sequence_note_event(note, 0.8, i * 0.5, 0.4)  # Note, velocity, start, duration (beats)
            print('Added', event.uuid)
        clip.set_length(2.0)
        clip.play()
        session.play()
        session.set_bpm(100)
        try:
            session.load('A session that does not exist')
        except ShepherdActionError as e:
            print(e)


App(ws_host='localhost', ws_port=8126).run()  # The address in Shepherd's About panel
```

`run()` waits until the state is synced, calls `main()` and disconnects when it returns. Each method waits for
Shepherd's reply: when it returns, the local state already shows the change (methods that create something return
it), and a failed action raises `ShepherdActionError` (`TimeoutError` without a reply in time). `wait=False` sends
without waiting, e.g. for a parameter moved many times a second. After `Session.new` or `Session.load` (which return
the new session) the objects of the old session raise `StaleObjectError`. To follow the state, override
`on_state_update_received(update)`; its calls don't wait. See the [API documentation](https://ffont.github.io/shepherd/)
for what else it can do, [api_examples.py](pyshepherd/examples/api_examples.py) for longer examples (devices, a session
with instruments and effects, clips), and [AGENTS.md](AGENTS.md) for its tests.


## Legacy

The earlier versions of Shepherd (a backend for the Raspberry Pi, the Python Push 2 controller, their configuration
files and deployment) are documented in [legacy/README.md](legacy/README.md), and the controller is in
[legacy/Push2Controller](legacy/Push2Controller).


## License

Shepherd is released under the **MIT** open source license (see the [LICENSE](LICENSE) file), with its code available
at [https://github.com/ffont/shepherd](https://github.com/ffont/shepherd). It uses the following software, each under
its own license:

- [JUCE](https://juce.com) (v9), dual licensed under the AGPLv3 and the commercial JUCE licence (Starter, Indie or
  Pro). Builds distributed as closed binaries (e.g. through the App Store) use JUCE under a JUCE licence. JUCE bundles
  other libraries (zlib, HarfBuzz, SheenBidi, LunaSVG, PlutoVG, libpng, IJG JPEG, libwebp, FLAC, libogg, libvorbis,
  Opus, VST3 SDK, Audio Unit SDK, LV2...), listed with their licenses in `Shepherd/3rdParty/JUCE/JUCE.spdx.json`.
- [Signalsmith Stretch](https://github.com/Signalsmith-Audio/signalsmith-stretch) (MIT license), for time stretching
  and pitch shifting audio clips.
- [Simple-WebSocket-Server](https://gitlab.com/eidheim/Simple-WebSocket-Server) (MIT license) and
  [asio](https://github.com/chriskohlhoff/asio) (Boost Software License), for the WebSocket server (for pyshepherd).

Sounds downloaded from [Freesound](https://freesound.org) are licensed by their authors under Creative Commons
licenses, shown with each sound (attribution is required for CC BY and CC BY-NC sounds, and CC BY-NC sounds can't be
used commercially).
