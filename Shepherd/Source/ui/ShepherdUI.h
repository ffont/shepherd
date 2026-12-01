/*
  ==============================================================================

    ShepherdUI.h

    Native UI of Shepherd (macOS and iPad), laid out like the Push2 controller:

    - 8 endless knobs at the top. Their function depends on the page: in the
      session page, knob N changes the length of the clip playing in track N;
      in the setup page they set the tempo, meter, fixed length, fixed
      velocity, metronome, test synth, and save and load sessions (turn to
      choose the slot, tap the knob to save/load).
    - The simulated Push2 display (PushDisplay).
    - A button per track (select it; long press: input monitoring on/off).
    - The 8x8 clip grid (tracks in columns, scenes in rows) with the clip
      states of the Push2 pads, and a button per scene to play it.
    - Transport and action buttons: Play, Rec (tap: record on the selected
      track; hold or latch + tap a clip: record on/off in that clip),
      Metronome, Fixed length, Setup, and Delete, Double, Quantize and Undo
      (tap to latch, or hold, then tap a clip), Duplicate (scene).

    The UI reads the sequencer's state on the message thread and changes it
    with Sequencer::performAction (the same actions as the Push2 controller).

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "Sequencer.h"
#include "ShepherdModel.h"
#include "PushDisplay.h"


/** An endless rotary encoder: dragging up/down (or the mouse wheel) sends increments, tapping it calls onTap. */
class EncoderKnob : public juce::Component
{
public:
    std::function<void (int increment)> onIncrement;
    std::function<void()> onTap;

    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;

    static constexpr float pixelsPerStep = 8.0f;

private:
    void step (int increment);
    float lastY = 0.0f, accumulated = 0.0f;
    bool dragged = false;
    float angle = 0.0f;  // Visual feedback of the rotation (the encoder has no position)
};


/** A button with a "LED" colour (off: dark), like the Push2 buttons. It can pulse (cued states). */
class LedButton : public juce::Component
{
public:
    explicit LedButton (const juce::String& text = {}) : label (text) {}

    std::function<void()> onTap;        // Quick press (released before the long press time)
    std::function<void()> onLongPress;  // Held for longPressSeconds
    std::function<void (bool)> onPressedChanged;

    void setLabel (const juce::String& newLabel) { if (newLabel != label) { label = newLabel; repaint(); } }
    void setLed (juce::Colour newColour, bool shouldPulse = false);
    void setLabelColour (juce::Colour colour) { labelColour = colour; repaint(); }
    bool isPressed() const { return pressed; }

    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

    static constexpr double longPressSeconds = 0.5;

private:
    juce::String label;
    std::optional<juce::Colour> led;
    juce::Colour labelColour = ShepherdColours::white;
    bool pulse = false, pressed = false, longPressTriggered = false;
    double pressTime = 0.0;
    friend class ShepherdUI;
    void checkLongPress();
};


/** The 8x8 clip grid. */
class ClipGrid : public juce::Component
{
public:
    std::function<void (int track, int scene)> onPadTapped;
    std::function<void (int track, int scene)> onPadLongPressed;

    struct Pad
    {
        juce::Colour colour = ShepherdColours::black;
        bool pulse = false;
    };
    void setPads (const std::array<std::array<Pad, 8>, 8>& newPads, float newPulsePhase);  // [scene][track]

    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;
    void checkLongPresses();

private:
    juce::Point<int> padAt (juce::Point<float> position) const;  // (track, scene), -1 if none
    juce::Rectangle<float> padBounds (int track, int scene) const;

    std::array<std::array<Pad, 8>, 8> pads {};
    float pulsePhase = 0.0f;
    struct Touch { juce::Point<int> pad; double time = 0.0; bool longPressed = false; };
    std::map<int, Touch> touches;  // Per mouse source
};


class ShepherdUI : public juce::Component,
                   private juce::Timer
{
public:
    explicit ShepherdUI (Sequencer& sequencerToUse);
    ~ShepherdUI() override;

    void paint (juce::Graphics& g) override;
    void resized() override;

    /** Renders the UI to an image (debug snapshots). */
    juce::Image createSnapshot (float scale);

private:
    enum class Page { session, setup };

    void timerCallback() override;
    void update();
    std::array<PushDisplay::KnobInfo, 8> getSetupKnobs() const;
    void knobIncrement (int knob, int increment);
    void knobTapped (int knob);

    void padTapped (int track, int scene);
    void sceneTapped (int scene);
    void selectTrack (int track);
    void globalRecord();
    void notify (const juce::String& text) { display.showNotification (text); }

    /** Performs an action on a clip (with the track and clip UUIDs, and the extra parameters). */
    void clipAction (const juce::String& action, int track, int scene, juce::StringArray extra = {});
    juce::ValueTree state() const { return sequencer.getState(); }
    juce::ValueTree session() const { return ShepherdModel::getSession (state()); }

    // Modifier buttons: tap to latch them (until a clip is tapped), or hold them while tapping clips
    enum class Modifier { none, record, clear, doubleClip, quantize, undo };
    Modifier activeModifier() const;
    void modifierUsed();

    void setUpDebugHooks();

    Sequencer& sequencer;
    Page page = Page::session;
    int selectedTrack = 0, selectedScene = 0;
    int saveSlot = 0, loadSlot = 0;

    std::array<EncoderKnob, 8> knobs;
    PushDisplay display;
    std::array<LedButton, 8> trackButtons;
    ClipGrid grid;
    std::array<LedButton, 8> sceneButtons;
    LedButton playButton { "Play" }, recordButton { "Rec" }, metronomeButton { "Metro" }, fixedLengthButton { "Fixed" };
    LedButton setupButton { "Setup" }, clearButton { "Delete" }, doubleButton { "Double" }, quantizeButton { "Quantize" };
    LedButton undoButton { "Undo" }, duplicateButton { "Duplicate" };
    juce::Label tempoLabel, positionLabel;

    Modifier latchedModifier = Modifier::none;
    bool modifierUsedWhileHeld = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ShepherdUI)
};
