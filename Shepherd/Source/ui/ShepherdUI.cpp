/*
  ==============================================================================

    ShepherdUI.cpp

  ==============================================================================
*/

#include "ShepherdUI.h"

namespace
{
    double nowSeconds() { return juce::Time::getMillisecondCounterHiRes() * 0.001; }

    /** Pulsing brightness (0..1) for a phase in beats: fades out during each beat (like the Push2 pulsing animation). */
    float pulseAmount (float phase) { return 0.35f + 0.65f * (1.0f - (phase - std::floor (phase))); }
}

//==============================================================================
// EncoderKnob

void EncoderKnob::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    const float size = juce::jmin (bounds.getWidth(), bounds.getHeight()) - 4.0f;
    const auto circle = juce::Rectangle<float> (size, size).withCentre (bounds.getCentre());
    g.setColour (ShepherdColours::control);
    g.fillEllipse (circle);
    g.setColour (ShepherdColours::control.brighter (0.4f));
    g.drawEllipse (circle.reduced (1.0f), 1.5f);
    // A notch that turns with the increments (the encoder has no position, this only shows that it moves)
    const auto centre = circle.getCentre();
    const float radius = size * 0.5f;
    const auto inner = centre.getPointOnCircumference (radius * 0.35f, angle);
    const auto outer = centre.getPointOnCircumference (radius * 0.85f, angle);
    g.setColour (ShepherdColours::white);
    g.drawLine ({ inner, outer }, 2.5f);
}

void EncoderKnob::mouseDown (const juce::MouseEvent& e)
{
    lastY = e.position.y;
    accumulated = 0.0f;
    dragged = false;
}

void EncoderKnob::mouseDrag (const juce::MouseEvent& e)
{
    // Up increases, down decreases (and right/left, for horizontal drags)
    accumulated += (lastY - e.position.y);
    lastY = e.position.y;
    if (e.getDistanceFromDragStart() > 4)
        dragged = true;
    while (std::abs (accumulated) >= pixelsPerStep)
    {
        const int increment = accumulated > 0.0f ? 1 : -1;
        accumulated -= (float) increment * pixelsPerStep;
        step (increment);
    }
}

void EncoderKnob::mouseUp (const juce::MouseEvent&)
{
    if (! dragged && onTap)
        onTap();
}

void EncoderKnob::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    const float delta = (std::abs (wheel.deltaY) >= std::abs (wheel.deltaX) ? wheel.deltaY : wheel.deltaX) * (wheel.isReversed ? -1.0f : 1.0f);
    accumulated += delta * 60.0f;
    while (std::abs (accumulated) >= pixelsPerStep)
    {
        const int increment = accumulated > 0.0f ? 1 : -1;
        accumulated -= (float) increment * pixelsPerStep;
        step (increment);
    }
}

void EncoderKnob::step (int increment)
{
    angle += (float) increment * 0.3f;
    repaint();
    if (onIncrement)
        onIncrement (increment);
}

//==============================================================================
// LedButton

void LedButton::setLed (juce::Colour newColour, bool shouldPulse)
{
    if (! led.has_value() || *led != newColour || shouldPulse != pulse || shouldPulse)
    {
        led = newColour;
        pulse = shouldPulse;
        repaint();
    }
}

void LedButton::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat().reduced (1.5f);
    auto colour = led.value_or (ShepherdColours::control);
    if (pulse)
        colour = colour.withMultipliedBrightness (pulseAmount ((float) nowSeconds() * 2.0f));
    if (pressed)
        colour = colour.brighter (0.3f);
    g.setColour (colour);
    g.fillRoundedRectangle (bounds, 5.0f);
    g.setColour (labelColour);
    g.setFont (juce::Font (juce::FontOptions (juce::jlimit (11.0f, 16.0f, bounds.getHeight() * 0.32f), juce::Font::bold)));
    g.drawFittedText (label, bounds.reduced (4.0f).toNearestInt(), juce::Justification::centred, 2);
}

void LedButton::mouseDown (const juce::MouseEvent&)
{
    pressed = true;
    longPressTriggered = false;
    pressTime = nowSeconds();
    repaint();
    if (onPressedChanged)
        onPressedChanged (true);
}

void LedButton::mouseUp (const juce::MouseEvent&)
{
    pressed = false;
    repaint();
    if (onPressedChanged)
        onPressedChanged (false);
    if (! longPressTriggered && onTap)
        onTap();
}

void LedButton::checkLongPress()
{
    if (pressed && ! longPressTriggered && onLongPress != nullptr && nowSeconds() - pressTime >= longPressSeconds)
    {
        longPressTriggered = true;
        onLongPress();
    }
}

//==============================================================================
// ClipGrid

void ClipGrid::setPads (const std::array<std::array<Pad, 8>, 8>& newPads, float newPulsePhase)
{
    pads = newPads;
    pulsePhase = newPulsePhase;
    repaint();
}

juce::Rectangle<float> ClipGrid::padBounds (int track, int scene) const
{
    const float w = (float) getWidth() / 8.0f, h = (float) getHeight() / 8.0f;
    return juce::Rectangle<float> ((float) track * w, (float) scene * h, w, h).reduced (3.0f);
}

juce::Point<int> ClipGrid::padAt (juce::Point<float> position) const
{
    const int track = (int) std::floor (position.x / ((float) getWidth() / 8.0f));
    const int scene = (int) std::floor (position.y / ((float) getHeight() / 8.0f));
    if (! juce::isPositiveAndBelow (track, 8) || ! juce::isPositiveAndBelow (scene, 8))
        return { -1, -1 };
    return { track, scene };
}

void ClipGrid::paint (juce::Graphics& g)
{
    const float pulse = pulseAmount (pulsePhase);
    for (int scene = 0; scene < 8; ++scene)
    {
        for (int track = 0; track < 8; ++track)
        {
            const auto& pad = pads[(size_t) scene][(size_t) track];
            const auto bounds = padBounds (track, scene);
            auto colour = pad.colour;
            if (pad.pulse)
                colour = colour.withMultipliedBrightness (pulse);
            g.setColour (colour == ShepherdColours::black ? ShepherdColours::panel : colour);
            g.fillRoundedRectangle (bounds, 4.0f);
            g.setColour (ShepherdColours::control);
            g.drawRoundedRectangle (bounds, 4.0f, 1.0f);
        }
    }
    // Pads being pressed
    for (const auto& touch : touches)
    {
        if (touch.second.pad.x < 0)
            continue;
        g.setColour (ShepherdColours::white.withAlpha (0.6f));
        g.drawRoundedRectangle (padBounds (touch.second.pad.x, touch.second.pad.y), 4.0f, 2.5f);
    }
}

void ClipGrid::mouseDown (const juce::MouseEvent& e)
{
    touches[e.source.getIndex()] = { padAt (e.position), nowSeconds(), false };
    repaint();
}

void ClipGrid::mouseUp (const juce::MouseEvent& e)
{
    const auto it = touches.find (e.source.getIndex());
    if (it == touches.end())
        return;
    const auto touch = it->second;
    touches.erase (it);
    repaint();
    // A tap on the pad where the touch started (long presses were handled already)
    if (touch.pad.x >= 0 && ! touch.longPressed && padAt (e.position) == touch.pad && onPadTapped)
        onPadTapped (touch.pad.x, touch.pad.y);
}

void ClipGrid::checkLongPresses()
{
    for (auto& touch : touches)
    {
        if (touch.second.pad.x >= 0 && ! touch.second.longPressed && nowSeconds() - touch.second.time >= LedButton::longPressSeconds)
        {
            touch.second.longPressed = true;
            if (onPadLongPressed)
                onPadLongPressed (touch.second.pad.x, touch.second.pad.y);
        }
    }
}

//==============================================================================
// ShepherdUI

ShepherdUI::ShepherdUI (Sequencer& sequencerToUse) : sequencer (sequencerToUse)
{
    for (int i = 0; i < 8; ++i)
    {
        knobs[(size_t) i].onIncrement = [this, i] (int increment) { knobIncrement (i, increment); };
        knobs[(size_t) i].onTap = [this, i] { knobTapped (i); };
        addAndMakeVisible (knobs[(size_t) i]);

        auto& trackButton = trackButtons[(size_t) i];
        trackButton.setLabel ("Track " + juce::String (i + 1));
        trackButton.onTap = [this, i] { selectTrack (i); };
        trackButton.onLongPress = [this, i]
        {
            // Long press: input monitoring on/off
            const auto tracks = ShepherdModel::getTracks (state());
            if (! juce::isPositiveAndBelow (i, (int) tracks.size()))
                return;
            const bool monitoring = tracks[(size_t) i].getProperty (ShepherdIDs::inputMonitoring, false);
            sequencer.performAction (ACTION_ADDRESS_TRACK_SET_INPUT_MONITORING, { tracks[(size_t) i].getProperty (ShepherdIDs::uuid).toString(), monitoring ? "0" : "1" });
            notify ("Track " + juce::String (i + 1) + " input monitoring: " + (monitoring ? "off" : "on"));
        };
        addAndMakeVisible (trackButton);

        auto& sceneButton = sceneButtons[(size_t) i];
        sceneButton.setLabel ("Scene " + juce::String (i + 1));
        sceneButton.onTap = [this, i] { sceneTapped (i); };
        addAndMakeVisible (sceneButton);
    }
    addAndMakeVisible (display);
    grid.onPadTapped = [this] (int track, int scene) { padTapped (track, scene); };
    grid.onPadLongPressed = [this] (int track, int scene)
    {
        if (activeModifier() == Modifier::none)
            notify ("Clip " + juce::String (track + 1) + "-" + juce::String (scene + 1) + ": editing comes later");
    };
    addAndMakeVisible (grid);

    playButton.onTap = [this] { sequencer.performAction (ACTION_ADDRESS_TRANSPORT_PLAY_STOP, {}); };
    metronomeButton.onTap = [this]
    {
        const bool on = session().getProperty (ShepherdIDs::metronomeOn, true);
        sequencer.performAction (ACTION_ADDRESS_METRONOME_ON_OFF, {});
        notify (juce::String ("Metronome: ") + (on ? "Off" : "On"));
    };
    fixedLengthButton.onTap = [this]
    {
        // 1 to 8 bars, then off (like the Push2 controller); long press: off
        const int current = session().getProperty (ShepherdIDs::fixedLengthRecordingBars, 0);
        const int next = current + 1 > 8 ? 0 : current + 1;
        sequencer.performAction (ACTION_ADDRESS_SETTINGS_FIXED_LENGTH, { juce::String (next) });
        const int meter = session().getProperty (ShepherdIDs::meter, 4);
        notify (next > 0 ? "Fixed length bars: " + juce::String (next) + " (" + juce::String (next * meter) + " beats)" : "No fixed length recording");
    };
    fixedLengthButton.onLongPress = [this]
    {
        sequencer.performAction (ACTION_ADDRESS_SETTINGS_FIXED_LENGTH, { "0" });
        notify ("No fixed length recording");
    };
    setupButton.onTap = [this] { page = page == Page::setup ? Page::session : Page::setup; update(); };
    duplicateButton.onTap = [this]
    {
        if (selectedScene < 7)
        {
            sequencer.performAction (ACTION_ADDRESS_SCENE_DUPLICATE, { juce::String (selectedScene) });
            selectedScene += 1;
            notify ("Duplicated scene: " + juce::String (selectedScene + 1));
        }
    };
    // Modifier buttons: a quick tap without using them latches them (Rec: records on the selected track instead)
    for (auto* button : { &recordButton, &clearButton, &doubleButton, &quantizeButton, &undoButton })
    {
        button->onPressedChanged = [this, button] (bool pressed)
        {
            if (pressed)
            {
                modifierUsedWhileHeld = false;
                return;
            }
            if (modifierUsedWhileHeld)
                return;
            if (button == &recordButton)
            {
                globalRecord();
                return;
            }
            const auto modifier = button == &clearButton ? Modifier::clear : button == &doubleButton ? Modifier::doubleClip
                                : button == &quantizeButton ? Modifier::quantize : Modifier::undo;
            latchedModifier = latchedModifier == modifier ? Modifier::none : modifier;
        };
    }
    for (auto* button : { &playButton, &recordButton, &metronomeButton, &fixedLengthButton, &setupButton, &clearButton,
                          &doubleButton, &quantizeButton, &undoButton, &duplicateButton })
        addAndMakeVisible (button);

    for (auto* label : { &tempoLabel, &positionLabel })
    {
        label->setJustificationType (juce::Justification::centred);
        label->setColour (juce::Label::textColourId, ShepherdColours::white);
        addAndMakeVisible (label);
    }
    tempoLabel.setFont (juce::Font (juce::FontOptions (18.0f, juce::Font::bold)));
    positionLabel.setFont (juce::Font (juce::FontOptions (16.0f)));

    setUpDebugHooks();
    // Select the first track (only the selected track monitors its input, as in the Push2 controller)
    juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<ShepherdUI> (this)] { if (safe != nullptr) safe->selectTrack (0); });
    update();
    startTimerHz (30);
}

ShepherdUI::~ShepherdUI()
{
    stopTimer();
}

void ShepherdUI::paint (juce::Graphics& g)
{
    g.fillAll (ShepherdColours::background);
}

void ShepherdUI::resized()
{
    // Left: transport and action buttons. Centre: knobs, display, track buttons and the clip grid. Right: tempo and
    // position (next to the knobs and display) and the scene buttons (next to the grid rows).
    auto b = getLocalBounds().reduced (8);
    const int gap = 6;
    auto left = b.removeFromLeft (juce::jlimit (80, 120, b.getWidth() / 10));
    b.removeFromLeft (gap);
    auto right = b.removeFromRight (juce::jlimit (70, 110, b.getWidth() / 11));
    b.removeFromRight (gap);

    auto knobRow = b.removeFromTop (juce::jlimit (50, 70, b.getHeight() / 12));
    b.removeFromTop (gap);
    const int knobWidth = knobRow.getWidth() / 8;
    for (auto& knob : knobs)
        knob.setBounds (knobRow.removeFromLeft (knobWidth));

    const int displayHeight = juce::jmin (b.getWidth() * PushDisplay::height / PushDisplay::width + 12, b.getHeight() / 4);
    display.setBounds (b.removeFromTop (displayHeight));
    b.removeFromTop (gap);
    auto trackRow = b.removeFromTop (34);
    b.removeFromTop (gap);
    const int trackWidth = trackRow.getWidth() / 8;
    for (auto& button : trackButtons)
        button.setBounds (trackRow.removeFromLeft (trackWidth).reduced (3, 0));
    grid.setBounds (b);

    // Right column: tempo and position next to the knobs and the display, scene buttons next to the grid rows
    auto info = right.removeFromTop (b.getY() - right.getY());
    tempoLabel.setBounds (info.removeFromTop (info.getHeight() / 2));
    positionLabel.setBounds (info);
    const float rowHeight = (float) b.getHeight() / 8.0f;
    for (int i = 0; i < 8; ++i)
        sceneButtons[(size_t) i].setBounds (juce::Rectangle<int> (right.getX(), b.getY() + (int) (rowHeight * (float) i), right.getWidth(), (int) rowHeight).reduced (0, 3));

    // Left column: 10 buttons
    std::array<LedButton*, 10> leftButtons { &playButton, &recordButton, &metronomeButton, &fixedLengthButton, &setupButton,
                                             &clearButton, &doubleButton, &quantizeButton, &undoButton, &duplicateButton };
    const int buttonHeight = (left.getHeight() - gap * 9) / 10;
    for (auto* button : leftButtons)
    {
        button->setBounds (left.removeFromTop (buttonHeight));
        left.removeFromTop (gap);
    }
}

void ShepherdUI::timerCallback()
{
    for (auto* button : { &fixedLengthButton })
        button->checkLongPress();
    for (auto& button : trackButtons)
        button.checkLongPress();
    grid.checkLongPresses();
    update();
}

void ShepherdUI::update()
{
    const auto st = state();
    const auto sess = ShepherdModel::getSession (st);
    const auto tracks = ShepherdModel::getTracks (st);
    const bool playing = sess.getProperty (ShepherdIDs::playing, false);
    const double position = sess.getProperty (ShepherdIDs::playheadPositionInBeats, 0.0);
    const int meter = juce::jmax (1, (int) sess.getProperty (ShepherdIDs::meter, 4));
    // Pulses follow the beats while playing (otherwise 2 per second)
    const float pulsePhase = playing ? (float) position : (float) nowSeconds() * 2.0f;

    // Display
    std::array<PushDisplay::KnobInfo, 8> knobInfo {};
    if (page == Page::setup)
        knobInfo = getSetupKnobs();
    display.update (st, page == Page::setup ? PushDisplay::Page::setup : PushDisplay::Page::session, selectedTrack, knobInfo);

    // Clip grid (the colours of the Push2 pads in ClipTriggeringMode)
    bool anyRecording = false;
    std::array<std::array<ClipGrid::Pad, 8>, 8> pads {};
    for (int t = 0; t < juce::jmin (8, (int) tracks.size()); ++t)
    {
        const auto clips = ShepherdModel::getClips (tracks[(size_t) t]);
        const auto trackColour = ShepherdColours::trackColour (t);
        for (int s = 0; s < juce::jmin (8, (int) clips.size()); ++s)
        {
            const auto clip = ClipInfo::fromState (clips[(size_t) s]);
            auto& pad = pads[(size_t) s][(size_t) t];
            pad.colour = clip.isEmpty() ? ShepherdColours::black : ShepherdColours::darker1 (trackColour);
            if (clip.playing)
                pad.colour = trackColour;
            if (clip.cuedToPlay || clip.cuedToStop)
            {
                pad.colour = trackColour;
                pad.pulse = true;
            }
            if (clip.cuedToRecord || clip.cuedToStopRecording)
            {
                pad.colour = ShepherdColours::red;
                pad.pulse = true;
            }
            if (clip.recording)
                pad.colour = ShepherdColours::red;
            anyRecording = anyRecording || clip.isRecordingOrCued();
        }
    }
    grid.setPads (pads, pulsePhase);

    // Buttons
    for (int t = 0; t < 8; ++t)
    {
        const auto colour = ShepherdColours::trackColour (t);
        trackButtons[(size_t) t].setLed (t == selectedTrack ? colour : ShepherdColours::darker1 (colour));
        trackButtons[(size_t) t].setLabelColour (t == selectedTrack ? ShepherdColours::black : ShepherdColours::white);
        sceneButtons[(size_t) t].setLed (t == selectedScene ? ShepherdColours::green : ShepherdColours::control);
    }
    playButton.setLed (playing ? ShepherdColours::green : ShepherdColours::control);
    recordButton.setLed (anyRecording || recordButton.isPressed() ? ShepherdColours::red : ShepherdColours::control, recordButton.isPressed());
    metronomeButton.setLed ((bool) sess.getProperty (ShepherdIDs::metronomeOn, true) ? ShepherdColours::grayLight.darker (0.4f) : ShepherdColours::control);
    const int fixedLength = sess.getProperty (ShepherdIDs::fixedLengthRecordingBars, 0);
    fixedLengthButton.setLabel (fixedLength > 0 ? "Fixed\n" + juce::String (fixedLength) + (fixedLength == 1 ? " bar" : " bars") : "Fixed");
    fixedLengthButton.setLed (fixedLength > 0 ? ShepherdColours::grayLight.darker (0.4f) : ShepherdColours::control);
    setupButton.setLed (page == Page::setup ? ShepherdColours::grayLight.darker (0.4f) : ShepherdColours::control);
    const auto modifier = activeModifier();
    for (auto pair : { std::make_pair (&clearButton, Modifier::clear), std::make_pair (&doubleButton, Modifier::doubleClip),
                       std::make_pair (&quantizeButton, Modifier::quantize), std::make_pair (&undoButton, Modifier::undo) })
        pair.first->setLed (modifier == pair.second ? ShepherdColours::grayLight.darker (0.4f) : ShepherdColours::control,
                            modifier == pair.second && ! pair.first->isPressed());

    // Tempo and position (bar.beat), or the count in
    tempoLabel.setText (juce::String ((double) sess.getProperty (ShepherdIDs::bpm, 120.0), 1) + " BPM", juce::dontSendNotification);
    if ((bool) sess.getProperty (ShepherdIDs::doingCountIn, false))
        positionLabel.setText ("Count in", juce::dontSendNotification);
    else
        positionLabel.setText (juce::String ((int) (position / meter) + 1) + "." + juce::String ((int) std::fmod (position, (double) meter) + 1),
                               juce::dontSendNotification);
}

std::array<PushDisplay::KnobInfo, 8> ShepherdUI::getSetupKnobs() const
{
    const auto st = state();
    const auto sess = ShepherdModel::getSession (st);
    const int fixedLength = sess.getProperty (ShepherdIDs::fixedLengthRecordingBars, 0);
    const int fixedVelocity = st.getProperty (ShepherdIDs::fixedVelocity, -1);
    const bool metronomeOn = sess.getProperty (ShepherdIDs::metronomeOn, true);
    const bool testSynthOn = st.getProperty (ShepherdIDs::renderWithInternalSynth, true);
    return {{
        { "TEMPO", juce::String ((double) sess.getProperty (ShepherdIDs::bpm, 120.0), 1) },
        { "METER", juce::String ((int) sess.getProperty (ShepherdIDs::meter, 4)) + " beats" },
        { "FIXED LENGTH", fixedLength > 0 ? juce::String (fixedLength) + " bars" : juce::String ("Off") },
        { "FIXED VELOCITY", fixedVelocity > 0 ? juce::String (fixedVelocity) : juce::String ("Off") },
        { "METRONOME", metronomeOn ? "On" : "Off", metronomeOn ? ShepherdColours::green : ShepherdColours::white },
        { "TEST SYNTH", testSynthOn ? "On" : "Off", testSynthOn ? ShepherdColours::green : ShepherdColours::white },
        { "SAVE SESSION", juce::String (saveSlot), ShepherdColours::orange },
        { "LOAD SESSION", juce::String (loadSlot), ShepherdColours::orange },
    }};
}

void ShepherdUI::knobIncrement (int knob, int increment)
{
    if (page == Page::session)
    {
        // The length of the clip playing (or cued to play) in the knob's track, in beats (at least 1)
        const auto tracks = ShepherdModel::getTracks (state());
        if (! juce::isPositiveAndBelow (knob, (int) tracks.size()))
            return;
        const int clipIndex = ShepherdModel::getPlayingOrCuedClipIndex (tracks[(size_t) knob]);
        if (clipIndex < 0)
            return;
        const auto clip = ClipInfo::fromState (ShepherdModel::getClips (tracks[(size_t) knob])[(size_t) clipIndex]);
        if (! clip.isEmpty())
            clipAction (ACTION_ADDRESS_CLIP_SET_LENGTH, knob, clipIndex, { juce::String (juce::jmax (1.0, clip.length + increment)) });
        return;
    }

    const auto st = state();
    const auto sess = ShepherdModel::getSession (st);
    switch (knob)
    {
        case 0:
        {
            const double bpm = juce::jlimit (10.0, 300.0, (double) sess.getProperty (ShepherdIDs::bpm, 120.0) + increment);
            sequencer.performAction (ACTION_ADDRESS_TRANSPORT_SET_BPM, { juce::String (bpm) });
            break;
        }
        case 1:
            sequencer.performAction (ACTION_ADDRESS_TRANSPORT_SET_METER, { juce::String (juce::jlimit (1, 16, (int) sess.getProperty (ShepherdIDs::meter, 4) + increment)) });
            break;
        case 2:
            sequencer.performAction (ACTION_ADDRESS_SETTINGS_FIXED_LENGTH, { juce::String (juce::jlimit (0, 16, (int) sess.getProperty (ShepherdIDs::fixedLengthRecordingBars, 0) + increment)) });
            break;
        case 3:
        {
            // Off (-1) or 1..127
            int velocity = (int) st.getProperty (ShepherdIDs::fixedVelocity, -1);
            velocity = velocity <= 0 ? (increment > 0 ? 1 : -1) : velocity + increment;
            sequencer.performAction (ACTION_ADDRESS_SETTINGS_FIXED_VELOCITY, { juce::String (velocity <= 0 ? -1 : juce::jmin (127, velocity)) });
            break;
        }
        case 4:
            sequencer.performAction (increment > 0 ? ACTION_ADDRESS_METRONOME_ON : ACTION_ADDRESS_METRONOME_OFF, {});
            break;
        case 5:
            if ((increment > 0) != (bool) st.getProperty (ShepherdIDs::renderWithInternalSynth, true))
                sequencer.performAction (ACTION_ADDRESS_SETTINGS_TOGGLE_DEBUG_SYNTH, {});
            break;
        case 6: saveSlot = juce::jlimit (0, 99, saveSlot + increment); break;
        case 7: loadSlot = juce::jlimit (0, 99, loadSlot + increment); break;
        default: break;
    }
    update();
}

void ShepherdUI::knobTapped (int knob)
{
    if (page != Page::setup)
        return;
    if (knob == 6)
    {
        sequencer.performAction (ACTION_ADDRESS_SETTINGS_SAVE_SESSION, { juce::String (saveSlot) });
        notify ("Saved session " + juce::String (saveSlot));
    }
    else if (knob == 7)
    {
        sequencer.performAction (ACTION_ADDRESS_SETTINGS_LOAD_SESSION, { juce::String (loadSlot) });
        notify ("Loaded session " + juce::String (loadSlot));
    }
}

ShepherdUI::Modifier ShepherdUI::activeModifier() const
{
    // Buttons being held, then the latched one
    if (recordButton.isPressed()) return Modifier::record;
    if (clearButton.isPressed()) return Modifier::clear;
    if (doubleButton.isPressed()) return Modifier::doubleClip;
    if (quantizeButton.isPressed()) return Modifier::quantize;
    if (undoButton.isPressed()) return Modifier::undo;
    return latchedModifier;
}

void ShepherdUI::modifierUsed()
{
    if (recordButton.isPressed() || clearButton.isPressed() || doubleButton.isPressed() || quantizeButton.isPressed() || undoButton.isPressed())
        modifierUsedWhileHeld = true;
    else
        latchedModifier = Modifier::none;
}

void ShepherdUI::clipAction (const juce::String& action, int track, int scene, juce::StringArray extra)
{
    const auto tracks = ShepherdModel::getTracks (state());
    const auto clip = ShepherdModel::getClip (state(), track, scene);
    if (! clip.isValid())
        return;
    juce::StringArray parameters { tracks[(size_t) track].getProperty (ShepherdIDs::uuid).toString(), clip.getProperty (ShepherdIDs::uuid).toString() };
    parameters.addArray (extra);
    sequencer.performAction (action, parameters);
}

void ShepherdUI::padTapped (int track, int scene)
{
    const auto clipState = ShepherdModel::getClip (state(), track, scene);
    if (! clipState.isValid())
        return;
    const auto clip = ClipInfo::fromState (clipState);
    const auto name = juce::String (track + 1) + "-" + juce::String (scene + 1);
    const auto modifier = activeModifier();
    switch (modifier)
    {
        case Modifier::record:
            clipAction (ACTION_ADDRESS_CLIP_RECORD_ON_OFF, track, scene);
            break;
        case Modifier::clear:
            if (! clip.isEmpty())
            {
                clipAction (ACTION_ADDRESS_CLIP_CLEAR, track, scene);
                notify ("Cleared clip: " + name);
            }
            break;
        case Modifier::doubleClip:
            if (! clip.isEmpty())
            {
                clipAction (ACTION_ADDRESS_CLIP_DOUBLE, track, scene);
                notify ("Doubled clip: " + name);
            }
            break;
        case Modifier::quantize:
            if (! clip.isEmpty())
            {
                // No quantization -> 16th -> 8th -> 4th notes -> no quantization
                const double step = clip.quantizationStep;
                const double next = step == 0.0 ? 0.25 : step == 0.25 ? 0.5 : step == 0.5 ? 1.0 : 0.0;
                clipAction (ACTION_ADDRESS_CLIP_QUANTIZE, track, scene, { juce::String (next) });
                const auto label = next == 0.25 ? "16th note" : next == 0.5 ? "8th note" : next == 1.0 ? "4th note" : "no quantization";
                notify ("Quantized clip " + name + " to " + label);
            }
            break;
        case Modifier::undo:
            clipAction (ACTION_ADDRESS_CLIP_UNDO, track, scene);
            notify ("Undo clip: " + name);
            break;
        case Modifier::none:
            clipAction (ACTION_ADDRESS_CLIP_PLAY_STOP, track, scene);
            break;
    }
    if (modifier != Modifier::none)
        modifierUsed();
    update();
}

void ShepherdUI::sceneTapped (int scene)
{
    sequencer.performAction (ACTION_ADDRESS_SCENE_PLAY, { juce::String (scene) });
    selectedScene = scene;
    update();
}

void ShepherdUI::selectTrack (int track)
{
    // Input monitoring only for the selected track (it receives the MIDI input), as in the Push2 controller
    const auto tracks = ShepherdModel::getTracks (state());
    if (! juce::isPositiveAndBelow (track, (int) tracks.size()))
        return;
    selectedTrack = track;
    for (int t = 0; t < (int) tracks.size(); ++t)
        sequencer.performAction (ACTION_ADDRESS_TRACK_SET_INPUT_MONITORING, { tracks[(size_t) t].getProperty (ShepherdIDs::uuid).toString(), t == track ? "1" : "0" });
    sequencer.performAction (ACTION_ADDRESS_TRACK_SET_ACTIVE_UI_NOTES_MONITORING_TRACK, { tracks[(size_t) track].getProperty (ShepherdIDs::uuid).toString() });
    update();
}

void ShepherdUI::globalRecord()
{
    // In the selected track, record on/off in the clip that plays (or is cued to record); in the other tracks, stop
    // recording (and clear record cues), as in the Push2 controller
    const auto tracks = ShepherdModel::getTracks (state());
    for (int t = 0; t < (int) tracks.size(); ++t)
    {
        const auto clips = ShepherdModel::getClips (tracks[(size_t) t]);
        for (int s = 0; s < (int) clips.size(); ++s)
        {
            const auto clip = ClipInfo::fromState (clips[(size_t) s]);
            if (t == selectedTrack)
            {
                if (clip.playing || clip.cuedToRecord)
                {
                    clipAction (ACTION_ADDRESS_CLIP_RECORD_ON_OFF, t, s);
                    break;
                }
            }
            else if (clip.recording || clip.cuedToRecord)
            {
                clipAction (ACTION_ADDRESS_CLIP_RECORD_ON_OFF, t, s);
            }
        }
    }
}

juce::Image ShepherdUI::createSnapshot (float scale)
{
    return createComponentSnapshot (getLocalBounds(), true, scale);
}

void ShepherdUI::setUpDebugHooks()
{
    // Debug hooks (environment variables, for development on the Mac):
    //  SHEPHERD_DEBUG_DEMO=1           fills some clips with notes, plays scene 1 and starts the transport
    //  SHEPHERD_DEBUG_PAGE=setup       shows the setup page
    //  SHEPHERD_DEBUG_SNAPSHOT=<png>   saves a snapshot of the UI after SHEPHERD_DEBUG_SNAPSHOT_DELAY ms (default 3000)
    //                                  with SHEPHERD_DEBUG_SNAPSHOT_SCALE (default 1) and quits
    if (juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_PAGE", {}) == "setup")
        page = Page::setup;
    if (juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_DEMO", {}) == "1")
    {
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<ShepherdUI> (this)]
        {
            if (safe == nullptr)
                return;
            juce::Random random (42);
            auto makeSequence = [&random] (double length, int lowest, int range, int numNotes, double noteLength)
            {
                juce::Array<juce::var> events;
                for (int i = 0; i < numNotes; ++i)
                {
                    auto* event = new juce::DynamicObject();
                    event->setProperty ("type", (int) SequenceEventType::note);
                    event->setProperty ("midiNote", lowest + random.nextInt (range));
                    event->setProperty ("midiVelocity", 0.8);
                    event->setProperty ("timestamp", length * i / numNotes);
                    event->setProperty ("duration", noteLength);
                    events.add (juce::var (event));
                }
                auto* sequence = new juce::DynamicObject();
                sequence->setProperty ("clipLength", length);
                sequence->setProperty ("sequenceEvents", events);
                return juce::JSON::toString (juce::var (sequence), true);
            };
            const std::array<std::tuple<int, int, double, int, int, int, double>, 9> clips {{
                { 0, 0, 8.0, 36, 4, 16, 0.25 }, { 1, 0, 4.0, 60, 12, 8, 0.4 }, { 2, 0, 16.0, 48, 7, 6, 2.0 },
                { 3, 0, 8.0, 72, 12, 24, 0.2 }, { 0, 1, 4.0, 38, 3, 8, 0.25 }, { 1, 1, 8.0, 64, 8, 12, 0.5 },
                { 4, 2, 2.0, 55, 5, 4, 0.5 }, { 5, 0, 12.0, 50, 10, 9, 1.0 }, { 6, 3, 8.0, 67, 6, 5, 1.5 } }};
            for (const auto& [track, scene, length, lowest, range, numNotes, noteLength] : clips)
                safe->clipAction (ACTION_ADDRESS_CLIP_SET_SEQUENCE, track, scene, { makeSequence (length, lowest, range, numNotes, noteLength) });
            safe->sequencer.performAction (ACTION_ADDRESS_SCENE_PLAY, { "0" });
            safe->sequencer.performAction (ACTION_ADDRESS_TRANSPORT_PLAY, {});
        });
    }
    const auto snapshotPath = juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_SNAPSHOT", {});
    if (snapshotPath.isNotEmpty())
    {
        const int delay = juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_SNAPSHOT_DELAY", "3000").getIntValue();
        const float scale = juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_SNAPSHOT_SCALE", "1").getFloatValue();
        juce::Timer::callAfterDelay (delay, [safe = juce::Component::SafePointer<ShepherdUI> (this), snapshotPath, scale]
        {
            if (safe == nullptr)
                return;
            safe->update();
            const auto image = safe->createSnapshot (scale > 0.0f ? scale : 1.0f);
            juce::File file (snapshotPath);
            file.deleteFile();
            juce::FileOutputStream stream (file);
            juce::PNGImageFormat().writeImageToStream (image, stream);
            stream.flush();
            juce::JUCEApplicationBase::quit();
        });
    }
}
