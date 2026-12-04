# Shepherd (legacy README)

> This is the README of the earlier versions of Shepherd: a backend and a Python controller for the Push 2
> (`legacy/Push2Controller`), to run on a Raspberry Pi. Shepherd is now a native app for macOS and iPad: see the
> [main README](../README.md). Some parts of this file are out of date.

Shepherd is an **open source MIDI sequencer** which I built to learn how sequencers work and to have an open, hackeable
environment to experiment with music sequencing. Shepherd consists of a *backend* application written in C++ using JUCE 
which does the actual sequencing of the MIDI messages (see [Shepherd](/tree/main/Shepherd) folder in this repo), and a *controller* application (written in Python) which controls
the backend and provides a user interface. Bi-directional communication between the backend and the controller is 
achieved using Web Sockets. Even though in this repository we provide code to make it very easy to develop alternative
controller applications using Python (see below), these could be developed in any other language as long as they 
support Web Sockets for communication with the backend and implement the communication protocol to send/receive 
messages to/from the backend.

One of my main goals when starting to develop Shepherd was that it should be able to run on a **Raspberry Pi** (Rpi) and 
should be controllable from a hardware device that should serve as its user interface. In particular, I focused on using
**Ableton's Push2** as the user interface for Shepherd. In the past I developed a Python package to control Ableton's 
Push2, [push2-python](https://github.com/ffont/push2-python), therefore I developed a Python-based controller for 
Shepherd that uses Push2 as the user interface. That *controller script* is kept in this repository in the
[legacy/Push2Controller](/tree/main/legacy/Push2Controller) folder. To communicate with the backend, I implemented a
Python package, [pyshepherd](/tree/main/pyshepherd), which is used by Push2Controller, but that could be easily reuse by
other controller scripts interfacing with the backend.

**Update:** Shepherd is now a native app (macOS and iPad, see below) with its own UI, which also drives a Push 2
directly (its pads, buttons and display), so the Python Push2Controller is no longer needed: it is kept in the `legacy`
folder for reference, and so is the Raspberry Pi setup that runs it (a headless build of the app could control the
Push 2 on the Raspberry Pi instead). pyshepherd is still maintained (and tested) for scripts that control Shepherd
through its WebSocket server.

Shepherd is work in progress and will most likely be never finished. It is released under the **MIT** open source 
software license (see below) and I can't really provide support for it, but if anyone is trying to reuse it I'll be
happy to help.


## Shepherd Backend

The Shepherd backend implements a MIDI clip trigger system which works in an Ableton Live-like style. Shepherd *sessions* consist of a number of MIDI tracks and a number of scenes that must be defined when creating a new session (and can't be changed until a new session is loaded). This creates a *num tracks* * *num scenes* grid of MIDI clips that can be triggered independently, but only one clip per track can be played at the same time.

TODO: add more general information about the backend, block diagram, description of features


### Building the backend

The first step, common to all platforms, clone repository (with submodules):

```
git clone https://github.com/ffont/shepherd.git && cd shepherd && git submodule update --init
```

#### macOS

Before compiling, you'll need to install `openssl` (e.g. `brew install openssl`), as it is required for the backend.

Then you can compile the Shepherd backend from XCode (opening the XCode project in `Shepherd/Builds/MacOSX`), or from 
the terminal using `xcodebuild` command:

```
cd Shepherd/Builds/MacOSX
xcodebuild -arch 'x86_64' -configuration Release GCC_PREPROCESSOR_DEFINITIONS='$GCC_PREPROCESSOR_DEFINITIONS LLVM_LTO=NO'
```

Note that I'm not running an arm-based mac and I had to force-set the architecture in the build command 
(`-arch 'x86_64'`) to make it compile properly, not sure why...

If compiled from XCode, Shepherd will start running right after compilation, otherwise you can run it like:

```
cd Shepherd/Builds/MacOSX/build/Release/Shepherd.app/Contents/MacOS
./Shepherd
```

NOTE: If compiling in Debug mode (this is what XCode will do by default if you compile it from there), Shepherd backend
will open a window when running which will load the Push2 simulator implemented in Push2Controller (if available), but
this will not happen when running in Release mode.


#### Linux (including RaspberryPi running Raspbian)

Before compilation, you'll need to install [JUCE linux dependencies]( https://github.com/juce-framework/JUCE/blob/master/docs/Linux%20Dependencies.md
), and also `xvfb`, which is used to run Shepherd headlessly without any errors:

```
sudo apt update
sudo apt install libasound2-dev libjack-jackd2-dev \
    libcurl4-openssl-dev  \
    libfreetype6-dev \
    libx11-dev libxcomposite-dev libxcursor-dev libxcursor-dev libxext-dev libxinerama-dev libxrandr-dev libxrender-dev \
    libwebkit2gtk-4.0-dev \
    libglu1-mesa-dev mesa-common-dev
sudo apt-get install xvfb
```

Then, you can compile using `make`:

```
cd /home/pi/shepherd/Shepherd/Builds/LinuxMakefile
make CONFIG=Release -j4
```

Once compiled, you can run Shepherd backend like:

```
cd /home/pi/shepherd/Shepherd/Builds/LinuxMakefil/build/
./Shepherd
```


### Backend configuration files

Shepherd uses configuration files to set some general settings and, most importantly, to define a list of input/output
MIDI devices that will be accessible from the backend when running. In the context of Shepherd, these MIDI devices are
called *hardware devices* although this can include any type of devices that offers input/output MIDI ports, being it
a real hardware device or some software creating virtual MIDI ports. A `backendSettings.json` file and a 
`hardwareDevices.json` file should be placed in a 'Shepherd' folder in the user Documents folder 
(i.e. `~/Documents/Shepherd/`). Below are template to create these files.

#### backendSettings.json

This file is used to specify the MIDI devices that will be used to send metronome MIDI messages, to send MIDI clock
messages, and a special kind of MIDI clock syncing required to send tempo information to Ableton's push. This file
is **optional**, and if left blank then no metronome note messages and no MIDI clock data will be sent to any device.
This is how the `backendSettings.json` should look like:

```json
{
    "metronomeMidiDevice": "OUTPUT_MIDI_DEVICE_NAME",
    "metronomeMidiChannel": "MIDI_DEVICE_CHANNEL_FROM_1_TO_16",
    "midiDevicesToSendClockTo": ["OUTPUT_MIDI_DEVICE_NAME1", "OUTPUT_MIDI_DEVICE_NAME2", ...],
    "pushClockDeviceName": "OUTPUT_MIDI_DEVICE_NAME",
}
```

For example, in my Rpi-based setup, my `backendSettings.json` file looks like this: 

```json
{
    "metronomeMidiDevice": "ESI M4U eX MIDI 5",
    "metronomeMidiChannel": "16",
    "midiDevicesToSendClockTo": [],
    "pushClockDeviceName": "Ableton Push 2 MIDI 1",
}
```

#### hardwareDevices.json

In the native app, the devices can also be created and edited in the setup panel (Hardware devices), which saves
this file. This file **is mandatory** if you want Shepherd to be able to communicate with MIDI devices of any kind (which you
surely do as otherwise Shepherd is useless :)). Using this file you configure a number of input and  output 
*hardware devices* to which you give a name, indicate the corresponding MIDI port names and add some other extra info. 
This is how the `hardwareDevices.json` should look like:

```json
[
	{
            "type": "output",
            "name": "A GIVEN NAME",
	    "shortName": "A GIVEN NAME WHICH IS SHORTER",
	    "midiChannel": "MIDI_DEVICE_CHANNEL_TO_SEND_MESSAGES_TO_FROM_1_TO_16",
	    "midiOutputDeviceName": "OUTPUT_MIDI_DEVICE_NAME:"
	},{
            "type": "input",
            "name": "A GIVEN NAME",
	    "shortName": "A GIVEN NAME WHICH IS SHORTER",
	    "midiInputDeviceName": "INPUT_MIDI_DEVICE_NAME"
	},
	...
]
```

It can contain any number of input/output hardware devices. Here is an example `hardwareDevices.json` that I use in
my local development setup:

```json
[
	{
            "type": "output",
            "name": "Bus1 ch 1",
	    "shortName": "B1-1",
	    "midiChannel": 1,
	    "midiOutputDeviceName": "IAC Driver Bus 1"
	},{
            "type": "output",
            "name": "Bus1 ch 2",
	    "shortName": "B1-2",
	    "midiChannel": 2,
	    "midiOutputDeviceName": "IAC Driver Bus 1"
	},{
            "type": "output",
            "name": "Bus1 ch 3",
	    "shortName": "B1-3",
	    "midiChannel": 3,
	    "midiOutputDeviceName": "IAC Driver Bus 1"
	},{
            "type": "output",
            "name": "Bus1 ch 4",
	    "shortName": "B1-4",
	    "midiChannel": 4,
	    "midiOutputDeviceName": "IAC Driver Bus 1"
	},{
            "type": "output",
            "name": "Bus1 ch 5",
	    "shortName": "B1-5",
	    "midiChannel": 5,
	    "midiOutputDeviceName": "IAC Driver Bus 1"
	},{
            "type": "output",
            "name": "Bus1 ch 6",
	    "shortName": "B1-6",
	    "midiChannel": 6,
	    "midiOutputDeviceName": "IAC Driver Bus 1"
	},{
            "type": "output",
            "name": "Bus1 ch 7",
	    "shortName": "B1-7",
	    "midiChannel": 7,
	    "midiOutputDeviceName": "IAC Driver Bus 1"
	},{
            "type": "output",
            "name": "Bus1 ch 8",
	    "shortName": "B1-8",
	    "midiChannel": 8,
	    "midiOutputDeviceName": "IAC Driver Bus 1"
	},{
            "type": "input",
            "name": "Push",
	    "shortName": "Push",
	    "midiInputDeviceName": "Push2Simulator",
	    "controlChangeMessagesAreRelative": true,
	    "notesMapping": "-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1",
	    "controlChangeMapping": "-1,1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,64,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1"
	},{
            "type": "input",
            "name": "iConKeyboard",
	    "shortName": "iConKeyboard",
	    "midiInputDeviceName": "iCON iKEY V1.02"
	}
]
```


## Shepherd Controllers

### Native app (macOS and iPad)

`Shepherd/CMakeLists.txt` builds Shepherd as a standalone app with a native JUCE UI that reads and changes the
sequencer state directly (on the message thread, through `Sequencer::performAction`, the same actions that the Push2
controller sends). It does not need the Push2Controller or the WebSocket server. The UI follows the Push2 controller:

- A slim display at the top with what each knob does (title and value) and notifications, and below it 8 endless
  knobs (drag up/down or use the mouse wheel; tap to "press" them). In the session page, knob N changes the
  length of the clip playing in track N. In the setup page (Setup button) they set tempo, meter, fixed length, fixed
  velocity, metronome, and save/load a session (turn to pick the slot, tap to save or load). Setup also opens the
  setup panel (taller, from below the track buttons), with three columns: the saved sessions (newest first; New,
  Save and Save as with a name; each session has Load and Delete buttons, double tap it to load it, long press it to
  rename it); the hardware devices of `hardwareDevices.json` (+ Output and + Input add one; Edit, or double tap, sets
  its name, short name, MIDI port, channel, standard MIDI or MPE, and the audio inputs of an output or absolute or
  relative CCs of an input; Delete removes it; a green dot when its MIDI port is connected; the devices are created
  again when they change, and tracks follow a renamed device); and the audio settings (the audio device, its inputs
  and outputs, sample rate and buffer size). Tap the tempo
  or the meter below it (right of the display) for a popup to change the tempo (-10, -1, +1, +10, tap tempo) and the
  meter (beats per bar, - and +). Menus and popups are black, in the app's colours.
- Track buttons with the track's output device; the selected one is black, the others in the track colour, and a dot
  shows input monitoring. Tap: select the track (it also monitors its input); tap the selected track: open its
  track panel; long press on the screen: a menu (open the track panel, rename, input monitoring); long press on a
  Push: input monitoring on/off.
- The 8x8 clip grid (tracks in columns, scenes in rows, with the pad colours of the Push2 controller): each clip shows
  its notes, a playhead and its length. Long press a clip on the screen for a menu (play/stop, edit,
  record, double, quantize, undo, clear); on a Push, long press opens the clip editor. Scene buttons on the
  right (long press on the screen: play, stop, duplicate or clear the scene). Notifications also show as a toast over the grid.
- Buttons on the left (most with an icon), from the top: Setup, Metro, Fixed (cycles fixed lengths of 1 to 8 bars;
  long press: off), Delete, Double, Quantize and Undo (hold, or tap to latch, then tap a clip), Duplicate (scene), Keys,
  Mixer, Rec (tap to latch, or hold, then tap a clip: record on/off in that clip, whose track gets selected so that it
  plays the input; tap while clips record: stop recording) and Play (Stop while playing).
- Keys shows an on-screen keyboard over the bottom of the clip grid, as the other panels (one panel at a time; multitouch, velocity from where the key is touched). It is the
  "On-screen keyboard" MIDI input device: the selected track (which monitors its input) plays it, and clips recording
  record it. Its layout button switches between a piano keyboard (octave buttons), 4x4 drum pads (36 to 51 as the Push
  2 rhythmic mode, octave buttons move banks of 16) and Grid melodic pads (8 rows of square pads, as many columns as fit up to 16; rows a fourth apart as the Push 2 melodic
  mode, with root note and scale), and the panel is as tall as the layout needs. The notes the selected track is
  playing (its clips and its input) light up on the keys and pads, and on the Push 2 pads in its note modes.
- Clip editor (slides up from the bottom): the options of the Push2 clip edit mode on the knobs (clip: clip, length,
  quantization, BPM multiplier, view scale, grid, view; selected note: note, start, duration, micro time, chance,
  velocity; generator: algorithm and its parameters, tap the first knob to generate) and buttons (play, record,
  quantize, double, clear, undo, delete note, generate, grid; the button next to Close expands the editor up to right
  below the track buttons, and collapses it). Piano roll: tap an empty cell to add a note, tap a
  note to select it (tap again to unselect), double tap to delete it, drag it to move it, drag its edges to change
  its start and end; drag the empty area to scroll, pinch or scroll to zoom. Notes show their recorded expression
  (glide as a line following the pitch, pressure and slide as lines inside the note). Expression (button, or the 7th
  knob of a selected note) picks pressure, slide or glide to edit on the selected note: its points get handles
  (pressure and slide on a band above the note, glide in place, on the rows of the notes it bends to, snapping to whole
  semitones unless the grid is off); drag a handle to move it, tap next to the note to add a point, double tap a
  handle to delete it; its menu also clears the note's curves. Lanes shows an automation lane below the piano roll
  (control changes, pitch bend, channel pressure), edited the same way, and adds and deletes lanes.
- Track panel (slides up from the bottom), from left to right: the source, either the external device (its MIDI
  output and the audio inputs where its audio comes in; tap a CC knob's name to rename it in the device definition),
  the Test Synth (an oscillator, sine, triangle, saw or square, through a low-pass filter that the notes' pressure opens up
  to 3 octaves, with an ADSR envelope and pitch bend; its knobs below, and an MPE button: MPE, per-note pitch bend and
  pressure, or standard MIDI, the channel's pitch bend and polyphonic aftertouch as pressure) or an instrument plugin (Audio Units, AUv3 on iPad, with a
  button to show its UI and knobs for up to 8 of its parameters: the first 8, or the ones ticked in its "Parameters"
  menu); the effects (built-in filter, EQ, delay, reverb, drive and compressor, each with a visualization of what it
  does, and effect plugins; bypass, move, remove), scrolling horizontally when there are many; and the gain and a
  level meter. The audio device and its inputs and outputs are chosen in the Audio column of the setup panel. The EQ has 4 bands (low shelf,
  two peaks, high shelf): drag their handles on the curve to set frequency and gain, scroll or pinch for the Q.
  Plugin UIs open in their own window on the Mac (resizable if the plugin allows it); on the iPad they float over the
  app, drag their corner to resize them.
- Device definitions: "presets" of the external devices, the Python controller's files
  (`<data location>/device_definitions/<name>.json`: `midi_cc` sections with the names and CC numbers of the device's
  controls and value labels, `default_layout` for the pads). Each device uses the one chosen in its track panel (saved
  in `deviceDefinitionAssignments.json`) or, by default, the one named as its short name; without one, CC 0 to 127 in
  sections of 16. The track panel shows the device's definition (New creates a copy, or one with the generic CCs, to
  edit; Show reveals the file on macOS), its sections and pages, and knobs for its CCs.
- Mixer (slides up from the bottom): a strip per track (pan, mute, solo, volume fader and level meter; tap its name to
  open the track panel) and the master volume and output level. While it is open the knobs set the track volumes.
- Push 2 (for now, the Push 2 simulator: View > Push 2 Simulator, macOS only): the app is also controlled from a Push 2,
  as with the Python controller. Its buttons do what the window's buttons do (Play, Record, Metronome, Fixed Length,
  Setup, Delete, Double Loop, Quantize, Undo, Duplicate, Mix: Mixer; the lower row selects tracks; the scene buttons play
  scenes; Tap Tempo), its pads trigger and edit clips (long press), its encoders are the knobs (Shift + touch taps a
  knob), the tempo encoder sets the tempo (Shift: meter) and the master encoder the master volume. The upper row are the
  buttons of what is open (clip editor: play, record, quantize, double, clear, undo, delete note, generate; mixer: mute;
  setup page: save and load; otherwise: play/stop the clips of the selected scene), labelled on the display. Note plays
  notes with the pads (the selected track plays them, clips recording record them), cycling the modes of the Python
  controller: melodic (rows a fourth apart, the root note in the track colour and the scale's notes in white; Octave
  up/down, Shift: semitones; Scale changes the scale), rhythmic (a 4x4 drum grid and three more banks) and slices
  (groups of 16 notes; Octave moves them); Session goes back to the clips. Accent: fixed velocity on/off. While the clip
  editor is open, the pads are a step editor of the clip (as the Python controller's clip edit mode): 8 notes by 8 grid
  steps (shown on the piano roll); tap an empty pad to add a note, tap a note to remove it, long press it to edit it
  with the knobs; Up/Down and Left/Right move the pads over the clip; Double, Quantize, Delete, Record act on the clip
  and Clip opens the generator. While the pads play notes, the knobs control the selected track's instrument (as the
  Python controller's MIDI CC mode): the MIDI CCs of its external device, by sections (upper row) and pages of 8 (Page
  left/right), or the parameters of its instrument plugin. Its pads
  and buttons show the same colours, and its display shows the full Push 2 display of the Python controller (the clips
  playing with their notes and position, the knobs' values in the other pages, and the track names), which has more
  than the slim display of the window. The simulator (adapted from push2-python's) runs in a window of the app and speaks
  the Push 2 MIDI protocol with it; the display is served to it as an image.

The metronome (Metro button, and the count in) clicks in the app's audio output (higher on the first beat of the bar),
besides sending its MIDI notes to the `metronomeMidiDevice` of the settings file, if any.

New sessions have 8 tracks and 8 scenes. Without hardware, tracks make sound with instrument plugins;
`hardwareDevices.json` (in `~/Documents/Shepherd` on macOS and
in the app's Documents folder on iPad, which is visible in the Files app) adds real MIDI devices. Output devices can
have an `"audioInputChannels"` property (e.g. `"1-2"` or `"3"`): the audio interface inputs where their audio comes
in, mixed in the tracks that play them (a track can also choose its own inputs).

MPE: output devices (`"mpe": true` in `hardwareDevices.json`, or the MPE button next to the MIDI output device in the
track panel, which saves it there) and instrument plugins (the MPE button next to the plugin, saved with the session)
can receive the tracks' notes as MPE instead of standard MIDI. Each note then plays in a MIDI channel of its own (the
lower zone: master channel 1, notes in channels 2 to 16; the upper zone if the device's MIDI channel is 16, with
`"mpeMemberChannels"` to use fewer channels), with its pitch bend, timbre (CC74) and pressure reset before it starts;
polyphonic aftertouch becomes the pressure of the note's channel and the other messages (CCs, pitch bend) go to the
master channel. Switching MPE on sends the MPE Configuration Message (and switching it off ends the zone).

MPE input: input devices with `"mpe": true` in `hardwareDevices.json` (or that send an MPE Configuration Message) are
decoded into notes and their per-note expression (pitch bend, scaled from the controller's pitch bend range; pressure;
timbre, CC74); the messages of the master channel apply to all the notes. The tracks carry that expression with their
notes (as polyphonic aftertouch and private messages that never leave the app): MPE outputs get it in each note's
channel, standard MIDI outputs only what can be adapted (the pressure, as polyphonic aftertouch; per-note pitch bend
and timbre are dropped). The on-screen keyboard and pads
play expression too with their MPE button: Keys, drag a key up for pressure and left or right to bend it to the pitch
of the key under the finger; 4x4, where the pad is touched sets the slide (timbre, bottom to top) and the pressure (left
to right); Grid, drag left or right to bend to the pitch of the pad under the finger.

Recording expression: clips store it independently of MIDI (see `Expression.h`). Each note keeps curves of its
pressure (0 to 1), slide (0 to 1, 0.5 neutral) and glide (semitones), as points `time:value` (beats from the note's
start) in its `pressure`, `slide` and `glide` properties; the curves are simplified when the note ends (a ramp is 2
points). Control changes (with record automation on), pitch bend and channel pressure go to automation lanes:
`SEQUENCE_EVENT`s of type 2 (`automation`) with a `controller` (`cc<number>`, `pitchBend`, `channelPressure`) and
`points` (beats from the clip's start), one per controller; recording over a lane replaces what it had where new
values came in. When the clip plays, curves are interpolated and sampled (every 1/64 beat, when the MIDI value
changes): note curves become the track's per-note expression, so MPE outputs get pressure, slide and glide and
standard outputs only the pressure (polyphonic aftertouch); lanes become control changes, pitch bend and channel
pressure. `/clip/setSequence` and `/clip/editSequence` accept these properties too.

The tracks' audio (source, effects, gain) is stored in the session, in a `TRACK_AUDIO` child at the end of each
`TRACK` (plugin states are stored when the session is saved). The audio engine is `TrackAudioEngine`; the audio thread
and the message thread share the engine through a lock (`ShepherdHelpers::getEngineLock`): the audio thread holds it
while it renders a block, and the message thread while it changes engine objects (actions, timers, plugin swaps).

On iPad the app needs the Inter-App Audio entitlement to find the AUv3 plugins installed in the system (without it,
only Apple's Audio Units are found). Wildcard provisioning profiles and free developer accounts don't allow it: to sign
with them, build with `CMAKE_ARGS=-DSHEPHERD_IOS_INTER_APP_AUDIO=OFF` (no third-party AUv3s). The plugin list is
scanned again when a track panel opens.

Building (needs CMake and Ninja, and Xcode for the iPad):

```
git submodule update --init Shepherd/3rdParty/JUCE
cd Shepherd
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build --target Shepherd
open build/Shepherd_artefacts/Debug/Shepherd.app

./build_ios.sh --simulator --install                  # iPad simulator (booted)
TEAM_ID=<team id> ./build_ios.sh --device --install   # connected iPad
```

Debug hooks (environment variables): `SHEPHERD_DEBUG_DEMO=1` adds some clips with notes and starts playing,
`SHEPHERD_DEBUG_PAGE=setup` opens the setup page and panel, `SHEPHERD_DEBUG_MENU=clip|track|scene|tempo` opens a
long-press menu or the tempo popup, `SHEPHERD_DEBUG_SNAPSHOT=<png>` renders the UI to a PNG and quits
(after `SHEPHERD_DEBUG_SNAPSHOT_DELAY` ms, default 3000, and `SHEPHERD_DEBUG_SNAPSHOT_SCALE`),
`SHEPHERD_DEBUG_EDIT_CLIP=<track>,<scene>` opens the clip editor, `SHEPHERD_DEBUG_TRACK_PANEL=<track>` opens the track
panel (with `SHEPHERD_DEBUG_TRACK_INSTRUMENT=<plugin name>` or `synth` for the Test Synth and `SHEPHERD_DEBUG_TRACK_EFFECTS=filter,delay,plugin:<name>`),
`SHEPHERD_DEBUG_MIXER=1` opens the mixer, `SHEPHERD_DEBUG_PUSH_SIMULATOR=1` opens the Push 2 simulator (with
`SHEPHERD_DEBUG_SNAPSHOT`, the Push 2 display is saved too, as `<name>-push2.png`; `SHEPHERD_DEBUG_PUSH_TEST=1` checks the
link from the simulator page, pressing some of its buttons, and prints what it shows), `SHEPHERD_DEBUG_PLUGIN_UI=1` (with the track panel) shows the instrument's plugin UI
(sized with `SHEPHERD_DEBUG_PLUGIN_UI_SIZE=<w>x<h>`), `SHEPHERD_DEBUG_STRESS=1` performs random actions every 20 ms (clips, notes, tempo, effects, Apple's instrument
plugins, session loads; `SHEPHERD_DEBUG_STRESS_SEED` sets the seed).

ThreadSanitizer build (run it after threading changes, with the stress hook):

```
cmake -S . -B build-tsan -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_CXX_FLAGS="-fsanitize=thread -fno-omit-frame-pointer" \
      -DCMAKE_C_FLAGS="-fsanitize=thread" -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=thread"
cmake --build build-tsan --target Shepherd
SHEPHERD_DEBUG_STRESS=1 SHEPHERD_DEBUG_DEMO=1 SHEPHERD_DEBUG_SNAPSHOT=/tmp/s.png SHEPHERD_DEBUG_SNAPSHOT_DELAY=60000 \
      ./build-tsan/Shepherd_artefacts/Debug/Shepherd.app/Contents/MacOS/Shepherd 2>&1 | grep -A30 ThreadSanitizer
```

Not there yet: MIDI routing and device setup from the UI, per-track MIDI effects.

### Push2Controller (legacy)

**Legacy:** the native app drives the Push 2 itself; the Push2Controller is in `legacy/Push2Controller`, no longer
maintained, and needs a Shepherd built with the WebSocket server (see pyshepherd below).

The Push2Controller is a Python 3 script which interacts with the Shepherd backend and a Push2 device to provide the UI.
To run Shepherd Controller you'll need to install the Python requirements and simply run the app
(from `legacy/Push2Controller`):

```
pip install -r requirements.txt
python app.py
```
The Shepherd Controller app is based on 
[push2-python](https://github.com/ffont/push2-python). `push2-python` requires [pyusb](https://github.com/pyusb/pyusb) 
which is based in [libusb](https://libusb.info/). You'll most probably need to manually install `libusb` for your 
operative system if `pip install -r requirements.txt` does not do it for you. Moreover, to draw on Push2's screen, 
Push2Controller uses [`pycairo`](https://github.com/pygobject/pycairo) Python package. You'll most probably also 
need to install [`cairo`](https://www.cairographics.org/) if `pip install -r requirements.txt` does not do it for 
you (see [this page](https://pycairo.readthedocs.io/en/latest/getting_started.html) for info on that).

**NOTE**: if running Push2Controller in macOS, there seem to be compatibility issues with Python versions other than
3.8 so please use that Python version :).

Here are some screenshots of Push2Controller and Shepherd running using a real Push2 device:

<p align="center">
<img src="../docs/ss_session_mode_playing.png"/>
Session mode
</p>

<p align="center">
<img src="../docs/ss_melodic_mode.png"/>
Melodic mode
</p>

<p align="center">
<img src="../docs/ss_clip_edit.png"/>
Clip edit mode
</p>

<p align="center">
<img src="../docs/ss_note_edit.png"/>
Note edit mode
</p>

<p align="center">
<img src="../docs/ss_generator.png"/>
Generator mode
</p>




#### Local development with Push2 simulator

The Push2Controller script initializes a Push2 simulator that can be used for development without the actual Push2 
device being connected. While running the script, you can open the simulator by pointing your browser at `localhost:6128`.
If running the backend in Debug mode, a window will automatically be opened which will run a simple web browser loading
`localhost:6128` so you don't need to manually open your browser. Here is a screenshot of the simulator in action:

![simulator_screenshot](https://user-images.githubusercontent.com/478615/208401787-9c055069-9904-4f10-9cd1-6b065b762e37.png)


#### Push2Controller device definition files

TODO


### pyshepherd

A Pythong package independent of Push2Controller is provided to develop Python-based apps that interact with Shepherd's
backend. All you need to do is to create a class that inherits from `pyshepherd.ShepherdBackendControllerApp` and
implement some abstract methods. Below is an example of a very simple testing app. `pyshepherd`'s docstrings (and the
examples provided in Push2Controller) should hopefully be enough to get you started using `pyshepherd` and making your
own Shepherd controller script.

````python
from pyshepherd.pyshepherd import ShepherdBackendControllerApp
import time


class App(ShepherdBackendControllerApp):

    def on_state_first_synced(self):
        # Create new empty session when  we first sync with backend
        self.session.new(num_tracks=2, num_scenes=1)

    def on_new_session_loaded(self):
        # When the session has been loaded, add events to some clips and play them
        clip = self.session.tracks[0].clips[0]
        clip.clear()
        clip.add_sequence_note_event(60, 1.0, 0.0, 0.5)
        clip.add_sequence_note_event(61, 1.0, 0.5, 0.5)
        clip.add_sequence_note_event(62, 1.0, 1.0, 0.5)
        clip.add_sequence_note_event(63, 1.0, 1.5, 0.5)
        clip.set_length(2.0)
        clip.play()

        clip = self.session.tracks[1].clips[0]
        clip.clear()
        clip.add_sequence_note_event(62, 1.0, 0.0, 0.5)
        clip.add_sequence_note_event(64, 1.0, 0.5, 0.5)
        clip.add_sequence_note_event(66, 1.0, 1.0, 0.5)
        clip.set_length(1.5)
        clip.play()

        self.session.play()

    def on_state_update_received(self, update_data):
        # Here we print state updates from Shepherd backend just to give an idea of the type of information that
        # is being exchanged
        print(update_data)

    def __init__(self, *args, **kwargs):
        super().__init__(*args, **kwargs)
        try:
            while True:
                time.sleep(1)
        except KeyboardInterrupt:
            if self.session is not None:
                self.session.stop()


if __name__ == "__main__":
    # Start the app and indicate a port in which the "state debugger" should run. While your app is running, point your
    # browser to http://localhost:5100 to see the whole Shepherd backend state as it has been synced with your 
    # controller script and converted to Python objects. This shows all the state information that is available to
    # the controller script and that can be used to provide the user interface.
    app = App(debugger_port=5100)
````

The native app is built without the WebSocket server that pyshepherd connects to (port 8126). To use pyshepherd with
it, build it with the server on (it needs OpenSSL, e.g. `brew install openssl`):

```bash
cmake -S Shepherd -B Shepherd/build-ws -DSHEPHERD_WS_SERVER=ON -DOPENSSL_ROOT_DIR=$(brew --prefix openssl)
cmake --build Shepherd/build-ws --target Shepherd
```

pyshepherd itself only needs the Python standard library, plus `websocket-client` to connect (and `flask` for the
state debugger, `mido` to send MIDI messages).

#### pyshepherd tests

The tests in `pyshepherd/tests` check that pyshepherd understands Shepherd's state and its updates, and that the
messages it sends are ones Shepherd knows (read from the backend's source code). Run them from the repository root:

```bash
pip install pytest websocket-client
python -m pytest pyshepherd/tests
```

The tests in `test_live.py` run against a running Shepherd built with the WebSocket server (see above), and are skipped
if none is running (`SHEPHERD_WS_PORT` sets the port, 8126 by default). They change the session and put it back as it
was (they add notes to an empty clip, change the tempo...), but leave steps in its undo history: run them with a session
you don't mind, e.g. starting Shepherd with `SHEPHERD_DEBUG_DEMO=1`.


## Deploying Shepherd backend and Push2Controller in a Raspberry Pi (legacy)

**NOTE**: All instructions below assume you have ssh connection with the Raspberry Pi. Here are the instructions 
for [enabling ssh](https://www.raspberrypi.org/documentation/remote-access/ssh/) on the Pi. Here are instructions 
for [setting up wifi networks](https://www.raspberrypi.org/documentation/configuration/wireless/wireless-cli.md). 
Also, here are instructions for [changing the hostname](https://thepihut.com/blogs/raspberry-pi-tutorials/19668676-renaming-your-raspberry-pi-the-hostname) 
of the Pi so for example you can access it like `ssh pi@shepherd`.

### Deploying Shepherd backend on Raspberry Pi

To run Shepherd on the Rapsberry Pi you need yo use `xvfb` to avoid window errors. This needs to be revised as this dependency can probably be removed quite easily. Use the following command to use Shepherd:

```
xvfb-run -a /home/pi/shepherd/Shepherd/Builds/LinuxMakefile/build/Shepherd
```

Alternatively, install following `systemd` service at `/lib/systemd/system/shepherd.service` (change paths is accordingly):

```
[Unit]
Description=shepherd
After=network-online.target

[Service]
Type=simple
WorkingDirectory=/home/pi/shepherd/
ExecStart=xvfb-run -a /home/pi/shepherd/Shepherd/Builds/LinuxMakefile/build/Shepherd
User=pi

[Install]
WantedBy=multi-user.target
```

Then you can enable the service...

```
sudo systemctl enable shepherd
```

...and start/stop/restart it with:

```
sudo systemctl start shepherd
sudo systemctl stop shepherd
sudo systemctl restart shepherd
```

Using that service configured, Shepherd will automatically be started after Raspberry Pi boots.

When running as a servie, check stdout with:

```
sudo journalctl -fu shepherd
```

### Deploying Push2Controller on Raspberry Pi

To run Shepherd Controller on the Rapsberry Pi you need to install Python requirements as described above. Then, a `systemd` service should be configured so that Shepherd Controller is run together with Shepherd. Create a file at `/lib/systemd/system/shepherd_cotroller.service` (change paths is accordingly):

These are instructions to get Shepherd Controller running on a Rapsberry Pi and load at startup. 

1. Install system dependencies
```
sudo apt-get update && sudo apt-get install -y libusb-1.0-0-dev libcairo2-dev python3 python3-pip git libasound2-dev libatlas-base-dev
```

2. Clone the app repository
```
git clone https://github.com/ffont/shepherd.git
```

3. Install Python dependencies
```
cd shepherd/legacy/Push2Controller
pip3 install -r requirements.txt
```

4. Configure permissions for using libusb without sudo (untested with these specific commands, but should work)

Create a file in `/etc/udev/rules.d/50-push2.rules`...

    sudo nano /etc/udev/rules.d/50-push2.rules

...with these contents:

    add file contents: SUBSYSTEM=="usb", ATTR{idVendor}=="2982", ATTR{idProduct}=="1967", GROUP="audio"

Then run:

    sudo udevadm control --reload-rules
    sudo udevadm trigger


5. Configure Python script to run at startup:

Create file...

    sudo nano /lib/systemd/system/shepherd_controller.service

...with these contents:

```
[Unit]
Description=shepherd_controller
After=network-online.target

[Service]
WorkingDirectory=/home/pi/shepherd/legacy/Push2Controller
ExecStart=/usr/bin/python3 app.py                                                
StandardOutput=syslog
User=pi
Restart=always
RestartSec=3

[Install]
WantedBy=multi-user.target
```

Then you can enable the service...

```
sudo systemctl enable shepherd_controller
```

...and start/stop/restart it with:

```
sudo systemctl start shepherd_controller
sudo systemctl stop shepherd_controller
sudo systemctl restart shepherd_controller
```

Using that service configured, Shepherd Controller will automatically be started after Raspberry Pi boots.

When running as a servie, check stdout with:

```
sudo journalctl -fu shepherd_controller
```


## License

Shepherd is released under the **MIT** open source software license 
(see [LICENSE](https://github.com/ffont/shepherd/blob/main/LICENSE) file) with the code being available 
at [https://github.com/ffont/shepherd](https://github.com/ffont/shepherd). Shepherd uses the following software
libraries, each under its own license:

* [JUCE](https://juce.com) (v9), dual licensed under the AGPLv3 and the commercial JUCE licence (Starter, Indie or Pro).
  Builds distributed as closed binaries (e.g. through the App Store) use JUCE under a JUCE licence. JUCE bundles other
  libraries (zlib, HarfBuzz, SheenBidi, LunaSVG, PlutoVG, libpng, IJG JPEG, libwebp, FLAC, libogg, libvorbis, Opus,
  VST3 SDK, Audio Unit SDK, LV2...), listed with their licenses in `Shepherd/3rdParty/JUCE/JUCE.spdx.json`.
* [Signalsmith Stretch](https://github.com/Signalsmith-Audio/signalsmith-stretch), available under MIT license.
* [asio](https://github.com/chriskohlhoff/asio), available under Boost Software License ([@f0a1e1c](https://github.com/chriskohlhoff/asio/tree/f0a1e1c7c0387ad16358c81eb52528f190df625c)) - Used by the WebSocket server (for the Python controllers)
* [Simple-WebSocket-Server](https://gitlab.com/eidheim/Simple-WebSocket-Server), available under MIT license ([@293a407](https://gitlab.com/eidheim/Simple-WebSocket-Server/-/tree/293a407f39fe50e285c8599b3d98a7da25371d20)) - Used by the WebSocket server (for the Python controllers)
* [source](https://github.com/ffont/source), available under GPLv3 license ([@ae89f3a](https://github.com/ffont/source/commit/ae89f3a8d48f461a5045fa45ed256637c62825ca)) - Only required if enabling the "sampler" mode (builds with it are GPLv3)
* [ff_meters](https://github.com/ffAudio/ff_meters), available under BSD 3 clause license ([@968bb8e](https://github.com/ffAudio/ff_meters/tree/968bb8e00c5e47aaf18b388341493edc771a088f)) - Only required if enabling the "sampler" mode

Sounds downloaded from [Freesound](https://freesound.org) are licensed by their authors under Creative Commons licenses.
