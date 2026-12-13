# Push navigation: plan

The diagram of the target is `push-navigation-new.svg` (the current one is `push-navigation.svg`).

## Target model

Two layers, managed separately in `ShepherdUI`:

- **The view** (display, encoders, upper row): one of Session, Mix, Track, Clip, Settings. Views can open nested
  panels (device and effect panels, Generate, Freesound...). In a nested panel, upper row button 1 is always Back
  (on a Push 3, the jog wheel moved left too).
- **The pads**: clips (Session), notes (Note button), or the clip's steps or notes (Clip). Note takes the pads without
  changing the view. Session or Clip pressed again gives the pads back to that view. Mix, Track and Settings don't
  use the pads: they keep the last layer (notes or clips). A plugin page that asks for the pads gets them only while it
  is open, and they go back to the last layer when it closes.

| View | Opened with | Pads | Notes |
|---|---|---|---|
| Session | Session (press: switch, hold: show while held) | Clips | Session again: playing clips / clip grid |
| Mix | Mix (press: switch, hold: show while held) | Last layer | One page: knobs set volume, Shift + knob sets pan |
| Track | A track button (Shift + track: track settings). Default when a session opens (track 1) | Last layer, or a plugin page's | Macro knobs, the chain on the upper row, then "+ Add effect". Audio tracks: input, recording settings |
| Clip | Clip (the selected track and scene's clip), Shift + pad in Session view | Steps or notes | Encoder 1 picks the clip. Clip menu merged in. Empty clips can be opened |
| Settings | Setup | Last layer | Shortcuts: long press Metronome (metronome section), Document on Push 3 (sessions) |

## Steps

1. **View and pad layers in `ShepherdUI`.** Replace the mix of `PushPadMode`, the page stack and the open panel with
   two values: `pushView` (session, mix, track, clip, settings) and `pushPads` (clips, notes, clip). Each view keeps a
   stack of nested panels; Back pops it. Session and Mix get the press / hold behaviour that Session has now (generalise
   `sessionPeek`). Opening a session selects track 1 and shows Track view.
2. **Back on button 1, everywhere.** A shared helper in `PushPage` reserves upper row button 1 for Back in nested
   panels, and maps the Push 3 jog wheel left to it. Device, Generate, Freesound, audio files and the source menu use it.
3. **Track view.** Merge `DevicePage` with the master knobs: macro knobs when no device is selected, the chain on the
   upper row, "+ Add effect" in the first free slot. Add Device on Push 2 and the double-arrow button on Push 3 open
   the source menu.
3b. **Track settings panel (Shift + track button).** Replaces the track menu: rename, colour, input monitoring, the
   other track menu actions, the source selector (None / Device / Audio, the same as Add Device) and, later, the MPE
   switch. A nested panel of Track view, with Back.
4. **Source menu: None / Device / Audio.** Device opens a second level: the plugins and Test synth. Remove Test synth
   as a top-level source, on the Push and in the app's TrackPanel (no state change: the source stays the same value).
   MPE per track goes in the track settings panel later.
5. **Mix view.** One page: volume on the knobs, pan with Shift. Remove the volume / pan toggle.
6. **Clip view.** Merge the clip menu into the clip editor's Push page: encoder 1 is the clip (switches clips), then
   length and the other settings; an empty clip shows "Empty clip" with the same controls. Freeze becomes an action
   here (Convert is no longer used). Copy and Paste (from the clip menu) go on its upper row: paste works on an
   empty clip too, as Clip view opens empty clips. Duplicate + pad, then pad, stays the quick copy in Session view. Its nested panels, with Back: Generate (MIDI clips), Load audio and Freesound (audio clips).
7. **Clip editor grid controls.** Remove view scale / view on the Push; keep grid size, and add "Lowest note" (or the
   first step row) that scrolls the pads, and the rectangle on the display follows it.
8. **Double, Delete and Record.**
   - Remove the virtual Double and Delete buttons.
   - Hold Double or Delete + a pad: only in Session view with clip pads; pressing the button shows a toast
     "Select a clip to double" / "Select a clip to delete".
   - In Clip view: they apply to the clip; Delete applies to the selected note if there is one.
   - Record outside Session view arms or disarms recording into the selected clip.
9. **Selection rectangle colour.** The rectangle moved with the jog wheel is drawn in the track's colour, or gray
   without a track.
9b. **Scene settings panel (Shift + scene button).** The scene page becomes a nested panel of Session view, with
   Back on button 1. Encoders: Scene, Length, Position (as now). Upper row: Back, Copy clips, Paste clips, Rename,
   Remove. Play, Stop clips, Duplicate and Clear clips go: the scene button, Stop + scene, Duplicate + scene and
   Delete + scene already do them.
10. **Shift instead of Select** (see below).
11. **Settings.** Add a metronome section (its volume); long press Metronome opens it; Document (Push 3) opens the
    sessions section.
12. **Docs and checks.** Update `docs/push.md`, retake the pictures in `docs/push` with `SHEPHERD_DEBUG_PUSH_PAGE`
    (rename its values to the new views), and update the debug hooks' list. Check on the simulator and a real Push 2 and
    Push 3.

Steps 1, 2 and 10 come first; the rest can follow in any order, one commit each.

## Decisions

- Pads in Mix, Track and Settings: the last layer (notes or clips). Plugin pages don't keep the pads after they close.
- Track menu: replaced by the track settings panel, opened with Shift + track button (step 3b).
- Clip button: the Push 2 and Push 3 Clip button is free outside the clip editor. In the clip editor it presses the
  editor's Generate button today (`ClipEditor::getPushActionButton ("clip")`, `ShepherdUI.cpp:2157`). That mapping
  goes: Clip opens Clip view (or gives it the pads back), and Generate is a panel on Clip view's upper row.
- Opening Clip view from a pad: Shift + pad, only in Session view with clip pads.

## Shift instead of Select

Select today, and what replaces it:

| Select + ... | Does now | Becomes |
|---|---|---|
| A pad (session) | The clip menu (`ShepherdUI.cpp:1678`) | Shift + pad: Clip view on that clip |
| A scene button | The scene page (`:1727`) | Shift + scene button: the scene settings panel (step 9b) |
| A track button | The track menu (`:1759`) | Shift + track button: the track settings panel |
| A pad (clip editor) | Adds or removes the note from the selection (`:1354`) | Shift + pad |
| Touching an encoder (device pages) | Assigns the parameter to a master knob (`PushPages.cpp:524`, `:1293`) | Shift + touch |
| Metronome | The setup's General tab (`:1808`) | A long press on Metronome |
| Select alone | Closes the page on top (menus, scene, device, mixer, setup, browse...) | Back (upper row button 1, or the jog wheel left on a Push 3), or switching view |
| Plugin pages | `modSelect` in the modifiers sent to plugins (`PushPages.cpp:1206`) | Never set; `modShift` stays. The protocol keeps the flag, so plugins still build |

Shift today, which must keep working next to the new uses: finer encoder steps, Shift + touch to tap a knob (setup
page) or to reset volume / pan (mixer), Shift + Undo (redo), Shift + Up / Down (a page of scenes), Shift + arrows in
the note pads (root note), Shift + Scale (previous scale), Shift + tempo encoder (meter), Shift + Stop (all clips),
Shift + Record (session recording), Shift + Setup / Mix (on the screen), Shift + Save (Save as), Shift while typing.

Conflicts to resolve:

- Shift + Record is the session recording, and plain Record outside Session view becomes arming the selected clip
  (step 8): keep both.
- Shift + touch already has two meanings (tap a knob in setup, reset in the mixer). In device pages it becomes
  "assign to a master knob": each page handles touch itself, so they don't clash, but the mixer's reset and the
  setup's tap should stay limited to those pages.
- Shift + pad in the note pads: not used today; leave it unused (Shift + pad opens Clip view only with clip pads).
- After this, Select has no use: it stays unlit and does nothing.
