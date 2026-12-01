/*
  ==============================================================================

    KeyboardPanel.h

    On-screen keyboard of the native UI (Keys button): a piano keyboard at the
    bottom of the window that plays MIDI into Shepherd as if it came from a
    MIDI input device ("On-screen keyboard"). The tracks monitoring their input
    (the selected one) play it, and the clips recording record it. Several
    keys can be played at once (multitouch); the velocity follows where the
    key is touched (stronger towards the bottom).

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "ShepherdWidgets.h"

class KeyboardPanel : public juce::Component,
                      private juce::MidiKeyboardState::Listener
{
public:
    /** Called with each note on and note off (message thread). */
    std::function<void (const juce::MidiMessage&)> onMidiMessage;

    KeyboardPanel();
    ~KeyboardPanel() override;

    /** Releases the keys being played (sends their note offs). */
    void allNotesOff();

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    void handleNoteOn (juce::MidiKeyboardState*, int midiChannel, int midiNoteNumber, float velocity) override;
    void handleNoteOff (juce::MidiKeyboardState*, int midiChannel, int midiNoteNumber, float velocity) override;
    void setOctave (int newOctave);

    static constexpr int midiChannel = 1;
    int octave = 4;  // The lowest visible key is the C with MIDI note octave * 12 (48: C2, as the clip editor names notes)
    juce::MidiKeyboardState keyboardState;
    juce::MidiKeyboardComponent keyboard { keyboardState, juce::MidiKeyboardComponent::horizontalKeyboard };
    LedButton octaveDownButton { "Oct -" }, octaveUpButton { "Oct +" };
    juce::Label octaveLabel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KeyboardPanel)
};
