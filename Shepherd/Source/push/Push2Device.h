/*
  ==============================================================================

    Push2Device.h

    Ableton Push 2 (or Push 3) as a controller of the native app, independent
    of how it is connected (its transports, there can be several at once): the
    Push 2 simulator window (macOS, see Push2SimulatorWindow) and a real Push
    (its MIDI ports and the USB display, see Push2Hardware).

    It speaks the Push 2 MIDI protocol (as push2-python and the Python
    controller did, see AbleTon's "Push 2 MIDI and Display Interface"):

    - Input: pads (notes 36..99), buttons (CCs), encoders (relative CCs, and
      touch notes 0..10; a Push 3's jog wheel is CC 70, its press CC 94 and its
      tilts left and right CCs 93 and 95, reported as Left and Right). They are
      reported with the callbacks.
    - Output: the colours of the pads and buttons as palette indices (note on
      / CC values; the MIDI channel is the LED animation). The palette is set
      with sysex messages when the transport connects: the colours of the app
      (ShepherdColours, and their darker1 and darker2 versions, as the Python
      controller did). Only what changed is sent, when a batch ends (flush).
    - The display: 960x160 frames, sent to the transports.
    - The pads' expression: a Push 2's pads are set to polyphonic aftertouch
      when it connects (each pad its own pressure). A Push 3 in MPE mode plays
      each pad on a channel of its own (2..16) with its pitch bend (sideways),
      CC74 (up and down) and channel pressure. Both are reported with
      onPadExpression. SHEPHERD_DEBUG_PUSH_MIDI=1 prints the Push's MIDI.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>

namespace Push2
{
    constexpr int displayWidth = 960, displayHeight = 160;

    // Buttons (CC numbers)
    enum Button
    {
        tapTempo = 3, metronome = 9, lowerRow1 = 20, master = 28, stop = 29, setup = 30, layout = 31, convert = 35,
        scene1_4 = 36, scene1_32t = 43, left = 44, right = 45, up = 46, down = 47, select = 48, shift = 49, note = 50,
        session = 51, addDevice = 52, addTrack = 53, octaveDown = 54, octaveUp = 55, repeat = 56, accent = 57, scale = 58,
        user = 59, mute = 60, solo = 61, pageLeft = 62, pageRight = 63, play = 85, record = 86, newButton = 87,
        duplicate = 88, automate = 89, fixedLength = 90, upperRow1 = 102, device = 110, browse = 111, mix = 112, clip = 113,
        quantize = 116, doubleLoop = 117, deleteButton = 118, undo = 119,
        // Push 3 only: pressing its jog wheel (tilting it left or right is reported as Left and Right), the session
        // display button, Capture, Files, Help, Save, Lock. (Its Add, Browse and New, CCs 32, 33 and 92, are reported
        // as addDevice, browse and newButton, and its tempo knob's press as tapTempo, see Push2Device::setPush3)
        jogPress = 94, sessionDisplay = 34, capture = 65, files = 80, help = 81, save = 82, lock = 83
    };

    /** CC of a scene button (scene 0 is the top one, 1/32t). */
    inline int sceneButton (int scene) { return scene1_32t - scene; }

    // Encoders: 0..7 the ones above the display, 8 master, 9 tempo, 10 swing (the ones with touch notes), 11 a Push 3's
    // jog wheel
    constexpr int numEncoders = 11;
    constexpr int masterEncoder = 8, tempoEncoder = 9, swingEncoder = 10, jogEncoder = 11;

    // LED animations (the MIDI channel of the colour messages)
    constexpr int animationStatic = 0, animationPulsingQuarter = 9, animationBlinkingQuarter = 14;
}


/** Where the Push 2 is: sends what the device produces. */
class Push2Transport
{
public:
    virtual ~Push2Transport() = default;
    virtual void sendMidi (const juce::MidiMessage& message) = 0;
    virtual void sendDisplayFrame (const juce::Image& frame) = 0;
    /** Called after a batch of messages (e.g. once per UI update). */
    virtual void flush() {}
};


class Push2Device
{
public:
    Push2Device();

    /** Connects a transport, or sends everything again to one connected (the palette and all the colours). */
    void addTransport (Push2Transport* transportToAdd);
    void removeTransport (Push2Transport* transportToRemove);
    bool isConnected() const { return ! transports.empty(); }

    // Input (message thread) ---------------------------------------------------------------------------------------
    void handleIncomingMidi (const juce::MidiMessage& message);

    std::function<void (int track, int scene, int velocity)> onPadPressed;  // Pads in the clip grid's layout
    std::function<void (int track, int scene)> onPadReleased;
    std::function<void (int cc)> onButtonPressed, onButtonReleased;
    std::function<void (int encoder, int increment)> onEncoderRotated;
    std::function<void (int encoder, bool touched)> onEncoderTouched;
    /** A pad's expression while it is pressed: pressure (0..127), glide (pitch bend, 0..16383, centre 8192) or slide
        (0..127). */
    enum class Expression { pressure, glide, slide };
    std::function<void (int track, int scene, Expression kind, int value)> onPadExpression;

    bool isButtonPressed (int cc) const { return pressedButtons.count (cc) > 0; }

    /** A Push 3 (set by the transport that knows it): its Add, Browse and New buttons are CCs 32, 33 and 92 (a Push
        2's Add Device, Browse and New: 52, 111 and 87), reported and lit as those of a Push 2; its tempo knob's press
        (15) is Tap tempo; its master knob's press (111) is not used. */
    void setPush3 (bool isPush3) { push3 = isPush3; }
    bool isPush3() const { return push3; }

    // Output -------------------------------------------------------------------------------------------------------
    /** Pads by track (column) and scene (row, 0 is the top one). Black: off. */
    void setPadColour (int track, int scene, juce::Colour colour, bool pulse = false);
    void setButtonColour (int cc, juce::Colour colour, bool pulse = false);
    void sendDisplayFrame (const juce::Image& frame);
    /** Ends a batch of changes: sends the colours that changed (the last ones set) and flushes the transports. */
    void flush();

    /** The palette index of a colour: the nearest of the palette's. */
    int paletteIndexFor (juce::Colour colour) const;
    const std::vector<juce::Colour>& getPalette() const { return palette; }

    static int padNote (int track, int scene) { return 92 + track - 8 * scene; }

private:
    void sendPalette();
    void sendColour (bool isPad, int number, int value, int channel);
    void sendMidi (const juce::MidiMessage& message);

    std::vector<Push2Transport*> transports;
    std::vector<juce::Colour> palette;
    mutable std::map<juce::uint32, int> paletteCache;
    std::map<int, std::pair<int, int>> sentPads, sentButtons;    // Note/CC -> (palette index, channel)
    std::map<int, std::pair<int, int>> wantedPads, wantedButtons;
    std::set<int> pressedButtons;
    std::array<int, 17> channelPad;  // MIDI channel (1..16) -> the pad note last pressed on it (-1: none)
    bool printMidi = false;
    bool push3 = false;
    int toPush3Button (int cc) const;  // A Push 2's CC as a Push 3's (the same if it isn't one of the three)
};
