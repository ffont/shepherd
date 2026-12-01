/*
  ==============================================================================

    KeyboardPanel.cpp

  ==============================================================================
*/

#include "KeyboardPanel.h"

KeyboardPanel::KeyboardPanel()
{
    keyboardState.addListener (this);
    keyboard.setMidiChannel (midiChannel);
    keyboard.setVelocity (0.8f, true);  // From where the key is touched
    keyboard.setScrollButtonsVisible (false);
    keyboard.setWantsKeyboardFocus (false);
    keyboard.setColour (juce::MidiKeyboardComponent::whiteNoteColourId, juce::Colour (0xffe8e8e8));
    keyboard.setColour (juce::MidiKeyboardComponent::blackNoteColourId, ShepherdColours::panel);
    keyboard.setColour (juce::MidiKeyboardComponent::keySeparatorLineColourId, ShepherdColours::grayDark);
    keyboard.setColour (juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, juce::Colours::transparentBlack);
    keyboard.setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, ShepherdColours::orange.withAlpha (0.85f));
    keyboard.setColour (juce::MidiKeyboardComponent::shadowColourId, juce::Colours::transparentBlack);
    keyboard.setColour (juce::MidiKeyboardComponent::upDownButtonBackgroundColourId, ShepherdColours::control);
    addAndMakeVisible (keyboard);

    octaveDownButton.onTap = [this] { setOctave (octave - 1); };
    octaveUpButton.onTap = [this] { setOctave (octave + 1); };
    addAndMakeVisible (octaveDownButton);
    addAndMakeVisible (octaveUpButton);
    octaveLabel.setJustificationType (juce::Justification::centred);
    octaveLabel.setColour (juce::Label::textColourId, ShepherdColours::white);
    octaveLabel.setFont (juce::Font (juce::FontOptions (14.0f, juce::Font::bold)));
    octaveLabel.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (octaveLabel);
    setOctave (octave);
}

KeyboardPanel::~KeyboardPanel()
{
    allNotesOff();
    keyboardState.removeListener (this);
}

void KeyboardPanel::allNotesOff()
{
    keyboardState.allNotesOff (midiChannel);
}

void KeyboardPanel::handleNoteOn (juce::MidiKeyboardState*, int channel, int note, float velocity)
{
    if (onMidiMessage)
        onMidiMessage (juce::MidiMessage::noteOn (channel, note, velocity));
}

void KeyboardPanel::handleNoteOff (juce::MidiKeyboardState*, int channel, int note, float velocity)
{
    if (onMidiMessage)
        onMidiMessage (juce::MidiMessage::noteOff (channel, note, velocity));
}

void KeyboardPanel::setOctave (int newOctave)
{
    // The visible keys change: release the ones being played so that no note stays on
    octave = juce::jlimit (0, 9, newOctave);
    allNotesOff();
    // The keys start at the octave's C (without scroll buttons the keyboard starts at the start of its range)
    keyboard.setAvailableRange (octave * 12, 127);
    octaveLabel.setText (juce::MidiMessage::getMidiNoteName (octave * 12, true, true, 3), juce::dontSendNotification);  // Note 60 is C3, as in the clip editor
    octaveDownButton.setEnabledLook (octave > 0);
    octaveUpButton.setEnabledLook (octave < 9);
}

void KeyboardPanel::paint (juce::Graphics& g)
{
    g.setColour (ShepherdColours::panel.darker (0.3f));
    g.fillRoundedRectangle (getLocalBounds().toFloat().withTrimmedBottom (-8.0f), 10.0f);
    g.setColour (ShepherdColours::control);
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f).withTrimmedBottom (-8.0f), 10.0f, 1.0f);
}

void KeyboardPanel::resized()
{
    auto b = getLocalBounds().reduced (8);
    auto controls = b.removeFromLeft (juce::jlimit (64, 90, b.getWidth() / 12));
    b.removeFromLeft (8);
    const int buttonHeight = (controls.getHeight() - 8) / 3;
    octaveUpButton.setBounds (controls.removeFromTop (buttonHeight));
    controls.removeFromTop (4);
    octaveDownButton.setBounds (controls.removeFromBottom (buttonHeight));
    controls.removeFromBottom (4);
    octaveLabel.setBounds (controls);

    // About two and a half octaves on an iPad, from the lowest C
    keyboard.setBounds (b);
    keyboard.setKeyWidth (juce::jlimit (30.0f, 64.0f, (float) b.getWidth() / 17.0f));
}
