/*
  ==============================================================================

    ShepherdUI.h

    Native UI of Shepherd (macOS and iPad), laid out like the Push2 controller:

    - A slim display at the top with what each knob does (title and value)
      and, below it, the 8 endless knobs. In the session page, knob N changes the
      length of the clip playing in track N; in the setup page they set the
      tempo, meter, fixed length, fixed velocity, metronome, and
      save and load sessions (turn to choose the slot, tap the knob to
      save/load). The clip editor uses them for its clip, note and generator
      settings.
    - A button per track: its name and output, a dot if it monitors its input,
      the selected one in black. Tap: select it (and monitor its input), tap
      the selected one: open the track panel. Long press: input monitoring.
    - The 8x8 clip grid (tracks in columns, scenes in rows) with the clip
      states of the Push2 pads, the notes of each clip, a playhead and the
      length; and a button per scene to play it (with its length, if it has
      one, and how much of it played). Long press a clip to edit it. There
      can be more (or fewer) than 8 scenes: the grid shows 8 of them, scrolled
      with the mouse wheel, by dragging the scene buttons or an empty pad, or
      with the Push 2's up and down arrows; "+ Add scene", next to the track
      buttons, adds one at the end. The scene menu (long press) sets its
      length, moves, duplicates and removes it.
    - Transport and action buttons: Play, Rec (tap to latch, or hold, then
      tap a clip: record on/off in that clip; tap while recording: stop
      recording), Metronome, Fixed length, Setup, and Delete, Double,
      Quantize and Undo (tap to latch, or hold, then tap a clip), Duplicate
      (scene), Keys (on-screen keyboard) and Mixer.
    - Panels that slide up from the bottom: the clip editor, the track
      panel (output, instrument plugin, effects, gain and level) and the
      mixer (volume, pan, mute, solo and level of each track, and the master
      volume and level). The on-screen keyboard (Keys) goes there too: one
      of them at a time.

    The UI reads the sequencer's state on the message thread and changes it
    with Sequencer::performAction (the same actions as the Push2 controller).

    A Push 2 or Push 3 controls it too (Push2Device): a real one (Setup >
    Push: its MIDI ports, found by their names, and its display over USB,
    see Push2Hardware) or the Push 2 simulator (View menu
    on macOS), or both at once: its buttons press the same buttons of the window (Play,
    Record, Metronome, Fixed Length, Setup, Delete, Double Loop, Quantize,
    Undo, Duplicate, Mix: Mixer, the lower row: the track buttons, the scene
    buttons: the scenes), its pads the clips, its encoders the knobs (Shift +
    touch: tap the knob), the tempo encoder the tempo (Shift: meter), the
    master encoder the master volume, and Tap Tempo the tempo. Its upper row
    presses the buttons of the open sheet (BottomSheet::getUpperRowButtons),
    the setup page's save/load, or plays the clips of the selected scene.
    Note turns the pads into notes (melodic, rhythmic and slices modes of the
    Python controller), Session back to the clips. While the pads play notes,
    the knobs control the selected track's instrument (as MIDICCMode): the
    MIDI CCs of its external device (DeviceDefinitions: the Push 2 upper row
    chooses the section, Page left/right the page) or the parameters of its
    instrument plugin shown in the track panel. Its pads and buttons show the same colours, and its
    display shows the full Push 2 display of the Python controller
    (Push2DisplayRenderer: clips and track names), which has more than the
    slim display of the window.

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
#include "SetupPanel.h"
#include "FreesoundClient.h"
#include "FreesoundPanel.h"
#include "DefinitionEditor.h"
#include "AboutPanel.h"
#include "DeviceDefinitions.h"
#include "PluginWindow.h"
#include "push/Push2Device.h"
#include "push/Push2DisplayRenderer.h"
#include "push/Push2Hardware.h"
#include "push/PushPage.h"
#include "PushPages.h"


/** The 8x8 clip grid. Each pad shows the clip's state colour, its notes, a playhead and its length. */
class ClipGrid : public juce::Component
{
public:
    std::function<void (int track, int scene)> onPadTapped;
    std::function<void (int track, int scene, bool onScreen)> onPadLongPressed;  // onScreen: a touch (not a Push 2 pad)
    std::function<void (int track, int scene)> onPadRightClicked;  // A right click (or control-click) with the mouse
    /** A clip dragged to another pad (copy: with alt held, else it moves). */
    std::function<void (juce::Point<int> from, juce::Point<int> to, bool copy)> onPadDragged;

    struct Pad
    {
        juce::Colour colour = ShepherdColours::black;  // Black: empty
        juce::Colour noteColour = ShepherdColours::white;
        bool pulse = false, playing = false, editing = false;
        bool exists = true;  // False: past the last scene (nothing drawn)
        bool frozen = false, freezing = false;  // A snowflake (blinking while freezing)
        juce::String frozenRatio;               // Next to it: how much faster or slower than when frozen ("x1.05")
        double length = 0.0, playhead = 0.0;
        std::vector<NoteInfo> notes;
        std::vector<float> waveform;  // Audio clips: the peaks (0..1) of the audio, from the clip's start to its end
        std::vector<float> recordingWaveform;  // Audio clips recording: the peaks of what is recorded (in white), across the pad
    };
    void setPads (std::array<std::array<Pad, 8>, 8>&& newPads, float newPulsePhase);  // [scene][track]

    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;
    void checkLongPresses();

    /** A pad pressed or released elsewhere (a Push 2), as a touch on it (source: an id of its own, not a mouse's). */
    void padDown (int track, int scene, int source);
    void padUp (int source);

    juce::Rectangle<float> padBounds (int track, int scene) const;
    /** An empty pad (or where there is no scene) dragged up or down: the distance, and whether the drag ends. */
    std::function<void (float deltaY, bool ended)> onScrollDragged;

private:
    juce::Point<int> padAt (juce::Point<float> position) const;  // (track, scene), -1 if none
    void paintPad (juce::Graphics& g, const Pad& pad, juce::Rectangle<float> bounds, float pulse) const;

    std::array<std::array<Pad, 8>, 8> pads {};
    float pulsePhase = 0.0f;
    struct Touch
    {
        juce::Point<int> pad;
        double time = 0.0;
        bool longPressed = false;
        // Dragging the pad's clip (to move it, or copy it with alt)
        juce::Point<float> start, position;
        bool dragging = false, copy = false;
        bool scrolling = false;  // An empty pad dragged: scrolls the scenes
    };
    std::map<int, Touch> touches;  // Per mouse source
};


class ShepherdUI : public juce::Component,
                  #if JUCE_MAC
                   public juce::MenuBarModel,
                  #endif
                   private juce::Timer
{
    // The Push's pages use the UI's functions (scenes, tracks, actions...)
    friend class ScenePage;
    friend class DevicePage;
    friend class DeviceUIPage;
    friend class MixerPage;
    friend class SetupPage;
    friend class TextPage;
    friend class FreesoundPage;
    friend class BrowsePage;
public:
    ShepherdUI (Sequencer& sequencerToUse, TrackAudioEngine* audioEngineToUse = nullptr);
    ~ShepherdUI() override;

    void paint (juce::Graphics& g) override;
    void resized() override;
    /** Backspace (or Delete): deletes the clip editor's selected note, otherwise taps the Delete button. */
    bool keyPressed (const juce::KeyPress& key) override;

    /** Renders the UI to an image (debug snapshots). */
    juce::Image createSnapshot (float scale);

    /** A real Push (Setup > Push, kept in backendSettings.json as pushEnabled). Its MIDI ports are found by their
        names (its User port; again when the MIDI devices change), its display over USB (see Push2Hardware). */
    void setPushEnabled (bool shouldBeEnabled);
    SetupPanel::PushStatus getPushStatus() const;

    /** The Push 2 simulator window (macOS). */
    void showPushSimulator (bool shouldShow);
    bool isPushSimulatorShown() const { return pushSimulator != nullptr; }

   #if JUCE_MAC
    // View menu
    juce::StringArray getMenuBarNames() override { return { "View" }; }
    juce::PopupMenu getMenuForIndex (int index, const juce::String& name) override;
    void menuItemSelected (int itemId, int index) override;
   #endif

private:
    enum class Page { session, setup };

    void timerCallback() override;
    void update();
    std::array<PushDisplay::KnobInfo, 8> getKnobs() const;  // The Push 2's encoders
    std::array<PushDisplay::KnobInfo, 8> getSetupKnobs() const;
    void knobIncrement (int knob, int increment);
    void knobTapped (int knob);
    // The window's knobs and display: the selected track's instrument controls (the clip editor's, while it is open)
    std::array<PushDisplay::KnobInfo, 8> getAppKnobs() const;
    void appKnobIncrement (int knob, int increment);
    void appKnobTapped (int knob);
    void undo();
    void redo();
    juce::String sessionTitle() const;

    void padTapped (int track, int scene);
    void sceneTapped (int scene);
    void selectTrack (int track);
    void recordTapped();
    /** Duplicates a scene into the next one (and selects it). */
    void duplicateScene (int scene);
    /** Rec tapped on the screen (not held while tapping a clip): stops the clips that record, or records in the selected
        track's playing clip (or else its clip in the selected scene). */
    void recordTappedOnScreen();
    /** Records in a clip (stopping any other that records or is cued to: one at a time), or stops recording it. */
    void toggleClipRecording (int track, int scene);
    /** Stops (or uncues) the clips that record, except one. Returns whether there were any. */
    bool stopRecordingClips (int exceptTrack = -1, int exceptScene = -1);
    void showKeyboard (bool shouldShow);
    /** A message for the user: a toast over the grid (and on the Push 2 display). */
    void notify (const juce::String& text) { toast.show (text); pushDisplay.showNotification (text); }

    // Push 2
    void setUpPush();
    void updatePushPads (const std::array<std::array<ClipGrid::Pad, 8>, 8>& pads);
    void updatePush (const std::array<PushDisplay::KnobInfo, 8>& knobInfo);  // Buttons and display
    void pushButtonPressed (int cc);
    void pushButtonReleased (int cc);
    void pushEncoderRotated (int encoder, int increment);
    LedButton* ledButtonForPushButton (int cc);
    void pushUpperRowPressed (int index, bool pressed);
    std::array<LedButton*, 8> getPushSheetUpperRowButtons() const;
    std::array<juce::Component::SafePointer<LedButton>, 8> pushUpperButtonsHeld;
    std::array<juce::String, 8> getPushUpperRowLabels();

    // Push 2 pads: the clips, or notes (the modes of the Python controller: Note cycles melodic, rhythmic and slices,
    // Session goes back to the clips). The notes go to the sequencer as the on-screen keyboard's.
    enum class PushPads { clips, notes, clip };
    enum class PushPadMode { melodic, rhythmic, slices };
    int pushPadNote (int track, int scene) const;  // In the current note mode
    juce::Colour pushNotePadColour (int track, int scene) const;
    juce::String pushPadModeText() const;
    void setPushPadMode (PushPadMode newMode);
    /** The open sheet that uses the pads (the clip editor's step editor), if the pads are not playing notes. */
    BottomSheet* getPadsSheet() const;

    // The knobs controlling the selected track's instrument (while the pads play notes)
    bool instrumentControlsActive() const;
    std::shared_ptr<PluginSlot> getSelectedInstrumentPlugin() const;
    juce::String getSelectedTrackSource() const;  // "device", "plugin", "audio" or "none"
    bool selectedTrackUsesDevice() const;  // If the selected track plays a plugin
    std::array<PushDisplay::KnobInfo, 8> getInstrumentKnobs() const;
    void instrumentKnobIncrement (int knob, int increment);
    juce::String instrumentControlsText() const;
    bool showsClipsOnPushDisplay() const;
    void checkPushPadLongPresses();
    LedButton* sheetButtonForPushButton (int cc) const;

    // Panels from the bottom
    void openClipEditor (int track, int scene);
    void openTrackPanel (int track);
    void toggleMixer();
    /** The setup page (knobs) and the setup panel (sessions and settings). */
    void toggleSetup();
    bool isSetupOpen() const { return dynamic_cast<SetupPanel*> (sheet.get()) != nullptr; }
    void saveSession (const juce::File& file);
    void loadSession (const juce::File& file);
    bool isMixerOpen() const { return dynamic_cast<MixerPanel*> (sheet.get()) != nullptr; }
    void showSheet (std::unique_ptr<BottomSheet> newSheet);
    void closeSheet();
    juce::Rectangle<int> sheetBounds() const;
    void layOutKeyboard();
    ClipEditor* getClipEditor() const;
    void showFloatingPanel (const juce::String& title, std::unique_ptr<juce::Component> content, std::shared_ptr<PluginSlot> slot = {});
    void closeFloatingPanel (FloatingPanel* panel);
    void showPluginEditor (std::shared_ptr<PluginSlot> slot, const juce::String& title);
    bool isTrackPanelOpenFor (int track) const;

    /** Performs an action on a clip (with the track and clip UUIDs, and the extra parameters). */
    /** Performs a /clip/... action (Sequencer::performAction) on a clip; errors are shown in the toast. */
    ActionResult clipAction (const juce::String& action, int track, int scene, juce::StringArray extra = {});
    /** The same for /track/... actions of the session's tracks (name, keyboard layout...). */
    ActionResult trackAction (const juce::String& action, int track, juce::StringArray extra = {});
    /** Any other action (scenes, session); errors are shown in the toast. */
    ActionResult action (const juce::String& address, const juce::StringArray& parameters = {});

    // Menus of the clips, tracks and scenes (long press on the screen)
    void showClipMenu (int track, int scene);
    /** Freezes, unfreezes or cancels; a polymeter clip over 32 bars asks first (unless confirmed). */
    void toggleFreeze (int track, int scene, bool confirmed = false);
    void showTrackMenu (int track);
    void showSceneMenu (int scene);
    // Scenes: the grid shows 8 of them from firstScene (scrolled with the mouse wheel or the trackpad, by dragging the
    // scene buttons or an empty pad, or with the Push 2's up and down arrows); there can be more or fewer than 8
    int firstScene = 0;
    int numScenes() const;
    int visibleSceneRows() const;  // 8, or those above the open sheet
    void scrollScenesTo (int newFirstScene, bool updateNow = true);
    void showScene (int scene, bool updateNow = true);  // Scrolled so that it is visible
    std::pair<int, int> indicatorShown { -1, -1 };  // The scenes and rows the scroll indicator was painted for
    int sceneDragStart = 0;
    bool sceneDragging = false;
    float wheelScenes = 0.0f;
    void sceneDragged (float deltaY, bool ended);
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;
    juce::String sceneName (int scene) const;  // Its name, or "Scene <n>"
    void addScene();
    void removeScene (int scene);
    void moveScene (int scene, int newPosition);
    void setSceneLength (int scene, double beats);
    void askSceneLength (int scene);  // Bars and beats
    int sceneAdvanceCount = 0;  // The sequencer's: a scene played after another (selected then)
    void renameTrack (int track);
    void renameScene (int scene);
    /** The keyboard layout of a track (TRACK's keyboardLayout: "keys", "4x4" or "grid"), if it has one, and applying
        the selected track's to the keyboard shown. */
    std::optional<KeyboardPanel::Layout> trackKeyboardLayout (int track) const;
    void applyTrackKeyboardLayout();
    void showMenu (juce::PopupMenu& menu, juce::Rectangle<int> target);
    /** A menu on the Push if it was asked from the Push (actingFromPush), otherwise on the screen. */
    void showMenu (MenuModel& menu, juce::Rectangle<int> target);
    /** The presets of the instrument ("") or an effect: the factory and user presets (the ones chosen ticked), and
        saving, renaming and deleting user presets. skipName: a program name not to list (plugin pages' unused ones). */
    MenuModel makePresetMenu (int track, const juce::String& effectUuid, const juce::String& skipName = {});
    void showPresetMenu (int track, const juce::String& effectUuid, juce::Rectangle<int> target);
    /** Asks before doing something: on the Push if asked from it, otherwise on the screen. */
    void askConfirmation (const juce::String& title, const juce::String& message, const juce::String& button, std::function<void()> onConfirmed,
                          std::function<void()> onCancelled = {});
    void stopSceneClips (int scene);
    void stopTrackClips (int track);
    void clearSceneClips (int scene);  // Asked first
    /** Asks for a text: on the Push (TextPage) if asked from it, otherwise on the screen. plainCharacters: on the
        Push, only letters, digits and the space (a session's name). */
    void askText (const juce::String& title, const juce::String& initial, const juce::StringArray& suggestions,
                  std::function<void (const juce::String&)> onDone, bool plainCharacters = false, std::function<void()> onCancelled = {});
    /** What the setup panel (and the Push's setup page) use: the sessions, devices, audio device... */
    SetupPanel::Callbacks makeSetupCallbacks();
    void setupKnobIncrement (int knob, int increment);
    juce::ValueTree state() const { return sequencer.getState(); }
    juce::ValueTree session() const { return ShepherdModel::getSession (state()); }

    // Modifier buttons: hold them while tapping clips (on the Push 2, a tap also latches them until a clip is tapped)
    enum class Modifier { none, record, clear, quantize };
    Modifier activeModifier() const;
    void modifierUsed();

    void setUpDebugHooks();
    void debugOpenPushPage (const juce::String& name);
    void debugStressStep (juce::Random& random);
    std::unique_ptr<juce::Timer> debugStressTimer;

    ShepherdLookAndFeel lookAndFeel;  // The default look and feel (first, so that it is deleted last)
    ScrollTapGuard scrollTapGuard;    // Touches that scroll a panel don't tap its buttons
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
    LedButton addSceneButton { "+ Add scene" };  // Next to the track buttons (above the scenes)
    using Icon = LedButton::Icon;
    LedButton playButton { "Play", Icon::play }, recordButton { "Rec", Icon::record }, metronomeButton { "Metro", Icon::metronome };
    LedButton fixedLengthButton { "Fix len" }, setupButton { "Setup", Icon::setup };
    LedButton quantizeButton { "Quantize", Icon::quantize }, undoButton { "Undo", Icon::undo };
    LedButton redoButton { "Redo", Icon::redo };
    LedButton duplicateButton { "Duplicate", Icon::duplicate }, keysButton { "Keys", Icon::keys }, mixerButton { "Mixer", Icon::mixer };
    LoadMeter loadMeter;            // CPU and memory, above the session
    SessionTitle sessionTitleView;  // The session (its number or file, a dot if modified) and its name. Tap: the setup panel
    LedButton saveButton { "Save" };
    LedButton sessionRecordButton { "Record session", LedButton::Icon::record };  // Next to Save: armed (blinks), recording
    std::unique_ptr<juce::FileChooser> recordingFolderChooser;
    void showSessionRecordMenu();
    TappableLabel tempoLabel, meterLabel;  // Tap: the tempo popup (tempo and meter)
    juce::Label positionLabel;
    Toast toast;
    int countInBeatsShown = 0;  // The count in's notification (beats left), 0: none

    std::unique_ptr<BottomSheet> sheet;
    // Freesound: the client (its login, kept in the app's support folder) and the import panel of an audio clip
    std::unique_ptr<FreesoundClient> freesound;
    std::unique_ptr<FreesoundPanel> freesoundPanel;
    /** Editing an output device's definition (its controls: names and MIDI CCs), from Setup. */
    std::unique_ptr<DefinitionEditor> definitionEditor;
    ShepherdLogo logoButton { juce::ImageCache::getFromMemory (BinaryData::rita_aurora_hens_png, BinaryData::rita_aurora_hens_pngSize) };  // Above Setup: the About panel
    std::unique_ptr<AboutPanel> aboutPanel;
    void showAbout();
    void showDefinitionEditor (const juce::String& deviceName);
    /** The Freesound sounds being downloaded into clips (track, scene): their name and progress (0 to 1). */
    std::map<std::pair<int, int>, std::pair<juce::String, float>> freesoundDownloads;
    void downloadFreesoundSound (int track, int scene, const FreesoundSound& sound);
    /** A clip dragged to another pad: moved there (cut and paste), or copied (alt). */
    void moveClip (int fromTrack, int fromScene, int toTrack, int toScene, bool copy);
    /** The parameter of a master knob (the 8 at the top) of the selected track ("" if none), and its menu (clear,
        rename). See TrackControllers.h. */
    juce::String getMasterKnobController (int knob) const;
    void showMasterKnobMenu (int knob);
    void showFreesoundPanel (int track, int scene);
    /** Copies the file into the session's audio folder and loads it in the clip. */
    void loadAudioFileIntoClip (int track, int scene, const juce::URL& file);
    int trackPanelTrack = -1;  // The track of the open track panel (-1: none)
    std::vector<std::unique_ptr<BottomSheet>> closingSheets;
    std::vector<std::unique_ptr<FloatingPanel>> floatingPanels;
    std::vector<std::unique_ptr<PluginWindow>> pluginWindows;  // Plugin UIs on macOS (own windows)
    void closePluginWindow (PluginWindow* window);
    std::unique_ptr<KeyboardPanel> keyboardPanel;  // On-screen keyboard (Keys button), at the bottom when shown
    KeyboardPanel::Layout keyboardLayout = KeyboardPanel::Layout::keys;  // Its layout (kept while hidden)
    bool keyboardMpe = false;                                              // Whether it plays MPE (kept while hidden)

    DeviceDefinitions* deviceDefinitions = nullptr;  // The sequencer's
    Push2Device push;
    Push2DisplayRenderer pushDisplay;
    std::unique_ptr<juce::DocumentWindow> pushSimulator;
    std::unique_ptr<Push2Hardware> pushHardware;  // A real Push (while enabled)
    bool pushEnabled = false;
    juce::String pushMidiIn, pushMidiOut;  // The ports of the Push found
    juce::MidiDeviceListConnection pushPortsConnection;
    void updatePushHardware();
    juce::TimedCallback pushFrameTimer { [this] { sendPushFrame(); } };
    double lastPushFrameTime = 0.0;
    void sendPushFrame();
    std::vector<double> tapTempoTimes;
    /** A tap of the tempo (Push 2 Tap Tempo, the tempo popup): the tempo of the last taps. */
    void tapTempo();
    void showTempoPopup();
    PushPads pushPads = PushPads::clips, lastPushPads = PushPads::clips;
    PushPadMode pushPadMode = PushPadMode::melodic;
    int melodicRootNote = 64;  // As the Python controller
    int sliceStartNote = 0;
    int scaleIndex = 0;
    std::map<int, int> pushPadNotesPlaying;  // Pad (track + 8 * scene) -> note playing
    // The pads' expression while they play notes (backendSettings.json): off, pressure only, or MPE (pressure, glide
    // and slide); and the curves of the velocity and the pressure (linear, soft, hard)
    enum class PadExpression { off, pressure, mpe };
    PadExpression pushPadExpression = PadExpression::mpe;
    int pushVelocityCurve = 0, pushPressureCurve = 0;
    static int applyPadCurve (int value, int curve);
    void setPushPadSettings (PadExpression expression, int velocityCurve, int pressureCurve);
    struct SheetPadPress { double time = 0.0; int velocity = 127; bool longPressed = false; };
    std::map<int, SheetPadPress> sheetPadPresses;  // Pads pressed in the sheet's pads (track + 8 * scene)
    std::map<int, SheetPadPress> pagePadPresses;   // Pads pressed in the Push page's pads
    std::set<int> pagePadsDown;                    // Pads held, of a page that gets presses and releases

    // Push pages (PushPage.h): a stack, the top one is shown. They work without the window (menus, confirmations,
    // text entry, Setup...). While the Push's input is handled, actingFromPush is true: what asks the user something
    // (a confirmation, a name) asks it on the Push instead of the screen
    enum class PushView { session, mix, track, clip, settings, count };
    using PushPageStack = std::vector<std::unique_ptr<PushPage>>;
    std::array<PushPageStack, (size_t) PushView::count> pushPageStacks;
    PushPageStack& pushPages() { return pushPageStacks[(size_t) pushView]; }
    const PushPageStack& pushPages() const { return pushPageStacks[(size_t) pushView]; }
    /** The page shown on the Push (none while Session is held: the session shows). */
    PushPage* currentPushPage() const { return sessionPeek ? nullptr : mixPeekPage != nullptr ? mixPeekPage.get() : pushPages().empty() ? nullptr : pushPages().back().get(); }
    /** The sheet the Push shows (none in the setup page or while Session is held). */
    BottomSheet* pushSheet() const;
    BottomSheet* pushSheetWithUpperRow() const;
    /** The pads play notes (no page on them): the scene buttons are the note repeat. */
    PushPads effectivePushPads() const;
    bool pushPlaysNotes() const;
    bool pushSessionGrid = false;  // The session on the Push's display: the grid of clips (or the clips playing)
    int noteRepeatRow = -1;  // The scene button held for note repeat (-1: none)
    static constexpr std::array<double, 8> noteRepeatSteps { 1.0, 2.0 / 3.0, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125, 1.0 / 12.0 };
    void releasePushPanelPads();
    // Session held: the session is shown on the Push for a moment (the pad mode before it comes back when released)
    bool sessionPeek = false, sessionPeekUsed = false;
    double sessionPeekStart = 0.0;
    void endSessionPeek (bool stayInSession);
    // Push views: what the display, the encoders and the upper row show. Session: the clips (Session; again: the
    // clips playing or the grid). Mix: MixerPage (Mix). Track: DevicePage (a track button; the view when a session
    // opens). Clip: the clip editor (Clip, Shift + pad in Session). Settings: SetupPage (Setup). The pages of Mix,
    // Track and Settings are at the bottom of the stack, their panels (menus, a device's page, the text...) go on
    // them: Back (upper row button 1, Left) closes a panel. The pads are a layer of their own (pushPadMode: the
    // view's, or notes with Note): Mix, Track and Settings keep the pads as they were.
    PushView pushView = PushView::session;
    PushView pushViewBeforeSettings = PushView::session;
    PushPads pushPadsBeforeSettings = PushPads::clips;
    juce::String pushViewSessionUuid;  // The session the view was chosen for (another opened: Track view, track 1)
    void showPushView (PushView view, int settingsTab = -1, bool returningFromSettings = false);
    /** A page on the view's own page (or any page in Session and Clip view): a panel, which Back closes. */
    bool isNestedPushPage (const PushPage* pushPage) const;
    // Mix held: the mixer while it is held (released: back to the view before); a tap switches to Mix view
    std::unique_ptr<PushPage> mixPeekPage;
    bool mixPeekUsed = false;
    double mixPeekStart = 0.0;
    void endMixPeek (bool stayInMix);
    void openPushPage (std::unique_ptr<PushPage> newPage);
    void closePushPage (PushPage* pageToClose);
    /** The device page of a plugin of a track (its instrument: effectUuid empty), on the device chain. */
    void openDeviceUIPage (int track, const juce::String& effectUuid);
    void closeAllPushPages();
    bool actingFromPush = false;
    /** A pad or button pressed with another held (Shift, Duplicate, Undo, Delete, Stop, Mute, Solo...): true if that
        did something. */
    bool pushPadCombo (int track, int scene);
    bool pushButtonCombo (int cc, bool shift);
    bool pushDuplicateUsed = false, pushUndoUsed = false, pushStopUsed = false;
    juce::Point<int> pushCopySource { -1, -1 };  // Duplicate + pad: the clip to copy (track, scene)
    /** The waveforms of the clips shown on the Push's session page (audio and frozen clips; empty: notes). */
    std::array<std::vector<float>, 8> getSessionWaveforms();
    std::map<const void*, std::vector<float>> frozenPeaks;  // Frozen audio buffers' peaks
    bool snapshotting = false;  // SHEPHERD_DEBUG_SNAPSHOT: the Push display is drawn too

    Modifier latchedModifier = Modifier::none;
    bool modifierUsedWhileHeld = false;
    double modifierPressTime = 0.0;  // When the modifier held last was pressed

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ShepherdUI)
};
