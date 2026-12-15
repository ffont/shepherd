/*
  ==============================================================================

    MixerPanel.cpp

  ==============================================================================
*/

#include "MixerPanel.h"
#include "MasterEffectsPanel.h"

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

ChannelStrip::ChannelStrip (TrackAudioEngine& engineToUse, int trackIndex, bool shouldShowName)
    : engine (engineToUse), track (trackIndex), showName (shouldShowName),
      colour (trackIndex >= 0 ? ShepherdColours::trackColour (trackIndex) : ShepherdColours::white)
{
    using Mixer = MixerPanel;
    nameButton.setLabel (track >= 0 ? "Track " + juce::String (track + 1) : juce::String ("Master"));
    nameButton.setLed (track >= 0 ? ShepherdColours::darker1 (colour) : ShepherdColours::control);
    nameButton.onTap = [this] { if (track >= 0 && onNameTapped) onNameTapped (track); };
    addChildComponent (nameButton);
    nameButton.setVisible (showName);

    fader.setSliderStyle (juce::Slider::LinearVertical);
    fader.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    fader.setRange (Mixer::minimumDb, Mixer::maximumDb, 0.1);
    fader.setSkewFactorFromMidPoint (faderMidPointDb);
    fader.setDoubleClickReturnValue (true, 0.0);
    fader.setColour (juce::Slider::trackColourId, colour.withAlpha (0.8f));
    fader.setColour (juce::Slider::backgroundColourId, ShepherdColours::black);
    fader.setColour (juce::Slider::thumbColourId, ShepherdColours::white);
    fader.onValueChange = [this]
    {
        const float db = fader.getValue() <= Mixer::minimumDb + 0.05 ? -100.0f : (float) fader.getValue();
        if (track >= 0)
            engine.performTrackAction (ACTION_ADDRESS_TRACK_SET_GAIN, track, { juce::String (db) });
        else
            engine.performUiAction (ACTION_ADDRESS_SESSION_SET_MASTER_GAIN, { juce::String (db) });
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
        pan.onValueChange = [this] { engine.performTrackAction (ACTION_ADDRESS_TRACK_SET_PAN, track, { juce::String (pan.getValue()) }); };
        addAndMakeVisible (pan);
        muteButton.onTap = [this] { engine.performTrackAction (ACTION_ADDRESS_TRACK_SET_MUTE, track, { isOn (TrackAudioIDs::mute) ? "0" : "1" }); };
        soloButton.onTap = [this] { engine.performTrackAction (ACTION_ADDRESS_TRACK_SET_SOLO, track, { isOn (TrackAudioIDs::solo) ? "0" : "1" }); };
        addAndMakeVisible (muteButton);
        addAndMakeVisible (soloButton);
    }
    else
    {
        eqThumbnail = std::make_unique<MasterEffectThumbnail> (engine, "eq");
        limiterThumbnail = std::make_unique<MasterEffectThumbnail> (engine, "limiter");
        addAndMakeVisible (*eqThumbnail);
        addAndMakeVisible (*limiterThumbnail);
    }
    update();
}

ChannelStrip::~ChannelStrip() = default;

bool ChannelStrip::isOn (const juce::Identifier& property) const
{
    return engine.getTrackAudioState (track, false).getProperty (property, false);
}

void ChannelStrip::update()
{
    float db = 0.0f;
    if (track >= 0)
    {
        const auto audio = engine.getTrackAudioState (track, false);
        db = audio.getProperty (TrackAudioIDs::gain, 0.0f);
        const float panValue = audio.getProperty (TrackAudioIDs::pan, 0.0f);
        if (! pan.isMouseButtonDown())
            pan.setValue (panValue, juce::dontSendNotification);
        panLabel.setText (panText ((float) pan.getValue()), juce::dontSendNotification);
        muteButton.setLed (isOn (TrackAudioIDs::mute) ? ShepherdColours::orange.darker (0.3f) : ShepherdColours::control);
        soloButton.setLed (isOn (TrackAudioIDs::solo) ? ShepherdColours::cyan.darker (0.4f) : ShepherdColours::control);
        levels = engine.getAndResetPeakLevels (track);
    }
    else
    {
        db = engine.getMasterGain();
        levels = engine.getAndResetMasterPeakLevels();
        eqThumbnail->update();
        limiterThumbnail->update();
        const float reduction = engine.getLimiterReductionForDisplay();
        if (std::abs (reduction - limiterReduction) > 0.05f)
        {
            limiterReduction = reduction;
            repaint (reductionArea);
        }
    }
    if (! fader.isMouseButtonDown())
        fader.setValue (db, juce::dontSendNotification);
    dbLabel.setText (MixerPanel::dbText ((float) fader.getValue()) + " dB", juce::dontSendNotification);
    meter.setLevels (levels.first, levels.second);
}

void ChannelStrip::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat().reduced (2.0f);
    g.setColour (ShepherdColours::panel);
    g.fillRoundedRectangle (bounds, 6.0f);
    g.setColour (colour.withAlpha (0.9f));
    g.fillRoundedRectangle (bounds.withHeight (4.0f), 2.0f);
    if (track < 0 && ! reductionArea.isEmpty())
    {
        // The limiter's gain reduction: 0 to 12 dB from the top
        const auto area = reductionArea.toFloat();
        g.setColour (ShepherdColours::black.withAlpha (0.6f));
        g.fillRect (area);
        g.setColour (ShepherdColours::orange);
        g.fillRect (area.withHeight (area.getHeight() * juce::jmin (1.0f, limiterReduction / LimiterVisualization::maxReductionDb)));
    }
}

void ChannelStrip::resized()
{
    auto b = getLocalBounds().reduced (6, 8);
    b.removeFromTop (2);
    if (showName)
    {
        nameButton.setBounds (b.removeFromTop (30));
        b.removeFromTop (4);
    }
    auto panArea = b.removeFromTop (juce::jlimit (36, 56, b.getHeight() / 5));
    if (track < 0)
    {
        // The EQ and the limiter where a track has its pan, label and buttons
        eqThumbnail->setBounds (panArea.withTrimmedBottom (-14));
        b.removeFromTop (16);
        limiterThumbnail->setBounds (b.removeFromTop (28));
        b.removeFromTop (6);  // (as the tracks: their faders line up)
        dbLabel.setBounds (b.removeFromBottom (18));
        auto meterArea = b.removeFromRight (juce::jlimit (14, 22, b.getWidth() / 3));
        meter.setBounds (meterArea.reduced (0, 6));
        b.removeFromRight (3);
        reductionArea = b.removeFromRight (5).reduced (0, 6);
        fader.setBounds (b);
        return;
    }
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

//==============================================================================

MetronomeStrip::MetronomeStrip (Sequencer& sequencerToUse) : sequencer (sequencerToUse)
{
    volume.setSliderStyle (juce::Slider::LinearVertical);
    volume.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    volume.setRange (minimumDb, maximumDb, 1.0);
    volume.setDoubleClickReturnValue (true, 0.0);
    volume.setColour (juce::Slider::trackColourId, ShepherdColours::grayLight);
    volume.setColour (juce::Slider::backgroundColourId, ShepherdColours::black);
    volume.setColour (juce::Slider::thumbColourId, ShepherdColours::white);
    volume.onValueChange = [this] { sequencer.performAction (ACTION_ADDRESS_METRONOME_SET_VOLUME, { juce::String (volume.getValue()) }); };
    addAndMakeVisible (volume);
    title.setText ("Metro", juce::dontSendNotification);
    for (auto* label : { &title, &dbLabel })
    {
        label->setJustificationType (juce::Justification::centred);
        label->setColour (juce::Label::textColourId, ShepherdColours::white);
        label->setFont (juce::Font (juce::FontOptions (12.0f)));
        label->setInterceptsMouseClicks (false, false);
        addAndMakeVisible (*label);
    }
    title.setColour (juce::Label::textColourId, ShepherdColours::dimText);
    update();
}

void MetronomeStrip::update()
{
    const float db = ShepherdModel::getSession (sequencer.getState()).getProperty (ShepherdIDs::metronomeVolume, 0.0f);
    if (! volume.isMouseButtonDown())
        volume.setValue (db, juce::dontSendNotification);
    const float shown = (float) volume.getValue();
    dbLabel.setText (shown <= minimumDb ? juce::String ("Silent") : (shown > 0.0f ? "+" : "") + juce::String (juce::roundToInt (shown)) + " dB",
                     juce::dontSendNotification);
}

void MetronomeStrip::paint (juce::Graphics& g)
{
    g.setColour (ShepherdColours::panel);
    g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (2.0f), 6.0f);
}

void MetronomeStrip::resized()
{
    // The title at the height of the tracks' names, the slider down to the value (at the height of the faders' values)
    auto b = getLocalBounds().reduced (2, 8);
    b.removeFromTop (2);
    title.setBounds (b.removeFromTop (30));
    b.removeFromTop (4);
    dbLabel.setBounds (b.removeFromBottom (18));
    volume.setBounds (b.reduced (0, 6));
}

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
    metronomeStrip = std::make_unique<MetronomeStrip> (sequencer);
    addAndMakeVisible (*metronomeStrip);
    addStrips();
}

void MixerPanel::addStrips()
{
    for (int t = 0; t < getNumTracks(); ++t)
    {
        auto* strip = strips.add (new ChannelStrip (engine, t));
        strip->onNameTapped = [this] (int track) { if (onTrackTapped) onTrackTapped (track); };
        addAndMakeVisible (strip);
    }
    addAndMakeVisible (strips.add (new ChannelStrip (engine, -1)));
}

MixerPanel::~MixerPanel()
{
    strips.clear();
    metronomeStrip.reset();
    setLookAndFeel (nullptr);
}

int MixerPanel::getNumTracks() const
{
    return juce::jmin (8, (int) ShepherdModel::getTracks (sequencer.getState()).size());
}

std::pair<float, float> MixerPanel::getPeakLevels (int track) const
{
    const int master = strips.size() - 1;
    const auto* strip = track < 0 ? strips[master] : track < master ? strips[track] : nullptr;
    return strip != nullptr ? strip->getPeakLevels() : std::pair<float, float> {};
}

void MixerPanel::update()
{
    if (strips.size() != getNumTracks() + 1)
    {
        // Another session (with other tracks) was loaded
        strips.clear();
        addStrips();
        resized();
    }
    for (auto* strip : strips)
        strip->update();
    metronomeStrip->update();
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
    // The master on the right, apart from the tracks, and the thin Metro column next to the last track
    const int metronomeWidth = 44;
    const int stripWidth = juce::jlimit (64, 120, (b.getWidth() - 16 - metronomeWidth - 4) / strips.size());
    strips.getLast()->setBounds (b.removeFromRight (stripWidth));
    b.removeFromRight (16);
    metronomeStrip->setBounds (b.getX() + stripWidth * (strips.size() - 1) + 4, b.getY(), metronomeWidth, b.getHeight());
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
    engine.performTrackAction (ACTION_ADDRESS_TRACK_SET_GAIN, knob, { juce::String (newDb <= minimumDb + 0.05f ? -100.0f : std::round (newDb * 10.0f) / 10.0f) });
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
        engine.performTrackAction (ACTION_ADDRESS_TRACK_SET_GAIN, knob, { "0" });
}
