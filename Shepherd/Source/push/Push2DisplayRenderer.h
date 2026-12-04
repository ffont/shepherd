/*
  ==============================================================================

    Push2DisplayRenderer.h

    Draws the Push 2 display (960x160 pixels) as the Python controller did
    (legacy/Push2Controller/utils.py and its modes). It shows more than the slim
    display of the app's window (PushDisplay), which only has the knobs:

    - Session page: for each track, the clip that is playing (or cued to play)
      with a progress bar, its position and length, and its notes (as in
      ClipTriggeringMode).
    - Other pages (setup, clip editor, track panel, mixer): a title and a value
      for each of the 8 encoders, with a bar for the values that have a
      position, and at the top what the upper row buttons do (if anything).
    - Note modes (pads playing notes): the layout, its range and scale.
    - Track labels at the bottom (TrackSelectionMode): the output device of
      each track, "+" if it monitors its input; the selected track inverted.
    - Notifications (e.g. "Tempo: 120 bpm"), fading out in 3 seconds.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "ShepherdModel.h"
#include "PushDisplay.h"
#include "Push2Device.h"


class Push2DisplayRenderer
{
public:
    static constexpr int width = Push2::displayWidth, height = Push2::displayHeight;

    /** What to draw. showClips: the session page (otherwise, the knobs). */
    void update (const juce::ValueTree& newState, bool newShowClips, int newSelectedTrack, const std::array<PushDisplay::KnobInfo, 8>& newKnobs,
                 const std::array<juce::String, 8>& newUpperRowLabels = {}, const juce::String& newPadModeText = {});
    void showNotification (const juce::String& text);
    void clearNotification() { notificationText.clear(); }

    /** Renders a frame (reusing the same image). */
    const juce::Image& render();
    /** Draws the display on a 960x160 canvas. */
    void draw (juce::Graphics& g);

private:
    void drawSessionPage (juce::Graphics& g);
    void drawKnobs (juce::Graphics& g);
    void drawTrackLabels (juce::Graphics& g);
    void drawNotification (juce::Graphics& g);

    juce::ValueTree state;
    bool showClips = true;
    int selectedTrack = 0;
    std::array<PushDisplay::KnobInfo, 8> knobs;
    std::array<juce::String, 8> upperRowLabels;
    juce::String padModeText;
    juce::String notificationText;
    double notificationTime = 0.0;
    static constexpr double notificationSeconds = 3.0;
    juce::Image image { juce::Image::RGB, width, height, true };
};
