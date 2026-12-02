/*
  ==============================================================================

    ShepherdUI.cpp

  ==============================================================================
*/

#include "ShepherdUI.h"
#include "push/Push2SimulatorWindow.h"

using namespace ShepherdUIHelpers;

//==============================================================================
// ClipGrid

void ClipGrid::setPads (std::array<std::array<Pad, 8>, 8>&& newPads, float newPulsePhase)
{
    pads = std::move (newPads);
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

void ClipGrid::paintPad (juce::Graphics& g, const Pad& pad, juce::Rectangle<float> bounds, float pulse) const
{
    auto colour = pad.colour;
    if (pad.pulse)
        colour = colour.withMultipliedBrightness (pulse);
    const bool empty = pad.colour == ShepherdColours::black;
    g.setColour (empty ? ShepherdColours::panel : colour);
    g.fillRoundedRectangle (bounds, 4.0f);
    g.setColour (pad.editing ? ShepherdColours::white : ShepherdColours::control);
    g.drawRoundedRectangle (bounds, 4.0f, pad.editing ? 2.0f : 1.0f);
    if (pad.length <= 0.0)
        return;

    // The notes (one row per note between the lowest and the highest, as utils.draw_clip), the playhead, the length
    const auto area = bounds.reduced (4.0f, 5.0f);
    juce::Graphics::ScopedSaveState saved (g);
    g.reduceClipRegion (bounds.toNearestInt());
    if (! pad.notes.empty())
    {
        int lowest = 127, highest = 0;
        for (const auto& note : pad.notes)
        {
            lowest = juce::jmin (lowest, note.midiNote);
            highest = juce::jmax (highest, note.midiNote);
        }
        const int rows = juce::jmax (4, highest - lowest + 1);
        lowest -= (rows - (highest - lowest + 1)) / 2;  // Centred when there are few rows
        const float rowHeight = area.getHeight() / (float) rows;
        auto xFor = [&] (double beats) { return area.getX() + (float) (beats / pad.length) * area.getWidth(); };
        for (const auto& note : pad.notes)
        {
            const float y = area.getBottom() - (float) (note.midiNote - lowest + 1) * rowHeight;
            const float h = juce::jmax (1.5f, rowHeight - (rowHeight > 4.0f ? 1.0f : 0.0f));
            g.setColour (pad.noteColour.withMultipliedAlpha (0.4f + 0.6f * note.chance));
            if (note.start <= note.end)
            {
                g.fillRect (juce::Rectangle<float>::leftTopRightBottom (xFor (note.start), y, juce::jmax (xFor (note.start) + 2.0f, xFor (note.end)), y + h));
            }
            else
            {
                // The note wraps around the end of the clip
                g.fillRect (juce::Rectangle<float>::leftTopRightBottom (xFor (note.start), y, area.getRight(), y + h));
                g.fillRect (juce::Rectangle<float>::leftTopRightBottom (area.getX(), y, xFor (note.end), y + h));
            }
        }
    }
    if (pad.playing)
    {
        const float x = area.getX() + (float) juce::jlimit (0.0, 1.0, pad.playhead / pad.length) * area.getWidth();
        g.setColour (ShepherdColours::white);
        g.fillRect (x - 1.0f, bounds.getY() + 2.0f, 2.0f, bounds.getHeight() - 4.0f);
    }
    // The length (beats), small at the bottom right
    const auto text = juce::String (pad.length, pad.length == std::floor (pad.length) ? 0 : 1);
    g.setFont (juce::Font (juce::FontOptions (11.0f, juce::Font::bold)));
    const auto textBounds = bounds.reduced (4.0f, 2.0f).removeFromBottom (13.0f).removeFromRight (30.0f);
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillRoundedRectangle (textBounds.withLeft (textBounds.getRight() - (float) text.length() * 7.0f - 4.0f), 3.0f);
    g.setColour (ShepherdColours::white);
    g.drawText (text, textBounds.withTrimmedRight (2.0f), juce::Justification::centredRight, false);
}

void ClipGrid::paint (juce::Graphics& g)
{
    const float pulse = pulseAmount (pulsePhase);
    for (int scene = 0; scene < 8; ++scene)
        for (int track = 0; track < 8; ++track)
            paintPad (g, pads[(size_t) scene][(size_t) track], padBounds (track, scene), pulse);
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

void ClipGrid::padDown (int track, int scene, int source)
{
    touches[source] = { { track, scene }, nowSeconds(), false };
    repaint();
}

void ClipGrid::padUp (int source)
{
    const auto it = touches.find (source);
    if (it == touches.end())
        return;
    const auto touch = it->second;
    touches.erase (it);
    repaint();
    if (touch.pad.x >= 0 && ! touch.longPressed && onPadTapped)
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

ShepherdUI::ShepherdUI (Sequencer& sequencerToUse, TrackAudioEngine* audioEngineToUse)
    : sequencer (sequencerToUse), audioEngine (audioEngineToUse)
{
    for (int i = 0; i < 8; ++i)
    {
        knobs[(size_t) i].onIncrement = [this, i] (int increment) { knobIncrement (i, increment); };
        knobs[(size_t) i].onTap = [this, i] { knobTapped (i); };
        addAndMakeVisible (knobs[(size_t) i]);

        auto& trackButton = trackButtons[(size_t) i];
        trackButton.onTap = [this, i]
        {
            // Tap: select the track; tap on the selected track: open (or close) its panel
            if (i == selectedTrack)
            {
                if (isTrackPanelOpenFor (i))
                    closeSheet();
                else
                    openTrackPanel (i);
            }
            else
            {
                selectTrack (i);
                if (trackPanelTrack >= 0)
                    openTrackPanel (i);
            }
        };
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
        // Long press: edit the clip
        if (activeModifier() == Modifier::none)
            openClipEditor (track, scene);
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
    // Modifier buttons: a quick tap without using them latches them (Rec: stops recording if any clip records)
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
                recordTapped();
                return;
            }
            const auto modifier = button == &clearButton ? Modifier::clear : button == &doubleButton ? Modifier::doubleClip
                                : button == &quantizeButton ? Modifier::quantize : Modifier::undo;
            latchedModifier = latchedModifier == modifier ? Modifier::none : modifier;
        };
    }
    keysButton.onTap = [this] { showKeyboard (keyboardPanel == nullptr); };
    mixerButton.onTap = [this] { toggleMixer(); };
    for (auto* button : { &playButton, &recordButton, &metronomeButton, &fixedLengthButton, &setupButton, &clearButton,
                          &doubleButton, &quantizeButton, &undoButton, &duplicateButton, &keysButton, &mixerButton })
        addAndMakeVisible (button);

    for (auto* label : { &tempoLabel, &positionLabel })
    {
        label->setJustificationType (juce::Justification::centred);
        label->setColour (juce::Label::textColourId, ShepherdColours::white);
        label->setInterceptsMouseClicks (false, false);
        addAndMakeVisible (label);
    }
    tempoLabel.setFont (juce::Font (juce::FontOptions (18.0f, juce::Font::bold)));
    positionLabel.setFont (juce::Font (juce::FontOptions (16.0f)));

    if (audioEngine != nullptr)
        audioEngine->onMessage = [this] (const juce::String& text) { notify (text); };
    setUpPush();
   #if JUCE_MAC
    juce::MenuBarModel::setMacMainMenu (this);
   #endif
    setUpDebugHooks();
    // Select the first track (only the selected track monitors its input, as in the Push2 controller)
    juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<ShepherdUI> (this)] { if (safe != nullptr) safe->selectTrack (0); });
    update();
    startTimerHz (30);
}

ShepherdUI::~ShepherdUI()
{
    stopTimer();
   #if JUCE_MAC
    juce::MenuBarModel::setMacMainMenu (nullptr);
   #endif
    pushSimulator.reset();
    push.setTransport (nullptr);
    debugStressTimer.reset();
    if (audioEngine != nullptr)
        audioEngine->onMessage = nullptr;
    floatingPanels.clear();
    keyboardPanel.reset();
    sheet.reset();
    closingSheets.clear();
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
    if (keyboardPanel != nullptr)
    {
        // The keyboard at the bottom, below the grid and the scene buttons
        keyboardPanel->setBounds (b.removeFromBottom (juce::jlimit (140, 220, getHeight() * 22 / 100)).expanded (4, 0).withBottom (getHeight()));
        b.removeFromBottom (gap);
    }
    auto right = b.removeFromRight (juce::jlimit (70, 110, b.getWidth() / 11));
    b.removeFromRight (gap);

    // The top rows keep their size when the keyboard is shown
    const int fullHeight = left.getHeight();
    auto knobRow = b.removeFromTop (juce::jlimit (46, 64, fullHeight / 13));
    b.removeFromTop (gap);
    const int knobWidth = knobRow.getWidth() / 8;
    for (auto& knob : knobs)
        knob.setBounds (knobRow.removeFromLeft (knobWidth));

    const int heightBelowKnobs = fullHeight - (b.getY() - left.getY());
    display.setBounds (b.removeFromTop (juce::jlimit (48, 64, heightBelowKnobs / 12)));
    b.removeFromTop (gap);
    const int heightBelowDisplay = fullHeight - (b.getY() - left.getY());
    auto trackRow = b.removeFromTop (juce::jlimit (34, 46, heightBelowDisplay / 14));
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

    // Left column: 12 buttons
    std::array<LedButton*, 12> leftButtons { &playButton, &recordButton, &metronomeButton, &fixedLengthButton, &setupButton,
                                             &clearButton, &doubleButton, &quantizeButton, &undoButton, &duplicateButton, &keysButton,
                                             &mixerButton };
    const int buttonHeight = (left.getHeight() - gap * ((int) leftButtons.size() - 1)) / (int) leftButtons.size();
    for (auto* button : leftButtons)
    {
        button->setBounds (left.removeFromTop (buttonHeight));
        left.removeFromTop (gap);
    }

    if (sheet != nullptr)
        sheet->setBounds (sheetBounds());
}

juce::Rectangle<int> ShepherdUI::sheetBounds() const
{
    // Over the grid and the scene buttons, below the first rows of clips (the first one only when the keyboard is
    // shown, above it, so that the sheet has room)
    if (keyboardPanel != nullptr)
        return juce::Rectangle<int>::leftTopRightBottom (grid.getX() - 4, grid.getY() + grid.getHeight() / 8, getWidth() - 4, keyboardPanel->getY() - 4);
    const int top = grid.getY() + (int) std::round (grid.getHeight() * 3.0f / 8.0f);
    return juce::Rectangle<int>::leftTopRightBottom (grid.getX() - 4, top, getWidth() - 4, getHeight());
}

void ShepherdUI::showSheet (std::unique_ptr<BottomSheet> newSheet)
{
    const bool wasOpen = sheet != nullptr;
    if (wasOpen)
    {
        // Replace the open one without animation
        removeChildComponent (sheet.get());
        sheet.reset();
    }
    sheet = std::move (newSheet);
    sheet->notify = [this] (const juce::String& text) { notify (text); };
    sheet->onClose = [this] { closeSheet(); };
    addAndMakeVisible (*sheet);
    const auto target = sheetBounds();
    if (wasOpen)
    {
        sheet->setBounds (target);
    }
    else
    {
        // Slide up from the bottom
        sheet->setBounds (target.withY (getHeight()));
        juce::Desktop::getInstance().getAnimator().animateComponent (sheet.get(), target, 1.0f, 200, false, 0.2, 0.0);
    }
    sheet->update();
    update();
}

void ShepherdUI::closeSheet()
{
    if (sheet == nullptr)
        return;
    trackPanelTrack = -1;
    // Slide down, then delete it
    auto* closing = sheet.get();
    closingSheets.push_back (std::move (sheet));
    juce::Desktop::getInstance().getAnimator().animateComponent (closing, closing->getBounds().withY (getHeight()), 1.0f, 180, false, 0.0, 0.2);
    juce::Timer::callAfterDelay (260, [safe = juce::Component::SafePointer<ShepherdUI> (this), closing]
    {
        if (safe == nullptr)
            return;
        auto& sheets = safe->closingSheets;
        sheets.erase (std::remove_if (sheets.begin(), sheets.end(), [closing] (const auto& s) { return s.get() == closing; }), sheets.end());
    });
    update();
}

ClipEditor* ShepherdUI::getClipEditor() const
{
    return dynamic_cast<ClipEditor*> (sheet.get());
}

bool ShepherdUI::isTrackPanelOpenFor (int track) const
{
    return sheet != nullptr && trackPanelTrack == track;
}

void ShepherdUI::openClipEditor (int track, int scene)
{
    if (! ShepherdModel::getClip (state(), track, scene).isValid())
        return;
    if (auto* editor = getClipEditor())
    {
        editor->setClip (track, scene);
        return;
    }
    auto editor = std::make_unique<ClipEditor> (sequencer);
    editor->setClip (track, scene);
    trackPanelTrack = -1;
    showSheet (std::move (editor));
}

void ShepherdUI::timerCallback()
{
    grid.checkLongPresses();
    if (sheet != nullptr)
        sheet->update();
    update();
}

std::array<PushDisplay::KnobInfo, 8> ShepherdUI::getKnobs() const
{
    if (page == Page::setup)
        return getSetupKnobs();
    if (sheet != nullptr && sheet->usesKnobs())
        return sheet->getKnobs();
    // Session: the length of the clip playing (or cued to play) in each track
    std::array<PushDisplay::KnobInfo, 8> knobInfo {};
    const auto tracks = ShepherdModel::getTracks (state());
    for (int t = 0; t < juce::jmin (8, (int) tracks.size()); ++t)
    {
        const int clipIndex = ShepherdModel::getPlayingOrCuedClipIndex (tracks[(size_t) t]);
        juce::String value = "-";
        if (clipIndex >= 0)
        {
            const auto clip = ClipInfo::fromState (ShepherdModel::getClips (tracks[(size_t) t])[(size_t) clipIndex]);
            value = juce::String (clip.length, 1) + " (" + juce::String (t + 1) + "-" + juce::String (clipIndex + 1) + ")";
        }
        knobInfo[(size_t) t] = { "LENGTH", value, ShepherdColours::trackColour (t) };
    }
    return knobInfo;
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

    const auto knobInfo = getKnobs();
    display.update (knobInfo);
    for (size_t i = 0; i < knobs.size(); ++i)
        knobs[i].setDisplay (knobInfo[i].position, knobInfo[i].colour, knobInfo[i].title.isNotEmpty());

    // Clip grid (the colours of the Push2 pads in ClipTriggeringMode, and the notes of each clip)
    const auto* editor = getClipEditor();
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
            pad.noteColour = trackColour;
            if (clip.playing)
            {
                pad.colour = trackColour;
                pad.noteColour = ShepherdColours::darker1 (trackColour);
            }
            if (clip.cuedToPlay || clip.cuedToStop)
            {
                pad.colour = trackColour;
                pad.noteColour = ShepherdColours::darker1 (trackColour);
                pad.pulse = true;
            }
            if (clip.cuedToRecord || clip.cuedToStopRecording)
            {
                pad.colour = ShepherdColours::red;
                pad.pulse = true;
            }
            if (clip.recording)
                pad.colour = ShepherdColours::red;
            if (clip.recording || clip.cuedToRecord || clip.cuedToStopRecording)
                pad.noteColour = ShepherdColours::white;
            pad.playing = clip.playing;
            pad.length = clip.length;
            pad.playhead = clip.playhead;
            pad.editing = editor != nullptr && editor->getTrack() == t && editor->getScene() == s;
            if (! clip.isEmpty())
                pad.notes = ClipInfo::getNotes (clips[(size_t) s]);
            anyRecording = anyRecording || clip.isRecordingOrCued();
        }
    }
    updatePushPads (pads);
    grid.setPads (std::move (pads), pulsePhase);

    // Buttons
    for (int t = 0; t < 8; ++t)
    {
        juce::String output;
        bool monitoring = false;
        if (t < (int) tracks.size())
        {
            output = tracks[(size_t) t].getProperty (ShepherdIDs::outputHardwareDeviceName).toString();
            monitoring = tracks[(size_t) t].getProperty (ShepherdIDs::inputMonitoring, false);
        }
        trackButtons[(size_t) t].setTrack ("Track " + juce::String (t + 1), output, ShepherdColours::trackColour (t), t == selectedTrack, monitoring);
        sceneButtons[(size_t) t].setLed (t == selectedScene ? ShepherdColours::green : ShepherdColours::control);
    }
    playButton.setLed (playing ? ShepherdColours::green : ShepherdColours::control);
    const bool recordLatched = latchedModifier == Modifier::record && ! recordButton.isPressed();
    recordButton.setLed (anyRecording || recordButton.isPressed() || recordLatched ? ShepherdColours::red : ShepherdColours::control, recordLatched);
    keysButton.setLed (keyboardPanel != nullptr ? ShepherdColours::grayLight.darker (0.4f) : ShepherdColours::control);
    mixerButton.setLed (isMixerOpen() ? ShepherdColours::grayLight.darker (0.4f) : ShepherdColours::control);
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
    updatePush (knobInfo);
}

//==============================================================================
// Push 2

void ShepherdUI::setUpPush()
{
    push.onPadPressed = [this] (int track, int scene, int) { grid.padDown (track, scene, 10000 + track + 8 * scene); };
    push.onPadReleased = [this] (int track, int scene) { grid.padUp (10000 + track + 8 * scene); };
    push.onButtonPressed = [this] (int cc) { pushButtonPressed (cc); };
    push.onButtonReleased = [this] (int cc) { pushButtonReleased (cc); };
    push.onEncoderRotated = [this] (int encoder, int increment) { pushEncoderRotated (encoder, increment); };
    push.onEncoderTouched = [this] (int encoder, bool touched)
    {
        // Shift + touch: tap the knob (e.g. save or load a session in the setup page)
        if (touched && encoder < 8 && push.isButtonPressed (Push2::shift))
            knobTapped (encoder);
    };
}

LedButton* ShepherdUI::ledButtonForPushButton (int cc)
{
    switch (cc)
    {
        case Push2::play:         return &playButton;
        case Push2::record:       return &recordButton;
        case Push2::metronome:    return &metronomeButton;
        case Push2::fixedLength:  return &fixedLengthButton;
        case Push2::setup:        return &setupButton;
        case Push2::deleteButton: return &clearButton;
        case Push2::doubleLoop:   return &doubleButton;
        case Push2::quantize:     return &quantizeButton;
        case Push2::undo:         return &undoButton;
        case Push2::duplicate:    return &duplicateButton;
        case Push2::note:         return &keysButton;
        case Push2::mix:          return &mixerButton;
        default: break;
    }
    if (cc >= Push2::scene1_4 && cc <= Push2::scene1_32t)
        return &sceneButtons[(size_t) (Push2::scene1_32t - cc)];
    return nullptr;
}

void ShepherdUI::pushButtonPressed (int cc)
{
    // The same as pressing the button of the window
    if (auto* button = ledButtonForPushButton (cc))
        button->press();
    else if (cc >= Push2::lowerRow1 && cc < Push2::lowerRow1 + 8)
        trackButtons[(size_t) (cc - Push2::lowerRow1)].press();
    else if (cc == Push2::tapTempo)
    {
        // The tempo of the last taps (as the Python controller)
        const double now = nowSeconds();
        tapTempoTimes.push_back (now);
        if (tapTempoTimes.size() > 4)
            tapTempoTimes.erase (tapTempoTimes.begin());
        if (tapTempoTimes.size() >= 3 && now - tapTempoTimes[tapTempoTimes.size() - 2] < 2.0)
        {
            const double bpm = 60.0 * (double) (tapTempoTimes.size() - 1) / (tapTempoTimes.back() - tapTempoTimes.front());
            if (bpm >= 30.0 && bpm <= 300.0)
            {
                sequencer.performAction (ACTION_ADDRESS_TRANSPORT_SET_BPM, { juce::String ((int) bpm) });
                notify ("Tempo: " + juce::String ((int) bpm) + " bpm");
            }
        }
    }
    update();
}

void ShepherdUI::pushButtonReleased (int cc)
{
    if (auto* button = ledButtonForPushButton (cc))
        button->release();
    else if (cc >= Push2::lowerRow1 && cc < Push2::lowerRow1 + 8)
        trackButtons[(size_t) (cc - Push2::lowerRow1)].release();
    update();
}

void ShepherdUI::pushEncoderRotated (int encoder, int increment)
{
    if (encoder < 8)
    {
        knobIncrement (encoder, increment);
        return;
    }
    const auto sess = session();
    if (encoder == Push2::tempoEncoder)
    {
        if (push.isButtonPressed (Push2::shift))
        {
            const int meter = juce::jmax (1, (int) sess.getProperty (ShepherdIDs::meter, 4) + increment);
            sequencer.performAction (ACTION_ADDRESS_TRANSPORT_SET_METER, { juce::String (meter) });
            notify ("Meter: " + juce::String (meter) + " beats");
        }
        else
        {
            const double bpm = juce::jmax (10.0, (double) sess.getProperty (ShepherdIDs::bpm, 120.0) + increment);
            sequencer.performAction (ACTION_ADDRESS_TRANSPORT_SET_BPM, { juce::String (bpm) });
            notify ("Tempo: " + juce::String ((int) bpm) + " bpm");
        }
    }
    else if (encoder == Push2::masterEncoder && audioEngine != nullptr)
    {
        const float db = juce::jlimit (MixerPanel::minimumDb, MixerPanel::maximumDb, juce::jmax (MixerPanel::minimumDb, audioEngine->getMasterGain()) + 0.5f * (float) increment);
        audioEngine->setMasterGain (db <= MixerPanel::minimumDb ? -100.0f : db);
        notify ("Master volume: " + MixerPanel::dbText (db) + " dB");
    }
    update();
}

void ShepherdUI::updatePushPads (const std::array<std::array<ClipGrid::Pad, 8>, 8>& pads)
{
    for (int scene = 0; scene < 8; ++scene)
        for (int track = 0; track < 8; ++track)
        {
            const auto& pad = pads[(size_t) scene][(size_t) track];
            push.setPadColour (track, scene, pad.colour, pad.pulse);
        }
}

void ShepherdUI::updatePush (const std::array<PushDisplay::KnobInfo, 8>& knobInfo)
{
    // The buttons: the colours of the window's buttons (unlit: dim, lit grays: white)
    auto pushColour = [] (juce::Colour colour)
    {
        if (colour == ShepherdColours::control)
            return ShepherdColours::grayDark;
        if (colour.getSaturation() < 0.1f)
            return ShepherdColours::white;
        return colour;
    };
    for (int cc : { (int) Push2::play, (int) Push2::record, (int) Push2::metronome, (int) Push2::fixedLength, (int) Push2::setup,
                    (int) Push2::deleteButton, (int) Push2::doubleLoop, (int) Push2::quantize, (int) Push2::undo,
                    (int) Push2::duplicate, (int) Push2::note, (int) Push2::mix })
        if (auto* button = ledButtonForPushButton (cc))
            push.setButtonColour (cc, pushColour (button->isPressed() ? ShepherdColours::white : button->getLed()), button->isPulsing());
    for (int scene = 0; scene < 8; ++scene)
        push.setButtonColour (Push2::sceneButton (scene), scene == selectedScene ? ShepherdColours::green : ShepherdColours::white);
    const int numTracks = (int) ShepherdModel::getTracks (state()).size();
    for (int t = 0; t < 8; ++t)
    {
        // The lower row: the track colours (as TrackSelectionMode; the display shows the selected one); the upper row: off
        const auto colour = t >= numTracks ? ShepherdColours::black : ShepherdColours::trackColour (t);
        push.setButtonColour (Push2::lowerRow1 + t, colour);
        push.setButtonColour (Push2::upperRow1 + t, ShepherdColours::black);
    }
    for (int cc : { (int) Push2::shift, (int) Push2::tapTempo })
        push.setButtonColour (cc, push.isButtonPressed (cc) ? ShepherdColours::white : ShepherdColours::grayDark);

    // The display (at most 20 frames per second)
    if (push.isConnected())
    {
        const double now = nowSeconds();
        if (now - lastPushFrameTime >= 0.05)
        {
            lastPushFrameTime = now;
            pushDisplay.update (state(), page == Page::session && ! (sheet != nullptr && sheet->usesKnobs()), selectedTrack, knobInfo);
            push.sendDisplayFrame (pushDisplay.render());
        }
    }
    push.flush();
}

void ShepherdUI::showPushSimulator (bool shouldShow)
{
   #if JUCE_MAC && JUCE_WEB_BROWSER
    if (shouldShow == isPushSimulatorShown())
    {
        if (pushSimulator != nullptr)
            pushSimulator->toFront (true);
        return;
    }
    if (shouldShow)
    {
        auto window = std::make_unique<Push2SimulatorWindow> (push);
        window->onClose = [this]
        {
            juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<ShepherdUI> (this)]
            {
                if (safe != nullptr)
                    safe->showPushSimulator (false);
            });
        };
        pushSimulator = std::move (window);
    }
    else
    {
        pushSimulator.reset();  // Disconnects it from the device
    }
    menuItemsChanged();
   #else
    juce::ignoreUnused (shouldShow);
   #endif
}

#if JUCE_MAC
juce::PopupMenu ShepherdUI::getMenuForIndex (int, const juce::String& name)
{
    juce::PopupMenu menu;
    if (name == "View")
        menu.addItem (1, "Push 2 Simulator", true, isPushSimulatorShown());
    return menu;
}

void ShepherdUI::menuItemSelected (int itemId, int)
{
    if (itemId == 1)
        showPushSimulator (! isPushSimulatorShown());
}
#endif

std::array<PushDisplay::KnobInfo, 8> ShepherdUI::getSetupKnobs() const
{
    const auto st = state();
    const auto sess = ShepherdModel::getSession (st);
    const int fixedLength = sess.getProperty (ShepherdIDs::fixedLengthRecordingBars, 0);
    const int fixedVelocity = st.getProperty (ShepherdIDs::fixedVelocity, -1);
    const bool metronomeOn = sess.getProperty (ShepherdIDs::metronomeOn, true);
    const bool testSynthOn = st.getProperty (ShepherdIDs::renderWithInternalSynth, true);
    const double bpm = sess.getProperty (ShepherdIDs::bpm, 120.0);
    const int meter = sess.getProperty (ShepherdIDs::meter, 4);
    return {{
        { "TEMPO", juce::String (bpm, 1), ShepherdColours::white, (float) ((bpm - 10.0) / 290.0) },
        { "METER", juce::String (meter) + " beats", ShepherdColours::white, (float) (meter - 1) / 15.0f },
        { "FIXED LENGTH", fixedLength > 0 ? juce::String (fixedLength) + " bars" : juce::String ("Off"), ShepherdColours::white, (float) fixedLength / 16.0f },
        { "FIXED VELOCITY", fixedVelocity > 0 ? juce::String (fixedVelocity) : juce::String ("Off"), ShepherdColours::white, (float) juce::jmax (0, fixedVelocity) / 127.0f },
        { "METRONOME", metronomeOn ? "On" : "Off", metronomeOn ? ShepherdColours::green : ShepherdColours::white, metronomeOn ? 1.0f : 0.0f },
        { "TEST SYNTH", testSynthOn ? "On" : "Off", testSynthOn ? ShepherdColours::green : ShepherdColours::white, testSynthOn ? 1.0f : 0.0f },
        { "SAVE SESSION", juce::String (saveSlot), ShepherdColours::orange, (float) saveSlot / 99.0f },
        { "LOAD SESSION", juce::String (loadSlot), ShepherdColours::orange, (float) loadSlot / 99.0f },
    }};
}

void ShepherdUI::knobIncrement (int knob, int increment)
{
    if (page == Page::session && sheet != nullptr && sheet->usesKnobs())
    {
        sheet->knobIncrement (knob, increment);
        update();
        return;
    }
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
    if (page == Page::session && sheet != nullptr && sheet->usesKnobs())
    {
        sheet->knobTapped (knob);
        update();
        return;
    }
    if (page != Page::setup)
        return;
    if (knob == 6)
    {
        if (audioEngine != nullptr)
            audioEngine->storePluginStates();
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
        {
            // Record on/off in the clip; its track is selected so that it plays the input while recording
            clipAction (ACTION_ADDRESS_CLIP_RECORD_ON_OFF, track, scene);
            if (track != selectedTrack)
                selectTrack (track);
            const bool stopping = clip.recording || clip.cuedToRecord;
            notify ((stopping ? "Stop recording clip: " : "Record clip: ") + name);
            break;
        }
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

void ShepherdUI::recordTapped()
{
    // Tap on Rec: while clips record (or are cued to record), stop them; otherwise latch Rec, so that the next clip
    // tapped records (tap Rec again to cancel)
    if (latchedModifier == Modifier::record)
    {
        latchedModifier = Modifier::none;
        update();
        return;
    }
    bool stopped = false;
    const auto tracks = ShepherdModel::getTracks (state());
    for (int t = 0; t < (int) tracks.size(); ++t)
    {
        const auto clips = ShepherdModel::getClips (tracks[(size_t) t]);
        for (int s = 0; s < (int) clips.size(); ++s)
        {
            const auto clip = ClipInfo::fromState (clips[(size_t) s]);
            if ((clip.recording || clip.cuedToRecord) && ! clip.cuedToStopRecording)
            {
                clipAction (ACTION_ADDRESS_CLIP_RECORD_ON_OFF, t, s);
                stopped = true;
            }
        }
    }
    if (stopped)
    {
        notify ("Stop recording");
    }
    else
    {
        latchedModifier = Modifier::record;
        notify ("Tap a clip to record in it");
    }
    update();
}

void ShepherdUI::showKeyboard (bool shouldShow)
{
    if (shouldShow == (keyboardPanel != nullptr))
        return;
    if (shouldShow)
    {
        keyboardPanel = std::make_unique<KeyboardPanel>();
        keyboardPanel->onMidiMessage = [this] (const juce::MidiMessage& message) { sequencer.addOnScreenKeyboardMessage (message); };
        addAndMakeVisible (*keyboardPanel);
        notify ("Keyboard: plays track " + juce::String (selectedTrack + 1));
    }
    else
    {
        keyboardPanel.reset();  // Sends the note offs of the keys being played
    }
    resized();
    // Floating panels (plugin UIs) stay on top
    for (auto& panel : floatingPanels)
        panel->toFront (false);
    update();
}

void ShepherdUI::openTrackPanel (int track)
{
    if (audioEngine == nullptr || ! juce::isPositiveAndBelow (track, (int) ShepherdModel::getTracks (state()).size()))
        return;
    audioEngine->scanPlugins();  // Plugins installed since the last scan (the scan doesn't instantiate them)
    auto panel = std::make_unique<TrackPanel> (sequencer, *audioEngine, track);
    panel->showPluginEditor = [this] (std::shared_ptr<PluginSlot> slot, const juce::String& title) { showPluginEditor (slot, title); };
    panel->closePluginEditor = [this] (PluginSlot* slot)
    {
        for (auto& floating : floatingPanels)
            if (floating->getSlot() == slot)
                return closeFloatingPanel (floating.get());
    };
    panel->showAudioSettings = [this] { showAudioSettings(); };
    showSheet (std::move (panel));
    trackPanelTrack = track;
}

void ShepherdUI::toggleMixer()
{
    if (isMixerOpen())
    {
        closeSheet();
        return;
    }
    if (audioEngine == nullptr)
        return;
    auto mixer = std::make_unique<MixerPanel> (sequencer, *audioEngine);
    mixer->onTrackTapped = [this] (int track)
    {
        selectTrack (track);
        openTrackPanel (track);
    };
    trackPanelTrack = -1;
    showSheet (std::move (mixer));
}

void ShepherdUI::showFloatingPanel (const juce::String& title, std::unique_ptr<juce::Component> content, std::shared_ptr<PluginSlot> slot)
{
    auto panel = std::make_unique<FloatingPanel> (title, std::move (content), std::move (slot));
    auto* raw = panel.get();
    panel->onClose = [this, raw] { closeFloatingPanel (raw); };
    addAndMakeVisible (*panel);
    panel->fitToContent (true);
    floatingPanels.push_back (std::move (panel));
}

void ShepherdUI::closeFloatingPanel (FloatingPanel* panel)
{
    // Deleted asynchronously (this can be called from one of its buttons)
    juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<ShepherdUI> (this), panel]
    {
        if (safe == nullptr)
            return;
        auto& panels = safe->floatingPanels;
        panels.erase (std::remove_if (panels.begin(), panels.end(), [panel] (const auto& p) { return p.get() == panel; }), panels.end());
    });
}

void ShepherdUI::showPluginEditor (std::shared_ptr<PluginSlot> slot, const juce::String& title)
{
    if (slot == nullptr || slot->instance == nullptr)
        return;
    for (auto& panel : floatingPanels)
    {
        if (panel->getSlot() == slot.get())
        {
            panel->toFront (true);
            return;
        }
    }
    std::unique_ptr<juce::Component> editor (slot->instance->hasEditor() ? slot->instance->createEditorIfNeeded() : nullptr);
    if (editor == nullptr)
        editor = std::make_unique<juce::GenericAudioProcessorEditor> (*slot->instance);
    if (editor->getWidth() <= 0 || editor->getHeight() <= 0)
        editor->setSize (480, 320);
    showFloatingPanel (title, std::move (editor), slot);
}

void ShepherdUI::showAudioSettings()
{
    if (audioEngine == nullptr)
        return;
    for (auto& panel : floatingPanels)
    {
        if (dynamic_cast<juce::AudioDeviceSelectorComponent*> (panel->getChildComponent (0)) != nullptr)
        {
            panel->toFront (true);
            return;
        }
    }
    auto selector = std::make_unique<juce::AudioDeviceSelectorComponent> (audioEngine->getDeviceManager(), 0, 16, 2, 2, false, false, false, false);
    selector->setSize (520, 420);
    showFloatingPanel ("Audio settings", std::move (selector));
}

juce::Image ShepherdUI::createSnapshot (float scale)
{
    return createComponentSnapshot (getLocalBounds(), true, scale);
}

void ShepherdUI::debugStressStep (juce::Random& random)
{
    const int track = random.nextInt (8), scene = random.nextInt (4);
    switch (random.nextInt (16))
    {
        case 0: clipAction (ACTION_ADDRESS_CLIP_PLAY_STOP, track, scene); break;
        case 1: sequencer.performAction (ACTION_ADDRESS_TRANSPORT_SET_BPM, { juce::String (80 + random.nextInt (80)) }); break;
        case 2: clipAction (ACTION_ADDRESS_CLIP_SET_LENGTH, track, scene, { juce::String (1 + random.nextInt (16)) }); break;
        case 3:
        {
            auto* eventData = new juce::DynamicObject();
            eventData->setProperty ("type", (int) SequenceEventType::note);
            eventData->setProperty ("midiNote", 48 + random.nextInt (24));
            eventData->setProperty ("midiVelocity", 0.8);
            eventData->setProperty ("timestamp", random.nextInt (32) * 0.25);
            eventData->setProperty ("duration", 0.25 + random.nextInt (4) * 0.25);
            eventData->setProperty ("utime", 0.0);
            eventData->setProperty ("chance", 1.0);
            auto* data = new juce::DynamicObject();
            data->setProperty ("action", "addEvent");
            data->setProperty ("eventData", juce::var (eventData));
            clipAction (ACTION_ADDRESS_CLIP_EDIT_SEQUENCE, track, scene, { juce::JSON::toString (juce::var (data), true) });
            break;
        }
        case 4:
        {
            const auto notes = ClipInfo::getNoteEvents (ShepherdModel::getClip (state(), track, scene));
            if (! notes.empty())
            {
                auto* data = new juce::DynamicObject();
                data->setProperty ("action", "removeEvent");
                data->setProperty ("eventUUID", notes[(size_t) random.nextInt ((int) notes.size())].uuid);
                clipAction (ACTION_ADDRESS_CLIP_EDIT_SEQUENCE, track, scene, { juce::JSON::toString (juce::var (data), true) });
            }
            break;
        }
        case 5: clipAction (random.nextBool() ? ACTION_ADDRESS_CLIP_DOUBLE : ACTION_ADDRESS_CLIP_UNDO, track, scene); break;
        case 6: clipAction (ACTION_ADDRESS_CLIP_QUANTIZE, track, scene, { random.nextBool() ? "0.25" : "0" }); break;
        case 7: sequencer.performAction (ACTION_ADDRESS_SCENE_PLAY, { juce::String (scene) }); break;
        case 8: if (random.nextInt (20) == 0) sequencer.performAction (ACTION_ADDRESS_TRANSPORT_PLAY_STOP, {}); break;
        case 9: if (audioEngine != nullptr) audioEngine->setGain (track, -24.0f + (float) random.nextInt (24)); break;
        case 10:
            if (audioEngine != nullptr && random.nextInt (4) == 0)
                audioEngine->addEffect (track, BuiltInEffects::getTypes()[random.nextInt (BuiltInEffects::getTypes().size())]);
            break;
        case 11:
            if (audioEngine != nullptr)
            {
                const auto audio = audioEngine->getTrackAudioState (track, false);
                if (audio.getNumChildren() > 0)
                {
                    const auto effect = audio.getChild (random.nextInt (audio.getNumChildren()));
                    const auto uuid = effect.getProperty (TrackAudioIDs::uuid).toString();
                    const auto specs = BuiltInEffects::getParameters (effect.getProperty (TrackAudioIDs::effectType).toString());
                    switch (random.nextInt (4))
                    {
                        case 0: audioEngine->removeEffect (track, uuid); break;
                        case 1: audioEngine->moveEffect (track, uuid, random.nextBool() ? 1 : -1); break;
                        case 2: audioEngine->setEffectBypassed (track, uuid, random.nextBool()); break;
                        default:
                            if (! specs.empty())
                            {
                                const auto& spec = specs[(size_t) random.nextInt ((int) specs.size())];
                                audioEngine->setEffectParameter (track, uuid, spec.id, spec.minimum + random.nextFloat() * (spec.maximum - spec.minimum));
                            }
                            break;
                    }
                }
            }
            break;
        case 12:
            if (audioEngine != nullptr && random.nextInt (10) == 0)
            {
                // Only Apple's (other plugins may show dialogs)
                std::vector<juce::PluginDescription> plugins;
                for (const auto& description : audioEngine->getInstrumentPlugins())
                    if (description.manufacturerName == "Apple" || description.fileOrIdentifier.contains ("appl"))
                        plugins.push_back (description);
                if (random.nextBool() && ! plugins.empty())
                    audioEngine->setInstrument (track, plugins[(size_t) random.nextInt ((int) plugins.size())]);
                else
                    audioEngine->setSource (track, random.nextBool() ? "device" : "plugin");
            }
            break;
        case 13: selectTrack (track); break;
        case 14: if (random.nextInt (150) == 0) sequencer.performAction (ACTION_ADDRESS_SETTINGS_LOAD_SESSION, { "0" }); break;
        default: clipAction (ACTION_ADDRESS_CLIP_RECORD_ON_OFF, track, scene); break;
    }
}

void ShepherdUI::setUpDebugHooks()
{
    // Debug hooks (environment variables, for development on the Mac):
    //  SHEPHERD_DEBUG_DEMO=1           fills some clips with notes, plays scene 1 and starts the transport
    //  SHEPHERD_DEBUG_PAGE=setup       shows the setup page
    //  SHEPHERD_DEBUG_SNAPSHOT=<png>   saves a snapshot of the UI after SHEPHERD_DEBUG_SNAPSHOT_DELAY ms (default 3000)
    //                                  with SHEPHERD_DEBUG_SNAPSHOT_SCALE (default 1) and quits
    //  SHEPHERD_DEBUG_EDIT_CLIP=<t>,<s>  opens the clip editor (track and scene, from 1)
    //  SHEPHERD_DEBUG_TRACK_PANEL=<t>    opens the track panel (track, from 1)
    //  SHEPHERD_DEBUG_MIXER=1            opens the mixer
    //  SHEPHERD_DEBUG_PUSH_SIMULATOR=1   opens the Push 2 simulator (macOS); with SHEPHERD_DEBUG_SNAPSHOT, the Push 2
    //                                    display is also saved, next to the snapshot (<name>-push2.png)
    //  SHEPHERD_DEBUG_PLUGIN_UI=1        also shows the plugin UI of the track's instrument (with the track panel),
    //                                    sized SHEPHERD_DEBUG_PLUGIN_UI_SIZE=<w>x<h> (resized as with its corner)
    if (juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_PAGE", {}) == "setup")
        page = Page::setup;
    const auto editClip = juce::StringArray::fromTokens (juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_EDIT_CLIP", {}), ",", "");
    if (editClip.size() == 2)
        juce::Timer::callAfterDelay (500, [safe = juce::Component::SafePointer<ShepherdUI> (this), editClip]
        {
            if (safe != nullptr)
                safe->openClipEditor (editClip[0].getIntValue() - 1, editClip[1].getIntValue() - 1);
        });
    const auto trackPanel = juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_TRACK_PANEL", {}).getIntValue();
    if (trackPanel > 0)
        juce::Timer::callAfterDelay (500, [safe = juce::Component::SafePointer<ShepherdUI> (this), trackPanel]
        {
            if (safe == nullptr)
                return;
            // SHEPHERD_DEBUG_TRACK_EFFECTS=<type>,<type>... adds effects (built-in types, or "plugin:<name>")
            // SHEPHERD_DEBUG_TRACK_INSTRUMENT=<name> plays the first instrument plugin whose name contains it
            if (auto* engine = safe->audioEngine)
            {
                const auto instrument = juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_TRACK_INSTRUMENT", {});
                for (const auto& description : engine->getInstrumentPlugins())
                    if (instrument.isNotEmpty() && description.name.containsIgnoreCase (instrument))
                        { engine->setInstrument (trackPanel - 1, description); break; }
                for (const auto& type : juce::StringArray::fromTokens (juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_TRACK_EFFECTS", {}), ",", ""))
                {
                    if (! type.startsWith ("plugin:"))
                        engine->addEffect (trackPanel - 1, type);
                    else
                        for (const auto& description : engine->getEffectPlugins())
                            if (description.name.containsIgnoreCase (type.fromFirstOccurrenceOf (":", false, false)))
                                { engine->addEffect (trackPanel - 1, "plugin", &description); break; }
                }
            }
            safe->selectTrack (trackPanel - 1);
            safe->openTrackPanel (trackPanel - 1);
        });
    if (juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_PUSH_SIMULATOR", {}) == "1")
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<ShepherdUI> (this)] { if (safe != nullptr) safe->showPushSimulator (true); });
   #if JUCE_MAC && JUCE_WEB_BROWSER
    // SHEPHERD_DEBUG_PUSH_TEST=1 (with SHEPHERD_DEBUG_PUSH_SIMULATOR=1): checks the link with the simulator from its page,
    // printing what it shows (colours of some pads and buttons, the display) and pressing some of its buttons
    if (juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_PUSH_TEST", {}) == "1")
    {
        const juce::String probe = R"JS((() => {
            const c = (id) => { const e = document.getElementById(id); return e ? e.style.backgroundColor + (e.classList.contains('pulse') ? ' pulse' : '') : null; };
            const img = document.getElementById('displayImg');
            return { visibility: document.visibilityState, wrapper: document.getElementById('uiWrapper').getBoundingClientRect().width + 'x' + document.getElementById('uiWrapper').getBoundingClientRect().height, status: document.getElementById('status').textContent, paletteEntries: Object.keys(palette).length,
                     pad_t1s1: c('nn92'), pad_t2s1: c('nn93'), pad_t1s2: c('nn84'), pad_t8s8: c('nn43'), play: c('cc85'),
                     setup: c('cc30'), scene1: c('cc43'), track1: c('cc20'), display: img.naturalWidth + 'x' + img.naturalHeight };
        })())JS";
        auto press = [] (const char* trigger) { return juce::String ("(() => { const e = document.getElementById('") + trigger + "'); const s = buttonsCurrentlyPressed;"
                                                       " press(s, '" + trigger + "', e); release(s, '" + trigger + "', e); return 'pressed " + trigger + "'; })()"; };
        auto run = [safe = juce::Component::SafePointer<ShepherdUI> (this)] (int delay, juce::String script, juce::String label)
        {
            juce::Timer::callAfterDelay (delay, [safe, script, label]
            {
                if (safe == nullptr)
                    return;
                if (auto* window = dynamic_cast<Push2SimulatorWindow*> (safe->pushSimulator.get()))
                    window->runScript (script, [safe, label] (const juce::String& result)
                    {
                        std::cerr << "PUSHTEST " << label << ": " << result << " | app page: " << (safe != nullptr && safe->page == Page::setup ? "setup" : "session")
                                  << ", playing: " << (safe != nullptr && (bool) safe->session().getProperty (ShepherdIDs::playing, false) ? "yes" : "no")
                                  << ", bpm: " << (safe != nullptr ? (double) safe->session().getProperty (ShepherdIDs::bpm, 0.0) : 0.0)
                                  << ", clip 1-2: " << (safe != nullptr ? (ClipInfo::fromState (ShepherdModel::getClip (safe->state(), 0, 1)).cuedToPlay ? "cued to play" : "not cued") : "") << std::endl;
                    });
            });
        };
        run (4000, probe, "initial");
        run (4500, press ("cc30"), "Setup");
        run (5500, probe, "after Setup");
        run (6000, press ("cc85"), "Play");
        run (7000, probe, "after Play");
        run (7500, "(() => { const e = document.getElementById('nn84'); press(padsCurrentlyPressed, 'nn84', e); release(padsCurrentlyPressed, 'nn84', e); sendMidi([0xB0, 71, 5]); return 'pad 1-2, encoder 1 +5'; })()", "Pad and encoder");
        run (8500, probe, "after pad and encoder");
    }
   #endif
    if (juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_MIXER", {}) == "1")
        juce::Timer::callAfterDelay (600, [safe = juce::Component::SafePointer<ShepherdUI> (this)] { if (safe != nullptr) safe->toggleMixer(); });
    if (trackPanel > 0 && juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_PLUGIN_UI", {}) == "1")
        juce::Timer::callAfterDelay (2000, [safe = juce::Component::SafePointer<ShepherdUI> (this), trackPanel]
        {
            if (safe == nullptr || safe->audioEngine == nullptr)
                return;
            safe->showPluginEditor (safe->audioEngine->getInstrumentSlot (trackPanel - 1), "Plugin UI");
            const auto size = juce::StringArray::fromTokens (juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_PLUGIN_UI_SIZE", {}), "x", "");
            if (size.size() == 2 && ! safe->floatingPanels.empty())
                safe->floatingPanels.back()->resizeByUser (size[0].getIntValue(), size[1].getIntValue());
        });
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
    // SHEPHERD_DEBUG_STRESS=1: random actions every 20 ms (clips, notes, tempo, effects, plugins, sessions), to check
    // the threading with ThreadSanitizer (SHEPHERD_DEBUG_STRESS_SEED: the random seed)
    if (juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_STRESS", {}) == "1")
    {
        struct StressTimer : juce::Timer
        {
            std::function<void()> callback;
            void timerCallback() override { callback(); }
        };
        auto timer = std::make_unique<StressTimer>();
        timer->callback = [this, random = std::make_shared<juce::Random> (juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_STRESS_SEED", "7").getLargeIntValue())] { debugStressStep (*random); };
        timer->startTimer (20);
        debugStressTimer = std::move (timer);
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
            // The Push 2 display
            safe->pushDisplay.update (safe->state(), safe->page == Page::session && ! (safe->sheet != nullptr && safe->sheet->usesKnobs()),
                                      safe->selectedTrack, safe->getKnobs());
            juce::File pushFile (file.getSiblingFile (file.getFileNameWithoutExtension() + "-push2.png"));
            pushFile.deleteFile();
            juce::FileOutputStream pushStream (pushFile);
            juce::PNGImageFormat().writeImageToStream (safe->pushDisplay.render(), pushStream);
            juce::JUCEApplicationBase::quit();
        });
    }
}
