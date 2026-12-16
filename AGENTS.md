# Notes for agents working on Shepherd

Shepherd is a JUCE (v9) standalone app for macOS, Windows, Linux and iPad: a clip sequencer (MIDI and audio) with a native UI that
follows the Push 2 controller. See [README.md](README.md) for what it does. This file has the details useful when
changing it.

## Rules

- **Never commit `Shepherd/Source/freesound/FreesoundApiKey.h`** (git-ignored; it has the Freesound API credentials)
  and don't print its contents. `FreesoundApiKey.example.h` documents it.
- The state is modified **only on the message thread**. The audio thread and the message thread share the audio
  engine through a lock (`ShepherdHelpers::getEngineLock`): the audio thread holds it while it renders a block, the
  message thread while it changes engine objects (actions, timers, plugin swaps), or reads what the audio thread
  writes. After threading changes, run the ThreadSanitizer build with the stress hook (below).
- The UI changes the session only through `Sequencer::performAction`; a new feature that changes the session adds an
  action (address in `defines_shepherd.h`) and a pyshepherd method.
- Keep the UI working on both macOS and iPad (touch: long press stands for right click, no hover, multitouch). Mac-only
  code (Audio Units, mach calls, the Push 2 simulator's web view) is guarded, so that Windows and Linux still build.
- The repository is public: no secrets in it (credentials come from the git-ignored header, CMake options or GitHub
  secrets).
- Comments and docs: plain, short sentences that say what the code does (see the file headers in `Source/ui`).
- Commit messages end with a `Co-Authored-By:` line for the agent.

## Layout

```
Shepherd/                  The app (CMake: Shepherd/CMakeLists.txt)
  Source/                  Sequencer (state, actions, WebSocket server), Track, Clip, AudioClip, HardwareDevice,
                           TrackAudioEngine (instruments, effects, audio clips, mixing), Expression (MPE curves),
                           MpeConverter, MidiEffects (arpeggiator, harmonizer...: built-in effect types that process the track's MIDI,
                           from Sequencer::processMidiEffects), MusicalContext, Playhead, DeviceDefinitions (the controls of hardware
                           devices), ActionResult, defines_shepherd.h (state IDs, action addresses)
  Source/ui/               The native UI: ShepherdUI (the main component, debug hooks), ClipEditor (ClipGenerators: its generators), TrackPanel,
                           MixerPanel, KeyboardPanel, SetupPanel, PushPages (the Push's menus and pages),
                           FreesoundPanel, DefinitionEditor, AboutPanel, AssignMenus (the menus that assign a parameter to a macro
                           or a modulator, on the screen and the Push),
                           ShepherdWidgets (buttons, knobs, toast...), ShepherdModel (colours, read-only state views)
  Source/push/             Push 2 and Push 3 support (protocol, display renderer, PushPage: a page on the Push, the
                           real Push: its MIDI ports and its display over USB with IOKit, usbfs or WinUSB, simulator
                           window on macOS)
  Source/push/pushui/      Plugin pages on the Push: the protocol (PushUIProtocol.h), the display list Shepherd plays,
                           the connection (PushUIServer: plugins connect on 127.0.0.1), the demo page, and client/ShepherdPushUI.h
                           (the helper plugins include; MIT). DeviceUIPage (ui/PushPages) shows them
  Source/freesound/        Freesound client and OAuth login
  Source/common/           Fifo (SPSC queue), ReleasePool, ValueTreeObjectList
  Source/ios/              iPad-only code (audio file picker; PushDisplayDriver: the DriverKit extension of the Push
                           display, built and embedded by CMake for devices)
  Resources/               Icon (make_icon.py), Push 2 simulator page, images
  3rdParty/                JUCE, Simple-WebSocket-Server and asio (submodules), Signalsmith Stretch
  build_ios.sh             iPad build (Xcode project, simulator or device)
  make_release.sh          GitHub release: builds the macOS app here, the workflow adds the Windows and Linux builds
  linux/, windows/         Linux (also in Docker) and Windows release build scripts; linux/raspberrypi: the headless
                           setup of a Raspberry Pi (install.sh, systemd service, udev rule; in the Linux zips)
.github/workflows/         release-builds.yml: the Windows and Linux builds of a release
  Builds/, RaspberryPi/,
  Shepherd.jucer           Legacy (Projucer builds of the old backend)
examples/PushUIExample/    A small JUCE synth with a page on the Push (CMake), to try plugin pages
pyshepherd/                Python package to control Shepherd over WebSocket, with tests (pyshepherd/tests) and examples
legacy/                    The old README and the Python Push 2 controller (no longer maintained)
docs/                      The API documentation site (MkDocs, mkdocs.yml; GitHub Pages), the Push user manual (docs/push.md,
                           its display pictures in docs/push, taken with SHEPHERD_DEBUG_PUSH_PAGE) and screenshots (docs/app)
```

## Building

```bash
git submodule update --init Shepherd/3rdParty/JUCE Shepherd/3rdParty/Simple-WebSocket-Server Shepherd/3rdParty/asio
cd Shepherd
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug     # Run cmake -S again after adding source files
cmake --build build --target Shepherd
open build/Shepherd_artefacts/Debug/Shepherd.app

./build_ios.sh --simulator --install                      # iPad simulator (booted)
TEAM_ID=<team id> ./build_ios.sh --device --install       # Connected iPad (BUILD_DIR sets the build folder)
TEAM_ID=<team id> ./ota_ios.sh                            # Over the air, through Tailscale (see its header)
```

CMake options: `SHEPHERD_HEADLESS` (off; Linux: start without a window, the Push as the UI, as `--headless` or
`SHEPHERD_HEADLESS=1` do; `ShepherdHelpers::headless()`), `SHEPHERD_WS_SERVER` (on; the WebSocket server for pyshepherd), `SHEPHERD_IOS_PUSH_DRIVER` (on for
device builds, off for the simulator: the Push display's DriverKit extension in `Shepherd.app/SystemExtensions`, signed
with development profiles; `build_ios.sh` sets it), `SHEPHERD_IOS_INTER_APP_AUDIO` (on; off
to sign with free accounts or wildcard profiles, without third-party AUv3s), `SHEPHERD_FREESOUND_API_KEY` and
`SHEPHERD_FREESOUND_CLIENT_ID` (the Freesound credentials, instead of `FreesoundApiKey.h`; used by the release workflow).
Plugin formats: Audio Units on Apple, VST3 on Windows, VST3 and LV2 on Linux. Build folders configured before
`SHEPHERD_WS_SERVER` defaulted to on keep it off in their cache: reconfigure them with `-DSHEPHERD_WS_SERVER=ON`.

To install a macOS build over the one in `/Applications`, quit Shepherd, replace the bundle (`ditto`) and sign it
ad hoc (`codesign --force --deep -s - /Applications/Shepherd.app`).

## Releases

`Shepherd/make_release.sh <version>` (see its header; `--dry-run` builds and packages without publishing) builds the
universal macOS app, zips it to `Shepherd/dist`, creates the GitHub release `v<version>` and waits for the "Linux and
Windows release builds" workflow, which the published release starts: it builds Linux x86_64 and arm64 (Ubuntu 22.04)
and Windows x64, and uploads their zips to the release (it can also be run by hand, without a tag, to check the
builds). The workflow reads the Freesound credentials from the repository secrets `FREESOUND_API_KEY` and
`FREESOUND_CLIENT_ID` (without them the builds have no Freesound). The version is `project(Shepherd VERSION ...)` in
`CMakeLists.txt`.

## State and actions

The state is a `juce::ValueTree` (IDs in `defines_shepherd.h` and `TrackAudioIDs` in `TrackAudioEngine.h`):

```
STATE (settings)
  HARDWARE_DEVICES > HARDWARE_DEVICE          MIDI devices (hardwareDevices.json)
  SESSION (tempo, meter, scene names and lengths...)
    TRACK
      CLIP > SEQUENCE_EVENT                   type 0 MIDI, 1 note, 2 automation lane
      CLIP > STEP_ROW_LENGTH                  polymeter: a step sequencer row's length (note, steps)
      TRACK_AUDIO (no uuid) > AUDIO_EFFECT    instrument source, gain/pan/mute/solo, master knobs, modulators, effects
  AUDIO_DEVICE, MIDI_PORTS,                   read-only (not saved or undone): what can be chosen, as JSON
  DEVICE_DEFINITIONS, PLUGINS, RECORDING      properties (Sequencer::setInfoNodeProperty), for the UI and API clients
```

- Changes go through actions (`Sequencer::performAction`, addresses `ACTION_ADDRESS_*` in `defines_shepherd.h`), the
  same ones external controllers send over WebSocket (`/clip/editSequence` takes JSON: addEvent, editEvent,
  removeEvent, removeEvents).
- Polymeter (`Source/Polymeter.h`): with the clip property `polymeter` on, each row of the step sequencer loops at its
  own length (`STEP_ROW_LENGTH` children, set with `/clip/setStepRowLength`; rows without one, and notes outside the
  rows, use `clipLengthInBeats`). The clip loops when all rows line up again (`cycleLengthInBeats`, their least
  common multiple), or at `maxClipLengthInBeats` if that is shorter (always set: 64 bars by default, see
  `Clip::updatePolymeterLengths`): `polymeterLengthInBeats`, what
  `Clip::getLengthInBeats` returns (looping, launching, recording, freezing). The two computed lengths are read-only
  and not undo steps. In the sequence for the audio thread, each event's annotations have its row's `loopLength`:
  `Clip::processSlice` plays it at every repeat of that length. Polymeter clips can't be doubled.
- Frozen clips (`frozenAudioFile`, `frozenBpm`: the clip's tempo when frozen) play their audio, stretched in the
  background to the clip's tempo once the tempo stays the same for a moment (as audio clips that follow the tempo,
  `audioFollowTempo` and `audioBpm`; see `TrackAudioEngine::updateFreezing` and `updateAudioClips`). The clip
  actions that would need a frozen clip frozen again (notes, length, quantize, double, record) fail.
- Modulators (`Source/Modulators.h`): each track has 4 slots (`1` to `4`), each empty or an LFO, an envelope, steps, random, notes or an audio follower;
  their types, parameters and targets (controllers, with a depth -1..1; an effect's on/off is `fx:<uuid>:on`; another track's parameter `track:<uuid>/<controller>`) in the
  TRACK_AUDIO property `modulators` (JSON, by slot), set with `/track/setModulatorType`,
  `/track/setModulatorParameter`, `/track/setModulation` and `/track/removeModulation`. They run on the audio thread
  after the MIDI effects (`TrackAudioEngine::processModulators`, from `processTrackMidi`), and move their targets once all the tracks' have run (`applyModulation`, from `Sequencer::afterMidiEffects`; each target is on its own track's render, with its sources: track, slot, depth, which add up) and never write the state.
  Built-in effects read the modulated value (`AudioEffectModule::getParameter`; `getBaseParameter` is their own),
  CCs are added to the track's MIDI, and plugin parameters are set by the message thread (`applyPluginModulation`, at
  50 Hz as automation: setting them on the audio thread deadlocks with hosted Audio Units). A plugin parameter's own
  value is kept in its target (`ModTarget::base`): the UI shows it, and knobs, automation and the plugin's interface
  change it; the plugins' states are saved with their own values. A modulated on/off sets the effect's `modulatedOn`
  (`isOff()` is what the audio thread follows). The modulators' parameters are controllers too (`mod:1:rate`; a
  target's depth `mod:1:target:<n>`).
- Session recording (`Source/SessionRecorder.h`, owned by `TrackAudioEngine`): armed with `/recording/arm`, it records
  each time the transport plays (not counting in) until it stops, the mix after the master bus (EQ, volume and limiter:
  `/session/setMasterEffect`, the SESSION's `masterEffects`; no metronome or preview) and, with `/recording/setMultitrack`, each track after its gain and pan (not saved if completely silent), to 24-bit stereo WAV files in
  `/recording/setFolder` (default `recordings` in the session's folder; both kept in `backendSettings.json`). Writers are
  made ready (hidden temporary files) while armed, so the audio thread starts at the first block; `ThreadedWriter`s
  write to the disk in the background, so memory stays flat. The files get their names when a recording ends
  (`YYYYMMDD-HHMM <session name>[-n].wav`, `...-<track name>.wav`). The RECORDING node has its status, folder,
  multitrack and lastFiles.
- Clips are pasted (`/clip/paste`, `/clip/copyTo`, `/scene/paste`) only into tracks of their kind: a note clip in an
  audio track or an audio clip in another track fails (the UI shows the error), except a frozen note clip, whose
  frozen audio becomes an audio clip (`Sequencer::pasteClipCopy`).
- Session edits are undoable (snapshots, `Sequencer::commitSessionEdit`); volatile properties (playback, recording,
  plugin states) are left out (`isVolatileProperty`). Undo matches the clips by uuid (scenes added, removed, moved).
- Scenes are the clips at the same position in every track (1 to `MAX_NUM_SCENES`; new sessions have 8): added,
  removed, moved and duplicated (into a new scene after it) with `/scene/add`, `/scene/remove`, `/scene/move`,
  `/scene/duplicate`. Their names and lengths are JSON lists in the session (`sceneNames`, `sceneLengths`, kept in step
  by `Sequencer::insertSceneListEntries`...). A scene with a length, played with `/scene/play`, plays for that long from
  when it starts, then the next one plays, or the clips stop after the last one (`Sequencer::updateSceneFollow`, in the
  timer: it cues the next scene a bar before the end). A removed clip's notes playing get their note offs in the next
  slice (`Track::removeClipAt`).
- Note expression (`Expression.h`): `pressure`, `slide` and `glide` curves on notes as `time:value` points; lanes are
  type 2 events with a `controller` (`cc<n>`, `pitchBend`, `channelPressure`) and `points`.
- Plugin states are stored in the session when it is saved.
- Session files (`Sequencer.h`, "Session files"): a session is a folder with its name, `<name>/<name>.xml` (the SESSION
  `name` is the folder's; Save as is the only way to rename), with `freeze`, `audio_clips` and `recordings` (the
  default of the session recording). The session refers to its audio files by name (`Sequencer::findSessionAudioFile`,
  which also finds them in the old shared `audio` and `frozen` folders). A session not saved yet uses a working folder
  (`.unsaved/<id>` in the data location; its recordings go to `recordings` in the data location); saving in another
  folder copies the audio files. Saving deletes the files the session, its undo history and the copied clips don't use
  (not those changed in the last 2 minutes). Pasting a clip from another session copies its files. The STATE property
  `sessionFile` is the session's file. Recent sessions (macOS list) are `recentSessions` in `backendSettings.json`;
  on iPad the list is the `sessions` folder. At start, old sessions (`<name>.xml` in the data location) are moved to
  `sessions/<name>/` (`Sequencer::moveOldSessionsToSessionFolders`; the old files go to `old sessions`).
- Data location: `~/Documents/Shepherd` (macOS), the app's Documents folder (iPad): `sessions`, `hardwareDevices.json`,
  `backendSettings.json`, `device_definitions/<name>.json`, `deviceDefinitionAssignments.json`, `freesound.json`,
  `audioDeviceSettings.xml` (the audio device chosen last, with `/audio/setDevice`).

The WebSocket server (`ShepherdWebSocketsServer` in `Sequencer.h`) listens on 127.0.0.1, or on 0.0.0.0 if other
devices are allowed (About > Allow connections from external devices, saved as `allowOtherDevicesToConnect` in `backendSettings.json`; switching
restarts the server on the same port), on the first port from 8126 where nothing listens (each running instance has
its own; the About panel shows the address), at `ws://<host>:<port>/shepherd_coms/`. Its
handshake uses `Source/common/WebSocketCrypto.h` instead of OpenSSL (it must be included before `server_ws.hpp`).
Every state change is broadcast to the connected controllers as `/state_update` messages
(`propertyChanged`, `addedChild`, `removedChild`; a node without a uuid, `TRACK_AUDIO`, is named by its parent's) and
the full state is sent on `/get_state`; a reordered child is `movedChild` (parent, old and new index). A client that
wants the result of an action sends it as `#<id> /address:params`: it gets `/actionResult:<id>;<ok|error|started>;
<error text>;<result JSON>` (e.g. `{"event": "<uuid>"}`), on its connection only and after the state updates the
action caused. Long actions (freezing, loading plugins or audio files, the audio device) answer `started` and then
again with the same id when they finish. `performAction` returns an `ActionResult` (`Source/ActionResult.h`). The track audio actions (`/track/setGain`,
`/track/addEffect`...) are handled by `TrackAudioEngine` (`TrackAudioEngineActions.cpp`), which registers its handler
with the Sequencer; the UI calls them with `TrackAudioEngine::performTrackAction`. Keep pyshepherd
in step when the state or the actions change.

## Debug hooks (environment variables, macOS)

Run the app binary (`.../Shepherd.app/Contents/MacOS/Shepherd`) with:

- `SHEPHERD_DEBUG_DATA_LOCATION=<folder>`: uses that folder as the data location (sessions, settings), e.g. a copy of
  `~/Documents/Shepherd` to try changes that move or delete session files.
- `SHEPHERD_DEBUG_DEMO=1`: fills some clips with notes, plays scene 1 and starts the transport.
- `SHEPHERD_DEBUG_SNAPSHOT=<png>`: renders the UI to a PNG and quits, after `SHEPHERD_DEBUG_SNAPSHOT_DELAY` ms (default
  3000), at `SHEPHERD_DEBUG_SNAPSHOT_SCALE` (default 1). The Push 2 display is saved too, as `<name>-push2.png`. This
  is how to check UI changes (and to take the screenshots in `docs/app`, at scale 2).
- `SHEPHERD_DEBUG_PAGE=setup`, `SHEPHERD_DEBUG_MIXER=1`, `SHEPHERD_DEBUG_KEYBOARD=keys|4x4|16x8`: open those.
- `SHEPHERD_DEBUG_EDIT_CLIP=<track>,<scene>` (from 1): the clip editor; `SHEPHERD_DEBUG_EDIT_CLIP_STEPS=1` in step
  view, `SHEPHERD_DEBUG_EDIT_CLIP_GENERATOR=<n>` generates n times (`SHEPHERD_DEBUG_EDIT_CLIP_ALGORITHM=<name>[,<pattern>]` with that algorithm), `SHEPHERD_DEBUG_EDIT_CLIP_FX_NOTES=<types>` adds MIDI effects and shows the notes played, `SHEPHERD_DEBUG_EDIT_CLIP_NOTE=1|all` selects a note (all: all, moved).
- `SHEPHERD_DEBUG_TRACK_PANEL=<track>`: the track panel; `SHEPHERD_DEBUG_TRACK_INSTRUMENT=<plugin name>|synth`,
  `SHEPHERD_DEBUG_TRACK_EFFECTS=filter,delay,plugin:<name>`, `SHEPHERD_DEBUG_PLUGIN_UI=1` (sized with
  `SHEPHERD_DEBUG_PLUGIN_UI_SIZE=<w>x<h>`), `SHEPHERD_DEBUG_TRACK_MODULATOR=<slot>` (its modulator's card; with
  `SHEPHERD_DEBUG_PUSH_PAGE=modulators`, which sets some up).
- `SHEPHERD_DEBUG_MENU=clip|track|scene|tempo|record|assign`: a long-press menu or the tempo popup.
- `SHEPHERD_DEBUG_SCENES=<n>[,<first>]`: n scenes (scenes 1 and 2 with lengths), shown from scene `<first>`.
- `SHEPHERD_DEBUG_DEFINITION_EDITOR=<device>`: the device definition editor; `SHEPHERD_DEBUG_ABOUT=1`: the About panel.
- `SHEPHERD_DEBUG_PUSH_SIMULATOR=1`: the Push 2 simulator; `SHEPHERD_DEBUG_PUSH_TEST=1` presses some of its buttons.
  `SHEPHERD_DEBUG_PUSH_PAGE=session|grid|notes|scene|confirm|text|mix|track|device|modulators[:<page>[:<slot>[:<type>]]]|addeffect|deviceui|source|trackmenu|audioinput|clip|emptyclip|generate|browse|freesound|settings[:<tab>]` opens
  that page of the Push (for snapshots of its display); `SHEPHERD_DEBUG_PUSH_MIDI=1` prints the Push's MIDI.
  `deviceui` is track 1's device page (with `SHEPHERD_DEBUG_TRACK_INSTRUMENT`); `SHEPHERD_DEBUG_PUSH_UI=demo|demo-drawn`
  gives every plugin the demo page, `SHEPHERD_DEBUG_PUSH_UI_TEST=knobs|lists|menu|text|confirm` presses some of its
  controls.
  A real Push is used when Setup > Push is on (`pushEnabled` in `backendSettings.json`; the Push's
  ports are found by name, `Push2Hardware::findPushPort`; use `SHEPHERD_DEBUG_DATA_LOCATION` to try it without changing yours). Both can be connected at once (Push2Device
  sends to all its transports).
- `SHEPHERD_DEBUG_FREESOUND=<query>` (and `SHEPHERD_DEBUG_FREESOUND_SELECT=1|random`), `SHEPHERD_DEBUG_AUDIO_FILE`,
  `SHEPHERD_DEBUG_AUDIO_STRETCH`: audio clips and Freesound.
- `SHEPHERD_DEBUG_UNDO_TEST=1`, `SHEPHERD_DEBUG_FREEZE_TEST=1`, `SHEPHERD_DEBUG_AUTOMATION_TEST=1` (with the demo):
  print what they check.
- `SHEPHERD_DEBUG_STRESS=1`: random actions every 20 ms (`SHEPHERD_DEBUG_STRESS_SEED` sets the seed); its session
  recordings go to `Shepherd stress recordings` in the temporary folder.

They are read in `ShepherdUI::setUpDebugHooks` (the full list is in its comment). For a one-off check, add a temporary
hook there and remove it before committing.

## Testing

There are no C++ unit tests: check changes by building, with the debug hooks and snapshots, and with
ThreadSanitizer after threading changes:

```bash
cmake -S . -B build-tsan -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_CXX_FLAGS="-fsanitize=thread -fno-omit-frame-pointer" \
      -DCMAKE_C_FLAGS="-fsanitize=thread" -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=thread"
cmake --build build-tsan --target Shepherd
SHEPHERD_DEBUG_STRESS=1 SHEPHERD_DEBUG_DEMO=1 SHEPHERD_DEBUG_SNAPSHOT=/tmp/s.png SHEPHERD_DEBUG_SNAPSHOT_DELAY=60000 \
      ./build-tsan/Shepherd_artefacts/Debug/Shepherd.app/Contents/MacOS/Shepherd 2>&1 | grep -A30 ThreadSanitizer
```

pyshepherd's tests (from the repository root; they need only `pytest`, plus `websocket-client` for the live ones):

```bash
python -m pytest pyshepherd/tests
```

They build pyshepherd's objects from a fixture state, apply updates in the backend's wire format, and check the
messages it sends against the addresses in `defines_shepherd.h`. The tests in `test_live.py` run against a running
Shepherd (e.g. started with `SHEPHERD_DEBUG_DEMO=1`; `SHEPHERD_WS_PORT` sets the port, default 8126) and are skipped if
none is running; they change the session and put it back.

## API documentation

The site at https://ffont.github.io/shepherd/ is built from `docs/` with MkDocs (`mkdocs.yml`; the Python reference
comes from pyshepherd's docstrings) by the "API documentation" workflow (`.github/workflows/docs.yml`) on pushes to
main that change the docs, pyshepherd or `defines_shepherd.h`. A new action goes in `docs/reference/actions.md`
(`pyshepherd/tests/test_docs.py` fails otherwise), and the guides should show new features. To preview it:

```bash
pip install -r docs/requirements.txt
mkdocs serve            # http://127.0.0.1:8000/shepherd/
```

## Licenses

Shepherd is MIT. Anything added from elsewhere must have a compatible license, and be listed in the License section
of the README and in the licenses of the About panel (`Source/ui/AboutPanel.h`).
