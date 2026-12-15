/*
  ==============================================================================

    MixerPanel.h

    The mixer (Mixer button), sliding up from the bottom like the track panel:
    a channel strip per track (its colour and name, pan, mute and solo, a
    volume fader and a level meter), a thin Metro column (the metronome's
    volume, a vertical slider) and the master strip: the master EQ's curve and
    the limiter's threshold (tap them to edit them, MasterEffectsPanel.h), the
    master volume, the level of the audio output and, next to it, the
    limiter's gain reduction (orange, from the top). Tap a track's name to open
    its panel.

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

    std::pair<float, float> getPeakLevels (int track) const;

    static constexpr float minimumDb = -60.0f, maximumDb = 12.0f;

    /** Fader position (0..1) of a volume in dB, and back (the same scale as the faders). */
    static float positionForDb (float db);
    static float dbForPosition (float position);
    static juce::String dbText (float db) { return db <= minimumDb + 0.05f ? juce::String ("-inf") : (db > 0.0f ? "+" : "") + juce::String (db, 1); }

private:
    int getNumTracks() const;
    void addStrips();

    Sequencer& sequencer;
    TrackAudioEngine& engine;
    juce::OwnedArray<class ChannelStrip> strips;  // One per track, then the master
    std::unique_ptr<class MetronomeStrip> metronomeStrip;
    LedButton closeButton { "Close" };
    std::unique_ptr<juce::LookAndFeel_V4> lookAndFeel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MixerPanel)
};


/** The mixer's Metro column: the metronome's volume (a vertical slider, -60 dB (silent) to +6 dB; double click: 0 dB). */
class MetronomeStrip : public juce::Component
{
public:
    explicit MetronomeStrip (Sequencer& sequencerToUse);

    void update();  // From the session (call it periodically)
    void paint (juce::Graphics& g) override;
    void resized() override;

    static constexpr float minimumDb = -60.0f, maximumDb = 6.0f;

private:
    Sequencer& sequencer;
    juce::Label title, dbLabel;
    juce::Slider volume;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MetronomeStrip)
};


/** A channel strip of the mixer: a track's (its name, pan, mute, solo, volume fader and level meter) or the
    master's (volume and level). Also the output section of the track panel (without the name). */
class ChannelStrip : public juce::Component
{
public:
    ChannelStrip (TrackAudioEngine& engineToUse, int trackIndex, bool showName = true);  // trackIndex -1: the master
    ~ChannelStrip() override;

    std::function<void (int track)> onNameTapped;
    std::pair<float, float> getPeakLevels() const { return levels; }
    LedButton* getMuteButton() { return track >= 0 ? &muteButton : nullptr; }

    void update();  // From the settings and the meters (call it periodically)
    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    bool isOn (const juce::Identifier& property) const;

    TrackAudioEngine& engine;
    int track;
    bool showName;
    juce::Colour colour;
    LedButton nameButton, muteButton { "M" }, soloButton { "S" };
    juce::Slider pan, fader;
    juce::Label dbLabel, panLabel;
    LevelMeter meter;
    std::pair<float, float> levels {};
    // The master's EQ and limiter, and the limiter's gain reduction (dB) next to the meter
    std::unique_ptr<class MasterEffectThumbnail> eqThumbnail, limiterThumbnail;
    float limiterReduction = 0.0f;
    juce::Rectangle<int> reductionArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChannelStrip)
};
