/*
  ==============================================================================

    ClipEditor.h

    The clip editor, sliding up from the bottom when a clip is opened (long
    press on a clip). It has the options of the Push2 controller's clip edit
    mode, on its header and on the knobs:

    - Clip (knobs): clip of the track, length, quantization, BPM multiplier,
      view scale, grid, note offset. Header: play/stop, record, double, clear,
      undo, quantize, generate.
    - Note (knobs, when a note is selected): note, start, duration, micro time,
      chance, velocity.
    - Generator (knobs, "Generate" button): algorithm (Rnd, Rnd+) and its
      parameters; tap the first knob to replace the sequence with a new one.

    With a Push 2, its pads are a step editor of the clip (as the Python
    controller's clip edit mode): 8 notes (rows) by 8 steps of the grid
    (columns). Tap an empty pad to add a note, tap a note to remove it, long
    press a note to select it (tap again to unselect); Up/Down move the notes
    shown by 7 (Shift: 1), Left/Right by a step. The note's first pad is in the
    track colour and the rest darker, the selected note white (pulsing), and
    the playhead a white column. The piano roll shows the pads' area. Double,
    Quantize, Delete (clear) and Record act on the clip, Clip toggles the
    generator.

    And a piano roll: tap an empty cell to add a note (of the grid's length),
    tap a note to select it, double tap it to delete it, drag it to move it
    (time and pitch), drag its left or right edge to change its start or end;
    tap the selected note to unselect it.
    Drag the empty area or the keyboard (or scroll) to move the view, pinch to
    zoom.

    All the changes are actions on the sequencer (/clip/editSequence, ...).

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "Sequencer.h"
#include "ShepherdWidgets.h"


class ClipEditor : public BottomSheet
{
public:
    explicit ClipEditor (Sequencer& sequencerToUse);

    void setClip (int trackIndex, int sceneIndex);
    int getTrack() const { return track; }
    int getScene() const { return scene; }

    void update() override;
    bool usesKnobs() const override { return true; }
    std::array<PushDisplay::KnobInfo, 8> getKnobs() override;
    void knobIncrement (int knob, int increment) override;
    void knobTapped (int knob) override;
    /** Push 2 upper row: Play and Quantize where the Python controller had them (1 and 3), then the other buttons. */
    std::array<LedButton*, 8> getUpperRowButtons() override
    {
        return { &playButton, &recordButton, &quantizeButton, &doubleButton, &clearButton, &undoButton, &deleteNoteButton, &generateButton };
    }

    // Push 2 step editor
    bool usesPads() const override { return true; }
    std::array<std::array<PadLed, 8>, 8> getPads() override;
    void padPressed (int column, int row, int velocity, bool longPress) override;
    bool arrowPressed (int dx, int dy, bool shift) override;
    LedButton* getPushActionButton (const juce::String& name) override;

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    enum class Mode { clip, note, generator };

    class PianoRoll : public juce::Component
    {
    public:
        explicit PianoRoll (ClipEditor& ownerToUse) : owner (ownerToUse) {}
        void paint (juce::Graphics& g) override;
        void mouseDown (const juce::MouseEvent& e) override;
        void mouseDrag (const juce::MouseEvent& e) override;
        void mouseUp (const juce::MouseEvent& e) override;
        void mouseDoubleClick (const juce::MouseEvent& e) override;
        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;
        void mouseMagnify (const juce::MouseEvent& e, float scaleFactor) override;

        static constexpr float keyboardWidth = 46.0f, rowHeight = 18.0f, edgeWidth = 10.0f;
        int numVisibleRows() const { return juce::jmax (1, (int) std::ceil ((float) getHeight() / rowHeight)); }

    private:
        juce::Rectangle<float> rollArea() const { return getLocalBounds().toFloat().withTrimmedLeft (keyboardWidth); }
        float xForBeat (double beat) const;
        double beatForX (float x) const;
        float yForNote (int note) const;  // Top of the row
        int noteForY (float y) const;
        juce::Rectangle<float> noteBounds (const NoteEvent& note) const;
        const NoteEvent* noteAt (juce::Point<float> position) const;

        ClipEditor& owner;
        enum class Drag { none, scroll, move, resizeStart, resizeEnd };
        Drag drag = Drag::none;
        NoteEvent dragNote;   // The note when the drag started
        bool dragged = false;
        double dragViewStart = 0.0;
        int dragLowestNote = 0;
        juce::String lastAddedNote;
        juce::String tappedSelectedNote;  // The touch started on the note that was selected  // A double tap on an empty cell must not delete the note its first tap added
    };

    // Helpers to read the clip and send actions
    juce::ValueTree clipState() const;
    ClipInfo clipInfo() const { return ClipInfo::fromState (clipState()); }
    double length() const { return clipInfo().length; }
    int meter() const;
    void clipAction (const juce::String& action, juce::StringArray extra = {});
    void editNote (const juce::String& uuid, juce::DynamicObject::Ptr properties);
    void removeNote (const juce::String& uuid);
    juce::String addNote (int midiNote, double timestamp, double duration, float velocity);
    std::optional<NoteEvent> getNote (const juce::String& uuid) const;
    void selectNote (const juce::String& uuid);
    void setLength (double newLength);
    void generateSequence();

    // Push 2 step editor: the lowest note of the pads (bottom row) and the beat of the first column; a pad is a grid step
    double padStep() const { return snapStep() > 0.0 ? snapStep() : 0.25; }
    std::vector<NoteEvent> notesInPad (int column, int row) const;
    void fitPadsToNotes();
    int padsLowestNote = 64;
    double padsBeatOffset = 0.0;

    double snapStep() const { return snaps[(size_t) snapIndex]; }
    double snap (double beats) const { return snapStep() > 0.0 ? std::round (beats / snapStep()) * snapStep() : beats; }
    double viewLength() const;
    void centreViewOnNotes();

    Sequencer& sequencer;
    int track = 0, scene = 0;
    Mode mode = Mode::clip;
    juce::String selectedNote;
    juce::ValueTree lastState;

    // View: the time range shown (viewScale: beats shown, 0: fit the clip) and the lowest note shown
    double viewStart = 0.0, viewScale = 0.0;
    int lowestNote = 48;
    bool needsCentring = true;  // Centre the view on the notes once the piano roll has its size
    static constexpr std::array<double, 5> snaps { 0.0, 0.125, 0.25, 0.5, 1.0 };
    int snapIndex = 2;
    float lastVelocity = 0.8f;

    // Generator (as Push2Controller/modes/generator_algorithms.py)
    int algorithm = 0;  // 0: Rnd, 1: Rnd+
    double generatorLength = 8.0, generatorMaxDuration = 0.5;
    int generatorDensity = 5;

    LedButton playButton { "Play" }, recordButton { "Rec" }, quantizeButton { "Quantize" }, doubleButton { "Double" };
    LedButton clearButton { "Clear" }, undoButton { "Undo" }, deleteNoteButton { "Delete note" }, generateButton { "Generate" };
    LedButton gridButton { "Grid" }, closeButton { "Close" };
    PianoRoll roll { *this };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ClipEditor)
};
