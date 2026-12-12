/*
  ==============================================================================

    Push2DisplayRenderer.h

    Draws the Push 2 display (960x160 pixels) as the Python controller did
    (legacy/Push2Controller/utils.py and its modes). It shows more than the slim
    display of the app's window (PushDisplay), which only has the knobs:

    - Session page: for each track, the clip that is playing (or cued to play)
      with its notes (as in ClipTriggeringMode) or, for audio clips and frozen
      clips, its waveform; a playhead, a progress bar, its position and length.
      Or the grid of clips: 8 scenes, a rectangle per clip (its progress if it
      plays, blinking if cued), the selected scene framed.
    - Other pages (setup, clip editor, track panel, mixer): a title and a value
      for each of the 8 encoders, with a bar for the values that have a
      position, and at the top what the upper row buttons do (if anything).
    - Note modes (pads playing notes): the layout, its range and scale.
    - Track labels at the bottom (TrackSelectionMode): the name of each
      track, "+" if it monitors its input; the selected track inverted.
    - Notifications (e.g. "Tempo: 120 bpm"), fading out in 3 seconds.
    - The open Push page (PushPage.h) or sheet can draw over the knobs
      (drawExtra), and use the lower row (its labels instead of the tracks).
      A page can also draw the rows' labels or the knobs itself (regions).

    It can render more often than the state changes (the clips' playheads
    are updated in it 20 times per second): between updates, the playheads of
    the clips playing move on with the tempo.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "ShepherdModel.h"
#include "PushDisplay.h"
#include "Push2Device.h"
#include "PushPage.h"


class Push2DisplayRenderer
{
public:
    static constexpr int width = Push2::displayWidth, height = Push2::displayHeight;

    /** What to draw. showClips: the session page (otherwise, the knobs). */
    void update (const juce::ValueTree& newState, bool newShowClips, int newSelectedTrack, const std::array<PushDisplay::KnobInfo, 8>& newKnobs,
                 const std::array<PushButtonInfo, 8>& newUpperRow = {}, const juce::String& newPadModeText = {},
                 std::optional<std::array<PushButtonInfo, 8>> newLowerRow = {}, int newPageRegions = 0);
    /** The session page: the waveform (peaks 0..1, from the clip's start to its end) of the clip shown in each track,
        for audio clips and frozen clips (empty: its notes). */
    void setSessionWaveforms (std::array<std::vector<float>, 8> newWaveforms) { sessionWaveforms = std::move (newWaveforms); }
    /** The session page as the grid of clips (8 scenes from firstScene: a rectangle per clip, its progress if it
        plays), with the selected scene framed; otherwise the clip playing in each track. */
    void setSessionGrid (bool grid, int firstScene, int selectedScene, int selectedTrack = -1)
    {
        sessionGrid = grid; gridFirstScene = firstScene; gridSelectedScene = selectedScene; gridSelectedTrack = selectedTrack;
    }
    /** Drawn after the knobs (the open page's or sheet's drawing), and whether it moves by itself. */
    std::function<void (juce::Graphics&)> drawExtra;
    std::function<bool()> isExtraAnimating;
    void showNotification (const juce::String& text);
    void clearNotification() { notificationText.clear(); }

    /** Whether the frames change by themselves: clips playing in the session page, or a notification fading. */
    bool isAnimating() const;

    /** Renders a frame (reusing the same image). */
    const juce::Image& render();
    /** Draws the display on a 960x160 canvas. */
    void draw (juce::Graphics& g);

private:
    void drawSessionPage (juce::Graphics& g);
    void drawSessionGrid (juce::Graphics& g);
    void drawKnobs (juce::Graphics& g);
    void drawTrackLabels (juce::Graphics& g);
    void drawLowerRow (juce::Graphics& g);
    void drawNotification (juce::Graphics& g);

    juce::ValueTree state;
    bool showClips = true;
    int selectedTrack = 0;
    std::array<PushDisplay::KnobInfo, 8> knobs;
    std::array<PushButtonInfo, 8> upperRow;
    std::optional<std::array<PushButtonInfo, 8>> lowerRow;
    int pageRegions = 0;  // The regions the open page draws itself (PushPage::DisplayRegion)
    std::array<std::vector<float>, 8> sessionWaveforms;
    bool sessionGrid = false;
    int gridFirstScene = 0, gridSelectedScene = 0, gridSelectedTrack = -1;
    juce::String padModeText;
    juce::String notificationText;
    double notificationTime = 0.0;
    static constexpr double notificationSeconds = 3.0;
    juce::Image image { juce::Image::RGB, width, height, true };

    /** The playhead of a clip playing, moved on with the tempo since the state last changed it. */
    double movingPlayhead (int track, const ClipInfo& clip);
    struct Playhead { double value = -1.0, time = 0.0; };
    std::array<Playhead, 8> playheads;
};
