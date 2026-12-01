/*
  ==============================================================================

    PushDisplay.h

    A simulated Push2 display (960x160 pixels, scaled to the component),
    drawn like the Push2 controller (Push2Controller/utils.py and its modes):

    - Session page: for each track, the clip that is playing (or cued to play)
      with a progress bar, its position and length, and its notes (as in
      ClipTriggeringMode).
    - Setup page: a title and a value for each of the 8 knobs.
    - Track labels at the bottom (TrackSelectionMode): the output device of
      each track, "+" if it monitors its input; the selected track inverted.
    - Notifications (e.g. "Tempo: 120 bpm"), fading out in 3 seconds.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "ShepherdModel.h"


class PushDisplay : public juce::Component
{
public:
    static constexpr int width = 960, height = 160;  // Push2 display

    enum class Page { session, setup };

    struct KnobInfo
    {
        juce::String title, value;
        juce::Colour colour = ShepherdColours::white;
    };

    /** What to draw (call it periodically, it repaints). */
    void update (const juce::ValueTree& newState, Page newPage, int newSelectedTrack, std::array<KnobInfo, 8> newKnobs);

    void showNotification (const juce::String& text);

    void paint (juce::Graphics& g) override;

    /** Draws the display on a 960x160 canvas (also used by tests and snapshots). */
    void drawDisplay (juce::Graphics& g);

private:
    void drawSessionPage (juce::Graphics& g);
    void drawSetupPage (juce::Graphics& g);
    void drawTrackLabels (juce::Graphics& g);
    void drawNotification (juce::Graphics& g);

    juce::ValueTree state;
    Page page = Page::session;
    int selectedTrack = 0;
    std::array<KnobInfo, 8> knobs;
    juce::String notificationText;
    double notificationTime = 0.0;
    static constexpr double notificationSeconds = 3.0;
};
