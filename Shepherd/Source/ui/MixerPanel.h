/*
  ==============================================================================

    MixerPanel.h

    The mixer (Mixer button), sliding up from the bottom like the track panel:
    a channel strip per track (its colour and name, pan, mute and solo, a
    volume fader and a level meter) and the master strip (master volume and
    the level of the audio output). Tap a track's name to open its panel.

    The track volumes are the same gains as in the track panel. While the
    mixer is open the knobs set the track volumes.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "Sequencer.h"
#include "ShepherdWidgets.h"
#include "TrackAudioEngine.h"


class MixerPanel : public BottomSheet
{
public:
    MixerPanel (Sequencer& sequencerToUse, TrackAudioEngine& engineToUse);
    ~MixerPanel() override;

    /** A track's name was tapped. */
    std::function<void (int track)> onTrackTapped;

    void update() override;
    void paint (juce::Graphics& g) override;
    void resized() override;

    bool usesKnobs() const override { return true; }
    std::array<PushDisplay::KnobInfo, 8> getKnobs() override;
    void knobIncrement (int knob, int increment) override;
    void knobTapped (int knob) override;
    /** Push 2 upper row: the mute buttons of the tracks. */
    std::array<LedButton*, 8> getUpperRowButtons() override;

    static constexpr float minimumDb = -60.0f, maximumDb = 12.0f;

    /** Fader position (0..1) of a volume in dB, and back (the same scale as the faders). */
    static float positionForDb (float db);
    static float dbForPosition (float position);
    static juce::String dbText (float db) { return db <= minimumDb + 0.05f ? juce::String ("-inf") : (db > 0.0f ? "+" : "") + juce::String (db, 1); }

private:
    class Strip;

    int getNumTracks() const;

    Sequencer& sequencer;
    TrackAudioEngine& engine;
    juce::OwnedArray<Strip> strips;  // One per track, then the master
    LedButton closeButton { "Close" };
    std::unique_ptr<juce::LookAndFeel_V4> lookAndFeel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MixerPanel)
};
