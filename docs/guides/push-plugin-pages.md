# Plugin pages on the Push

A plugin can give Shepherd its own **device page** for the Push: the page uses the 8 encoders, upper row buttons 3 to
8, the lower row and the display. Shepherd owns Back and Presets in the first two positions. Plugins without one get
the generic page, made from their parameters (see [Device pages](../push.md#device-pages) in the Push manual).

A page says what its controls are (knob titles and values, button labels and colours, lists) and draws what it
wants with a `juce::Graphics`, plus Shepherd's own widgets (knobs, sliders, labels, meters, waveforms, list rows),
so that it looks like the rest of Shepherd's pages. Shepherd shows the page, sends the plugin what the user does on
the Push, and asks it for a new frame when something changed, at most 30 times a second.

Pages are for JUCE plugins in any format (AU, AUv3, VST3, LV2), on all of Shepherd's platforms, including the iPad.

<img src="../../push/plugin-page.png" width="720"/>

*The page of the example plugin: its parameters on the knobs (drawn by the page as bars, the cutoff's with a mark
where an LFO has it now), the waves (the wave knob goes through them), and the filter's curve, which moves with the
LFO. The lower row still selects tracks.*

## Adding a page to a plugin

Copy two headers from Shepherd's repository into your plugin (they are MIT):

- `Shepherd/Source/push/pushui/PushUIProtocol.h`: the messages (plain C++17).
- `Shepherd/Source/push/pushui/client/ShepherdPushUI.h`: the helper (JUCE: `juce_audio_processors`,
  `juce_gui_basics`), which includes `../PushUIProtocol.h`.

Then write a page and give the processor a `PushUIExtension`:

```cpp
#include "client/ShepherdPushUI.h"
namespace pu = shepherd::pushui;

class MyPage : public pu::PushUIPage
{
public:
    explicit MyPage (MyProcessor& p) : processor (p) {}

    juce::String getName() override { return "My plugin"; }

    void getLayout (pu::Layout& layout) override
    {
        layout.knobs[0].parameter = 0;               // The plugin's parameter 0: Shepherd shows and turns it
        layout.knobs[1].title = "AMOUNT";            // The page's own knob
        layout.knobs[1].value = amount;              // 0..1
        layout.knobs[1].valueText = juce::String (juce::roundToInt (amount * 100)).toStdString() + "%";
        layout.upperRow[1] = { "Reset", 0xffffffffu, false, false };  // Upper row button 3
    }

    void paint (juce::Graphics& g, pu::PushCanvas& canvas) override
    {
        g.setColour (pu::PushCanvas::role (pu::roleTrack));         // The track's colour
        g.fillEllipse (500.0f, 40.0f, 60.0f, 60.0f);
    }

    void knobTurned (int knob, int increment, uint32_t modifiers) override
    {
        if (knob == 1)
            amount = juce::jlimit (0.0f, 1.0f, amount + increment * 0.01f);
    }

    void buttonPressed (int row, int index, bool, uint32_t) override
    {
        if (row == pu::rowUpper && index == 1)
            amount = 0.5f;
    }

private:
    MyProcessor& processor;
    float amount = 0.5f;
};

// In the processor
pu::PushUIExtension pushUI { [this] { return std::make_unique<MyPage> (*this); }, this };

void updateTrackProperties (const TrackProperties& properties) override
{
    pushUI.trackPropertiesChanged (properties);
}
```

The page is made when the user opens it and deleted when it closes. Its functions are called on the message thread.
After input (knobs, buttons...) Shepherd asks for a new frame; call `repaint()` when something else changed (the
plugin's state, an animation). With a processor given to `PushUIExtension`, a change of a parameter also gives a
new frame.

`examples/PushUIExample` in Shepherd's repository is a small synth with a page, built with CMake:

```bash
cd examples/PushUIExample
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
```

## The display

The display is 960 × 160 pixels. Its parts, in `PushCanvas`:

| Area | Where |
|---|---|
| `upperLabelArea (i)` | The labels of the upper row buttons, 18 pixels high (buttons 1 and 2, Back and Presets, are Shepherd's) |
| `bodyArea()` | The knobs and the rest, from 18 to 140 |
| `lowerLabelArea (i)` | The labels of the lower row buttons, from 140 |
| `part (i, top, bottom)` | The column of encoder i (120 pixels wide) |

By default Shepherd draws the labels of the buttons and the knobs from the layout, and the page's drawing goes over
them. A page that draws a region itself says so in `layout.regions` (`regionUpperLabels`, `regionBody`,
`regionLowerLabels`): Shepherd draws nothing there, and the page can use the canvas's widgets to draw it as Shepherd
would (`canvas.knob`, `upperLabel`, `lowerLabel`, `slider`, `meter`, `waveform`, `text`, `listRow`). The Back button
is always drawn over the page.

Colours can be Shepherd's style roles (`PushCanvas::role (pu::roleTrack)`, `roleAccent`, `roleText`,
`roleDimText`...), which Shepherd resolves when it draws: the track's colour is the colour of the track the plugin
is on.

Anything a `juce::Graphics` draws works: paths, gradients, text (glyphs are sent once per page), images (sent once,
as PNG) and transparency layers. Keep it to what changes: a frame is recorded each time the page is drawn.

## Controls

- **Knobs.** `layout.knobs[k].parameter` binds encoder k to one of the plugin's parameters: Shepherd shows it and
  turns it. Other knobs are the
  page's: it gets `knobTurned` and `knobTouched`, and sets their title, value and text. `bipolar` lights a knob
  from the middle; `modulation` (values 0..1, e.g. one per voice) shows where modulation has the value now, as dots
  (and, for a single value, a thin arc from the knob's value). Sliders (`canvas.slider`) take them too.
- **Buttons.** `layout.upperRow[1..6]` are upper row buttons 3 to 8. Leave index 0 free for Presets.
  `layout.lowerRow[0..7]` are the lower row (a label,
  the LED's colour, highlighted). With `layout.usesLowerRow = false` the lower row selects tracks again.
  `buttonPressed (row, index, pressed, modifiers)` gets their presses and releases (`pressed` false): `rowUpper`,
  `rowLower`, and with `layout.usesPageButtons`, `rowPageLeft`/`rowPageRight`. Modifiers: `modShift`, `modSelect`,
  `modDelete`.
- **Presets.** Set `layout.unusedProgramName` to omit programs with that name from the list.
- **Jog wheel** (`layout.usesJog`): `jogTurned`, and its press as `buttonPressed (rowJogPress...)`.
- **Pads** (`layout.usesPads`): `padPressed (column, row, velocity, pressed)` when one is pressed (with its velocity)
  and released; `layout.pads` sets their colours.
- **Frame rate**: `layout.frameRate`, 1 to 30 frames a second at most.

## Lists and tile grids

A list (or a grid of tiles) declared in `layout.lists` is kept by Shepherd: it scrolls it with an encoder
(`encoder` 0 to 7) or the jog wheel (`encoder` -1), skips headers, keeps it selected, and draws it where the page
calls `canvas.list (id)`. The page gets `listEvent (id, index, pressed)` when the selection changes, and when the
jog wheel is pressed on its list (pressed: true). `columns` 0 is a list, more is a grid of tiles (`colour` or a
picture, `image`: `canvas.imageId (image)`). Setting `selected` to another value moves the selection.

## Menus, text, confirmations

From any of the page's functions:

- `showMenu (requestId, title, items)`: a flat menu uses Shepherd's wrapping list selector. Turn an encoder or the
  jog wheel to browse and press Select or the jog wheel to choose. The answer is
  `requestResult (requestId, cancelled, itemId, {})`. Back cancels the selector. Menus with submenus use the upper-row
  buttons and send a result when an item is chosen.
- `askText (requestId, title, initialText)`: Shepherd's text entry; the answer has the text.
- `confirm (requestId, message, buttonLabel)`: a confirmation.
- `notify (message)`: a message shown for a moment.

## How Shepherd finds the page

When the user opens a plugin's device page, Shepherd tells the plugin where it is: it sets the plugin's track name
to `<track name> [shepherd-push-ui:<port>:<token>]` for a moment, and `PushUIExtension::trackPropertiesChanged`
connects to Shepherd on 127.0.0.1 (a `juce::InterprocessConnection`). Then the track name is set back. A plugin that
shows its track name can use `PushUIExtension::withoutMarker`. A plugin that doesn't connect within 3 seconds keeps
the generic page.

On macOS, a sandboxed plugin (AUv3) needs the `com.apple.security.network.client` entitlement.

The protocol itself (messages, fields, the display list's commands) is in `PushUIProtocol.h`: Shepherd and the
plugin say their version when the page opens, the lower one is used, and fields one side doesn't know are skipped.
