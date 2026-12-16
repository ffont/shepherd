/*
  ==============================================================================

    ClipEditor.h

    The clip editor, sliding up from the bottom when a clip is opened (long
    press on a clip). It has the options of the Push2 controller's clip edit
    mode, on its header and on the knobs:

    The button next to Close expands the editor up to right below the track
    buttons (as the keyboard's Grid), and collapses it back.

    - Clip (Push 2 knobs): clip of the track, length, quantization, BPM
      multiplier, view scale, grid, note offset. Header: play/stop, record,
      double, clear, undo, quantize, freeze, generate, grid, BPM multiplier,
      expression, lanes.
    - Note (Push 2 knobs, when a note is selected): note, start, duration,
      micro time, chance, velocity.
    - Generator ("Generate" button): a panel below it with the algorithm (Rnd,
      Rnd+, Melody, Arpeggio, Chords and Bassline in a key and scale over a chord
      progression, see ClipGenerators.h; Pattern and Euclidean in the step
      sequencer), its parameters and a Generate button that replaces the sequence
      with a new one (again and again while the panel is open). The Push 2
      shows them on its knobs (tap the first knob to generate).

    In the app the knobs keep controlling the track's instrument: the editor
    has its own controls. The handle in the ruler (the strip with the bar
    numbers, above the notes) changes the clip's length (drag it; the view fits the clip
    with a bar more, to make it longer). The zoom buttons (top right of the
    piano roll) zoom in and out in time, and fit the clip. With a note
    selected, a row of controls at the bottom of the piano roll changes its
    velocity, chance and micro time (drag them sideways; double tap: the
    default).

    With a Push 2, its pads are a step editor of the clip (as the Python
    controller's clip edit mode): 8 notes (rows) by 8 steps of the grid
    (columns). Tap an empty pad to add a note, tap a note to remove it, long
    press a note to select it (tap again to unselect); Up/Down move the notes
    shown by 7 (Shift: 1), Left/Right by a step. Page left/right (and a Push 3's
    jog wheel) select the previous or next note, and the pads follow it; Shift +
    touch the VIEW SCALE knob fits the pads and the piano roll to the notes. The
    display shows all the notes under the knobs, with the pads' area. The note's first pad is in the
    track colour and the rest darker, the selected note white (pulsing), and
    the playhead a white column. The piano roll shows the pads' area. Double,
    Quantize, Delete (clear) and Record act on the clip, Clip toggles the
    generator.

    And a piano roll: tap an empty cell to add a note (of the grid's length),
    tap a note to select it, double tap it to delete it, drag it to move it
    (time and pitch), drag its left or right edge to change its start or end;
    tap the selected note to unselect it. The step sequencer view works the
    same (notes a step long, on its rows); a long press (or right click) on a
    row's name shows its menu: Clear row and the rows' options. The notes
    added, and the notes moved to another pitch, play (at most a bar). A long
    press (or right click) in the notes, or in the audio of an audio clip,
    shows Play from here: the clip plays from there (now; it restarts if it was
    playing, and the transport starts if it was stopped).
    Drag the empty area or the keyboard (or scroll) to move the view, pinch to
    zoom.

    Several notes can be selected: Cmd or Shift + click (or a long press) on a
    note adds it to the selection or takes it out, Shift + drag on the empty
    area selects the notes in a rectangle (Cmd + drag: added to the
    selection), Cmd+A (or "Select all notes" in the long press menu) selects
    all. Dragging one of them moves them all; the arrow keys move them (a
    semitone or a grid step; Shift: an octave or a bar), Backspace deletes
    them, Escape unselects them. The velocity, chance and micro time controls
    set the value of all of them, and the Push 2's knobs change each of them.
    A tap on one of them leaves only it selected.

    A frozen clip's notes, length and the buttons that would change them
    (record, quantize, double, generate, expression, lanes) are greyed out
    and do nothing (unfreeze it first); the piano roll says at which tempo it
    was frozen and how much it is stretched now (also on the freeze button).
    Audio clips: the Audio BPM control (the tempo of the audio; double tap:
    the tempo now) and Follow tempo (the audio stretched to the clip's tempo,
    with how much on the button).

    Expression: the notes show their recorded expression (see Expression.h):
    glide as a line following the pitch, pressure and slide as lines inside
    the note. The selected note can be edited: the Expression button picks
    pressure, slide or glide, whose points get handles (pressure and slide on
    a band above the note, glide in place, on the rows of the notes it goes
    to). Drag a handle to move it, tap next to the note to add a point, double
    tap a handle to delete it. The Lanes button shows an automation lane
    (control changes, pitch bend, channel pressure) below the piano roll, to
    edit the same way; it also adds and deletes lanes.

    Polymeter (step sequencer, see Polymeter.h): the Polymeter button makes
    each row loop at its own length, set in its menu (Length: N steps; rows
    without one use the clip's length, which the length handle still sets).
    The clip then plays until all rows line up again (its polymeter length,
    shown greyed out at its end), or up to Max length if that is shorter.
    Past each row's length its notes are drawn again, faint: a repeat is its
    note (tapping it selects the note, and all its repeats show selected;
    dragging it moves the note, which goes round its row's length), and a
    tap on an empty step there adds the note in the row. A row's length can
    also be dragged (the handle at its end) or set from the long press menu
    in the notes (Set row length here). Each row has its own
    playhead. The generators fill each row in its length. The view button
    says Notes (piano roll) or Steps; Rows, Polym. and Max are next to
    it. Polymeter clips can't be doubled.

    All the changes are actions on the sequencer (/clip/editSequence, ...).

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "Sequencer.h"
#include "ShepherdWidgets.h"
#include "Expression.h"
#include "AudioClip.h"
#include "push/PushPage.h"


class ClipEditor : public BottomSheet,
                   private juce::ScrollBar::Listener
{
public:
    explicit ClipEditor (Sequencer& sequencerToUse);

    void setClip (int trackIndex, int sceneIndex);
    /** Freeze or unfreeze the clip (see TrackAudioEngine::freezeClip). */
    std::function<void (int track, int scene)> onFreeze;
    /** Audio tracks: their clips show their audio (see AudioClip.h) instead of the piano roll. */
    std::function<bool (int track)> isAudioTrack;
    std::function<juce::String (int track, int note)> getInstrumentNoteName;  // The instrument's name of a note (rows), or empty
    std::function<bool (int track, int scene)> isAudioLoading;
    std::function<void (int track, int scene, const juce::URL& file)> onLoadAudioFile;  // A URL: iOS's are security scoped
    std::function<void (int track, int scene)> onImportFromFreesound;
    std::function<bool (int track, int scene)> onBrowseAudioFile;  // Before the system's file chooser: true if it chose (the Push's browser)
    /** A sound being downloaded into the clip (from Freesound): its name and progress (0 to 1). */
    std::function<std::optional<std::pair<juce::String, float>> (int track, int scene)> getDownload;
    std::function<float (int track)> getInputLevel;  // The record input's peak since the last call
    std::function<std::vector<std::pair<juce::Range<double>, float>> (int track, int scene)> getRecordedPeaks;
    int getTrack() const { return track; }
    /** Debug: shows the generator panel (Rnd+, Pattern in the step sequencer, or the algorithm named, with the pattern
        given) and generates a number of times. */
    void debugGenerate (int times, const juce::String& algorithmToUse = {}, int pattern = 0)
    {
        algorithm = stepsMode() ? 2 : 1;
        for (int i = 0; i < 8; ++i)
            if (algorithmName (i).equalsIgnoreCase (algorithmToUse))
                algorithm = i;
        patternIndex = pattern;
        setGeneratorShown (true);
        for (int i = 0; i < times; ++i)
        {
            generateSequence();
            std::cerr << "GENTEST " << i << ": notes=" << ClipInfo::getNoteEvents (clipState()).size() << " length=" << length() << std::endl;
        }
    }
    /** Debug: shows the notes the track's MIDI effects play. */
    void debugShowEffectNotes() { setGeneratorShown (false); setEffectNotesShown (true); }
    void setEffectNotesShown (bool shown);
    ~ClipEditor() override { sequencer.watchPlayedNotes (-1, -1); }
    /** Debug: the step sequencer view. */
    void debugStepsMode()
    {
        setStepsMode (true);
    }
    /** Deletes the selected notes (false if none is selected). */
    bool deleteSelectedNotes();
    /** The editor's keys: Cmd+A selects all the notes, Escape unselects them, the arrows move the selected notes (a
        semitone or a grid step; Shift: an octave or a bar), Backspace deletes them. False if the key isn't one. */
    bool handleKey (const juce::KeyPress& key);
    void selectAllNotes();
    /** Selects the clip's first note (none if it has no notes). */
    void selectFirstNote() { const auto notes = ClipInfo::getNoteEvents (clipState()); selectNote (notes.empty() ? juce::String() : notes.front().uuid); update(); }
    int getScene() const { return scene; }

    void update() override;
    bool usesKnobs() const override { return true; }
    std::array<PushDisplay::KnobInfo, 8> getKnobs() override;
    void knobIncrement (int knob, int increment) override;
    void knobTapped (int knob) override;
    /** Push upper row (Clip view): the clip's actions (Double and Delete are the Push's own buttons). Generate, Load
        audio file and Freesound are panels: the generator's has Back first. */
    std::array<LedButton*, 8> getUpperRowButtons() override { return getPushUpperRowButtons (false); }
    std::array<LedButton*, 8> getPushUpperRowButtons (bool shift);
    bool showPushAutomationMenu();
    /** Leaves the generator or clears the note selection. */
    bool goBack();
    /** Below the knobs: audio clips, the whole file's waveform, the clip's part lit; MIDI clips, all the notes, the
        selected ones in white, and the pads' area, or with Automate the curve the pads edit (the selected note's
        expression, or the lane). */
    void drawPushDisplay (juce::Graphics& g) override;
    bool isPushDisplayAnimating() const override;

    // Push 2 step editor
    bool usesPads() const override { return true; }
    std::array<std::array<PadLed, 8>, 8> getPads() override;
    void padPressed (int column, int row, int velocity, bool longPress) override;
    bool arrowPressed (int dx, int dy, bool shift) override;
    /** MIDI clips: the previous or next note selected (by time, then pitch), the pads moved to show it; the jog
        wheel's press unselects it (or selects the first note on the pads). */
    bool pagePressed (int direction) override;
    bool usesPageButtons() const override;
    bool jogIncrement (int increment) override { return pagePressed (increment > 0 ? 1 : -1); }
    bool jogPressed() override;
    /** The pads and the piano roll fit the notes (the pads: their pitches, from the clip's start). */
    void fitToNotes();
    LedButton* getPushActionButton (const juce::String& name) override;
    /** Select + pad: the pad's note added to the selection, or taken out. */
    void togglePadSelection (int column, int row);
    /** A menu built for the screen or the Push (MenuModel, see PushPages.h): ShepherdUI shows it on the Push when it
        was asked from it; returns false to show it here. */
    std::function<bool (class MenuModel&, bool useList)> showMenuOnPush;

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    enum class Mode { clip, note, generator };

    /** A value of the selected note, changed by dragging sideways (double tap: its default). */
    class NoteValueControl : public juce::Component
    {
    public:
        NoteValueControl (juce::String titleToUse) : title (std::move (titleToUse)) {}
        std::function<juce::String()> getText;
        std::function<float()> getPosition;            // 0..1, the bar
        std::function<void (float pixels)> onDrag;      // From the last drag position
        std::function<void()> onReset;
        void paint (juce::Graphics& g) override;
        void mouseDown (const juce::MouseEvent& e) override { lastX = e.position.x; }
        void mouseDrag (const juce::MouseEvent& e) override { if (onDrag) onDrag (e.position.x - lastX); lastX = e.position.x; repaint(); }
        void mouseUp (const juce::MouseEvent&) override { if (onRelease) onRelease(); repaint(); }
        void mouseDoubleClick (const juce::MouseEvent&) override { if (onReset) onReset(); repaint(); }
        std::function<void()> onRelease;
        juce::Colour colour = ShepherdColours::orange;
    private:
        juce::String title;
        float lastX = 0.0f;
    };
    void zoom (double factor);

    /** The generator's options (below the Generate button, while the generator is on). */
    class GeneratorPanel : public juce::Component
    {
    public:
        explicit GeneratorPanel (ClipEditor& ownerToUse);
        void refresh();      // The values and the parameters of the algorithm
        int getIdealHeight (int numColumns) const;
        int columns = 1;  // Of the parameters
        void paint (juce::Graphics& g) override;
        void resized() override;
    private:
        struct Row
        {
            juce::String title;
            std::function<juce::String()> getValue;
            std::function<void (int direction)> change;
            LedButton minus { "-" }, plus { "+" };
            juce::Rectangle<int> area;
        };
        std::vector<Row*> visibleRows() const;
        ClipEditor& owner;
        static constexpr int rowHeight = 36;
        std::array<Row, 7> rows;  // The algorithm's parameters (ClipEditor::generatorParams)
        LedButton algorithmButton, patternButton, generateButton { "Generate" }, closeButton { "Close" }, autoApplyButton { "Auto apply" };
        juce::Rectangle<int> algorithmTitleArea, patternTitleArea;
    };
    GeneratorPanel generatorPanel { *this };
    void setGeneratorShown (bool shown);

    class PianoRoll : public juce::Component
    {
    public:
        explicit PianoRoll (ClipEditor& ownerToUse) : owner (ownerToUse) {}
        static constexpr float wheelPixels = 200.0f;  // How far the content scrolls per unit of a wheel's delta
        /** The change of a wheel event since the last one. On iOS, JUCE gives a trackpad's scroll as the distance
            since its gesture started (the pan gesture's translation), so it would scroll faster and faster. */
        struct WheelDeltas
        {
            juce::Point<float> next (const juce::MouseWheelDetails& wheel);
            juce::Point<float> total;
            double lastTime = 0.0;
        };
        void paint (juce::Graphics& g) override;
        void mouseDown (const juce::MouseEvent& e) override;
        void mouseDrag (const juce::MouseEvent& e) override;
        void mouseUp (const juce::MouseEvent& e) override;
        void mouseDoubleClick (const juce::MouseEvent& e) override;
        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;
        void mouseMagnify (const juce::MouseEvent& e, float scaleFactor) override;

        static constexpr float edgeWidth = 10.0f, laneHeight = 96.0f, handleRadius = 5.0f;
        static constexpr int expressionBandRows = 4;
        /** The keyboard (piano roll) or the names of the rows (step sequencer), and the height of a row (the step
            sequencer's fit its rows, if they are not too small). */
        float keyboardWidth() const;
        float rowHeight() const;
        int numVisibleRows() const { return juce::jmax (1, (int) std::ceil ((notesHeight() - rulerHeight) / rowHeight())); }
        int bottomSpaceRows() const { return (int) std::ceil (bottomSpace / rowHeight()); }
        static constexpr float bottomSpace = 60.0f;  // The note controls' height, and a margin
        static constexpr float rulerHeight = 18.0f;  // The strip at the top: bar numbers and the clip's length handle

    private:
        float notesHeight() const { return (float) getHeight() - (owner.getShownLane().has_value() ? laneHeight : 0.0f); }
        juce::Rectangle<float> rollArea() const { return getLocalBounds().toFloat().withTrimmedLeft (keyboardWidth()).withHeight (notesHeight()); }
        juce::Rectangle<float> laneArea() const { return getLocalBounds().toFloat().withTrimmedLeft (keyboardWidth()).withTrimmedTop (notesHeight()); }

        // Expression of the selected note: where its points are, and the point for a position
        bool editsExpression() const;
        juce::Rectangle<float> expressionBand (const NoteEvent& note) const;  // Pressure and slide: above the note
        juce::Point<float> expressionPosition (const NoteEvent& note, ClipExpression::Dimension dimension, const ClipExpression::Point& point) const;
        ClipExpression::Point expressionPointAt (const NoteEvent& note, juce::Point<float> position) const;
        bool isInExpressionArea (const NoteEvent& note, juce::Point<float> position) const;
        void drawExpression (juce::Graphics& g, const NoteEvent& note, bool selected) const;
        // Automation lane
        juce::Point<float> lanePosition (const juce::String& controller, const ClipExpression::Point& point) const;
        ClipExpression::Point lanePointAt (const juce::String& controller, juce::Point<float> position) const;
        void drawLane (juce::Graphics& g) const;
        // The point of a curve under a position (-1 if none)
        template <typename PositionOf>
        int handleAt (const ClipExpression::Curve& curve, juce::Point<float> position, PositionOf positionOf) const;
        void movePoint (juce::Point<float> position);
        void moveNotes (double deltaBeats, int deltaRows);  // The selected notes, dragged together
        juce::String valueText (float value) const;

        float xForBeat (double beat) const;
        double beatForX (float x) const;
        float yForNote (int note) const;  // Top of the row
        int noteForY (float y) const;
        juce::Rectangle<float> noteBounds (const NoteEvent& note) const;          // Where it plays (quantized)
        juce::Rectangle<float> originalNoteBounds (const NoteEvent& note) const;  // Its own position
        const NoteEvent* noteAt (juce::Point<float> position) const;
        /** Polymeter: how often a note repeats in the clip (its row's length; 0 if it plays once per loop). */
        double repeatLength (const NoteEvent& note) const;

        ClipEditor& owner;
        enum class Drag { none, scroll, move, resizeStart, resizeEnd, expressionPoint, lanePoint, clipLength, rowLength, select };
        /** Polymeter (step sequencer): the handle at the end of a row (where it loops), -1 if none there. */
        int rowLengthHandleAt (juce::Point<float> position) const;
        juce::Rectangle<float> rowLengthHandle (int note) const;
        int dragRow = -1;  // The row whose length is dragged
        juce::Rectangle<float> lengthHandle() const;  // In the ruler, at the clip's end
        void drawRuler (juce::Graphics& g, const ClipInfo& info, juce::Colour colour) const;
        bool lengthDragWasFit = false;
        Drag drag = Drag::none;
        enum class Add { none, expressionPoint, lanePoint };
        Add addOnTap = Add::none;           // A tap adds a point (next to the selected note, or on the lane)
        int dragPoint = -1;                 // The point of the curve being moved
        ClipExpression::Curve dragCurve;    // The curve when the drag started
        juce::String dragText;              // The value of the point being moved
        juce::Point<float> dragTextPosition;
        NoteEvent dragNote;   // The note when the drag started
        std::vector<NoteEvent> dragNotes;      // The selected notes when the drag started (moved together)
        juce::StringArray selectionBeforePress;  // A long press on a note adds it to these (or takes it out)
        juce::Point<float> selectionStart;     // Shift + drag: the rectangle's corner, and what was selected before
        juce::Rectangle<float> selectionRect;
        juce::StringArray selectionBeforeRect;
        WheelDeltas wheelDeltas;
        bool dragged = false;
        double dragViewStart = 0.0;
        int dragLowestNote = 0;
        juce::String lastAddedNote;
        int rowPress = 0;  // A long press on a row's name (step sequencer): its menu
        float wheelRows = 0.0f;  // Scrolling (wheel, two fingers): the part of a row not moved yet
        int rollPress = 0;       // A long press in the notes: Play from here
        juce::String tappedSelectedNote;  // The touch started on the note that was selected  // A double tap on an empty cell must not delete the note its first tap added
    };

    /** Audio tracks' clips: the waveform of the clip's audio (the whole file, stretched), the part the clip plays
        (from its start, as long as the clip: drag it, or its end), and the beats and bars there. */
    class AudioView : public juce::Component
    {
    public:
        explicit AudioView (ClipEditor& ownerToUse) : owner (ownerToUse) {}
        void paint (juce::Graphics& g) override;
        void mouseDown (const juce::MouseEvent& e) override;
        void mouseDrag (const juce::MouseEvent& e) override;
        void mouseUp (const juce::MouseEvent& e) override;
        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;
        void mouseMagnify (const juce::MouseEvent& e, float scaleFactor) override;
        void zoom (double factor);
        void fit() { viewFrom = viewTo = 0.0; repaint(); }
        bool isFit() const { return viewTo <= viewFrom; }

    private:
        struct Geometry
        {
            std::shared_ptr<const AudioClipPlayback> playback;
            double total = 0.0;            // Seconds of the (stretched) audio
            double startPosition = 0.0;    // Where the clip starts in it (seconds)
            double secondsPerBeat = 0.5;   // Of the audio, at the clip's tempo and speed
            double length = 0.0;           // Beats
            double from = 0.0, to = 1.0;   // Shown
            juce::Rectangle<float> area;
            float x (double seconds) const { return area.getX() + (float) ((seconds - from) / (to - from)) * area.getWidth(); }
            double seconds (float px) const { return from + (px - area.getX()) / area.getWidth() * (to - from); }
            double positionOf (double beat) const { return startPosition + beat * secondsPerBeat; }
        };
        Geometry geometry() const;
        ClipEditor& owner;
        double viewFrom = 0.0, viewTo = 0.0;  // Seconds shown (none: fit the audio and the clip)
        enum class Drag { none, scroll, slide, end };
        Drag drag = Drag::none;
        double dragStart = 0.0, dragViewFrom = 0.0, dragViewTo = 0.0;
        int press = 0;  // A long press: Play from here
        PianoRoll::WheelDeltas wheelDeltas;
        double beatAt (float x) const;
    };
    AudioView audioView { *this };
    std::vector<std::pair<juce::Range<double>, float>> recordedPeaks;  // While recording (see getRecordedPeaks)

    /** The level of the record input, next to the record button (coloured while recording or armed). */
    class InputMeter : public juce::Component
    {
    public:
        void setLevel (float newLevel, bool isActive)
        {
            level = juce::jmax (newLevel, level * 0.8f);
            active = isActive;
            repaint();
        }
        void paint (juce::Graphics& g) override;
        float getLevel() const { return level; }
    private:
        float level = 0.0f;
        bool active = false;
    };
    InputMeter inputMeter;
    bool meterShown = false;
    bool audioMode() const { return isAudioTrack != nullptr && isAudioTrack (track); }
    // Audio clips on the Push: the knobs are the audio's properties (start, length, gain, speed, stretch, pitch, BPM,
    // follow tempo), the pads 64 points along the clip (tap: play from there; long press: the clip starts there)
    std::array<PushDisplay::KnobInfo, 8> getAudioKnobs();
    void audioKnobIncrement (int knob, int increment);
    void audioKnobTapped (int knob);
    std::array<std::array<PadLed, 8>, 8> getAudioPads();
    void audioPadPressed (int column, int row, bool longPress);
    /** The clip's audio: the playback, its seconds per beat, and where the clip starts in it (stretched seconds). */
    struct AudioPosition { std::shared_ptr<const AudioClipPlayback> playback; double total = 0.0, start = 0.0, secondsPerBeat = 0.5; };
    AudioPosition getAudioPosition() const;
    juce::Range<double> audioExtent (const AudioPosition& audio) const;
    juce::Range<double> audioPadRange (const AudioPosition& audio) const;
    juce::Range<double> pushWaveformRange (const AudioPosition& audio) const;
    void changeWaveformRange (double zoom, int scroll);
    void drawPushAudio (juce::Graphics& g);
    void drawRecordedPeaks (juce::Graphics& g, juce::Rectangle<float> area, const std::function<float (double beat)>& xFor, double wrapLength) const;
    double lastPushAudioTurn = 0.0;  // Stretch, pitch and audio BPM turned on the Push: applied once they stop turning
    void applyPendingAudioValues (bool immediately = false);
    void loadAudioFile();
    std::unique_ptr<juce::FileChooser> fileChooser;
    NoteValueControl gainControl { "Gain" }, speedControl { "Speed" }, stretchControl { "Stretch" }, pitchControl { "Pitch" };
    NoteValueControl audioBpmControl { "Audio BPM" };  // The tempo of the audio (when the clip follows the tempo)
    LedButton followTempoButton { "Follow\ntempo" };
    float pendingAudioBpm = -1.0f;
    /** Frozen clips: what would need them frozen again (notes, length...) can't be changed. */
    bool isFrozen() const { return clipInfo().frozen; }
    bool refuseIfFrozen();  // True (and a message) if the clip is frozen
    float pendingStretch = -1.0f, pendingPitch = -100.0f;  // While dragging (applied on release: stretching takes a while)
   #if SHEPHERD_SPECTRAL_STRETCH
    void showSpectralStretch();
    void renderSpectralStretch (int factor, int milliseconds);
    void drawSpectralStretch (juce::Graphics&);
    int stretchFactorIndex = 2, stretchWindowIndex = 2;
    LedButton pushSpectralButton { "Spectral Stretch" }, renderSpectralButton { "Render Copy" };
    LedButton spectralStretchButton { "Spectral\nStretch" };
   #endif
    LedButton loadAudioButton { "Load\naudio file" }, freesoundButton { "Import from\nFreesound" };

    // Helpers to read the clip and send actions
    juce::ValueTree clipState() const;
    ClipInfo clipInfo() const { return ClipInfo::fromState (clipState()); }
    double length() const { return clipInfo().length; }
    double playLength() const { return clipInfo().playLength; }  // With polymeter: the polymeter length
    /** What the editor shows: the clip's length; polymeter: up to the end of its longest row (the first cycle of
        every row; their repeats are not shown). */
    double shownLength() const { return polymeter() ? juce::jmax (length(), Polymeter::longestRowLength (clipState())) : length(); }
    bool polymeter() const { return clipInfo().polymeter; }
    /** Polymeter: how long a row loops (beats); the clip's length if it has none of its own, or with polymeter off. */
    double rowLength (int note) const { return polymeter() ? Polymeter::rowLength (clipState(), note) : length(); }
    int meter() const;
    void clipAction (const juce::String& action, juce::StringArray extra = {});
    void editNote (const juce::String& uuid, juce::DynamicObject::Ptr properties);
    void removeNote (const juce::String& uuid);
    juce::String addNote (int midiNote, double timestamp, double duration, float velocity, bool extendClip = true);
    /** Plays a note added or moved to another pitch on the clip's track (at most a bar long). */
    void previewNote (int midiNote, double duration, float velocity);
    std::optional<NoteEvent> getNote (const juce::String& uuid) const;
    /** The selection: selectedNotes, and selectedNote, the one the knobs, the value controls and the expression show
        (the last one tapped; empty if none is selected). */
    void selectNote (const juce::String& uuid);
    void setSelection (const juce::StringArray& uuids, const juce::String& primary = {});
    void toggleSelected (const juce::String& uuid);
    bool isSelected (const juce::String& uuid) const { return selectedNotes.contains (uuid); }
    std::vector<NoteEvent> getSelectedNotes() const;
    /** Moves the selected notes together (kept in the clip's notes, or the step sequencer's rows). */
    void moveSelectedNotes (double beats, int semitones);
    void removeNotes (const juce::StringArray& uuids);
    void setLength (double newLength);
    void generateSequence();

    // Expression of the notes and automation lanes
    void setNoteExpression (const juce::String& uuid, ClipExpression::Dimension dimension, const ClipExpression::Curve& curve);
    std::optional<AutomationLane> getShownLane() const;
    void setLanePoints (const juce::String& uuid, const ClipExpression::Curve& curve);
    void addLane (const juce::String& controller, bool forPads);
    void showExpressionMenu (bool forPads = false);
    void showLanesMenu (bool forPads = false);
    ClipExpression::Dimension expressionDimension = ClipExpression::pressure;
    juce::String shownLane;  // The controller of the lane shown (none: empty)

    // The Push's pads (Automate): the steps (notes), the selected note's expression (8 points along the note), or the
    // lane shown (its value at the 8 steps of the pads); the rows are the values, from the bottom
    enum class PadView { notes, expression, lane };
    PadView padView = PadView::notes;
    LedButton automateButton { "Automate" };  // Not on the screen: the Push's Automate
    void toggleAutomate();
    std::array<std::array<PadLed, 8>, 8> getCurvePads();
    void curvePadPressed (int column, int row, bool longPress);

    // Push 2 step editor: the lowest note of the pads (bottom row) and the beat of the first column; a pad is a grid step
    double padStep() const { return snapStep() > 0.0 ? snapStep() : 0.25; }
    void scrollPushTime (int steps);
    void incrementPushStepSize (int increment);
    std::vector<NoteEvent> notesInPad (int column, int row) const;
    void clampPushPadRows();
    void fitPadsToNotes();
    void showNoteOnPads (const NoteEvent& note);  // Moves the pads (if needed) so that they show the note
    void drawPushNotes (juce::Graphics& g);
    void drawPushCurve (juce::Graphics& g);
    enum class PushPanel { none, trimStart, playFrom, waveform, spectralStretch };
    PushPanel pushPanel = PushPanel::none;
    int pushRowNote = 36;
    juce::Range<double> pushAudioRange;
    void showPushPanel (PushPanel panel);
    /** MIDI clips on the Push: the clip's controls in two pages (the upper row's last button turns them), no menus.
        Page 2 (step view): the step sequencer's settings and a row's (the row chosen with a knob, its length). */
    int pushClipPage = 0;
    bool pushStepsPage() const { return mode == Mode::clip && ! audioMode() && pushClipPage == 1 && stepsMode(); }
    void setPushClipPage (int page);
    std::array<PushDisplay::KnobInfo, 8> getPushStepsKnobs();
    void pushStepsKnobIncrement (int knob, int increment);
    std::array<PushDisplay::KnobInfo, 8> getPushPanelKnobs();
    void pushPanelKnobIncrement (int knob, int increment);
    void trimSelectedNoteStarts (double delta);
    int padsLowestNote = 64;
    double padsBeatOffset = 0.0;

    double snapStep() const { return stepsMode() ? stepSize() : snaps[(size_t) snapIndex]; }

    // Step sequencer (the clip's editorView "steps"): rows of notes (stepRows of them from stepBaseNote), each note
    // one step long (stepSize), on the steps. Saved in the clip.
    bool stepsMode() const;
    int stepRows() const;
    int stepBaseNote() const;
    double stepSize() const;
    enum class RowNames { notes, numbers, drums };
    RowNames stepRowNames() const;  // The rows' names: note names, numbers or drum names
    bool stepPluginNames() const;   // The instrument's names first, if it has them
    void setClipProperty (const juce::Identifier& id, const juce::var& value);
    void setStepsMode (bool steps);
    /** The step sequencer's options (rows, lowest note, drum names); for a row (its name long pressed), also Clear row. */
    void showStepRowsMenu (int rowNote = -1, juce::Point<int> screenPosition = {});
    /** Polymeter: a row's length in steps (0: the clip's length). */
    void setRowLength (int note, int steps);
    void showMaxLengthMenu();
    /** A long press (or right click) in the notes or the audio: Play from here (that beat of the clip). */
    void showPlayFromMenu (double beat, juce::Point<int> screenPosition, int rowNote = -1);  // Polymeter: Set row length here
    void clearRow (int midiNote);
    void clampLowestNote();
    juce::String rowName (int note) const;
    double snap (double beats) const { return snapStep() > 0.0 ? std::round (beats / snapStep()) * snapStep() : beats; }
    double viewLength() const;
    /** The beats shown to fit the clip (viewScale 0): the clip, with room after its end. */
    double fitLength() const;
    /** Shows the scroll bar below the notes when the view doesn't show the whole clip, and moves it with the view. */
    void updateTimeScrollBar();
    void scrollBarMoved (juce::ScrollBar*, double newRangeStart) override;
    void centreViewOnNotes();

    Sequencer& sequencer;
    int track = 0, scene = 0;
    Mode mode = Mode::clip;
    juce::String selectedNote;
    juce::StringArray selectedNotes;
    juce::ValueTree lastState;

    // View: the time range shown (viewScale: beats shown, 0: fit the clip) and the lowest note shown
    double viewStart = 0.0, viewScale = 0.0;
    int lowestNote = 48;
    bool needsCentring = true;  // Centre the view on the notes once the piano roll has its size
    static constexpr std::array<double, 5> snaps { 0.0, 0.125, 0.25, 0.5, 1.0 };
    int snapIndex = 2;
    float lastVelocity = 0.8f;

    // Generator (as legacy/Push2Controller/modes/generator_algorithms.py)
    // 0: Rnd, 1: Rnd+, 3: Melody, 4: Arpeggio, 5: Chords, 6: Bassline (piano roll); 0, 2: Pattern, 7: Euclidean (step sequencer)
    int algorithm = 0;
    int patternIndex = 0;
    int generatorRoot = 60, generatorScale = 1, generatorProgression = 0, generatorStyle = 0;  // Melody, arpeggio, chords, bassline
    bool generatorSevenths = false;
    struct GeneratorParam { juce::String name; std::function<juce::String()> value; std::function<void (int direction)> change; };
    /** The parameters of the algorithm (after it, and the pattern). */
    std::vector<GeneratorParam> generatorParams();
    void generateTonal();
    /** A generator parameter changed: with the clip's "Auto apply" on, a new sequence right away. */
    void generatorChanged (bool fromKnob = false);
    struct CallbackTimer : juce::Timer { std::function<void()> callback; void timerCallback() override { if (callback) callback(); } };
    CallbackTimer autoApplyTimer;  // Auto apply from the Push knobs: once they stop turning
    bool generatorAutoApply() const;
    void generateEuclidean();
    static juce::String algorithmName (int index);
    std::vector<int> availableAlgorithms() const;
    void generatePattern();
    double generatorLength = 8.0, generatorMaxDuration = 0.5;
    int generatorDensity = 5;

    using Icon = LedButton::Icon;
    LedButton playButton { "Play", Icon::play }, recordButton { "Rec", Icon::record }, quantizeButton { "Quantize", Icon::quantize };
    LedButton doubleButton { "Double", Icon::doubleClip }, clearButton { "Clear", Icon::deleteClip }, undoButton { "Undo", Icon::undo };
    LedButton deleteNoteButton { "Delete note" }, generateButton { "Generate" };
    LedButton copyButton { "Copy" }, pasteButton { "Paste" };  // On the Push (the clip menu's)
    LedButton pushPanelBackButton { "< Back" }, pushPageButton { "Page 2 >" };
    LedButton pushRowDefaultButton { "Row: clip len" }, pushClearRowButton { "Clear row" };
    LedButton pushSelectAllButton { "Select all" }, pushTrimButton { "Trim start" }, pushPlayFromButton { "Play from..." };
    LedButton pushWaveformButton { "Waveform" }, pushWaveformFitButton { "Fit" };
    LedButton noteBackButton { "< Back" };
    LedButton generatorBackButton { "< Back" }, runGeneratorButton { "Generate" }, pushPatternButton { "Patterns" }, pushAutoApplyButton { "Auto apply" };  // The generator's panel on the Push
    LedButton freezeButton { "Freeze", Icon::freeze };  // In the window in place of "Delete note" (which the Push 2 keeps)
    LedButton gridButton { "Grid" }, closeButton { "Close" }, expressionButton { "Expression" }, lanesButton { "Lanes" };
    LedButton viewButton { "View" }, stepRowsButton { "Rows" };
    // The notes the track plays (after its MIDI effects) while the clip plays, where they played in the clip, outlined
    // over its notes and fading out (see Sequencer::watchPlayedNotes)
    LedButton effectNotesButton { "FX notes" };
    bool showEffectNotes = false;
    struct EffectNote { int note = 0; double start = 0.0, length = -1.0; float velocity = 0.0f; double time = 0.0; };  // length -1: playing
    std::vector<EffectNote> effectNotes;
    CallbackTimer effectNotesTimer;
    static constexpr double effectNotesSeconds = 3.0;  // How long they take to fade out
    /** Whether the track has MIDI effects that are on. */
    bool trackHasMidiEffects() const;
    /** Takes the notes played, and forgets the ones faded out. */
    void updateEffectNotes();  // Piano roll / step sequencer; the step sequencer's rows
    LedButton polymeterButton { "Polymeter" }, maxLengthButton { "Max\nlength" };  // Step sequencer: polymeter
    LedButton expandButton { "Expand", Icon::expand };
    LedButton bpmMultiplierButton { "BPM" };
    LedButton zoomOutButton { "-" }, zoomFitButton { "Fit" }, zoomInButton { "+" };  // Over the piano roll
    juce::ScrollBar timeScrollBar { false };  // Below the piano roll: the part of the clip shown (when it doesn't fit)
    NoteValueControl velocityControl { "Velocity" }, chanceControl { "Chance" }, uTimeControl { "uTime" };  // Selected note
    void layoutOverlays();
    static inline bool expanded = false;  // Kept while the app runs (for the next clip editor)

public:
    bool isExpanded() const override { return expanded; }
    PianoRoll roll { *this };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ClipEditor)
};
