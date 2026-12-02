/*
  ==============================================================================

    KeyboardPanel.h

    On-screen keyboard of the native UI (Keys button): a panel at the bottom
    of the window that plays MIDI into Shepherd as if it came from a MIDI
    input device ("On-screen keyboard"). The tracks monitoring their input
    (the selected one) play it, and the clips recording record it. Several
    notes can be played at once (multitouch). It goes over the bottom of the
    clip grid (as the other panels). Three layouts (the Layout button), and
    the panel is as tall as the layout needs:

    - Keys: a piano keyboard; the velocity follows where the key is touched
      (stronger towards the bottom). Octave -/+ move it by octaves.
    - 4x4 pads: drum pads (as the Push 2 rhythmic mode: 36..51 from the bottom
      left); Octave -/+ move them by banks of 16.
    - Melodic pads: 8 rows of square pads, as many columns as fit (8 to 16) (as the Push 2 melodic mode: rows a fourth apart from
      the root note at the bottom left; the root notes in the track colour, the
      other notes of the scale light and the ones out of it dark). Octave -/+
      move the root by octaves, Root by semitones (long press: down), Scale
      changes the scale (PadLayouts.h).

    The notes the selected track is playing (its clips and its input, see
    Sequencer::isMonitoredNoteOn) are shown on the keys and pads (green), as on
    the Push 2.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "ShepherdWidgets.h"

class KeyboardPanel : public juce::Component,
                      private juce::MidiKeyboardState::Listener
{
public:
    enum class Layout { keys, pads4x4, pads16x8 };

    /** Called with each note on and note off (message thread). */
    std::function<void (const juce::MidiMessage&)> onMidiMessage;
    /** Called when the layout changes (the panel's height too). */
    std::function<void()> onLayoutChanged;

    explicit KeyboardPanel (Layout initialLayout = Layout::keys);
    ~KeyboardPanel() override;

    Layout getLayout() const { return layout; }
    void setLayout (Layout newLayout);
    /** The panel's height for its layout, in a window of the given height (at most maximumHeight). */
    int getPreferredHeight (int windowHeight, int maximumHeight) const;

    /** What to show (call it periodically): the track colour and whether each note is being played. */
    void setPlayingNotes (juce::Colour trackColour, std::function<bool (int)> isNotePlaying);

    /** Releases the keys and pads being played (sends their note offs). */
    void allNotesOff();

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    class Keyboard;
    class Pads;

    void handleNoteOn (juce::MidiKeyboardState*, int midiChannel, int midiNoteNumber, float velocity) override;
    void handleNoteOff (juce::MidiKeyboardState*, int midiChannel, int midiNoteNumber, float velocity) override;
    void octave (int direction);
    void updateLabels();
    int padNote (int column, int rowFromBottom) const;

    static constexpr int midiChannel = 1;
    Layout layout = Layout::keys;
    int keysOctave = 4;      // The lowest visible key is the C with MIDI note keysOctave * 12 (48: C2)
    int drumBankStart = 36;  // 4x4
    int melodicRoot = 64;    // 16x8 (as the Python controller)
    int scaleIndex = 0;

    juce::MidiKeyboardState keyboardState;
    std::unique_ptr<Keyboard> keyboard;
    std::unique_ptr<Pads> pads;
    LedButton layoutButton, octaveDownButton { "Oct -" }, octaveUpButton { "Oct +" }, rootButton { "Root" }, scaleButton { "Scale" };
    juce::Label rangeLabel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KeyboardPanel)
};
