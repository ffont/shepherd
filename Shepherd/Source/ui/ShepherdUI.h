/*
  ==============================================================================

    ShepherdUI.h

    Native UI of Shepherd (macOS and iPad), laid out like the Push2 controller:

    - 8 endless knobs at the top and, below them, a slim display with what each
      knob does (title and value). In the session page, knob N changes the
      length of the clip playing in track N; in the setup page they set the
      tempo, meter, fixed length, fixed velocity, metronome, test synth, and
      save and load sessions (turn to choose the slot, tap the knob to
      save/load). The clip editor uses them for its clip, note and generator
      settings.
    - A button per track: its name and output, a dot if it monitors its input,
      the selected one in black. Tap: select it (and monitor its input), tap
      the selected one: open the track panel. Long press: input monitoring.
    - The 8x8 clip grid (tracks in columns, scenes in rows) with the clip
      states of the Push2 pads, the notes of each clip, a playhead and the
      length; and a button per scene to play it. Long press a clip to edit it.
    - Transport and action buttons: Play, Rec (tap to latch, or hold, then
      tap a clip: record on/off in that clip; tap while recording: stop
      recording), Metronome, Fixed length, Setup, and Delete, Double,
      Quantize and Undo (tap to latch, or hold, then tap a clip), Duplicate
      (scene), Keys (on-screen keyboard) and Mixer.
    - Panels that slide up from the bottom: the clip editor, the track
      panel (output, instrument plugin, effects, gain and level) and the
      mixer (volume, pan, mute, solo and level of each track, and the master
      volume and level).

    The UI reads the sequencer's state on the message thread and changes it
    with Sequencer::performAction (the same actions as the Push2 controller).

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "Sequencer.h"
#include "ShepherdModel.h"
#include "ShepherdWidgets.h"
#include "PushDisplay.h"
#include "ClipEditor.h"
#include "TrackPanel.h"
#include "KeyboardPanel.h"
#include "MixerPanel.h"


/** The 8x8 clip grid. Each pad shows the clip's state colour, its notes, a playhead and its length. */
class ClipGrid : public juce::Component
{
public:
    std::function<void (int track, int scene)> onPadTapped;
    std::function<void (int track, int scene)> onPadLongPressed;

    struct Pad
    {
        juce::Colour colour = ShepherdColours::black;  // Black: empty
        juce::Colour noteColour = ShepherdColours::white;
        bool pulse = false, playing = false, editing = false;
        double length = 0.0, playhead = 0.0;
        std::vector<NoteInfo> notes;
    };
    void setPads (std::array<std::array<Pad, 8>, 8>&& newPads, float newPulsePhase);  // [scene][track]

    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;
    void checkLongPresses();

    juce::Rectangle<float> padBounds (int track, int scene) const;

private:
    juce::Point<int> padAt (juce::Point<float> position) const;  // (track, scene), -1 if none
    void paintPad (juce::Graphics& g, const Pad& pad, juce::Rectangle<float> bounds, float pulse) const;

    std::array<std::array<Pad, 8>, 8> pads {};
    float pulsePhase = 0.0f;
    struct Touch { juce::Point<int> pad; double time = 0.0; bool longPressed = false; };
    std::map<int, Touch> touches;  // Per mouse source
};


class ShepherdUI : public juce::Component,
                   private juce::Timer
{
public:
    ShepherdUI (Sequencer& sequencerToUse, TrackAudioEngine* audioEngineToUse = nullptr);
    ~ShepherdUI() override;

    void paint (juce::Graphics& g) override;
    void resized() override;

    /** Renders the UI to an image (debug snapshots). */
    juce::Image createSnapshot (float scale);

private:
    enum class Page { session, setup };

    void timerCallback() override;
    void update();
    std::array<PushDisplay::KnobInfo, 8> getKnobs() const;
    std::array<PushDisplay::KnobInfo, 8> getSetupKnobs() const;
    void knobIncrement (int knob, int increment);
    void knobTapped (int knob);

    void padTapped (int track, int scene);
    void sceneTapped (int scene);
    void selectTrack (int track);
    void recordTapped();
    void showKeyboard (bool shouldShow);
    void notify (const juce::String& text) { display.showNotification (text); }

    // Panels from the bottom
    void openClipEditor (int track, int scene);
    void openTrackPanel (int track);
    void toggleMixer();
    bool isMixerOpen() const { return dynamic_cast<MixerPanel*> (sheet.get()) != nullptr; }
    void showSheet (std::unique_ptr<BottomSheet> newSheet);
    void closeSheet();
    juce::Rectangle<int> sheetBounds() const;
    ClipEditor* getClipEditor() const;
    void showFloatingPanel (const juce::String& title, std::unique_ptr<juce::Component> content, std::shared_ptr<PluginSlot> slot = {});
    void closeFloatingPanel (FloatingPanel* panel);
    void showPluginEditor (std::shared_ptr<PluginSlot> slot, const juce::String& title);
    void showAudioSettings();
    bool isTrackPanelOpenFor (int track) const;

    /** Performs an action on a clip (with the track and clip UUIDs, and the extra parameters). */
    void clipAction (const juce::String& action, int track, int scene, juce::StringArray extra = {});
    juce::ValueTree state() const { return sequencer.getState(); }
    juce::ValueTree session() const { return ShepherdModel::getSession (state()); }

    // Modifier buttons: tap to latch them (until a clip is tapped), or hold them while tapping clips
    enum class Modifier { none, record, clear, doubleClip, quantize, undo };
    Modifier activeModifier() const;
    void modifierUsed();

    void setUpDebugHooks();
    void debugStressStep (juce::Random& random);
    std::unique_ptr<juce::Timer> debugStressTimer;

    Sequencer& sequencer;
    TrackAudioEngine* audioEngine = nullptr;
    Page page = Page::session;
    int selectedTrack = 0, selectedScene = 0;
    int saveSlot = 0, loadSlot = 0;

    std::array<EncoderKnob, 8> knobs;
    PushDisplay display;
    std::array<TrackButton, 8> trackButtons;
    ClipGrid grid;
    std::array<LedButton, 8> sceneButtons;
    LedButton playButton { "Play" }, recordButton { "Rec" }, metronomeButton { "Metro" }, fixedLengthButton { "Fixed" };
    LedButton setupButton { "Setup" }, clearButton { "Delete" }, doubleButton { "Double" }, quantizeButton { "Quantize" };
    LedButton undoButton { "Undo" }, duplicateButton { "Duplicate" }, keysButton { "Keys" }, mixerButton { "Mixer" };
    juce::Label tempoLabel, positionLabel;

    std::unique_ptr<BottomSheet> sheet;
    int trackPanelTrack = -1;  // The track of the open track panel (-1: none)
    std::vector<std::unique_ptr<BottomSheet>> closingSheets;
    std::vector<std::unique_ptr<FloatingPanel>> floatingPanels;
    std::unique_ptr<KeyboardPanel> keyboardPanel;  // On-screen keyboard (Keys button), at the bottom when shown

    Modifier latchedModifier = Modifier::none;
    bool modifierUsedWhileHeld = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ShepherdUI)
};
