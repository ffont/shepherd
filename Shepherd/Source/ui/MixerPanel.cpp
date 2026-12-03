/*
  ==============================================================================

    MixerPanel.cpp

  ==============================================================================
*/

#include "MixerPanel.h"

namespace
{
    constexpr float faderMidPointDb = -12.0f;  // The middle of the faders (and knobs)

    float faderSkew()
    {
        return std::log (0.5f) / std::log ((faderMidPointDb - MixerPanel::minimumDb) / (MixerPanel::maximumDb - MixerPanel::minimumDb));
    }

    juce::String panText (float pan)
    {
        const int amount = juce::roundToInt (std::abs (pan) * 50.0f);
        return amount == 0 ? juce::String ("C") : (pan < 0.0f ? "L" : "R") + juce::String (amount);
    }
}

float MixerPanel::positionForDb (float db)
{
    const float proportion = (juce::jlimit (minimumDb, maximumDb, db) - minimumDb) / (maximumDb - minimumDb);
    return std::pow (proportion, faderSkew());
}

float MixerPanel::dbForPosition (float position)
{
    return minimumDb + (maximumDb - minimumDb) * std::pow (juce::jlimit (0.0f, 1.0f, position), 1.0f / faderSkew());
}

//==============================================================================

/** A channel strip: a track's (name, pan, mute, solo, volume and level) or the master's (volume and level). */
class MixerPanel::Strip : public juce::Component
{
public:
    Strip (MixerPanel& ownerToUse, int trackIndex)
        : owner (ownerToUse), track (trackIndex), colour (trackIndex >= 0 ? ShepherdColours::trackColour (trackIndex) : ShepherdColours::white)
    {
        nameButton.setLabel (track >= 0 ? "Track " + juce::String (track + 1) : juce::String ("Master"));
        nameButton.setLed (track >= 0 ? ShepherdColours::darker1 (colour) : ShepherdColours::control);
        nameButton.onTap = [this] { if (track >= 0 && owner.onTrackTapped) owner.onTrackTapped (track); };
        addAndMakeVisible (nameButton);

        fader.setSliderStyle (juce::Slider::LinearVertical);
        fader.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        fader.setRange (minimumDb, maximumDb, 0.1);
        fader.setSkewFactorFromMidPoint (faderMidPointDb);
        fader.setDoubleClickReturnValue (true, 0.0);
        fader.setColour (juce::Slider::trackColourId, colour.withAlpha (0.8f));
        fader.setColour (juce::Slider::backgroundColourId, ShepherdColours::black);
        fader.setColour (juce::Slider::thumbColourId, ShepherdColours::white);
        fader.onValueChange = [this]
        {
            const float db = fader.getValue() <= minimumDb + 0.05 ? -100.0f : (float) fader.getValue();
            if (track >= 0)
                owner.engine.setGain (track, db);
            else
                owner.engine.setMasterGain (db);
        };
        addAndMakeVisible (fader);
        addAndMakeVisible (meter);
        for (auto* label : { &dbLabel, &panLabel })
        {
            label->setJustificationType (juce::Justification::centred);
            label->setColour (juce::Label::textColourId, ShepherdColours::white);
            label->setFont (juce::Font (juce::FontOptions (12.0f)));
            label->setInterceptsMouseClicks (false, false);
            addAndMakeVisible (*label);
        }

        if (track >= 0)
        {
            pan.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            pan.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            pan.setRange (-1.0, 1.0, 0.02);
            pan.setDoubleClickReturnValue (true, 0.0);
            pan.getProperties().set ("bipolar", true);  // Filled from the centre
            pan.setColour (juce::Slider::rotarySliderFillColourId, colour);
            pan.setColour (juce::Slider::rotarySliderOutlineColourId, ShepherdColours::control);
            pan.onValueChange = [this] { owner.engine.setPan (track, (float) pan.getValue()); };
            addAndMakeVisible (pan);
            muteButton.onTap = [this] { owner.engine.setMute (track, ! isOn (TrackAudioIDs::mute)); };
            soloButton.onTap = [this] { owner.engine.setSolo (track, ! isOn (TrackAudioIDs::solo)); };
            addAndMakeVisible (muteButton);
            addAndMakeVisible (soloButton);
        }
        else
        {
            panLabel.setText ("Output", juce::dontSendNotification);
            panLabel.setColour (juce::Label::textColourId, ShepherdColours::dimText);
        }
        update();
    }

    LedButton* getMuteButton() { return track >= 0 ? &muteButton : nullptr; }

    void update()
    {
        float db = 0.0f;
        std::pair<float, float> levels;
        if (track >= 0)
        {
            const auto audio = owner.engine.getTrackAudioState (track, false);
            db = audio.getProperty (TrackAudioIDs::gain, 0.0f);
            const float panValue = audio.getProperty (TrackAudioIDs::pan, 0.0f);
            if (! pan.isMouseButtonDown())
                pan.setValue (panValue, juce::dontSendNotification);
            panLabel.setText (panText ((float) pan.getValue()), juce::dontSendNotification);
            muteButton.setLed (isOn (TrackAudioIDs::mute) ? ShepherdColours::orange.darker (0.3f) : ShepherdColours::control);
            soloButton.setLed (isOn (TrackAudioIDs::solo) ? ShepherdColours::cyan.darker (0.4f) : ShepherdColours::control);
            levels = owner.engine.getAndResetPeakLevels (track);
        }
        else
        {
            db = owner.engine.getMasterGain();
            levels = owner.engine.getAndResetMasterPeakLevels();
        }
        if (! fader.isMouseButtonDown())
            fader.setValue (db, juce::dontSendNotification);
        dbLabel.setText (dbText ((float) fader.getValue()) + " dB", juce::dontSendNotification);
        meter.setLevels (levels.first, levels.second);
    }

    void paint (juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds().toFloat().reduced (2.0f);
        g.setColour (ShepherdColours::panel);
        g.fillRoundedRectangle (bounds, 6.0f);
        g.setColour (colour.withAlpha (0.9f));
        g.fillRoundedRectangle (bounds.withHeight (4.0f), 2.0f);
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced (6, 8);
        b.removeFromTop (2);
        nameButton.setBounds (b.removeFromTop (30));
        b.removeFromTop (4);
        auto panArea = b.removeFromTop (juce::jlimit (36, 56, b.getHeight() / 5));
        pan.setBounds (panArea.withSizeKeepingCentre (panArea.getHeight(), panArea.getHeight()));
        panLabel.setBounds (b.removeFromTop (16));
        b.removeFromTop (2);
        if (track >= 0)
        {
            auto buttons = b.removeFromTop (28);
            muteButton.setBounds (buttons.removeFromLeft (buttons.getWidth() / 2).reduced (1, 0));
            soloButton.setBounds (buttons.reduced (1, 0));
        }
        else
        {
            b.removeFromTop (28);
        }
        b.removeFromTop (4);
        dbLabel.setBounds (b.removeFromBottom (18));
        auto meterArea = b.removeFromRight (juce::jlimit (14, 22, b.getWidth() / 3));
        meter.setBounds (meterArea.reduced (0, 6));
        fader.setBounds (b);
    }

private:
    bool isOn (const juce::Identifier& property) const
    {
        return owner.engine.getTrackAudioState (track, false).getProperty (property, false);
    }

    MixerPanel& owner;
    int track;  // -1: master
    juce::Colour colour;
    LedButton nameButton, muteButton { "M" }, soloButton { "S" };
    juce::Slider pan, fader;
    juce::Label dbLabel, panLabel;
    LevelMeter meter;
};

//==============================================================================

MixerPanel::MixerPanel (Sequencer& sequencerToUse, TrackAudioEngine& engineToUse)
    : sequencer (sequencerToUse), engine (engineToUse)
{
    lookAndFeel = std::make_unique<ShepherdLookAndFeel> (juce::LookAndFeel_V4::getMidnightColourScheme());
    lookAndFeel->setColour (juce::Slider::rotarySliderOutlineColourId, ShepherdColours::control);
    lookAndFeel->setColour (juce::Slider::thumbColourId, ShepherdColours::white);
    setLookAndFeel (lookAndFeel.get());

    closeButton.onTap = [this] { if (onClose) onClose(); };
    addAndMakeVisible (closeButton);
    for (int t = 0; t < getNumTracks(); ++t)
        addAndMakeVisible (strips.add (new Strip (*this, t)));
    addAndMakeVisible (strips.add (new Strip (*this, -1)));
}

MixerPanel::~MixerPanel()
{
    strips.clear();
    setLookAndFeel (nullptr);
}

int MixerPanel::getNumTracks() const
{
    return juce::jmin (8, (int) ShepherdModel::getTracks (sequencer.getState()).size());
}

void MixerPanel::update()
{
    if (strips.size() != getNumTracks() + 1)
    {
        // Another session (with other tracks) was loaded
        strips.clear();
        for (int t = 0; t < getNumTracks(); ++t)
            addAndMakeVisible (strips.add (new Strip (*this, t)));
        addAndMakeVisible (strips.add (new Strip (*this, -1)));
        resized();
    }
    for (auto* strip : strips)
        strip->update();
}

void MixerPanel::paint (juce::Graphics& g)
{
    BottomSheet::paint (g);
    auto header = getLocalBounds().reduced (10, 6).removeFromTop (38);
    g.setColour (ShepherdColours::white);
    g.setFont (juce::Font (juce::FontOptions (18.0f, juce::Font::bold)));
    g.drawText ("Mixer", header, juce::Justification::centredLeft);
}

void MixerPanel::resized()
{
    auto b = getLocalBounds().reduced (10, 6);
    auto header = b.removeFromTop (38);
    b.removeFromTop (6);
    closeButton.setBounds (header.removeFromRight (80));
    if (strips.isEmpty())
        return;
    // The master on the right, apart from the tracks
    const int stripWidth = juce::jlimit (64, 120, (b.getWidth() - 16) / strips.size());
    strips.getLast()->setBounds (b.removeFromRight (stripWidth));
    b.removeFromRight (16);
    for (int i = 0; i < strips.size() - 1; ++i)
        strips[i]->setBounds (b.removeFromLeft (stripWidth));
}

std::array<PushDisplay::KnobInfo, 8> MixerPanel::getKnobs()
{
    std::array<PushDisplay::KnobInfo, 8> knobs {};
    for (int t = 0; t < getNumTracks(); ++t)
    {
        const float db = engine.getTrackAudioState (t, false).getProperty (TrackAudioIDs::gain, 0.0f);
        knobs[(size_t) t] = { "VOLUME " + juce::String (t + 1), dbText (db) + " dB", ShepherdColours::trackColour (t), positionForDb (db) };
    }
    return knobs;
}

void MixerPanel::knobIncrement (int knob, int increment)
{
    if (! juce::isPositiveAndBelow (knob, getNumTracks()))
        return;
    // Steps of 1% of the fader (finer near 0 dB, as the faders)
    const float db = juce::jmax (minimumDb, (float) engine.getTrackAudioState (knob, false).getProperty (TrackAudioIDs::gain, 0.0f));
    const float newDb = dbForPosition (positionForDb (db) + 0.01f * (float) increment);
    engine.setGain (knob, newDb <= minimumDb + 0.05f ? -100.0f : std::round (newDb * 10.0f) / 10.0f);
}

std::array<LedButton*, 8> MixerPanel::getUpperRowButtons()
{
    std::array<LedButton*, 8> buttons {};
    for (int t = 0; t < juce::jmin (8, strips.size() - 1); ++t)
        buttons[(size_t) t] = strips[t]->getMuteButton();
    return buttons;
}

void MixerPanel::knobTapped (int knob)
{
    if (juce::isPositiveAndBelow (knob, getNumTracks()))
        engine.setGain (knob, 0.0f);
}
