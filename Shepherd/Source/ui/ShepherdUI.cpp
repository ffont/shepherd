/*
  ==============================================================================

    ShepherdUI.cpp

  ==============================================================================
*/

#include "../MidiEffects.h"
#include "ShepherdUI.h"
#include "AssignMenus.h"
#include "TrackControllers.h"
#include "Modulators.h"
#include "BundledInstrumentEditor.h"
#include "push/Push2SimulatorWindow.h"
#include "PadLayouts.h"
#include "MpeConverter.h"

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
    if (! juce::isPositiveAndBelow (track, 8) || ! juce::isPositiveAndBelow (scene, 8) || ! pads[(size_t) scene][(size_t) track].exists)
        return { -1, -1 };
    return { track, scene };
}

void ClipGrid::paintPad (juce::Graphics& g, const Pad& pad, juce::Rectangle<float> bounds, float pulse) const
{
    if (! pad.exists)
        return;
    auto colour = pad.colour;
    if (pad.pulse)
        colour = colour.withMultipliedBrightness (pulse);
    const bool empty = pad.colour == ShepherdColours::black;
    g.setColour (empty ? ShepherdColours::panel : colour);
    g.fillRoundedRectangle (bounds, 4.0f);
    g.setColour (pad.editing ? ShepherdColours::white : ShepherdColours::control);
    g.drawRoundedRectangle (bounds, 4.0f, pad.editing ? 2.0f : 1.0f);
    if (pad.length <= 0.0 && pad.recordingWaveform.empty())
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
            const auto noteColour = pad.noteColour.withMultipliedAlpha (0.4f + 0.6f * note.chance);
            g.setColour (noteColour);
            if (note.loopLength > 0.0 && note.loopLength < pad.length)
            {
                // Polymeter: the note repeats every loopLength beats. Closer than 3 pixels, its repeats are a band (as
                // dense as the note is long), so that drawing it doesn't take longer with more repeats
                const float spacing = (float) (note.loopLength / pad.length) * area.getWidth();
                if (spacing < 3.0f)
                {
                    g.setColour (noteColour.withMultipliedAlpha (juce::jlimit (0.3f, 1.0f, (float) ((note.end - note.start) / note.loopLength))));
                    g.fillRect (juce::Rectangle<float>::leftTopRightBottom (area.getX(), y, area.getRight(), y + h));
                }
                else
                {
                    for (double offset = 0.0; note.start + offset < pad.length; offset += note.loopLength)
                        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (xFor (note.start + offset), y,
                                                                                juce::jmax (xFor (note.start + offset) + 2.0f, xFor (note.end + offset)), y + h));
                }
            }
            else if (note.start <= note.end)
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
    if (! pad.waveform.empty())
    {
        const float columnWidth = area.getWidth() / (float) pad.waveform.size();
        g.setColour (pad.noteColour);
        for (size_t i = 0; i < pad.waveform.size(); ++i)
        {
            const float h = juce::jmax (0.5f, pad.waveform[i] * area.getHeight() * 0.5f);
            g.fillRect (area.getX() + (float) i * columnWidth, area.getCentreY() - h, juce::jmax (1.0f, columnWidth - 0.5f), 2.0f * h);
        }
    }
    if (! pad.recordingWaveform.empty())
    {
        const float columnWidth = area.getWidth() / (float) pad.recordingWaveform.size();
        g.setColour (ShepherdColours::white.withAlpha (0.9f));  // Over the pad, red while recording
        for (size_t i = 0; i < pad.recordingWaveform.size(); ++i)
            if (pad.recordingWaveform[i] > 0.0f)
            {
                const float h = juce::jmax (0.5f, pad.recordingWaveform[i] * area.getHeight() * 0.5f);
                g.fillRect (area.getX() + (float) i * columnWidth, area.getCentreY() - h, juce::jmax (1.0f, columnWidth - 0.5f), 2.0f * h);
            }
    }
    if (pad.playing && pad.length > 0.0)
    {
        const float x = area.getX() + (float) juce::jlimit (0.0, 1.0, pad.playhead / pad.length) * area.getWidth();
        g.setColour (ShepherdColours::white);
        g.fillRect (x - 1.0f, bounds.getY() + 2.0f, 2.0f, bounds.getHeight() - 4.0f);
    }
    // Frozen (or freezing): a snowflake at the top left
    if (pad.frozen || pad.freezing)
    {
        const auto iconBounds = juce::Rectangle<float> (bounds.getX() + 3.0f, bounds.getY() + 3.0f, 15.0f, 15.0f);
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillRoundedRectangle (iconBounds, 3.0f);
        LedButton::drawIcon (g, LedButton::Icon::freeze, iconBounds.reduced (2.0f), ShepherdColours::frozen.withMultipliedAlpha (pad.freezing ? pulse : 1.0f));
        if (pad.frozen && pad.frozenRatio.isNotEmpty())
        {
            g.setFont (juce::Font (juce::FontOptions (10.0f, juce::Font::bold)));
            const auto ratioBounds = juce::Rectangle<float> (iconBounds.getRight() + 2.0f, iconBounds.getY(),
                                                             (float) juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), pad.frozenRatio) + 6.0f, iconBounds.getHeight());
            g.setColour (juce::Colours::black.withAlpha (0.55f));
            g.fillRoundedRectangle (ratioBounds, 3.0f);
            g.setColour (ShepherdColours::frozen);
            g.drawText (pad.frozenRatio, ratioBounds, juce::Justification::centred, false);
        }
    }
    // The length (beats), small at the bottom right
    if (pad.length <= 0.0)
        return;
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
        if (touch.second.pad.x < 0 || touch.second.scrolling)
            continue;
        g.setColour (ShepherdColours::white.withAlpha (0.6f));
        g.drawRoundedRectangle (padBounds (touch.second.pad.x, touch.second.pad.y), 4.0f, 2.5f);
        if (! touch.second.dragging)
            continue;
        // A clip being dragged: the pad it would go to, and the clip under the pointer ("+": a copy)
        const auto target = padAt (touch.second.position);
        if (target.x >= 0 && target != touch.second.pad)
        {
            g.setColour (ShepherdColours::white);
            g.drawRoundedRectangle (padBounds (target.x, target.y), 4.0f, 3.0f);
        }
        const auto source = padBounds (touch.second.pad.x, touch.second.pad.y);
        const auto ghost = source.withCentre (touch.second.position);
        g.beginTransparencyLayer (0.75f);
        paintPad (g, pads[(size_t) touch.second.pad.y][(size_t) touch.second.pad.x], ghost, pulse);
        g.endTransparencyLayer();
        if (touch.second.copy)
        {
            const auto badge = juce::Rectangle<float> (20.0f, 20.0f).withCentre (ghost.getTopRight().translated (-4.0f, 4.0f));
            g.setColour (ShepherdColours::green);
            g.fillEllipse (badge);
            g.setColour (ShepherdColours::white);
            g.setFont (juce::Font (juce::FontOptions (16.0f, juce::Font::bold)));
            g.drawText ("+", badge, juce::Justification::centred);
        }
    }
}

void ClipGrid::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() && onPadRightClicked != nullptr)
    {
        // The clip's menu (handled now: the touch is marked long pressed, so its release does nothing)
        const auto pad = padAt (e.position);
        touches[e.source.getIndex()] = { pad, nowSeconds(), true };
        if (pad.x >= 0)
            onPadRightClicked (pad.x, pad.y);
        return;
    }
    touches[e.source.getIndex()] = { padAt (e.position), nowSeconds(), false, e.position, e.position };
    repaint();
}

void ClipGrid::mouseDrag (const juce::MouseEvent& e)
{
    const auto it = touches.find (e.source.getIndex());
    if (it == touches.end())
        return;
    auto& touch = it->second;
    touch.position = e.position;
    touch.copy = e.mods.isAltDown();
    const bool hasClip = touch.pad.x >= 0 && pads[(size_t) touch.pad.y][(size_t) touch.pad.x].colour != ShepherdColours::black;
    // An empty pad (or where there is no scene) dragged up or down: scrolls the scenes
    if (! hasClip && ! touch.dragging && onScrollDragged != nullptr
        && (touch.scrolling || (! touch.longPressed && std::abs (e.position.y - touch.start.y) > 10.0f)))
    {
        touch.scrolling = true;
        touch.longPressed = true;  // No long press, nor tap
        onScrollDragged (e.position.y - touch.start.y, false);
        repaint();
        return;
    }
    if (touch.pad.x < 0)
        return;
    if (! touch.dragging)
    {
        // A clip (not an empty pad) dragged before its long press
        if (touch.longPressed || ! hasClip || e.position.getDistanceFrom (touch.start) < 10.0f || onPadDragged == nullptr)
            return;
        touch.dragging = true;
        touch.longPressed = true;  // No long press, nor tap
    }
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
    if (touch.scrolling)
    {
        if (onScrollDragged != nullptr)
            onScrollDragged (e.position.y - touch.start.y, true);
        return;
    }
    if (touch.dragging)
    {
        const auto target = padAt (e.position);
        if (target.x >= 0 && target != touch.pad)
            onPadDragged (touch.pad, target, e.mods.isAltDown());
        return;
    }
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
                onPadLongPressed (touch.second.pad.x, touch.second.pad.y, touch.first < 10000);
        }
    }
}

//==============================================================================
// ShepherdUI

ShepherdUI::ShepherdUI (Sequencer& sequencerToUse, TrackAudioEngine* audioEngineToUse)
    : sequencer (sequencerToUse), audioEngine (audioEngineToUse)
{
    juce::LookAndFeel::setDefaultLookAndFeel (&lookAndFeel);
    freesound = std::make_unique<FreesoundClient> (juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                                                       .getChildFile ("Application Support/Shepherd/freesound.json"));
    setWantsKeyboardFocus (true);  // Clicks on the buttons (which don't want it) give it the focus
    juce::Timer::callAfterDelay (500, [safe = juce::Component::SafePointer<ShepherdUI> (this)]
    {
        if (safe != nullptr && safe->isShowing())
            safe->grabKeyboardFocus();
    });
    for (int i = 0; i < 8; ++i)
    {
        knobs[(size_t) i].onIncrement = [this, i] (int increment) { appKnobIncrement (i, increment); };
        knobs[(size_t) i].onTap = [this, i] { appKnobTapped (i); };
        knobs[(size_t) i].onLongPress = [this, i] { showMasterKnobMenu (i); };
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
        trackButton.onTouchLongPress = [this, i] { showTrackMenu (i); };
        trackButton.onRightClick = [this, i] { showTrackMenu (i); };
        addAndMakeVisible (trackButton);

        auto& sceneButton = sceneButtons[(size_t) i];
        sceneButton.setLabel ("Scene " + juce::String (i + 1));
        // The scene shown there (scrolled: firstScene + i)
        sceneButton.onTap = [this, i] { if (firstScene + i < numScenes()) sceneTapped (firstScene + i); };
        sceneButton.onTouchLongPress = [this, i] { if (firstScene + i < numScenes()) showSceneMenu (firstScene + i); };
        sceneButton.onRightClick = [this, i] { if (firstScene + i < numScenes()) showSceneMenu (firstScene + i); };
        sceneButton.onDragged = [this] (float deltaY, bool ended) { sceneDragged (deltaY, ended); };
        addAndMakeVisible (sceneButton);
    }
    addAndMakeVisible (display);
    addSceneButton.onTap = [this] { addScene(); };
    addAndMakeVisible (addSceneButton);
    // The grid's rows are the scenes from firstScene
    grid.onPadTapped = [this] (int track, int row) { padTapped (track, firstScene + row); };
    grid.onPadLongPressed = [this] (int track, int row, bool onScreen)
    {
        if (activeModifier() != Modifier::none)
            return;
        const int scene = firstScene + row;
        if (onScreen)
            showClipMenu (track, scene);
        else if (effectivePushPads() == PushPads::clips && ShepherdModel::getClip (state(), track, scene).isValid())
        {
            const juce::ScopedValueSetter<bool> fromPush (actingFromPush, true);
            selectTrack (track);
            selectedScene = scene;
            openClipEditor (track, scene);
        }
    };
    grid.onPadRightClicked = [this] (int track, int row) { showClipMenu (track, firstScene + row); };
    grid.onPadDragged = [this] (juce::Point<int> from, juce::Point<int> to, bool copy) { moveClip (from.x, firstScene + from.y, to.x, firstScene + to.y, copy); };
    grid.onScrollDragged = [this] (float deltaY, bool ended) { sceneDragged (deltaY, ended); };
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
    // Long press: the mixer, where the Metro column has the metronome's volume; on the Push, Settings view's metronome
    metronomeButton.onTouchLongPress = [this]
    {
        if (! isMixerOpen())
            toggleMixer();
    };
    metronomeButton.onLongPress = [this]
    {
        const juce::ScopedValueSetter<bool> fromPush (actingFromPush, true);
        showPushView (PushView::settings, SetupPage::metronome);
    };
    setupButton.onTap = [this] { toggleSetup(); };
    // Duplicate: held on the screen while tapping a scene, that scene (a hint shows while held); on the Push 2, a tap
    // duplicates the selected scene
    duplicateButton.onPressedChanged = [this] (bool pressed)
    {
        if (! duplicateButton.isPressedByTouch())
            return;
        if (pressed)
            toast.show ("Select a scene to duplicate", true);
        else
            toast.hide (juce::String ("Select a scene to duplicate"));
        update();
    };
    duplicateButton.onTap = [this]
    {
        if (! duplicateButton.isPressedByTouch())
            duplicateScene (selectedScene);
    };
    // Modifier buttons: held while tapping clips (a hint shows while held on the screen); on the Push 2, a quick tap without
    // using them latches them. A tap on Rec: see recordTapped and recordTappedOnScreen.
    for (auto* button : { &recordButton, &quantizeButton })
    {
        button->onPressedChanged = [this, button] (bool pressed)
        {
            const auto hint = button == &recordButton ? "Select a clip to record" : "Select a clip to quantize";
            const bool onScreen = button->isPressedByTouch();
            if (pressed)
            {
                modifierUsedWhileHeld = false;
                modifierPressTime = nowSeconds();
                if (onScreen)
                {
                    latchedModifier = Modifier::none;
                    toast.show (hint, true);
                }
                update();
                return;
            }
            toast.hide (juce::String (hint));
            if (! modifierUsedWhileHeld)
            {
                if (button == &recordButton)
                {
                    // On the screen, only a quick tap records (held without tapping a clip: nothing)
                    if (! onScreen)
                        recordTapped();
                    else if (nowSeconds() - modifierPressTime < LedButton::longPressSeconds)
                        recordTappedOnScreen();
                    else
                        update();
                    return;
                }
                if (! onScreen)
                {
                    latchedModifier = latchedModifier == Modifier::quantize ? Modifier::none : Modifier::quantize;
                }
            }
            update();
        };
    }
    keysButton.onTap = [this] { showKeyboard (keyboardPanel == nullptr); };
    mixerButton.onTap = [this] { toggleMixer(); };
    undoButton.onTap = [this] { undo(); };
    redoButton.onTap = [this] { redo(); };
    saveButton.onTap = [this]
    {
        const auto file = sequencer.getSessionFile();
        if (file == juce::File())
        {
            // A new session: Save as, in the setup panel
            if (! isSetupOpen())
                toggleSetup();
            if (auto* setup = dynamic_cast<SetupPanel*> (sheet.get()))
                setup->saveAs();
            return;
        }
        saveSession (file);
    };
    // Session recording: a tap arms it (or disarms it, which stops a recording); the menu has its folder and multitrack
    sessionRecordButton.onTap = [this]
    {
        if (audioEngine == nullptr)
            return;
        const bool arm = ! audioEngine->getSessionRecorder().isArmed();
        sequencer.performAction (ACTION_ADDRESS_RECORDING_ARM, { arm ? "1" : "0" });
        notify (arm ? "Session recording armed: it records while the session plays" : "Session recording off");
    };
    sessionRecordButton.onLongPress = [this] { showSessionRecordMenu(); };
    sessionRecordButton.onRightClick = [this] { showSessionRecordMenu(); };
    for (auto* button : { &playButton, &recordButton, &metronomeButton, &fixedLengthButton, &setupButton,
                          &quantizeButton, &undoButton, &redoButton, &duplicateButton, &keysButton, &mixerButton,
                          &saveButton, &sessionRecordButton })
        addAndMakeVisible (button);
    sessionTitleView.onTap = [this] { if (! isSetupOpen()) toggleSetup(); };
    addAndMakeVisible (sessionTitleView);

    for (auto* label : std::initializer_list<juce::Label*> { &tempoLabel, &meterLabel, &positionLabel })
    {
        label->setJustificationType (juce::Justification::centred);
        label->setColour (juce::Label::textColourId, ShepherdColours::white);
        label->setInterceptsMouseClicks (false, false);
        addAndMakeVisible (label);
    }
    tempoLabel.setFont (juce::Font (juce::FontOptions (18.0f, juce::Font::bold)));
    tempoLabel.setInterceptsMouseClicks (true, false);
    tempoLabel.onTap = [this] { showTempoPopup(); };
    meterLabel.setFont (juce::Font (juce::FontOptions (16.0f, juce::Font::bold)));
    meterLabel.setColour (juce::Label::textColourId, ShepherdColours::grayLight);
    meterLabel.setInterceptsMouseClicks (true, false);
    meterLabel.onTap = [this] { showTempoPopup(); };
    logoButton.onTap = [this] { showAbout(); };
    addAndMakeVisible (logoButton);
    addChildComponent (toast);
    addAndMakeVisible (loadMeter);
    loadMeter.getCpu = [this] { return audioEngine != nullptr ? audioEngine->getDeviceManager().getCpuUsage() : 0.0; };
    positionLabel.setFont (juce::Font (juce::FontOptions (16.0f)));

    deviceDefinitions = &sequencer.getDeviceDefinitions();
    if (audioEngine != nullptr)
    {
        audioEngine->onMessage = [this] (const juce::String& text) { notify (text); };
        // What the engine's actions need from the device definitions (see TrackControllers)
        audioEngine->getDefaultMasterControllersForTrack = [this] (int track) { return TrackControllers::getDefaults (*audioEngine, deviceDefinitions, track); };
        audioEngine->getMasterKnobsSignatureForTrack = [this] (int track) { return TrackControllers::getSourceSignature (*audioEngine, deviceDefinitions, track); };
        audioEngine->setExternalController = [this] (int track, const juce::String& controller, float value)
        {
            const auto device = deviceDefinitions->getTrackDeviceName (track);
            if (device.isEmpty())
                return false;
            deviceDefinitions->sendValue (device, controller.substring (3).getIntValue(), juce::roundToInt (juce::jlimit (0.0f, 1.0f, value) * 127.0f));
            return true;
        };
        audioEngine->getExternalControllerValue = [this] (int track, const juce::String& controller)
        {
            const auto device = deviceDefinitions->getTrackDeviceName (track);
            if (device.isEmpty() || ! controller.startsWith ("cc:"))
                return -1.0f;
            return (float) deviceDefinitions->getValue (device, controller.substring (3).getIntValue()) / 127.0f;
        };
    }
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
    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
   #if JUCE_MAC
    juce::MenuBarModel::setMacMainMenu (nullptr);
   #endif
    pushFrameTimer.stopTimer();
    pushSimulator.reset();
    pushHardware.reset();
    debugStressTimer.reset();
    if (audioEngine != nullptr)
    {
        audioEngine->onMessage = nullptr;
        audioEngine->getDefaultMasterControllersForTrack = nullptr;
        audioEngine->getMasterKnobsSignatureForTrack = nullptr;
        audioEngine->setExternalController = nullptr;
        audioEngine->getExternalControllerValue = nullptr;
    }
    floatingPanels.clear();
    pluginWindows.clear();
    keyboardPanel.reset();
    sheet.reset();
    closingSheets.clear();
}

void ShepherdUI::paint (juce::Graphics& g)
{
    g.fillAll (ShepherdColours::background);
    // More scenes than the grid shows: where the ones shown are, in the gap between the grid and the scene buttons
    const int count = numScenes();
    if (count > visibleSceneRows())
    {
        const auto gridArea = grid.getBounds().toFloat();
        const float x = gridArea.getRight() + 1.5f;
        const float height = gridArea.getHeight() * (float) visibleSceneRows() / 8.0f;
        g.setColour (ShepherdColours::control);
        g.fillRoundedRectangle (x, gridArea.getY(), 3.0f, height, 1.5f);
        g.setColour (ShepherdColours::dimText);
        g.fillRoundedRectangle (x, gridArea.getY() + height * (float) firstScene / (float) count, 3.0f,
                                juce::jmax (8.0f, height * (float) visibleSceneRows() / (float) count), 1.5f);
    }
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

    // The display on top and the knobs below it (room to drag them up and down, between the display and the tracks)
    const int fullHeight = left.getHeight();
    display.setBounds (b.removeFromTop (juce::jlimit (48, 64, fullHeight / 13)));
    b.removeFromTop (gap);
    auto knobRow = b.removeFromTop (juce::jlimit (56, 84, fullHeight / 10));
    b.removeFromTop (gap);
    const int knobWidth = knobRow.getWidth() / 8;
    for (auto& knob : knobs)
        knob.setBounds (knobRow.removeFromLeft (knobWidth));
    const int heightBelowKnobs = fullHeight - (b.getY() - left.getY());
    auto trackRow = b.removeFromTop (juce::jlimit (34, 46, heightBelowKnobs / 14));
    const auto trackRowBounds = trackRow;
    b.removeFromTop (gap);
    const int trackWidth = trackRow.getWidth() / 8;
    for (auto& button : trackButtons)
        button.setBounds (trackRow.removeFromLeft (trackWidth).reduced (3, 0));
    grid.setBounds (b);

    // Right column: tempo and position next to the display and the knobs, Add scene next to the track buttons, scene
    // buttons next to the grid rows
    auto info = right.removeFromTop (trackRowBounds.getY() - gap - right.getY());
    addSceneButton.setBounds (right.getX(), trackRowBounds.getY(), right.getWidth(), trackRowBounds.getHeight());
    {
        // The app's load, then the session (number and name, on up to two lines) and its Save button below, above the tempo
        info.removeFromTop (10);  // Room for the system's microphone indicator (iPad: at the top right corner)
        loadMeter.setBounds (info.removeFromTop (14));
        info.removeFromTop (2);
        sessionTitleView.setBounds (info.removeFromTop (juce::jlimit (30, 36, info.getHeight() / 5)));
        auto saveRow = info.removeFromTop (juce::jlimit (22, 28, info.getHeight() / 6)).reduced (0, 1);
        sessionRecordButton.setBounds (saveRow.removeFromRight (saveRow.getHeight() + 6));
        saveRow.removeFromRight (4);
        saveButton.setBounds (saveRow);
        info.removeFromTop (2);
    }
    const int infoHeight = info.getHeight();
    tempoLabel.setBounds (info.removeFromTop (infoHeight * 2 / 5));
    meterLabel.setBounds (info.removeFromTop (infoHeight / 4).translated (0, -infoHeight / 20));
    positionLabel.setBounds (info);
    const float rowHeight = (float) b.getHeight() / 8.0f;
    for (int i = 0; i < 8; ++i)
        sceneButtons[(size_t) i].setBounds (juce::Rectangle<int> (right.getX(), b.getY() + (int) (rowHeight * (float) i), right.getWidth(), (int) rowHeight).reduced (0, 3));

    // Left column: the Rita & Aurora logo (About), then 10 buttons (Undo and Redo share one place)
    {
        // The name (as wide as the column) and the hens below
        const int logoHeight = (int) (ShepherdLogo::nameHeight ((float) left.getWidth()) + ShepherdLogo::gap) + juce::jlimit (48, 80, left.getHeight() / 11);
        logoButton.setBounds (left.removeFromTop (logoHeight));
    }
    left.removeFromTop (gap);
    std::array<LedButton*, 10> leftButtons { &setupButton, &mixerButton, &undoButton,
                                             &quantizeButton, &duplicateButton, &keysButton, &metronomeButton,
                                             &fixedLengthButton, &recordButton, &playButton };
    const int buttonHeight = (left.getHeight() - gap * ((int) leftButtons.size() - 1)) / (int) leftButtons.size();
    for (auto* button : leftButtons)
    {
        auto area = left.removeFromTop (buttonHeight);
        left.removeFromTop (gap);
        if (button == &undoButton)
        {
            undoButton.setBounds (area.removeFromLeft ((area.getWidth() - gap / 2) / 2));
            area.removeFromLeft (gap / 2);
            redoButton.setBounds (area);
            continue;
        }
        button->setBounds (area);
    }

    layOutKeyboard();
    if (sheet != nullptr)
        sheet->setBounds (sheetBounds());
    if (freesoundPanel != nullptr)
        freesoundPanel->setBounds (getLocalBounds().reduced (juce::jmin (40, getWidth() / 30), juce::jmin (30, getHeight() / 30)));
    if (aboutPanel != nullptr)
        aboutPanel->setBounds (getLocalBounds().withSizeKeepingCentre (juce::jmin (860, getWidth() - 40), juce::jmin (560, getHeight() - 40)));
    if (definitionEditor != nullptr)
        definitionEditor->setBounds (getLocalBounds().reduced (juce::jmin (40, getWidth() / 30), juce::jmin (30, getHeight() / 30)));
    toast.layOut (knobs.front().getBounds().getUnion (knobs.back().getBounds()));  // Over the knobs, above the clips
}

void ShepherdUI::layOutKeyboard()
{
    // Over the bottom of the grid and the scene buttons (as the sheets, which are never open at the same time), as tall
    // as its layout needs (at most all the grid)
    if (keyboardPanel == nullptr)
        return;
    const int height = keyboardPanel->getPreferredHeight (getHeight(), getHeight() - grid.getY());
    keyboardPanel->setBounds (juce::Rectangle<int>::leftTopRightBottom (grid.getX() - 4, getHeight() - height, getWidth() - 4, getHeight()));
}

juce::Rectangle<int> ShepherdUI::sheetBounds() const
{
    // Over the grid and the scene buttons, below the first rows of clips (expanded: all the grid, as the keyboard's Grid)
    const bool expanded = sheet != nullptr && sheet->isExpanded();
    const int top = expanded ? grid.getY() : grid.getY() + (int) std::round (grid.getHeight() * 3.0f / 8.0f);
    return juce::Rectangle<int>::leftTopRightBottom (grid.getX() - 4, top, getWidth() - 4, getHeight());
}

void ShepherdUI::showSheet (std::unique_ptr<BottomSheet> newSheet)
{
    if (dynamic_cast<SetupPanel*> (newSheet.get()) == nullptr)
        page = Page::session;  // The setup page goes with its panel
    showKeyboard (false);  // One panel at a time (the keyboard is one of them)
    const bool wasOpen = sheet != nullptr;
    if (wasOpen)
    {
        if (getClipEditor() != nullptr)
            pushPageStacks[(size_t) PushView::clip].clear();
        // Replace the open one without animation
        removeChildComponent (sheet.get());
        sheet.reset();
    }
    sheet = std::move (newSheet);
    sheet->notify = [this] (const juce::String& text) { notify (text); };
    sheet->onClose = [this] { closeSheet(); };
    sheet->onLayoutChanged = [this]
    {
        if (sheet != nullptr)
            juce::Desktop::getInstance().getAnimator().animateComponent (sheet.get(), sheetBounds(), 1.0f, 180, false, 0.2, 0.2);
    };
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
    if (getClipEditor() != nullptr)
        pushPageStacks[(size_t) PushView::clip].clear();
    trackPanelTrack = -1;
    if (isSetupOpen())
        page = Page::session;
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
    // The Push shows it (Clip view), from the Push or the screen
    if (pushView != PushView::clip || sessionPeek || mixPeekPage != nullptr)
    {
        releasePushPanelPads();
        endSessionPeek (false);
        mixPeekPage.reset();
        pushView = PushView::clip;
        pushPads = PushPads::clip;
    }
    if (auto* editor = getClipEditor())
    {
        if (editor->getTrack() != track || editor->getScene() != scene)
            pushPages().clear();
        editor->setClip (track, scene);
        update();
        return;
    }
    auto editor = std::make_unique<ClipEditor> (sequencer);
    editor->setClip (track, scene);
    editor->onFreeze = [this] (int t, int s) { toggleFreeze (t, s); };
    editor->isAudioTrack = [this] (int t) { return audioEngine != nullptr && audioEngine->isAudioTrack (t); };
    editor->getInstrumentNoteName = [this] (int t, int note) { return audioEngine != nullptr ? audioEngine->getInstrumentNoteName (t, note) : juce::String(); };
    editor->isAudioLoading = [this] (int t, int s) { return audioEngine != nullptr && audioEngine->isClipAudioLoading (sequencer.getClipAt (t, s)); };
    editor->onLoadAudioFile = [this] (int t, int s, const juce::URL& url) { loadAudioFileIntoClip (t, s, url); };
    editor->showMenuOnPush = [this] (MenuModel& menu, bool useList)
    {
        if (! actingFromPush)
            return false;
        if (useList)
            openPushPage (std::make_unique<PushListPage> (menu));
        else
            openPushPage (std::make_unique<MenuPage> (menu));
        return true;
    };
    editor->onBrowseAudioFile = [this] (int t, int s)
    {
        // From the Push: its browser
        if (! actingFromPush)
            return false;
        openPushPage (std::make_unique<BrowsePage> (*this, t, s));
        return true;
    };
    editor->onImportFromFreesound = [this] (int t, int s)
    {
        if (actingFromPush && freesound != nullptr)
        {
            // On the Push: its page, and the query to type
            auto freesoundPage = std::make_unique<FreesoundPage> (*this, t, s);
            auto* pagePointer = freesoundPage.get();
            openPushPage (std::move (freesoundPage));
            pagePointer->askQuery();
            return;
        }
        showFreesoundPanel (t, s);
    };
    editor->getDownload = [this] (int t, int s) -> std::optional<std::pair<juce::String, float>>
    {
        if (auto it = freesoundDownloads.find ({ t, s }); it != freesoundDownloads.end())
            return it->second;
        return std::nullopt;
    };
    editor->getInputLevel = [this] (int t) { return audioEngine != nullptr ? audioEngine->getAndResetInputLevel (t) : 0.0f; };
    editor->getRecordedPeaks = [this] (int t, int s)
    {
        return audioEngine != nullptr ? audioEngine->getRecordedPeaks (sequencer.getClipAt (t, s)) : std::vector<std::pair<juce::Range<double>, float>> {};
    };
    trackPanelTrack = -1;
    showSheet (std::move (editor));
    // Its scene among those above the editor
    if (scene < firstScene || scene >= firstScene + visibleSceneRows())
        scrollScenesTo (scene, false);
}

void ShepherdUI::loadAudioFileIntoClip (int t, int s, const juce::URL& url)
{
    if (audioEngine == nullptr)
        return;
    // Copied into the audio folder (read through the URL: on iOS it holds the access to the file)
    auto folder = audioEngine->getAudioFolder();
    folder.createDirectory();
    auto name = url.isLocalFile() ? url.getLocalFile().getFileName() : juce::URL::removeEscapeChars (url.getFileName());
    if (name.isEmpty())
        name = "audio.wav";
    const auto copy = folder.getNonexistentChildFile (juce::File::createLegalFileName (name).upToLastOccurrenceOf (".", false, false),
                                                      "." + name.fromLastOccurrenceOf (".", false, false), false);
    bool copied = false;
    if (auto in = url.createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)))
        if (auto out = std::unique_ptr<juce::FileOutputStream> (copy.createOutputStream()))
            copied = out->writeFromInputStream (*in, -1) > 0 && out->getStatus().wasOk();
    if (! copied)
    {
        copy.deleteFile();
        notify ("Could not read " + name);
        return;
    }
    if (clipAction (ACTION_ADDRESS_CLIP_LOAD_AUDIO_FILE, t, s, { copy.getFullPathName() }).isError())
        copy.deleteFile();
    else
        notify ("Loaded " + name + " in clip " + juce::String (t + 1) + "-" + juce::String (s + 1));
}

void ShepherdUI::showFreesoundPanel (int track, int scene)
{
    if (audioEngine == nullptr || freesound == nullptr)
        return;
    freesoundPanel = std::make_unique<FreesoundPanel> (*freesound, audioEngine);
    freesoundPanel->notify = [this] (const juce::String& message) { notify (message); };
    freesoundPanel->onClose = [this]
    {
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<ShepherdUI> (this)]
        {
            if (safe != nullptr)
                safe->freesoundPanel.reset();
        });
    };
    freesoundPanel->onSoundSelected = [this, track, scene] (const FreesoundSound& sound)
    {
        // The panel closes; the clip shows the download's progress
        if (freesoundPanel != nullptr && freesoundPanel->onClose)
            freesoundPanel->onClose();
        downloadFreesoundSound (track, scene, sound);
    };
    addAndMakeVisible (*freesoundPanel);
    resized();
    freesoundPanel->grabKeyboardFocus();
}

void ShepherdUI::showAbout()
{
    aboutPanel = std::make_unique<AboutPanel> (AboutPanel::RemoteControl {
        [this] { return sequencer.getWebSocketsPort(); },
        [this] { return sequencer.getWebSocketsAllowOtherDevices(); },
        [this] (bool shouldAllow) { sequencer.setWebSocketsAllowOtherDevices (shouldAllow); } });
    aboutPanel->onClose = [this]
    {
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<ShepherdUI> (this)]
        {
            if (safe != nullptr)
                safe->aboutPanel.reset();
        });
    };
    addAndMakeVisible (*aboutPanel);
    resized();
}

void ShepherdUI::showDefinitionEditor (const juce::String& deviceName)
{
    if (deviceDefinitions == nullptr)
        return;
    definitionEditor = std::make_unique<DefinitionEditor> (deviceName, deviceDefinitions->forDevice (deviceName));
    definitionEditor->notify = [this] (const juce::String& message) { notify (message); };
    definitionEditor->onClose = [this]
    {
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<ShepherdUI> (this)]
        {
            if (safe != nullptr)
                safe->definitionEditor.reset();
        });
    };
    definitionEditor->onSave = [this, deviceName] (const juce::String& originalName, const juce::String& name, const std::vector<DeviceDefinition::Control>& controls)
    {
        // Saved, and chosen for the device
        juce::Array<juce::var> list;
        for (const auto& control : controls)
        {
            auto* object = new juce::DynamicObject();
            object->setProperty ("name", control.name);
            object->setProperty ("section", control.section);
            object->setProperty ("cc", control.cc);
            list.add (juce::var (object));
        }
        auto* json = new juce::DynamicObject();
        json->setProperty ("controls", list);
        json->setProperty ("originalName", originalName);
        const auto result = sequencer.performAction (ACTION_ADDRESS_DEVICE_SAVE_DEFINITION, { name, juce::JSON::toString (juce::var (json), true) });
        if (! result.isOk())
        {
            notify ("Could not save the definition in " + deviceDefinitions->getFolder().getFullPathName());
            return false;
        }
        const auto saved = result.result["definition"].toString();
        action (ACTION_ADDRESS_DEVICE_SET_DEFINITION_CHOICE, { deviceName, saved });
        notify ("Saved device definition " + saved + " (" + juce::String ((int) controls.size()) + " controls) for " + deviceName);
        if (auto* setup = dynamic_cast<SetupPanel*> (sheet.get()))
            setup->refreshDevices();
        update();
        return true;
    };
    addAndMakeVisible (*definitionEditor);
    resized();
}

void ShepherdUI::downloadFreesoundSound (int track, int scene, const FreesoundSound& sound)
{
    if (audioEngine == nullptr || freesound == nullptr || freesoundDownloads.count ({ track, scene }) > 0)
        return;
    freesoundDownloads[{ track, scene }] = { sound.name, 0.0f };
    notify ("Downloading \"" + sound.name + "\"" + (freesound->willDownloadFullQuality() ? " (original file)" : " (HQ MP3 preview)"));
    auto updateEditor = [this, track, scene]
    {
        if (auto* editor = getClipEditor(); editor != nullptr && editor->getTrack() == track)
            editor->update();
        grid.repaint();
    };
    updateEditor();
    freesound->download (sound, audioEngine->getAudioFolder(),
        [this, safe = juce::Component::SafePointer<ShepherdUI> (this), track, scene, sound, updateEditor] (juce::File file, juce::String error)
        {
            if (safe == nullptr)
                return;
            freesoundDownloads.erase ({ track, scene });
            if (! file.existsAsFile())
                notify ("Could not download \"" + sound.name + "\": " + (error.isNotEmpty() ? error : juce::String ("unknown error")));
            else
            {
                // The clip plays it (the file is in the audio folder already); its author and license are kept in the clip
                auto* attribution = new juce::DynamicObject();
                attribution->setProperty ("freesoundId", sound.id);
                if (sound.bpm > 0.0)
                    attribution->setProperty ("bpm", sound.bpm);  // The tempo of the audio
                attribution->setProperty ("attribution", "\"" + sound.name + "\" by " + sound.username + " (freesound.org/s/" + juce::String (sound.id) + "), " + sound.licenseName());
                if (clipAction (ACTION_ADDRESS_CLIP_LOAD_AUDIO_FILE, track, scene, { file.getFullPathName(), juce::JSON::toString (juce::var (attribution), true) }).isError())
                {
                    updateEditor();
                    return;
                }
                notify ("Clip " + juce::String (track + 1) + "-" + juce::String (scene + 1) + ": \"" + sound.name + "\" by " + sound.username + " (" + sound.licenseName() + ")");
            }
            updateEditor();
        },
        [this, safe = juce::Component::SafePointer<ShepherdUI> (this), track, scene, updateEditor] (float progress)
        {
            if (safe == nullptr)
                return;
            if (auto it = freesoundDownloads.find ({ track, scene }); it != freesoundDownloads.end())
                it->second.second = progress;
            updateEditor();
        });
}

void ShepherdUI::timerCallback()
{
    grid.checkLongPresses();
    checkPushPadLongPresses();
    if (sheet != nullptr)
        sheet->update();
    if (auto* pushPage = currentPushPage())
        pushPage->update();
    update();
}

std::array<PushDisplay::KnobInfo, 8> ShepherdUI::getKnobs() const
{
    if (auto* pushPage = currentPushPage())
        return pushPage->getKnobs();
    if (auto* editor = pushSheet())
        return editor->getKnobs();
    if (instrumentControlsActive())
    {
        auto knobs = getInstrumentKnobs();
        for (auto& knob : knobs)
            knob.round = true;  // An instrument's parameters: round knobs on the Push
        return knobs;
    }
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

    if (audioEngine != nullptr)
        TrackControllers::syncMasterKnobs (*audioEngine, deviceDefinitions, selectedTrack);  // A new instrument: its first 8
    const auto knobInfo = getKnobs();  // The Push 2's
    const auto appKnobInfo = getAppKnobs();
    display.update (appKnobInfo);
    for (size_t i = 0; i < knobs.size(); ++i)
        knobs[i].setDisplay (appKnobInfo[i].position, appKnobInfo[i].colour, appKnobInfo[i].title.isNotEmpty());

    // Clip grid (the colours of the Push2 pads in ClipTriggeringMode, and the notes of each clip)
    const auto* editor = getClipEditor();
    bool anyRecording = false;
    struct TrackRecording { TrackButton::Recording first; float second; float start = 0.0f; };  // State, progress, its start
    std::array<TrackRecording, 8> trackRecording;
    trackRecording.fill ({ TrackButton::Recording::none, -1.0f });
    // The scenes shown (from firstScene), and the follow of a scene that plays another after it: it is selected
    if (sequencer.getSceneAdvanceCount() != sceneAdvanceCount)
    {
        sceneAdvanceCount = sequencer.getSceneAdvanceCount();
        selectedScene = sequencer.getLastAdvancedScene();
        showScene (selectedScene, false);
    }
    const int sceneCount = numScenes();
    selectedScene = juce::jlimit (0, juce::jmax (0, sceneCount - 1), selectedScene);
    // The selected track stays within the tracks (a session with fewer tracks was loaded)
    selectedTrack = juce::jlimit (0, juce::jmax (0, (int) ShepherdModel::getTracks (state()).size() - 1), selectedTrack);
    scrollScenesTo (firstScene, false);  // Within the scenes (some were removed, or the sheet closed)
    if (indicatorShown != std::make_pair (sceneCount, visibleSceneRows()))
    {
        indicatorShown = { sceneCount, visibleSceneRows() };
        repaint();
    }
    if (editor != nullptr && editor->getScene() >= sceneCount)
    {
        // Its clip was removed (e.g. undo, or an API client)
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<ShepherdUI> (this)] { if (safe != nullptr) safe->closeSheet(); });
        editor = nullptr;
    }
    std::array<std::array<ClipGrid::Pad, 8>, 8> pads {};
    for (int row = 0; row < 8; ++row)
        if (firstScene + row >= sceneCount)
            for (auto& pad : pads[(size_t) row])
                pad.exists = false;
    for (int t = 0; t < juce::jmin (8, (int) tracks.size()); ++t)
    {
        const auto clips = ShepherdModel::getClips (tracks[(size_t) t]);
        const auto trackColour = ShepherdColours::trackColour (t);
        for (int s = 0; s < (int) clips.size(); ++s)
        {
            const auto clip = ClipInfo::fromState (clips[(size_t) s]);
            // The pad (of a scene shown); the track's recording state, of any scene
            ClipGrid::Pad hiddenPad;
            const int row = s - firstScene;
            auto& pad = juce::isPositiveAndBelow (row, 8) ? pads[(size_t) row][(size_t) t] : hiddenPad;
            pad.colour = clip.isEmpty() ? ShepherdColours::black : trackColour.interpolatedWith (ShepherdColours::black, 0.67f);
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
            pad.frozen = clip.frozen;
            pad.frozenRatio = ClipInfo::ratioLabel (clip.frozenTempoRatio (clips[(size_t) s]));
            pad.freezing = clip.freezing;
            pad.length = clip.playLength;  // Polymeter: the polymeter length
            pad.playhead = clip.playhead;
            pad.editing = editor != nullptr && editor->getTrack() == t && editor->getScene() == s;
            const bool audioTrack = audioEngine != nullptr && audioEngine->isAudioTrack (t);
            if (! clip.isEmpty() && ! audioTrack && &pad != &hiddenPad)
                pad.notes = ClipInfo::getNotes (clips[(size_t) s]);
            // Audio clips: their waveform, from their start to their end
            if (auto* clipObject = clip.isEmpty() || ! audioTrack || &pad == &hiddenPad ? nullptr : sequencer.getClipAt (t, s))
            {
                if (auto playback = clipObject->audioPlayback)
                {
                    constexpr int columns = 48;
                    const double secondsPerBeat = 60.0 / juce::jmax (1.0, clipObject->getClipBpm());
                    pad.waveform.resize (columns);
                    for (int i = 0; i < columns; ++i)
                        pad.waveform[(size_t) i] = playback->peakBetween (clip.length * i / columns * secondsPerBeat, clip.length * (i + 1) / columns * secondsPerBeat);
                }
            }
            // Audio clips recording: what they record, as it records (over the clip's length, or up to the next bar)
            if (clip.recording && audioTrack)
            {
                const auto recorded = audioEngine->getRecordedPeaks (sequencer.getClipAt (t, s));
                if (! recorded.empty())
                {
                    double end = 0.0;
                    for (const auto& [beats, peak] : recorded)
                        end = juce::jmax (end, beats.getEnd());
                    const double shown = clip.length > 0.0 ? clip.length : juce::jmax ((double) meter, std::ceil (end / meter) * meter);
                    constexpr int columns = 48;
                    pad.recordingWaveform.assign (columns, 0.0f);
                    for (const auto& [beats, peak] : recorded)
                    {
                        const double start = clip.length > 0.0 ? std::fmod (beats.getStart(), clip.length) : beats.getStart();
                        const int a = juce::jlimit (0, columns - 1, (int) (start / shown * columns));
                        const int b = juce::jlimit (a, columns - 1, (int) ((start + beats.getLength()) / shown * columns));
                        for (int i = a; i <= b; ++i)
                            pad.recordingWaveform[(size_t) i] = juce::jmax (pad.recordingWaveform[(size_t) i], juce::jmin (1.0f, peak));
                    }
                }
            }
            anyRecording = anyRecording || clip.isRecordingOrCued();
            // The track button: recording (with its progress if the clip has a length) or cued to record
            auto& recordingState = trackRecording[(size_t) t];
            if (clip.recording)
                recordingState = { TrackButton::Recording::recording, clip.playLength > 0.0 ? (float) (std::fmod (clip.playhead, clip.playLength) / clip.playLength) : -1.0f };
            else if (clip.cuedToRecord && recordingState.first == TrackButton::Recording::none)
                recordingState = { TrackButton::Recording::cued, -1.0f };
            else if (clip.freezing && recordingState.first == TrackButton::Recording::none)
            {
                float start = 0.0f;
                const float progress = audioEngine != nullptr ? audioEngine->getFreezeProgress (t, &start) : -1.0f;
                recordingState = { TrackButton::Recording::freezing, progress, start };
            }
        }
    }
    updatePushPads (pads);
    grid.setPads (std::move (pads), pulsePhase);
    if (push.isConnected() || snapshotting)
        pushDisplay.setSessionWaveforms (getSessionWaveforms());

    // Buttons
    for (int t = 0; t < 8; ++t)
    {
        juce::String output;
        bool monitoring = false;
        if (t < (int) tracks.size())
        {
            output = tracks[(size_t) t].getProperty (ShepherdIDs::outputHardwareDeviceName).toString();
            // A hosted instrument: its name instead of the device's
            const auto source = tracks[(size_t) t].getChildWithName (TrackAudioIDs::TRACK_AUDIO).getProperty (TrackAudioIDs::source, "device").toString();
            if (source == "none")
                output = {};
            else if (source == "audio")
                output = "Audio";
            else if (source == "plugin")
            {
                auto slot = audioEngine != nullptr ? audioEngine->getInstrumentSlot (t) : nullptr;
                output = slot != nullptr && slot->description.name.isNotEmpty() ? slot->description.name : juce::String ("Plugin");
            }
            monitoring = tracks[(size_t) t].getProperty (ShepherdIDs::inputMonitoring, false);
        }
        auto name = t < (int) tracks.size() ? tracks[(size_t) t].getProperty (ShepherdIDs::name).toString() : juce::String();
        if (name.isEmpty())
            name = "Track " + juce::String (t + 1);
        trackButtons[(size_t) t].setTrack (name, output, ShepherdColours::trackColour (t), t == selectedTrack, monitoring);
        trackButtons[(size_t) t].setRecording (trackRecording[(size_t) t].first, trackRecording[(size_t) t].second, trackRecording[(size_t) t].start);
    }
    // Scene buttons: the scenes shown, their length (and how much of it played, if the next one plays after it)
    double followStart = 0.0;
    const int followedScene = sequencer.getFollowedScene (followStart);
    for (int row = 0; row < 8; ++row)
    {
        const int scene = firstScene + row;
        auto& button = sceneButtons[(size_t) row];
        button.setVisible (scene < sceneCount);
        if (scene >= sceneCount)
            continue;
        button.setLed (scene == selectedScene ? ShepherdColours::green : ShepherdColours::control);
        button.setLabel (sceneName (scene));
        const double length = sequencer.getSceneLength (scene);
        button.setBadge (length > 0.0 ? ClipInfo::barsAndBeatsLabel (length, meter) : juce::String());
        button.setProgress (scene == followedScene && length > 0.0 && playing && position >= followStart
                                ? (float) juce::jlimit (0.0, 1.0, (position - followStart) / length) : -1.0f);
    }
    addSceneButton.setEnabledLook (sceneCount < MAX_NUM_SCENES && ! tracks.empty());
    // Play (Stop while playing) and Rec: their colour in the icon, or in the whole button when active
    playButton.setLed (playing ? ShepherdColours::green : ShepherdColours::control);
    playButton.setLabel (playing ? "Stop" : "Play");
    playButton.setIcon (playing ? LedButton::Icon::stop : LedButton::Icon::play);
    playButton.setLabelColour (playing ? ShepherdColours::white : ShepherdColours::green);
    const bool recordLatched = latchedModifier == Modifier::record && ! recordButton.isPressed();
    const bool recordActive = anyRecording || recordButton.isPressed() || recordLatched;
    recordButton.setLed (recordActive ? ShepherdColours::red : ShepherdColours::control, recordLatched);
    recordButton.setLabelColour (recordActive ? ShepherdColours::white : ShepherdColours::red);
    keysButton.setLed (keyboardPanel != nullptr ? ShepherdColours::grayLight.darker (0.4f) : ShepherdColours::control);
    if (keyboardPanel != nullptr)
        keyboardPanel->setPlayingNotes (ShepherdColours::trackColour (selectedTrack), [this] (int note) { return sequencer.isMonitoredNoteOn (note); });
    mixerButton.setLed (isMixerOpen() ? ShepherdColours::grayLight.darker (0.4f) : ShepherdColours::control);
    metronomeButton.setLed ((bool) sess.getProperty (ShepherdIDs::metronomeOn, true) ? ShepherdColours::grayLight.darker (0.4f) : ShepherdColours::control);
    const int fixedLength = sess.getProperty (ShepherdIDs::fixedLengthRecordingBars, 0);
    fixedLengthButton.setLabel (fixedLength > 0 ? "Fix len\n" + juce::String (fixedLength) + (fixedLength == 1 ? " bar" : " bars") : "Fix len");
    fixedLengthButton.setLed (fixedLength > 0 ? ShepherdColours::grayLight.darker (0.4f) : ShepherdColours::control);
    setupButton.setLed (page == Page::setup ? ShepherdColours::grayLight.darker (0.4f) : ShepherdColours::control);
    const auto modifier = activeModifier();
    undoButton.setEnabledLook (sequencer.canUndo());
    redoButton.setEnabledLook (sequencer.canRedo());
    {
        const auto title = sessionTitle();
        sessionTitleView.setTitle (title.upToFirstOccurrenceOf ("\n", false, false), title.fromFirstOccurrenceOf ("\n", false, false));
    }
    saveButton.setEnabledLook (sequencer.isSessionModified());
    if (audioEngine != nullptr)
    {
        const auto status = audioEngine->getSessionRecorder().getStatus();
        sessionRecordButton.setLed (status == SessionRecorder::Status::off ? ShepherdColours::control : ShepherdColours::red,
                                    status == SessionRecorder::Status::armed);
        sessionRecordButton.setLabelColour (status == SessionRecorder::Status::off ? ShepherdColours::red : ShepherdColours::white);
    }
    sessionRecordButton.setVisible (audioEngine != nullptr);
    quantizeButton.setLed (modifier == Modifier::quantize ? ShepherdColours::grayLight.darker (0.4f) : ShepherdColours::control,
                           modifier == Modifier::quantize && ! quantizeButton.isPressed());

    // Tempo and position (bar.beat), or the count in
    tempoLabel.setText (juce::String ((double) sess.getProperty (ShepherdIDs::bpm, 120.0), 1) + " BPM", juce::dontSendNotification);
    meterLabel.setText (juce::String ((int) sess.getProperty (ShepherdIDs::meter, 4)) + "/4", juce::dontSendNotification);
    const bool doingCountIn = sess.getProperty (ShepherdIDs::doingCountIn, false);
    if (doingCountIn)
    {
        // The beats left before recording starts, as a notification (as the Push2Controller does); the count in is a bar
        const int beatsLeft = juce::jmax (1, (int) std::ceil (meter - (double) sess.getProperty (ShepherdIDs::countInPlayheadPositionInBeats, 0.0)));
        if (beatsLeft != countInBeatsShown)
        {
            countInBeatsShown = beatsLeft;
            notify ("Will start recording in: " + juce::String (beatsLeft));
        }
    }
    else if (countInBeatsShown > 0)
    {
        countInBeatsShown = 0;
        toast.hide();
        pushDisplay.clearNotification();
    }
    if (doingCountIn)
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
    // A real Push (Setup > Push), if enabled: its ports are found again when the MIDI devices change
    pushEnabled = sequencer.getIntPropertyFromSettingsFile ("pushEnabled") == 1 || ShepherdHelpers::headless();  // (Headless: the only UI)
    // The display: 60 frames per second (a real Push's; the simulator takes 20), rendered here and converted and sent
    // by the transports (only the frames that changed, see Push2Hardware)
    pushFrameTimer.startTimerHz (60);
    pushPortsConnection = juce::MidiDeviceListConnection::make ([this] { if (pushEnabled) updatePushHardware(); });
    if (pushEnabled)
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<ShepherdUI> (this)] { if (safe != nullptr) safe->updatePushHardware(); });

    push.onPadPressed = [this] (int track, int scene, int velocity)
    {
        const juce::ScopedValueSetter<bool> fromPush (actingFromPush, true);
        const int pad = track + 8 * scene;
        if (sessionPeek)
            sessionPeekUsed = true;  // (a pad while Session is held)
        if (mixPeekPage != nullptr)
            mixPeekUsed = true;
        if (auto* pushPage = currentPushPage(); pushPage != nullptr && pushPage->usesPads() && pushPage->wantsPadPressesAndReleases())
        {
            // The page's pads, pressed and released
            pagePadsDown.insert (pad);
            pushPage->padDown (track, scene, velocity);
            update();
            return;
        }
        if (auto* pushPage = currentPushPage(); pushPage != nullptr && pushPage->usesPads())
        {
            // The page's pads: a tap when released, or a long press (checkPushPadLongPresses)
            pagePadPresses[pad] = { nowSeconds(), velocity, false };
            return;
        }
        if (auto* editor = getClipEditor(); editor != nullptr && getPadsSheet() == editor && push.isButtonPressed (Push2::shift))
        {
            // Shift + pad: the note added to the selection (or taken out)
            editor->togglePadSelection (track, scene);
            update();
            return;
        }
        if (getPadsSheet() != nullptr)
        {
            // The sheet's pads: a tap when released, or a long press (checkPushPadLongPresses)
            sheetPadPresses[pad] = { nowSeconds(), velocity, false };
            return;
        }
        if (! pushPlaysNotes())
        {
            if (pushPadCombo (track, firstScene + scene))
                return;  // Its release does nothing (the grid didn't get it)
            grid.padDown (track, scene, 10000 + pad);
            return;
        }
        // A note, played as the on-screen keyboard's (the selected track plays it, clips recording record it)
        const int note = pushPadNote (track, scene);
        if (! juce::isPositiveAndBelow (note, 128))
            return;
        pushPadNotesPlaying[pad] = note;
        sequencer.addOnScreenKeyboardMessage (juce::MidiMessage::noteOn (1, note, (juce::uint8) juce::jlimit (1, 127, applyPadCurve (velocity, pushVelocityCurve))));
        update();
    };
    push.onPadReleased = [this] (int track, int scene)
    {
        const juce::ScopedValueSetter<bool> fromPush (actingFromPush, true);
        const int pad = track + 8 * scene;
        if (pagePadsDown.erase (pad) > 0)
        {
            if (auto* pushPage = currentPushPage(); pushPage != nullptr && pushPage->wantsPadPressesAndReleases())
                pushPage->padUp (track, scene);
            update();
            return;
        }
        if (const auto it = pagePadPresses.find (pad); it != pagePadPresses.end())
        {
            const auto press = it->second;
            pagePadPresses.erase (it);
            if (! press.longPressed)
                if (auto* pushPage = currentPushPage(); pushPage != nullptr && pushPage->usesPads())
                    pushPage->padPressed (track, scene, press.velocity, false);
            update();
            return;
        }
        if (const auto it = pushPadNotesPlaying.find (pad); it != pushPadNotesPlaying.end())
        {
            // Released after the mode changed too: its note off
            sequencer.addOnScreenKeyboardMessage (juce::MidiMessage::noteOff (1, it->second));
            pushPadNotesPlaying.erase (it);
            update();
            return;
        }
        if (const auto it = sheetPadPresses.find (pad); it != sheetPadPresses.end())
        {
            const auto press = it->second;
            sheetPadPresses.erase (it);
            if (! press.longPressed)
                if (auto* padsSheet = getPadsSheet())
                    padsSheet->padPressed (track, scene, press.velocity, false);
            update();
            return;
        }
        grid.padUp (10000 + pad);
    };
    // The page shown draws over the knobs, or else the open sheet (e.g. an audio clip's waveform)
    pushDisplay.drawExtra = [this] (juce::Graphics& g)
    {
        if (auto* pushPage = currentPushPage())
            pushPage->draw (g);
        else if (auto* shown = pushSheet())
            shown->drawPushDisplay (g);
    };
    pushDisplay.isExtraAnimating = [this]
    {
        if (auto* pushPage = currentPushPage())
            return pushPage->isAnimating();
        return pushSheet() != nullptr && pushSheet()->isPushDisplayAnimating();
    };
    // The pads' expression (pressure; a Push 3's glide and slide), as the on-screen keyboard's: the selected track
    // plays it (MpeConverter: as MPE to MPE devices and plugins, otherwise only the pressure, as polyphonic aftertouch)
    {
        const int expression = sequencer.getIntPropertyFromSettingsFile ("pushPadExpression");  // Saved + 1 (none: MPE)
        pushPadExpression = expression >= 1 ? (PadExpression) juce::jlimit (0, 2, expression - 1) : PadExpression::mpe;
        pushVelocityCurve = juce::jlimit (0, 2, sequencer.getIntPropertyFromSettingsFile ("pushVelocityCurve"));
        pushPressureCurve = juce::jlimit (0, 2, sequencer.getIntPropertyFromSettingsFile ("pushPressureCurve"));
    }
    push.onPadExpression = [this] (int track, int scene, Push2Device::Expression kind, int value)
    {
        const auto it = pushPadNotesPlaying.find (track + 8 * scene);
        if (it == pushPadNotesPlaying.end() || pushPadExpression == PadExpression::off)
            return;
        const int note = it->second;
        switch (kind)
        {
            case Push2Device::Expression::pressure:
                sequencer.addOnScreenKeyboardMessage (juce::MidiMessage::aftertouchChange (1, note, applyPadCurve (value, pushPressureCurve)));
                break;
            case Push2Device::Expression::glide:
                if (pushPadExpression == PadExpression::mpe)
                    sequencer.addOnScreenKeyboardMessage (NoteExpression::make (NoteExpression::pitchBend, note, value));
                break;
            case Push2Device::Expression::slide:
                if (pushPadExpression == PadExpression::mpe)
                    sequencer.addOnScreenKeyboardMessage (NoteExpression::make (NoteExpression::timbre, note, value << 7));
                break;
        }
    };
    push.onButtonPressed = [this] (int cc) { pushButtonPressed (cc); };
    push.onButtonReleased = [this] (int cc) { pushButtonReleased (cc); };
    push.onEncoderRotated = [this] (int encoder, int increment) { pushEncoderRotated (encoder, increment); };
    push.onEncoderTouched = [this] (int encoder, bool touched)
    {
        const juce::ScopedValueSetter<bool> fromPush (actingFromPush, true);
        if (auto* pushPage = currentPushPage(); pushPage != nullptr && encoder < 8)
        {
            pushPage->knobTouched (encoder, touched);
            update();
            return;
        }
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
        case Push2::quantize:     return &quantizeButton;
        case Push2::undo:         return push.isButtonPressed (Push2::shift) || redoButton.isPressed() ? &redoButton : &undoButton;
        case Push2::duplicate:    return &duplicateButton;
        case Push2::mix:          return &mixerButton;
        default: break;
    }
    if (cc >= Push2::scene1_4 && cc <= Push2::scene1_32t)
        return &sceneButtons[(size_t) (Push2::scene1_32t - cc)];
    return nullptr;
}

void ShepherdUI::pushButtonPressed (int cc)
{
    if (cc == Push2::select)
        return;
    const juce::ScopedValueSetter<bool> fromPush (actingFromPush, true);
    const bool shift = push.isButtonPressed (Push2::shift);
    if (mixPeekPage != nullptr && cc != Push2::mix)
        mixPeekUsed = true;  // (a button while Mix is held)
    if (auto* pushPage = currentPushPage())
    {
        // The page handles its own rows and controls before the view shortcuts.
        const bool handled = (cc >= Push2::upperRow1 && cc < Push2::upperRow1 + 8) ? (pushPage->upperRowPressed (cc - Push2::upperRow1), true)
                           : (cc >= Push2::lowerRow1 && cc < Push2::lowerRow1 + 8 && pushPage->usesLowerRow()) ? (pushPage->lowerRowPressed (cc - Push2::lowerRow1), true)
                           : pushPage->buttonPressed (cc, shift);
        if (handled)
        {
            update();
            return;
        }
        if (cc == Push2::jogLeft && isNestedPushPage (pushPage))
        {
            pushPage->upperRowPressed (0);
            update();
            return;
        }
        if (cc == Push2::jogLeft || (cc == Push2::left && pushPage->backWithLeft()))
        {
            // Left (a Push 3's jog wheel moved left): Back, in the page or out of a panel
            if (! pushPage->goBack() && isNestedPushPage (pushPage))
                closePushPage (pushPage);
            update();
            return;
        }
    }
    if (cc == Push2::shift)
    {
        update();
        return;
    }
    if (cc == Push2::automate && shift && pushSheet() != nullptr)
    {
        if (auto* editor = getClipEditor())
            editor->showPushAutomationMenu();
        update();
        return;
    }
    if ((cc == Push2::left || cc == Push2::jogLeft) && pushView == PushView::clip && currentPushPage() == nullptr && getClipEditor() != nullptr && getClipEditor()->goBack())
    {
        update();  // The generator: back to the clip
        return;
    }
    if ((cc == Push2::session || cc == Push2::sessionDisplay) && ! sessionPeek)
    {
        releasePushPanelPads();
        sessionPeek = true;
        sessionPeekUsed = false;
        sessionPeekStart = nowSeconds();
        update();
        return;
    }
    if (sessionPeek)
        sessionPeekUsed = true;
    if (cc == Push2::layout && showsClipsOnPushDisplay())
    {
        pushSessionGrid = ! pushSessionGrid;
        update();
        return;
    }
    if (pushButtonCombo (cc, shift))
    {
        update();
        return;
    }
    if (cc >= Push2::sceneButton (7) && cc <= Push2::sceneButton (0) && pushPlaysNotes())
    {
        noteRepeatRow = Push2::sceneButton (0) - cc;
        sequencer.setNoteRepeat (noteRepeatSteps[(size_t) noteRepeatRow]);
        update();
        return;
    }
    if (cc >= Push2::upperRow1 && cc < Push2::upperRow1 + 8)
    {
        pushUpperRowPressed (cc - Push2::upperRow1, true);
        update();
        return;
    }
    switch (cc)
    {
        case Push2::note:
            setPushPadMode (pushPads != PushPads::notes ? pushPadMode
                          : pushPadMode == PushPadMode::melodic ? PushPadMode::rhythmic
                          : pushPadMode == PushPadMode::rhythmic ? PushPadMode::slices : PushPadMode::melodic);
            update();
            return;
        case Push2::jogPress:
            // A Push 3's jog wheel pressed: the sheet's (the clip editor: a note selected or not), or plays the selected scene
            if (pushSheet() != nullptr && pushSheet()->jogPressed())
                update();
            else if (numScenes() > 0)
                sceneTapped (selectedScene);
            return;
        case Push2::clip:
            if (pushView == PushView::clip && getClipEditor() != nullptr)
                pushPads = PushPads::clip;
            else
                showPushView (PushView::clip);
            update();
            return;
        case Push2::deleteButton:
        case Push2::doubleLoop:
            // Delete and Double: the clip (or the selected notes) in Clip view; in Session view (the pads are the
            // clips), held with a clip's pad
            if (pushView == PushView::clip && sheetButtonForPushButton (cc) != nullptr)
                break;
            if ((! sessionPeek && (pushView != PushView::session || mixPeekPage != nullptr)) || effectivePushPads() != PushPads::clips)
            {
                update();
                return;
            }
            notify (cc == Push2::deleteButton ? "Select a clip to delete" : "Select a clip to double");
            update();
            return;
        case Push2::octaveUp:
        case Push2::octaveDown:
        {
            const int direction = cc == Push2::octaveUp ? 1 : -1;
            if (pushPadMode == PushPadMode::melodic)
            {
                // Octaves (Shift: semitones)
                melodicRootNote = juce::jlimit (0, 127 - 39, melodicRootNote + direction * (shift ? 1 : 12));
                notify ((shift ? "Root note: " : juce::String (direction > 0 ? "Octave up: " : "Octave down: "))
                        + MidiNoteNames::name (pushPadNote (0, 7)) + " to " + MidiNoteNames::name (pushPadNote (7, 0)));
            }
            else if (pushPadMode == PushPadMode::slices)
            {
                sliceStartNote = juce::jlimit (0, 128 - 64, sliceStartNote + direction * 16);
                notify ("MIDI notes range: " + juce::String (pushPadNote (0, 7)) + " to " + juce::String (pushPadNote (7, 0)));
            }
            update();
            return;
        }
        case Push2::up:
        case Push2::down:
        case Push2::jogLeft:
        case Push2::left:
        case Push2::right:
            if (auto* padsSheet = getPadsSheet())
            {
                padsSheet->arrowPressed ((cc == Push2::left || cc == Push2::jogLeft) ? -1 : cc == Push2::right ? 1 : 0, cc == Push2::up ? 1 : cc == Push2::down ? -1 : 0, shift);
                update();
            }
            else if (! pushPlaysNotes() && (cc == Push2::up || cc == Push2::down))
                scrollScenesTo (firstScene + (cc == Push2::up ? -1 : 1) * (shift ? visibleSceneRows() : 1));  // Shift: a page
            return;
        case Push2::pageLeft:
        case Push2::pageRight:
            if (pushSheet() != nullptr && pushSheet()->pagePressed (cc == Push2::pageRight ? 1 : -1))
                update();  // The sheet's (the clip editor: the previous or next note)
            else if (instrumentControlsActive() && selectedTrackUsesDevice())
            {
                deviceDefinitions->changePage (deviceDefinitions->getTrackDeviceName (selectedTrack), cc == Push2::pageRight ? 1 : -1);
                notify (instrumentControlsText());
                update();
            }
            else if (instrumentControlsActive() && getSelectedInstrumentPlugin() != nullptr)
            {
                // The instrument plugin's parameters, a page of 8 at a time
                audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_SET_PARAMETER_PAGE, selectedTrack, { "", juce::String (audioEngine->getPluginParameterPage (selectedTrack, {}) + (cc == Push2::pageRight ? 1 : -1)) });
                notify (instrumentControlsText());
                update();
            }
            return;
        case Push2::accent:
        {
            // Fixed velocity (127) on/off
            const bool on = (int) state().getProperty (ShepherdIDs::fixedVelocity, -1) > 0;
            sequencer.performAction (ACTION_ADDRESS_SETTINGS_FIXED_VELOCITY, { on ? "-1" : "127" });
            notify (juce::String ("Fixed velocity: ") + (on ? "Off" : "On"));
            update();
            return;
        }
        case Push2::scale:
            if (pushPadMode == PushPadMode::melodic)
            {
                scaleIndex = (scaleIndex + (shift ? (int) PadScales::all().size() - 1 : 1)) % (int) PadScales::all().size();
                notify ("Scale: " + MidiNoteNames::pitchClass (melodicRootNote) + " " + PadScales::all()[(size_t) scaleIndex].name);
                update();
            }
            return;
        default: break;
    }
    // The same as pressing the button of the window (or of the open sheet, e.g. the clip editor's Double)
    if (auto* sheetButton = sheetButtonForPushButton (cc))
        sheetButton->press();
    else if (auto* button = ledButtonForPushButton (cc))
        button->press();
    else if (cc >= Push2::lowerRow1 && cc < Push2::lowerRow1 + 8)
    {
        // A track button: Track view of that track
        const int track = cc - Push2::lowerRow1;
        if (track < (int) ShepherdModel::getTracks (state()).size())
        {
            selectTrack (track);
            if (pushView != PushView::track || pushPages().empty())
                showPushView (PushView::track);
            else
                while (pushPages().size() > 1)
                    closePushPage (pushPages().back().get());  // (its panels close: the track's chain)
        }
    }
    else if (cc == Push2::tapTempo)
    {
        tapTempo();
    }
    update();
}

bool ShepherdUI::pushPadCombo (int track, int scene)
{
    // A clip's pad with a button held: Shift (Clip view of it), Duplicate (copy it, then where to), Undo (the clip's
    // undo)
    const auto clipState = ShepherdModel::getClip (state(), track, scene);
    if (! clipState.isValid())
        return false;
    const auto clip = ClipInfo::fromState (clipState);
    const auto name = juce::String (track + 1) + "-" + juce::String (scene + 1);
    if (push.isButtonPressed (Push2::shift))
    {
        if (! sessionPeek && (pushView != PushView::session || mixPeekPage != nullptr))
            return false;
        selectTrack (track);
        selectedScene = scene;
        showPushView (PushView::clip);
        return true;
    }
    if (! sessionPeek && (pushView != PushView::session || mixPeekPage != nullptr))
        return false;
    if (push.isButtonPressed (Push2::deleteButton) || push.isButtonPressed (Push2::doubleLoop))
    {
        const bool deleting = push.isButtonPressed (Push2::deleteButton);
        if (! clip.isEmpty() && clipAction (deleting ? ACTION_ADDRESS_CLIP_CLEAR : ACTION_ADDRESS_CLIP_DOUBLE, track, scene).isOk())
            notify ((deleting ? "Cleared clip: " : "Doubled clip: ") + name);
        return true;
    }
    if (push.isButtonPressed (Push2::duplicate))
    {
        pushDuplicateUsed = true;
        if (pushCopySource.x < 0)
        {
            if (clip.isEmpty())
                notify ("Clip " + name + " is empty: choose a clip to copy");
            else
            {
                pushCopySource = { track, scene };
                notify ("Copy clip " + name + ": now choose where");
            }
        }
        else
        {
            moveClip (pushCopySource.x, pushCopySource.y, track, scene, true);
            pushCopySource = { -1, -1 };
        }
        return true;
    }
    if (push.isButtonPressed (Push2::undo))
    {
        pushUndoUsed = true;
        if (clipAction (ACTION_ADDRESS_CLIP_UNDO, track, scene).isOk())
            notify ("Undo clip: " + name);
        return true;
    }
    return false;
}

bool ShepherdUI::pushButtonCombo (int cc, bool shift)
{
    // Scene buttons with a button held: Shift (the scene settings, in Session view), Duplicate (duplicate it), Delete
    // (clear its clips), Stop (stop its clips)
    if (cc >= Push2::scene1_4 && cc <= Push2::scene1_32t)
    {
        const int scene = firstScene + (Push2::scene1_32t - cc);
        if (scene >= numScenes())
            return false;
        if (shift)
        {
            selectedScene = scene;
            if (pushView != PushView::session || sessionPeek || mixPeekPage != nullptr)
                showPushView (PushView::session);
            openPushPage (std::make_unique<ScenePage> (*this, scene));
            return true;
        }
        if (push.isButtonPressed (Push2::duplicate))
        {
            pushDuplicateUsed = true;
            duplicateScene (scene);
            return true;
        }
        if (push.isButtonPressed (Push2::deleteButton))
        {
            modifierUsed();
            clearSceneClips (scene);
            return true;
        }
        if (push.isButtonPressed (Push2::stop))
        {
            pushStopUsed = true;
            stopSceneClips (scene);
            return true;
        }
        return false;
    }
    // The lower row: Shift (the track's settings, a panel of Track view), Stop (stop its clips), Mute and Solo
    if (cc >= Push2::lowerRow1 && cc < Push2::lowerRow1 + 8)
    {
        const int track = cc - Push2::lowerRow1;
        if (track >= (int) ShepherdModel::getTracks (state()).size())
            return false;
        if (shift)
        {
            selectTrack (track);
            if (pushView != PushView::track || pushPages().empty())
                showPushView (PushView::track);
            showTrackMenu (track);
            return true;
        }
        if (push.isButtonPressed (Push2::stop))
        {
            pushStopUsed = true;
            stopTrackClips (track);
            return true;
        }
        if (audioEngine != nullptr && (push.isButtonPressed (Push2::mute) || push.isButtonPressed (Push2::solo)))
        {
            const auto property = push.isButtonPressed (Push2::mute) ? TrackAudioIDs::mute : TrackAudioIDs::solo;
            const bool on = audioEngine->getTrackAudioState (track, false).getProperty (property, false);
            audioEngine->performTrackAction (property == TrackAudioIDs::mute ? ACTION_ADDRESS_TRACK_SET_MUTE : ACTION_ADDRESS_TRACK_SET_SOLO, track, { on ? "0" : "1" });
            notify ("Track " + juce::String (track + 1) + (property == TrackAudioIDs::mute ? (on ? ": unmuted" : ": muted") : (on ? ": solo off" : ": solo")));
            return true;
        }
        return false;
    }
    switch (cc)
    {
        case Push2::mute:
        case Push2::solo:
            return true;  // Held with a pad or a button
        case Push2::browse:
            // In an audio clip's editor: its audio file
            if (auto* editor = getClipEditor(); pushView == PushView::clip && editor != nullptr && audioEngine != nullptr && audioEngine->isAudioTrack (editor->getTrack()))
            {
                openPushPage (std::make_unique<BrowsePage> (*this, editor->getTrack(), editor->getScene()));
                return true;
            }
            [[fallthrough]];
        case Push2::device:
        case Push2::addDevice:
            // Track view of the selected track; Add Device (a Push 3's swap button) and Browse: its source
            if (audioEngine != nullptr && selectedTrack < (int) ShepherdModel::getTracks (state()).size())
            {
                if (pushView != PushView::track || pushPages().empty())
                    showPushView (PushView::track);
                if (cc != Push2::device)
                    DevicePage::showSourceMenu (*this, selectedTrack);
            }
            return true;
        case Push2::files:
        {
            const auto* settings = pushView == PushView::settings && ! pushPages().empty()
                                   ? dynamic_cast<const SetupPage*> (pushPages().front().get()) : nullptr;
            if (settings != nullptr && settings->getTab() == SetupPage::sessions)
                showPushView (pushViewBeforeSettings, -1, true);
            else
                showPushView (PushView::settings, SetupPage::sessions);
            return true;
        }
        case Push2::save:
            // A Push 3's Save: saves the session (a name first if it has none; Shift: Save as), as Setup > Sessions does
            SetupPage (*this, SetupPage::sessions).lowerRowPressed (shift ? 2 : 1);
            return true;
        case Push2::setup:
            if (shift)
                return false;  // Shift + Setup: the setup on the screen
            if (pushView == PushView::settings)
                showPushView (pushViewBeforeSettings, -1, true);
            else
                showPushView (PushView::settings);
            return true;
        case Push2::mix:
            if (shift)
                return false;  // Shift + Mix: the mixer on the screen
            // Mix view while it is held, or (a tap) from now on (see pushButtonReleased)
            if (audioEngine != nullptr && mixPeekPage == nullptr && ! (pushView == PushView::mix && ! pushPages().empty()))
            {
                endSessionPeek (false);
                releasePushPanelPads();
                mixPeekPage = std::make_unique<MixerPage> (*this);
                mixPeekUsed = false;
                mixPeekStart = nowSeconds();
            }
            return true;
        case Push2::duplicate:
            // Held: copy clips (pad, then pad) or duplicate a scene (its button); a tap: duplicate the selected scene
            pushDuplicateUsed = false;
            pushCopySource = { -1, -1 };
            return true;
        case Push2::undo:
            pushUndoUsed = false;  // Undo (Shift: redo) on release, unless a clip's was undone (Undo + pad)
            return true;
        case Push2::stop:
            pushStopUsed = false;  // Shift + Stop: all the clips stop; Stop + track or scene: theirs
            if (shift)
            {
                pushStopUsed = true;
                for (int t = 0; t < (int) ShepherdModel::getTracks (state()).size(); ++t)
                    stopTrackClips (t);
                notify ("Stopped all clips");
            }
            return true;
        case Push2::newButton:
        {
            // A new scene after the selected one
            if (action (ACTION_ADDRESS_SCENE_ADD, { juce::String (selectedScene + 1) }).isOk())
            {
                selectedScene++;
                showScene (selectedScene);
                notify ("Added scene " + juce::String (selectedScene + 1));
            }
            return true;
        }
        case Push2::record:
            if (shift && audioEngine != nullptr)
            {
                // The session recording: armed (records while the session plays) or not
                const bool armed = audioEngine->getSessionRecorder().isArmed();
                sequencer.performAction (ACTION_ADDRESS_RECORDING_ARM, { armed ? "0" : "1" });
                notify (armed ? "Session recording: off" : "Session recording: armed (records while the session plays)");
                return true;
            }
            if (mixPeekPage != nullptr || (! sessionPeek && pushView != PushView::session && pushView != PushView::clip))
            {
                // Outside Session view: records in the selected track's clip of the selected scene (or stops it)
                toggleClipRecording (selectedTrack, selectedScene);
                return true;
            }
            return false;
        default: break;
    }
    return false;
}

void ShepherdUI::pushButtonReleased (int cc)
{
    const juce::ScopedValueSetter<bool> fromPush (actingFromPush, true);
    if (cc == Push2::select)
        return;
    if (cc >= Push2::upperRow1 && cc < Push2::upperRow1 + 8 && pushUpperButtonsHeld[(size_t) (cc - Push2::upperRow1)] != nullptr)
    {
        pushUpperRowPressed (cc - Push2::upperRow1, false);
        update();
        return;
    }
    if (auto* pushPage = currentPushPage())
        pushPage->buttonReleased (cc);
    if (noteRepeatRow >= 0 && cc == Push2::sceneButton (noteRepeatRow))
    {
        // Note repeat: another rate still held, or off
        noteRepeatRow = -1;
        for (int row = 0; row < 8; ++row)
            if (push.isButtonPressed (Push2::sceneButton (row)))
                noteRepeatRow = row;
        sequencer.setNoteRepeat (noteRepeatRow >= 0 ? noteRepeatSteps[(size_t) noteRepeatRow] : 0.0);
        update();
        return;
    }
    if (sessionPeek && (cc == Push2::session || cc == Push2::sessionDisplay))
    {
        endSessionPeek (nowSeconds() - sessionPeekStart < 0.4 && ! sessionPeekUsed);
        update();
        return;
    }
    if (mixPeekPage != nullptr && cc == Push2::mix)
    {
        endMixPeek (nowSeconds() - mixPeekStart < 0.4 && ! mixPeekUsed);
        update();
        return;
    }
    if (cc == Push2::record && pushView != PushView::session && pushView != PushView::clip && ! recordButton.isPressed())
        return;  // (it recorded in the selected clip when pressed)
    if (currentPushPage() == nullptr)
    {
        if (cc == Push2::duplicate)
        {
            if (! pushDuplicateUsed)
                duplicateScene (selectedScene);
            pushCopySource = { -1, -1 };
            update();
            return;
        }
        if (cc == Push2::undo)
        {
            if (! pushUndoUsed)
                push.isButtonPressed (Push2::shift) ? redo() : undo();
            update();
            return;
        }
    }
    if (auto* pushPage = currentPushPage())
        if ((cc >= Push2::upperRow1 && cc < Push2::upperRow1 + 8) || (cc >= Push2::lowerRow1 && cc < Push2::lowerRow1 + 8 && pushPage->usesLowerRow()))
            return;
    if (cc >= Push2::upperRow1 && cc < Push2::upperRow1 + 8)
    {
        pushUpperRowPressed (cc - Push2::upperRow1, false);
        update();
        return;
    }
    if (auto* sheetButton = sheetButtonForPushButton (cc))
        sheetButton->release();
    else if (auto* button = ledButtonForPushButton (cc))
        button->release();
    update();
}

void ShepherdUI::pushEncoderRotated (int encoder, int increment)
{
    const juce::ScopedValueSetter<bool> fromPush (actingFromPush, true);
    if (sessionPeek)
        sessionPeekUsed = true;
    if (mixPeekPage != nullptr)
        mixPeekUsed = true;  // (a knob turned while Mix is held: the mixer goes when it is released)
    if (auto* pushPage = currentPushPage(); pushPage != nullptr && encoder < 8)
    {
        pushPage->knobIncrement (encoder, increment);
        update();
        return;
    }
    if (encoder == Push2::jogEncoder)
    {
        // A Push 3's jog wheel: the page's list (e.g. a menu's items, the text page's characters), or else the
        // selected scene (shown; the jog wheel's press plays it)
        if (auto* pushPage = currentPushPage(); pushPage != nullptr && pushPage->jogIncrement (increment))
            update();
        else if (currentPushPage() == nullptr && pushSheet() != nullptr && pushSheet()->jogIncrement (increment))
            update();  // The sheet's (the clip editor: the notes)
        else if (currentPushPage() == nullptr && numScenes() > 0)
        {
            selectedScene = juce::jlimit (0, numScenes() - 1, selectedScene + (increment > 0 ? 1 : -1));
            showScene (selectedScene);
            if (! (pushSessionGrid && showsClipsOnPushDisplay()))
                notify ("Scene " + juce::String (selectedScene + 1));  // (the grid frames it)
            update();
        }
        return;
    }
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
        audioEngine->performUiAction (ACTION_ADDRESS_SESSION_SET_MASTER_GAIN, { juce::String (db <= MixerPanel::minimumDb ? -100.0f : db) });
        notify ("Master volume: " + MixerPanel::dbText (db) + " dB");
    }
    update();
}

std::array<std::vector<float>, 8> ShepherdUI::getSessionWaveforms()
{
    // The clip each track shows on the Push's session page (playing, or cued): audio clips and frozen clips
    std::array<std::vector<float>, 8> waveforms;
    constexpr int columns = 54;
    const auto tracks = ShepherdModel::getTracks (state());
    for (int t = 0; t < juce::jmin (8, (int) tracks.size()); ++t)
    {
        const int s = ShepherdModel::getPlayingOrCuedClipIndex (tracks[(size_t) t]);
        auto* clip = s >= 0 ? sequencer.getClipAt (t, s) : nullptr;
        if (clip == nullptr)
            continue;
        const auto info = ClipInfo::fromState (ShepherdModel::getClips (tracks[(size_t) t])[(size_t) s]);
        const double length = info.playLength > 0.0 ? info.playLength : info.length;
        if (auto playback = clip->audioPlayback; playback != nullptr && length > 0.0)
        {
            const double secondsPerBeat = 60.0 / juce::jmax (1.0, clip->getClipBpm());
            auto& peaks = waveforms[(size_t) t];
            peaks.resize (columns);
            for (int i = 0; i < columns; ++i)
                peaks[(size_t) i] = playback->peakBetween (length * i / columns * secondsPerBeat, length * (i + 1) / columns * secondsPerBeat);
        }
        else if (auto frozen = clip->frozenAudio; frozen != nullptr && frozen->getNumSamples() > 0)
        {
            // The frozen audio is the clip's length: its peaks are kept (computed once for each buffer)
            auto& cached = frozenPeaks[frozen.get()];
            if (cached.size() != (size_t) columns)
            {
                cached.assign (columns, 0.0f);
                const int samples = frozen->getNumSamples();
                for (int i = 0; i < columns; ++i)
                {
                    const int a = samples * i / columns, b = samples * (i + 1) / columns;
                    for (int ch = 0; ch < frozen->getNumChannels(); ++ch)
                        cached[(size_t) i] = juce::jmax (cached[(size_t) i], frozen->getMagnitude (ch, a, juce::jmax (1, b - a)));
                }
                if (frozenPeaks.size() > 64)
                    frozenPeaks.clear();
            }
            waveforms[(size_t) t] = cached;
        }
    }
    return waveforms;
}

void ShepherdUI::updatePushPads (const std::array<std::array<ClipGrid::Pad, 8>, 8>& pads)
{
    std::optional<std::array<std::array<BottomSheet::PadLed, 8>, 8>> sheetPads;
    if (auto* pushPage = currentPushPage(); pushPage != nullptr && pushPage->usesPads())
    {
        const auto pagePads = pushPage->getPads();
        for (int scene = 0; scene < 8; ++scene)
            for (int track = 0; track < 8; ++track)
                push.setPadColour (track, scene, pagePads[(size_t) scene][(size_t) track].colour, pagePads[(size_t) scene][(size_t) track].pulse);
        return;
    }
    if (auto* padsSheet = getPadsSheet())
        sheetPads = padsSheet->getPads();
    for (int scene = 0; scene < 8; ++scene)
        for (int track = 0; track < 8; ++track)
        {
            if (pushPlaysNotes())
            {
                push.setPadColour (track, scene, pushNotePadColour (track, scene));
                continue;
            }
            if (sheetPads.has_value())
            {
                const auto& led = (*sheetPads)[(size_t) scene][(size_t) track];
                push.setPadColour (track, scene, led.colour, led.pulse);
                continue;
            }
            const auto& pad = pads[(size_t) scene][(size_t) track];
            push.setPadColour (track, scene, pad.colour, pad.pulse);
        }
}

BottomSheet* ShepherdUI::getPadsSheet() const
{
    if (effectivePushPads() == PushPads::clip)
        if (auto* editor = getClipEditor(); editor != nullptr && editor->usesPads())
            return editor;
    return nullptr;
}

BottomSheet* ShepherdUI::pushSheet() const
{
    return ! sessionPeek && mixPeekPage == nullptr && pushView == PushView::clip ? getClipEditor() : nullptr;
}

ShepherdUI::PushPads ShepherdUI::effectivePushPads() const
{
    if (sessionPeek)
        return PushPads::clips;
    if (mixPeekPage != nullptr && pushPads == PushPads::clip)
        return lastPushPads;
    return pushPads;
}

bool ShepherdUI::pushPlaysNotes() const
{
    return effectivePushPads() == PushPads::notes && ! (currentPushPage() != nullptr && currentPushPage()->usesPads());
}

BottomSheet* ShepherdUI::pushSheetWithUpperRow() const
{
    // The sheet, if it has buttons for the upper row (the track panel has none: the device's sections stay there)
    if (auto* shown = pushSheet())
        for (auto* button : shown->getUpperRowButtons())
            if (button != nullptr)
                return shown;
    return nullptr;
}

void ShepherdUI::releasePushPanelPads()
{
    if (auto* shown = currentPushPage())
        for (const int pad : pagePadsDown)
            shown->padUp (pad % 8, pad / 8);
    pagePadsDown.clear();
    pagePadPresses.clear();
    sheetPadPresses.clear();
}

void ShepherdUI::endSessionPeek (bool stayInSession)
{
    if (! sessionPeek)
        return;
    sessionPeek = false;
    if (! stayInSession)
        return;
    if (pushView == PushView::session && pushPages().empty() && pushPads == PushPads::clips)
        pushSessionGrid = ! pushSessionGrid;
    else
        showPushView (PushView::session);
}

void ShepherdUI::endMixPeek (bool stayInMix)
{
    mixPeekPage.reset();
    if (stayInMix)
        showPushView (PushView::mix);
}

void ShepherdUI::showPushView (PushView view, int settingsTab, bool returningFromSettings)
{
    if (view == PushView::settings && pushView != PushView::settings)
    {
        pushViewBeforeSettings = pushView;
        pushPadsBeforeSettings = pushPads;
    }
    releasePushPanelPads();
    endSessionPeek (false);
    mixPeekPage.reset();
    if (returningFromSettings)
    {
        pushPads = pushPadsBeforeSettings;
        if (pushPads != PushPads::clip)
            lastPushPads = pushPads;
    }
    else if (view == PushView::session)
        pushPads = lastPushPads = PushPads::clips;
    else if (view == PushView::clip)
        pushPads = PushPads::clip;
    else if (pushPads == PushPads::clip)
        pushPads = lastPushPads;

    if (sheet != nullptr && getClipEditor() == nullptr)
        closeSheet();
    page = Page::session;
    pushView = view;

    if (view == PushView::settings && settingsTab >= 0)
        pushPages().clear();
    if (view == PushView::clip)
    {
        const auto* editor = getClipEditor();
        if (editor == nullptr || (! returningFromSettings && (editor->getTrack() != selectedTrack || editor->getScene() != selectedScene)))
            openClipEditor (selectedTrack, selectedScene);
    }
    else if (pushPages().empty())
    {
        if (view == PushView::mix && audioEngine != nullptr)
            openPushPage (std::make_unique<MixerPage> (*this));
        else if (view == PushView::track && audioEngine != nullptr && selectedTrack < (int) ShepherdModel::getTracks (state()).size())
            openPushPage (std::make_unique<DevicePage> (*this, selectedTrack));
        else if (view == PushView::settings)
            openPushPage (std::make_unique<SetupPage> (*this, juce::jmax (0, settingsTab)));
    }
    update();
}

bool ShepherdUI::isNestedPushPage (const PushPage* pushPage) const
{
    if (pushPage == nullptr || pushPage == mixPeekPage.get())
        return false;
    const bool viewHasPage = pushView == PushView::mix || pushView == PushView::track || pushView == PushView::settings;
    return ! (viewHasPage && ! pushPages().empty() && pushPages().front().get() == pushPage);
}

void ShepherdUI::checkPushPadLongPresses()
{
    auto* pushPage = currentPushPage();
    for (auto& [pad, press] : pagePadPresses)
    {
        if (pushPage != nullptr && pushPage->usesPads() && ! press.longPressed && nowSeconds() - press.time >= LedButton::longPressSeconds)
        {
            const juce::ScopedValueSetter<bool> fromPush (actingFromPush, true);
            press.longPressed = true;
            pushPage->padPressed (pad % 8, pad / 8, press.velocity, true);
            update();
            break;  // The page may have changed
        }
    }
    auto* padsSheet = getPadsSheet();
    for (auto& [pad, press] : sheetPadPresses)
    {
        if (padsSheet != nullptr && ! press.longPressed && nowSeconds() - press.time >= LedButton::longPressSeconds)
        {
            press.longPressed = true;
            padsSheet->padPressed (pad % 8, pad / 8, press.velocity, true);
            update();
            break;
        }
    }
}

LedButton* ShepherdUI::sheetButtonForPushButton (int cc) const
{
    if (pushSheet() == nullptr)
        return nullptr;
    switch (cc)
    {
        case Push2::doubleLoop:   return sheet->getPushActionButton ("double");
        case Push2::quantize:     return sheet->getPushActionButton ("quantize");
        case Push2::deleteButton: return sheet->getPushActionButton ("delete");
        case Push2::record:       return sheet->getPushActionButton ("record");
        case Push2::automate:     return sheet->getPushActionButton ("automate");
        case Push2::layout:       return sheet->getPushActionButton ("layout");
        default: break;
    }
    return nullptr;
}

void ShepherdUI::setPushPadMode (PushPadMode newMode)
{
    pushPads = lastPushPads = PushPads::notes;
    pushPadMode = newMode;
    notify (pushPadModeText());
}

int ShepherdUI::pushPadNote (int track, int scene) const
{
    // As MelodicMode, RhythmicMode and SliceNotesMode (pad_ij: row i from the top, column j)
    const int i = scene, j = track;
    switch (pushPadMode)
    {
        case PushPadMode::melodic: return PadLayouts::melodicNote (melodicRootNote, j, 7 - i);  // Rows a fourth apart
        case PushPadMode::rhythmic:
        {
            // The 4x4 grid at the bottom left (36..51, as drum racks), then 3 more banks of 16
            static const int matrix[8][8] = {
                { 64, 65, 66, 67, 96, 97, 98, 99 }, { 60, 61, 62, 63, 92, 93, 94, 95 },
                { 56, 57, 58, 59, 88, 89, 90, 91 }, { 52, 53, 54, 55, 84, 85, 86, 87 },
                { 48, 49, 50, 51, 80, 81, 82, 83 }, { 44, 45, 46, 47, 76, 77, 78, 79 },
                { 40, 41, 42, 43, 72, 73, 74, 75 }, { 36, 37, 38, 39, 68, 69, 70, 71 } };
            return matrix[i][j];
        }
        case PushPadMode::slices: return sliceStartNote + 8 * (7 - i) + j;
        default: break;
    }
    return -1;
}

juce::Colour ShepherdUI::pushNotePadColour (int track, int scene) const
{
    const int note = pushPadNote (track, scene);
    for (const auto& playing : pushPadNotesPlaying)
        if (playing.second == note)
            return ShepherdColours::green;  // NOTE_ON_COLOR
    if (sequencer.isMonitoredNoteOn (note))
        return ShepherdColours::green;  // Played by the selected track (its clips or its input), as the Python controller
    const auto trackColour = ShepherdColours::trackColour (selectedTrack);
    switch (pushPadMode)
    {
        case PushPadMode::melodic:
        {
            // The root notes in the track colour, the other notes of the scale white, the ones out of it off
            const auto kind = PadLayouts::melodicKind (note, melodicRootNote, scaleIndex);
            return kind == PadLayouts::Kind::root ? trackColour : kind == PadLayouts::Kind::inScale ? ShepherdColours::white : ShepherdColours::black;
        }
        case PushPadMode::rhythmic:
            return scene >= 4 && track < 4 ? trackColour : ShepherdColours::grayLight;
        case PushPadMode::slices:
            return (note / 16) % 2 == 0 ? trackColour : ShepherdColours::white;
        default: break;
    }
    return ShepherdColours::black;
}

juce::String ShepherdUI::pushPadModeText() const
{
    switch (pushPadMode)
    {
        case PushPadMode::melodic:
            return "Melodic: " + MidiNoteNames::name (pushPadNote (0, 7)) + " to " + MidiNoteNames::name (pushPadNote (7, 0)) + ", "
                   + MidiNoteNames::pitchClass (melodicRootNote)
                   + " " + PadScales::all()[(size_t) scaleIndex].name;
        case PushPadMode::rhythmic: return "Rhythmic: notes 36 to 99";
        case PushPadMode::slices: return "Slices: notes " + juce::String (sliceStartNote) + " to " + juce::String (sliceStartNote + 63);
        default: break;
    }
    return "Clips";
}

void ShepherdUI::pushUpperRowPressed (int index, bool pressed)
{
    auto& held = pushUpperButtonsHeld[(size_t) index];
    if (! pressed)
    {
        auto button = held;
        held = nullptr;
        if (button != nullptr)
            button->release();
        return;
    }
    if (pushSheetWithUpperRow() != nullptr)
    {
        held = getPushSheetUpperRowButtons()[(size_t) index];
        if (held != nullptr)
            held->press();
        return;
    }
    if (instrumentControlsActive())
    {
        // The device's sections (as MIDICCMode)
        if (selectedTrackUsesDevice())
        {
            const auto device = deviceDefinitions->getTrackDeviceName (selectedTrack);
            if (index < deviceDefinitions->forDevice (device).sections.size())
            {
                deviceDefinitions->setSection (device, index);
                notify (instrumentControlsText());
            }
        }
        return;
    }
    const auto clip = ShepherdModel::getClip (state(), index, selectedScene);
    if (clip.isValid() && ! ClipInfo::fromState (clip).isEmpty())
        clipAction (ACTION_ADDRESS_CLIP_PLAY_STOP, index, selectedScene);
}

std::array<LedButton*, 8> ShepherdUI::getPushSheetUpperRowButtons() const
{
    if (auto* shown = pushSheetWithUpperRow())
    {
        if (auto* editor = dynamic_cast<ClipEditor*> (shown))
            return editor->getPushUpperRowButtons (push.isButtonPressed (Push2::shift));
        return shown->getUpperRowButtons();
    }
    return {};
}

std::array<juce::String, 8> ShepherdUI::getPushUpperRowLabels()
{
    std::array<juce::String, 8> labels;
    if (pushSheetWithUpperRow() != nullptr)
    {
        const auto buttons = getPushSheetUpperRowButtons();
        for (size_t i = 0; i < buttons.size(); ++i)
            if (buttons[i] != nullptr)
                labels[i] = buttons[i]->getLabel().replace ("\n", " ");
    }
    else if (instrumentControlsActive())
    {
        if (selectedTrackUsesDevice())
        {
            const auto& sections = deviceDefinitions->forDevice (deviceDefinitions->getTrackDeviceName (selectedTrack)).sections;
            for (int i = 0; i < juce::jmin (8, sections.size()); ++i)
                labels[(size_t) i] = sections[i];
        }
    }
    return labels;
}

void ShepherdUI::updatePush (const std::array<PushDisplay::KnobInfo, 8>& knobInfo)
{
    // A session opened: Track view of its first track. A view whose page or panel is gone: Session view
    if (const auto uuid = session().getProperty (ShepherdIDs::uuid).toString(); uuid != pushViewSessionUuid)
    {
        pushViewSessionUuid = uuid;
        closeAllPushPages();
        if (getClipEditor() != nullptr)
            closeSheet();
        selectTrack (0);
        showPushView (PushView::track);
        return;  // (it updated)
    }
    if ((pushView == PushView::clip && getClipEditor() == nullptr)
        || ((pushView == PushView::mix || pushView == PushView::track || pushView == PushView::settings) && pushPages().empty()))
    {
        pushView = PushView::session;
        if (pushPads == PushPads::clip)
            pushPads = lastPushPads;
    }

    // The buttons: the colours of the window's buttons (unlit: dim, lit grays: white)
    auto pushColour = [] (juce::Colour colour)
    {
        if (colour == ShepherdColours::control)
            return ShepherdColours::grayDark;
        if (colour.getSaturation() < 0.1f)
            return ShepherdColours::white;
        return colour;
    };
    for (int cc : { (int) Push2::doubleLoop, (int) Push2::deleteButton })
        push.setButtonColour (cc, push.isButtonPressed (cc) ? ShepherdColours::white : ShepherdColours::grayDark);
    for (int cc : { (int) Push2::play, (int) Push2::record, (int) Push2::metronome, (int) Push2::fixedLength, (int) Push2::setup,
                    (int) Push2::deleteButton, (int) Push2::doubleLoop, (int) Push2::quantize, (int) Push2::mix })
        if (auto* button = sheetButtonForPushButton (cc) != nullptr ? sheetButtonForPushButton (cc) : ledButtonForPushButton (cc))
            push.setButtonColour (cc, pushColour (button->isPressed() ? ShepherdColours::white : button->getLed()), button->isPulsing());
    for (int cc : { (int) Push2::clip, (int) Push2::automate, (int) Push2::layout })
    {
        if (auto* sheetButton = sheetButtonForPushButton (cc))
            push.setButtonColour (cc, pushColour (sheetButton->isPressed() ? ShepherdColours::white : sheetButton->getLed()));
        else if (cc == Push2::layout && showsClipsOnPushDisplay())
            push.setButtonColour (cc, pushSessionGrid ? ShepherdColours::white : ShepherdColours::grayDark);  // The grid of clips
        else
            push.setButtonColour (cc, ShepherdColours::black);
    }
    // The arrows: the sheet's (the step editor), or up and down scroll the scenes
    const bool scenesScroll = getPadsSheet() == nullptr && ! pushPlaysNotes();
    for (int cc : { (int) Push2::left, (int) Push2::right })
        push.setButtonColour (cc, getPadsSheet() != nullptr ? ShepherdColours::white : ShepherdColours::black);
    push.setButtonColour (Push2::up, getPadsSheet() != nullptr || (scenesScroll && firstScene > 0) ? ShepherdColours::white : ShepherdColours::black);
    push.setButtonColour (Push2::down, getPadsSheet() != nullptr || (scenesScroll && firstScene + visibleSceneRows() < numScenes())
                                           ? ShepherdColours::white : ShepherdColours::black);
    if (noteRepeatRow >= 0 && ! pushPlaysNotes())
    {
        noteRepeatRow = -1;  // The pads no longer play notes (e.g. Session held): the repeat stops
        sequencer.setNoteRepeat (0.0);
    }
    for (int row = 0; row < 8; ++row)
    {
        const int scene = firstScene + row;
        if (pushPlaysNotes())
            // Note repeat: the rates (the one held lit)
            push.setButtonColour (Push2::sceneButton (row), row == noteRepeatRow ? ShepherdColours::white : ShepherdColours::grayDark);
        else
            push.setButtonColour (Push2::sceneButton (row), scene >= numScenes() ? ShepherdColours::black
                                                            : scene == selectedScene ? ShepherdColours::green : ShepherdColours::white);
    }
    const int numTracks = (int) ShepherdModel::getTracks (state()).size();
    const auto upperRowButtons = getPushSheetUpperRowButtons();
    const auto upperRowLabels = getPushUpperRowLabels();
    for (int t = 0; t < 8; ++t)
    {
        // The lower row: the track colours (as TrackSelectionMode; the display shows the selected one)
        push.setButtonColour (Push2::lowerRow1 + t, t >= numTracks ? ShepherdColours::black : ShepherdColours::trackColour (t));
        // The upper row: the sheet's buttons, the setup page's taps, or the clips of the selected scene
        juce::Colour upper = ShepherdColours::black;
        bool upperPulse = false;
        if (pushSheetWithUpperRow() != nullptr)
        {
            if (auto* button = upperRowButtons[(size_t) t])
            {
                upper = pushColour (button->isPressed() ? ShepherdColours::white : button->getLed());
                upperPulse = button->isPulsing();
            }
        }
        else if (instrumentControlsActive())
        {
            const bool selected = t == deviceDefinitions->getView (deviceDefinitions->getTrackDeviceName (selectedTrack)).section;
            upper = upperRowLabels[(size_t) t].isEmpty() ? ShepherdColours::black : selected ? ShepherdColours::trackColour (selectedTrack) : ShepherdColours::grayDark;
        }
        else if (t < numTracks)
        {
            const auto clipState = ShepherdModel::getClip (state(), t, selectedScene);
            const auto clip = ClipInfo::fromState (clipState);
            if (clipState.isValid() && ! clip.isEmpty())
            {
                upper = clip.playing || clip.cuedToPlay ? ShepherdColours::trackColour (t) : ShepherdColours::darker1 (ShepherdColours::trackColour (t));
                upperPulse = clip.cuedToPlay || clip.cuedToStop;
            }
        }
        push.setButtonColour (Push2::upperRow1 + t, upper, upperPulse);
    }
    // Pad modes and the note modes' buttons
    const bool noteMode = pushPlaysNotes();
    push.setButtonColour (Push2::note, noteMode ? ShepherdColours::white : ShepherdColours::grayDark);
    const bool octaves = pushPadMode == PushPadMode::melodic || pushPadMode == PushPadMode::slices;
    push.setButtonColour (Push2::octaveUp, octaves ? ShepherdColours::white : ShepherdColours::black);
    push.setButtonColour (Push2::octaveDown, octaves ? ShepherdColours::white : ShepherdColours::black);
    push.setButtonColour (Push2::scale, pushPadMode == PushPadMode::melodic ? ShepherdColours::white : ShepherdColours::black);
    {
        const bool deviceControls = instrumentControlsActive() && selectedTrackUsesDevice();
        const auto device = deviceDefinitions->getTrackDeviceName (selectedTrack);
        const int pageShown = deviceControls ? deviceDefinitions->getView (device).page : 0;
        const int pages = deviceControls ? deviceDefinitions->getNumPages (device) : 1;
        const bool sheetPages = pushSheet() != nullptr && pushSheet()->usesPageButtons();
        push.setButtonColour (Push2::pageLeft, sheetPages || pageShown > 0 ? ShepherdColours::white : ShepherdColours::black);
        push.setButtonColour (Push2::pageRight, sheetPages || pageShown < pages - 1 ? ShepherdColours::white : ShepherdColours::black);
    }
    // Accent: fixed velocity (every note at 127), blinking while on
    const bool fixedVelocityOn = (int) state().getProperty (ShepherdIDs::fixedVelocity, -1) > 0;
    push.setButtonColour (Push2::accent, fixedVelocityOn ? ShepherdColours::white : ShepherdColours::grayDark, fixedVelocityOn);
    for (int cc : { (int) Push2::shift, (int) Push2::tapTempo, (int) Push2::stop, (int) Push2::newButton,
                    (int) Push2::device, (int) Push2::addDevice, (int) Push2::browse, (int) Push2::mute, (int) Push2::solo })
        push.setButtonColour (cc, push.isButtonPressed (cc) ? ShepherdColours::white : ShepherdColours::grayDark);
    // The views' buttons: the one shown lit
    push.setButtonColour (Push2::select, ShepherdColours::black);
    push.setButtonColour (Push2::convert, ShepherdColours::black);
    push.setButtonColour (Push2::session, pushView == PushView::session || sessionPeek ? ShepherdColours::white : ShepherdColours::grayDark);
    push.setButtonColour (Push2::mix, (pushView == PushView::mix && ! sessionPeek) || mixPeekPage != nullptr ? ShepherdColours::white : ShepherdColours::grayDark);
    push.setButtonColour (Push2::device, pushView == PushView::track && ! sessionPeek ? ShepherdColours::white : ShepherdColours::grayDark);
    push.setButtonColour (Push2::clip, pushView == PushView::clip && ! sessionPeek ? ShepherdColours::white : ShepherdColours::grayDark);
    push.setButtonColour (Push2::setup, pushView == PushView::settings && ! sessionPeek ? ShepherdColours::white : ShepherdColours::grayDark);
    push.setButtonColour (Push2::duplicate, push.isButtonPressed (Push2::duplicate) ? ShepherdColours::white : ShepherdColours::grayDark);
    if (push.isPush3())
        for (int cc : { (int) Push2::files, (int) Push2::save, (int) Push2::sessionDisplay })
            push.setButtonColour (cc, push.isButtonPressed (cc) ? ShepherdColours::white : ShepherdColours::grayDark);
    push.setButtonColour (Push2::undo, push.isButtonPressed (Push2::undo) ? ShepherdColours::white : sequencer.canUndo() ? ShepherdColours::grayLight : ShepherdColours::grayDark);

    if (sheet != nullptr)
        sheet->setPushConnected (push.isConnected());

    std::array<PushButtonInfo, 8> upperRow;
    for (size_t i = 0; i < 8; ++i)
        upperRow[i].label = upperRowLabels[i];
    if (currentPushPage() == nullptr && pushSheetWithUpperRow() == nullptr && instrumentControlsActive() && selectedTrackUsesDevice())
    {
        // The device's section shown: highlighted
        const int section = deviceDefinitions->getView (deviceDefinitions->getTrackDeviceName (selectedTrack)).section;
        if (juce::isPositiveAndBelow (section, 8))
            upperRow[(size_t) section].highlighted = true;
    }
    std::optional<std::array<PushButtonInfo, 8>> lowerRow;
    if (auto* pushPage = currentPushPage())
    {
        // The page shown: its rows and the buttons it uses
        upperRow = pushPage->getUpperRow();
        for (int i = 0; i < 8; ++i)
            push.setButtonColour (Push2::upperRow1 + i, upperRow[(size_t) i].label.isEmpty() ? ShepherdColours::black : upperRow[(size_t) i].colour,
                                  upperRow[(size_t) i].pulse);
        if (pushPage->usesLowerRow())
        {
            lowerRow = pushPage->getLowerRow();
            for (int i = 0; i < 8; ++i)
                push.setButtonColour (Push2::lowerRow1 + i, (*lowerRow)[(size_t) i].label.isEmpty() ? ShepherdColours::black : (*lowerRow)[(size_t) i].colour,
                                      (*lowerRow)[(size_t) i].pulse);
        }
        for (int cc = 0; cc < 128; ++cc)
        {
            if ((cc >= Push2::upperRow1 && cc < Push2::upperRow1 + 8) || (cc >= Push2::lowerRow1 && cc < Push2::lowerRow1 + 8))
                continue;
            juce::Colour colour;
            if (pushPage->getButtonColour (cc, colour))
                push.setButtonColour (cc, colour);
        }
    }

    // What the display shows (pushFrameTimer renders and sends it while a Push is connected)
    pushDisplay.setSessionGrid (pushSessionGrid, firstScene, selectedScene, selectedTrack);
    pushDisplay.update (state(), showsClipsOnPushDisplay(), selectedTrack, knobInfo, upperRow,
                            noteMode && currentPushPage() == nullptr ? pushPadModeText() + (instrumentControlsActive() ? "  |  " + instrumentControlsText() : juce::String()) : juce::String(),
                            lowerRow, currentPushPage() != nullptr ? currentPushPage()->getRegionsDrawnByPage() : 0);
    push.flush();
}

void ShepherdUI::sendPushFrame()
{
    // 60 frames per second while something moves (clips playing, a notification), otherwise 30
    if (! push.isConnected())
        return;
    const double now = nowSeconds();
    if (! pushDisplay.isAnimating() && now - lastPushFrameTime < 1.0 / 30.0 - 0.002)
        return;
    lastPushFrameTime = now;
    push.sendDisplayFrame (pushDisplay.render());
}

int ShepherdUI::applyPadCurve (int value, int curve)
{
    // Linear, soft (more for a light touch) or hard (more force for the same value)
    if (curve == 0 || value <= 0)
        return value;
    return juce::jlimit (1, 127, juce::roundToInt (127.0 * std::pow (value / 127.0, curve == 1 ? 0.6 : 1.6)));
}

void ShepherdUI::setPushPadSettings (PadExpression expression, int velocityCurve, int pressureCurve)
{
    pushPadExpression = expression;
    pushVelocityCurve = juce::jlimit (0, 2, velocityCurve);
    pushPressureCurve = juce::jlimit (0, 2, pressureCurve);
    sequencer.setSettingsFileProperty ("pushPadExpression", (int) pushPadExpression + 1);
    sequencer.setSettingsFileProperty ("pushVelocityCurve", pushVelocityCurve);
    sequencer.setSettingsFileProperty ("pushPressureCurve", pushPressureCurve);
}

void ShepherdUI::openPushPage (std::unique_ptr<PushPage> newPage)
{
    releasePushPanelPads();
    auto* pagePointer = newPage.get();
    newPage->close = [this, pagePointer]
    {
        // Later: the page may be closing itself from one of its own functions
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<ShepherdUI> (this), pagePointer]
        {
            if (safe != nullptr)
            {
                safe->closePushPage (pagePointer);
                safe->update();
            }
        });
    };
    pushPages().push_back (std::move (newPage));
    pagePadPresses.clear();
    update();
}

void ShepherdUI::openDeviceUIPage (int track, const juce::String& effectUuid)
{
    // The track's devices (the chain, where Back goes), then the device's page on it
    if (audioEngine == nullptr || ! DeviceUIPage::hasPage (*this, track, effectUuid))
        return;
    selectTrack (track);
    showPushView (PushView::track);
    openPushPage (std::make_unique<DeviceUIPage> (*this, track, effectUuid));
}

void ShepherdUI::closePushPage (PushPage* pageToClose)
{
    for (auto& stack : pushPageStacks)
    {
        const auto pageToRemove = std::find_if (stack.begin(), stack.end(), [pageToClose] (const auto& entry) { return entry.get() == pageToClose; });
        if (pageToRemove != stack.end())
        {
            if (pageToClose == currentPushPage())
                releasePushPanelPads();
            stack.erase (pageToRemove);
            pagePadPresses.clear();
            return;
        }
    }
}

void ShepherdUI::closeAllPushPages()
{
    releasePushPanelPads();
    mixPeekPage.reset();
    for (auto& stack : pushPageStacks)
        stack.clear();
    pagePadPresses.clear();
}

void ShepherdUI::setPushEnabled (bool shouldBeEnabled)
{
    if (ShepherdHelpers::headless() && ! shouldBeEnabled)
    {
        notify ("Headless: the Push stays on");
        return;
    }
    pushEnabled = shouldBeEnabled;
    sequencer.setSettingsFileProperty ("pushEnabled", pushEnabled);
    updatePushHardware();
}

SetupPanel::PushStatus ShepherdUI::getPushStatus() const
{
    SetupPanel::PushStatus status;
    status.enabled = pushEnabled;
    status.midiIn = pushMidiIn;
    status.midiOut = pushMidiOut;
    status.displaySupported = Push2Hardware::isDisplaySupported();
    if (pushHardware != nullptr)
    {
        status.midiInOpen = pushHardware->isMidiInputOpen();
        status.midiOutOpen = pushHardware->isMidiOutputOpen();
        status.display = pushHardware->getDisplayName();
        status.displayError = pushHardware->getDisplayError();
    }
    return status;
}

void ShepherdUI::updatePushHardware()
{
    if (! pushEnabled)
    {
        pushHardware.reset();  // Disconnects it from the device
        sequencer.setPushClockOutput ({});
    }
    else
    {
        // The Push's ports (its User port), if it is connected
        pushMidiIn = Push2Hardware::findPushPort (juce::MidiInput::getAvailableDevices());
        pushMidiOut = Push2Hardware::findPushPort (juce::MidiOutput::getAvailableDevices());
        if (pushHardware == nullptr)
        {
            pushHardware = std::make_unique<Push2Hardware> (push);
            pushHardware->onStatusChanged = [this]
            {
                if (auto* setup = dynamic_cast<SetupPanel*> (sheet.get()))
                    setup->refreshPush();
                update();
            };
        }
        pushHardware->setMidiPorts (pushMidiIn, pushMidiOut);
        sequencer.setPushClockOutput (pushMidiOut);
    }
    if (auto* setup = dynamic_cast<SetupPanel*> (sheet.get()))
        setup->refreshPush();
    update();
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
    const float metronomeVolume = sess.getProperty (ShepherdIDs::metronomeVolume, 0.0f);
    const double bpm = sess.getProperty (ShepherdIDs::bpm, 120.0);
    const int meter = sess.getProperty (ShepherdIDs::meter, 4);
    return {{
        { "TEMPO", juce::String (bpm, 1), ShepherdColours::white, (float) ((bpm - 10.0) / 290.0) },
        { "METER", juce::String (meter) + " beats", ShepherdColours::white, (float) (meter - 1) / 15.0f },
        { "FIXED LENGTH", fixedLength > 0 ? juce::String (fixedLength) + " bars" : juce::String ("Off"), ShepherdColours::white, (float) fixedLength / 16.0f },
        { "FIXED VELOCITY", fixedVelocity > 0 ? juce::String (fixedVelocity) : juce::String ("Off"), ShepherdColours::white, (float) juce::jmax (0, fixedVelocity) / 127.0f },
        { "METRONOME", metronomeOn ? "On" : "Off", metronomeOn ? ShepherdColours::green : ShepherdColours::white, metronomeOn ? 1.0f : 0.0f },
        { "METRO VOLUME", metronomeVolume <= -60.0f ? juce::String ("Silent") : juce::String (juce::roundToInt (metronomeVolume)) + " dB", ShepherdColours::white, (metronomeVolume + 60.0f) / 66.0f },
        { "SAVE SESSION", juce::String (saveSlot), ShepherdColours::orange, (float) saveSlot / 99.0f },
        { "LOAD SESSION", juce::String (loadSlot), ShepherdColours::orange, (float) loadSlot / 99.0f },
    }};
}

void ShepherdUI::knobIncrement (int knob, int increment)
{
    if (auto* editor = pushSheet())
    {
        const auto previousScene = getClipEditor()->getScene();
        editor->knobIncrement (knob, increment);
        if (const int scene = getClipEditor()->getScene(); scene != previousScene)
        {
            selectedScene = scene;
            showScene (scene);
        }
        update();
        return;
    }
    if (instrumentControlsActive())
    {
        instrumentKnobIncrement (knob, increment);
        update();
        return;
    }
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
}

void ShepherdUI::setupKnobIncrement (int knob, int increment)
{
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
        {
            // 1 dB a step, from -60 (silent) to +6
            const float volume = juce::jlimit (-60.0f, 6.0f, (float) juce::roundToInt ((float) sess.getProperty (ShepherdIDs::metronomeVolume, 0.0f)) + (float) increment);
            sequencer.performAction (ACTION_ADDRESS_METRONOME_SET_VOLUME, { juce::String (volume) });
            break;
        }
        case 6: saveSlot = juce::jlimit (0, 99, saveSlot + increment); break;
        case 7: loadSlot = juce::jlimit (0, 99, loadSlot + increment); break;
        default: break;
    }
    update();
}

void ShepherdUI::knobTapped (int knob)
{
    if (auto* editor = pushSheet())
    {
        editor->knobTapped (knob);
        update();
    }
}

juce::String ShepherdUI::getMasterKnobController (int knob) const
{
    return audioEngine != nullptr ? audioEngine->getMasterKnob (selectedTrack, knob) : juce::String();
}

std::array<PushDisplay::KnobInfo, 8> ShepherdUI::getAppKnobs() const
{
    // The selected track's master knobs, whatever is open (the clip editor has its own controls): the parameter
    // assigned to each (by default the first 8 of its instrument), with its name or the one given to the knob
    std::array<PushDisplay::KnobInfo, 8> knobInfo {};
    if (audioEngine == nullptr)
        return knobInfo;
    const auto colour = ShepherdColours::trackColour (selectedTrack);
    for (int k = 0; k < 8; ++k)
    {
        const auto controller = getMasterKnobController (k);
        if (controller.isEmpty())
            continue;  // Nothing assigned
        const auto info = TrackControllers::getInfo (*audioEngine, deviceDefinitions, selectedTrack, controller);
        if (! info.valid)
            continue;
        const auto name = audioEngine->getMasterKnobName (selectedTrack, k);
        knobInfo[(size_t) k] = { (name.isNotEmpty() ? name : info.name.toUpperCase()).substring (0, 16), info.valueText, colour, info.value };
    }
    return knobInfo;
}

void ShepherdUI::appKnobIncrement (int knob, int increment)
{
    const auto controller = getMasterKnobController (knob);
    if (controller.isEmpty())
        return;
    const auto info = TrackControllers::getInfo (*audioEngine, deviceDefinitions, selectedTrack, controller);
    if (! info.valid)
        return;
    const float step = info.numSteps > 1 ? 1.0f / (float) (info.numSteps - 1) : 0.01f;
    TrackControllers::setValue (*audioEngine, deviceDefinitions, selectedTrack, controller, info.value + step * (float) increment);
    update();
}

void ShepherdUI::showMasterKnobMenu (int knob)
{
    // Long press (or right click) on a knob at the top: assign a parameter to it, clear it, rename it, or start all of them
    // again
    if (audioEngine == nullptr)
        return;
    const int track = selectedTrack;
    const auto controller = getMasterKnobController (knob);
    const auto info = TrackControllers::getInfo (*audioEngine, deviceDefinitions, track, controller);
    const auto name = audioEngine->getMasterKnobName (track, knob);
    juce::PopupMenu menu;
    menu.addSectionHeader ("Macro " + juce::String (knob + 1) + (info.valid ? ": " + (name.isNotEmpty() ? name : info.name) : juce::String (" (nothing assigned)")));
    // The track's parameters (the one there: ticked)
    AssignMenus::Context context { *audioEngine, deviceDefinitions, state() };
    const auto parameters = AssignMenus::parameters (context, track, [controller] (const juce::String& c) { return c == controller; },
                                                     [this, track, knob] (const juce::String& chosen, const juce::String& chosenName)
    {
        audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_SET_MASTER_KNOB, track, { juce::String (knob), chosen });
        notify ("Macro " + juce::String (knob + 1) + ": " + chosenName);
        update();
    });
    if (parameters.items.empty())
        menu.addItem ("Assign parameter (add an instrument or effects)", false, false, nullptr);
    else
        menu.addSubMenu ("Assign parameter", parameters.toPopupMenu());
    menu.addItem ("Rename...", info.valid, false, [this, track, knob, current = name.isNotEmpty() ? name : info.name]
    {
        auto* window = new juce::AlertWindow ("Rename knob " + juce::String (knob + 1), "The name shown above its value (empty: the parameter's)", juce::MessageBoxIconType::NoIcon);
        window->addTextEditor ("name", current, "Name");
        window->addButton ("Rename", 1, juce::KeyPress (juce::KeyPress::returnKey));
        window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        window->enterModalState (true, juce::ModalCallbackFunction::create ([this, safe = juce::Component::SafePointer<ShepherdUI> (this), window, track, knob] (int result)
        {
            if (safe == nullptr || result != 1)
                return;
            audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_SET_MASTER_KNOB_NAME, track, { juce::String (knob), window->getTextEditorContents ("name").trim() });
            update();
        }), true);
    });
    menu.addItem ("Clear assignment", controller.isNotEmpty(), false, [this, track, knob]
    {
        audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_SET_MASTER_KNOB, track, { juce::String (knob), "" });
        notify ("Macro " + juce::String (knob + 1) + ": nothing assigned");
        update();
    });
    menu.addSeparator();
    menu.addItem ("Reset all knobs (the first 8 parameters)", [this, track]
    {
        audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_RESET_MASTER_KNOBS, track);
        update();
    });
    showMenu (menu, knobs[(size_t) knob].getBounds());
}

void ShepherdUI::appKnobTapped (int)
{
    // The instrument's knobs: nothing on a tap
}

bool ShepherdUI::keyPressed (const juce::KeyPress& key)
{
    if (auto* editor = getClipEditor(); editor != nullptr && editor->handleKey (key))
        return true;  // Its selected notes, Cmd+A
    if (key != juce::KeyPress::backspaceKey && key != juce::KeyPress::deleteKey)
        return false;
    latchedModifier = latchedModifier == Modifier::clear ? Modifier::none : Modifier::clear;
    if (latchedModifier == Modifier::clear)
        notify ("Select a clip to delete");
    update();
    return true;
}

void ShepherdUI::undo()
{
    notify ((bool) action (ACTION_ADDRESS_SESSION_UNDO).result["done"] ? "Undo" : "Nothing to undo");
    if (sheet != nullptr)
        sheet->update();
    update();
}

void ShepherdUI::redo()
{
    notify ((bool) action (ACTION_ADDRESS_SESSION_REDO).result["done"] ? "Redo" : "Nothing to redo");
    if (sheet != nullptr)
        sheet->update();
    update();
}

juce::String ShepherdUI::sessionTitle() const
{
    // Its name (its folder's; a session not saved yet: "New", or the name of the old session's file it was loaded from),
    // with a dot if it was modified since it was loaded or saved
    const auto name = session().getProperty (ShepherdIDs::name).toString();
    auto title = sequencer.getCurrentSessionName().isNotEmpty() ? sequencer.getCurrentSessionName() : name.isNotEmpty() ? name : juce::String ("New");
    if (sequencer.isSessionModified())
        title = juce::String (juce::CharPointer_UTF8 ("\xe2\x97\x8f ")) + title;
    return title;
}

void ShepherdUI::saveSession (const juce::File& file)
{
    if (audioEngine != nullptr)
        audioEngine->storePluginStates();
    if (action (ACTION_ADDRESS_SESSION_SAVE, { file.getFullPathName() }).isOk())
        notify ("Saved session " + file.getFileNameWithoutExtension());
}

void ShepherdUI::loadSession (const juce::File& file)
{
    auto load = [safe = juce::Component::SafePointer<ShepherdUI> (this), file]
    {
        if (safe == nullptr)
            return;
        if (safe->action (ACTION_ADDRESS_SESSION_LOAD, { file.getFullPathName() }).isOk())
            safe->notify ("Loaded session " + file.getFileNameWithoutExtension());
    };
    // Stop the current session first (as the Stop button), and load once the audio thread has stopped its clips and
    // sent their note offs (the instruments' releases fade during the wait)
    if ((bool) session().getProperty (ShepherdIDs::playing, false))
    {
        sequencer.performAction (ACTION_ADDRESS_TRANSPORT_STOP, {});
        juce::Timer::callAfterDelay (250, load);
        return;
    }
    load();
}

void ShepherdUI::toggleSetup()
{
    if (isSetupOpen())
    {
        closeSheet();
        update();
        return;
    }
    showSheet (std::make_unique<SetupPanel> (makeSetupCallbacks()));
    page = Page::setup;
    update();
}

SetupPanel::Callbacks ShepherdUI::makeSetupCallbacks()
{
    SetupPanel::Callbacks callbacks;
    callbacks.getSessions = [this]
    {
       #if JUCE_IOS
        // All the sessions in the sessions folder ("<name>/<name>.xml")
        juce::Array<juce::File> files;
        for (const auto& folder : sequencer.getSessionsFolder().findChildFiles (juce::File::findDirectories, false))
            if (const auto file = folder.getChildFile (folder.getFileName() + ".xml"); file.existsAsFile())
                files.add (file);
        return files;
       #else
        return sequencer.getRecentSessions();
       #endif
    };
    callbacks.getSessionsFolder = [this] { return sequencer.getSessionsFolder(); };
    callbacks.getCurrentSession = [this] { return sequencer.getSessionFile(); };
    callbacks.sessionFileFor = [this] (const juce::String& nameOrPath) { return sequencer.sessionFileFor (nameOrPath); };
    callbacks.saveSession = [this] (const juce::File& file) { saveSession (file); };
    callbacks.loadSession = [this] (const juce::File& file) { loadSession (file); };
    callbacks.forgetSession = [this] (const juce::File& file) { sequencer.forgetRecentSession (file); };
    callbacks.newSession = [this]
    {
        // As many tracks as the current one, and the default scenes
        const auto tracks = ShepherdModel::getTracks (state());
        const int numTracks = juce::jmax (1, (int) tracks.size());
        action (ACTION_ADDRESS_SESSION_NEW, { juce::String (numTracks), juce::String (DEFAULT_NUM_SCENES) });
        notify ("New session");
    };
    callbacks.getHardwareDevices = [this] { return sequencer.getHardwareDeviceDefinitions(); };
    callbacks.setHardwareDevices = [this] (const juce::var& definitions, const std::map<juce::String, juce::String>& renamed)
    {
        auto* renamedObject = new juce::DynamicObject();
        for (const auto& [oldName, newName] : renamed)
            renamedObject->setProperty (oldName, newName);
        auto* json = new juce::DynamicObject();
        json->setProperty ("devices", definitions);
        json->setProperty ("renamed", juce::var (renamedObject));
        const bool saved = action (ACTION_ADDRESS_DEVICE_SET_HARDWARE_DEVICES, { juce::JSON::toString (juce::var (json), true) }).isOk();
        update();
        return saved;
    };
    callbacks.getAudioDeviceNode = [this] { return audioEngine != nullptr ? state().getChildWithName (ShepherdIDs::AUDIO_DEVICE) : juce::ValueTree(); };
    callbacks.setAudioDevice = [this] (const juce::var& setup)
    {
        const auto result = sequencer.performAction (ACTION_ADDRESS_AUDIO_SET_DEVICE, { juce::JSON::toString (setup, true) });
        return result.isError() ? result.error : juce::String();
    };
    callbacks.getFreesound = [this] { return freesound.get(); };
    callbacks.getDefinitionNames = [this]
    {
        juce::StringArray names;
        for (const auto& definition : deviceDefinitions->getAll())
            names.add (definition.name);
        names.sortNatural();
        return names;
    };
    callbacks.getDefinitionChoice = [this] (const juce::String& device) { return deviceDefinitions->getAssignedName (device); };
    callbacks.setDefinitionChoice = [this] (const juce::String& oldName, const juce::String& device, const juce::String& choice)
    {
        action (ACTION_ADDRESS_DEVICE_SET_DEFINITION_CHOICE, { device, choice, oldName });
        update();
    };
    callbacks.editDefinition = [this] (const juce::String& device) { showDefinitionEditor (device); };
    callbacks.getPushStatus = [this] { return getPushStatus(); };
    callbacks.setPushEnabled = [this] (bool enabled) { setPushEnabled (enabled); };

    callbacks.getDefinitionInUse = [this] (const juce::String& device)
    {
        const auto& definition = deviceDefinitions->forDevice (device);
        return definition.isGeneric() ? juce::String ("generic CCs") : definition.name + " controls";
    };
    return callbacks;
}

ShepherdUI::Modifier ShepherdUI::activeModifier() const
{
    // Buttons being held, then the latched one
    if (recordButton.isPressed()) return Modifier::record;
    if (quantizeButton.isPressed()) return Modifier::quantize;
    return latchedModifier;
}

void ShepherdUI::modifierUsed()
{
    if (recordButton.isPressed() || quantizeButton.isPressed())
        modifierUsedWhileHeld = true;
    else
        latchedModifier = Modifier::none;
}

void ShepherdUI::tapTempo()
{
    // The tempo of the last taps (as the Python controller)
    const double now = nowSeconds();
    if (! tapTempoTimes.empty() && now - tapTempoTimes.back() >= 2.0)
        tapTempoTimes.clear();  // A new series of taps
    tapTempoTimes.push_back (now);
    if (tapTempoTimes.size() > 4)
        tapTempoTimes.erase (tapTempoTimes.begin());
    if (tapTempoTimes.size() >= 3)
    {
        const double bpm = 60.0 * (double) (tapTempoTimes.size() - 1) / (tapTempoTimes.back() - tapTempoTimes.front());
        if (bpm >= 30.0 && bpm <= 300.0)
        {
            sequencer.performAction (ACTION_ADDRESS_TRANSPORT_SET_BPM, { juce::String ((int) bpm) });
            notify ("Tempo: " + juce::String ((int) bpm) + " bpm");
        }
    }
}

namespace
{
    /** The tempo popup (tap the tempo or the meter): the tempo with -10, -1, +1 and +10, a big Tap button, and the
        meter (beats per bar) with - and +. */
    class TempoPopup : public juce::Component,
                       private juce::Timer
    {
    public:
        TempoPopup (std::function<double()> getBpmToUse, std::function<void (double)> setBpmToUse, std::function<void()> tapToUse,
                    std::function<int()> getMeterToUse, std::function<void (int)> setMeterToUse)
            : getBpm (std::move (getBpmToUse)), setBpm (std::move (setBpmToUse)), tap (std::move (tapToUse)),
              getMeter (std::move (getMeterToUse)), setMeter (std::move (setMeterToUse))
        {
            meterTitle.setText ("Meter", juce::dontSendNotification);
            meterTitle.setFont (juce::Font (juce::FontOptions (17.0f)));
            meterTitle.setColour (juce::Label::textColourId, ShepherdColours::dimText);
            meterValue.setJustificationType (juce::Justification::centred);
            meterValue.setFont (juce::Font (juce::FontOptions (24.0f, juce::Font::bold)));
            meterValue.setColour (juce::Label::textColourId, ShepherdColours::white);
            addAndMakeVisible (meterTitle);
            addAndMakeVisible (meterValue);
            for (const auto& [button, step] : { std::make_pair (&meterMinus, -1), std::make_pair (&meterPlus, 1) })
            {
                button->onTap = [this, step = step] { setMeter (juce::jlimit (1, 16, getMeter() + step)); refresh(); };
                addAndMakeVisible (button);
            }
            value.setJustificationType (juce::Justification::centred);
            value.setFont (juce::Font (juce::FontOptions (30.0f, juce::Font::bold)));
            value.setColour (juce::Label::textColourId, ShepherdColours::white);
            addAndMakeVisible (value);
            const std::pair<LedButton*, double> steps[] = { { &minus10, -10.0 }, { &minus1, -1.0 }, { &plus1, 1.0 }, { &plus10, 10.0 } };
            for (const auto& [button, step] : steps)
            {
                button->onTap = [this, step = step] { setBpm (juce::jlimit (10.0, 300.0, std::round (getBpm()) + step)); refresh(); };
                addAndMakeVisible (button);
            }
            // On press (not release), so that the taps are in time
            tapButton.onPressedChanged = [this] (bool pressed) { if (pressed) { tap(); refresh(); } };
            tapButton.setLed (ShepherdColours::grayLight.darker (0.5f));
            addAndMakeVisible (tapButton);
            setSize (320, 266);
            refresh();
            startTimerHz (10);
        }

        void resized() override
        {
            auto b = getLocalBounds().reduced (8);
            value.setBounds (b.removeFromTop (44));
            b.removeFromTop (6);
            auto row = b.removeFromTop (48);
            const int width = (row.getWidth() - 3 * 6) / 4;
            for (auto* button : { &minus10, &minus1, &plus1, &plus10 })
            {
                button->setBounds (row.removeFromLeft (width));
                row.removeFromLeft (6);
            }
            b.removeFromTop (8);
            auto meterRow = b.removeFromBottom (48);
            b.removeFromBottom (10);
            tapButton.setBounds (b);
            meterTitle.setBounds (meterRow.removeFromLeft (70));
            meterPlus.setBounds (meterRow.removeFromRight (64));
            meterRow.removeFromRight (6);
            meterMinus.setBounds (meterRow.removeFromLeft (64));
            meterValue.setBounds (meterRow);
        }

    private:
        void timerCallback() override { refresh(); }
        void refresh()
        {
            value.setText (juce::String (getBpm(), 1) + " BPM", juce::dontSendNotification);
            meterValue.setText (juce::String (getMeter()) + "/4", juce::dontSendNotification);
        }

        std::function<double()> getBpm;
        std::function<void (double)> setBpm;
        std::function<void()> tap;
        std::function<int()> getMeter;
        std::function<void (int)> setMeter;
        juce::Label value, meterTitle, meterValue;
        LedButton meterMinus { "-" }, meterPlus { "+" };
        LedButton minus10 { "-10" }, minus1 { "-1" }, plus1 { "+1" }, plus10 { "+10" }, tapButton { "Tap" };
    };
}

void ShepherdUI::showTempoPopup()
{
    auto popup = std::make_unique<TempoPopup> ([this] { return (double) session().getProperty (ShepherdIDs::bpm, 120.0); },
                                               [this] (double bpm) { sequencer.performAction (ACTION_ADDRESS_TRANSPORT_SET_BPM, { juce::String (bpm) }); },
                                               [this] { tapTempo(); },
                                               [this] { return (int) session().getProperty (ShepherdIDs::meter, 4); },
                                               [this] (int meter) { sequencer.performAction (ACTION_ADDRESS_TRANSPORT_SET_METER, { juce::String (meter) }); });
    juce::CallOutBox::launchAsynchronously (std::move (popup), tempoLabel.getBounds().getUnion (meterLabel.getBounds()), this);
}

void ShepherdUI::showMenu (MenuModel& menu, juce::Rectangle<int> target)
{
    // On the Push if it was asked from it, otherwise on the screen
    if (actingFromPush)
        openPushPage (std::make_unique<MenuPage> (menu));
    else
    {
        auto popup = menu.toPopupMenu();
        showMenu (popup, target);
    }
}

MenuModel ShepherdUI::makePresetMenu (int track, const juce::String& effectUuid, const juce::String& skipName)
{
    MenuModel menu;
    auto& engine = *audioEngine;
    const auto folder = engine.getUserPresetsFolder (track, effectUuid);
    const auto title = folder.getFileName().fromFirstOccurrenceOf ("Shepherd - ", false, false);
    menu.addSectionHeader ((title.isNotEmpty() ? title : folder.getFileName()) + " presets");
    const auto trackUuid = ShepherdModel::getTracks (state())[(size_t) track].getProperty (ShepherdIDs::uuid).toString();
    // The actions are sent to the track and effect by uuid (the track may have moved when they run)
    auto run = [this, trackUuid, effectUuid] (const juce::String& address, juce::StringArray arguments)
    {
        const int index = sequencer.getTrackIndexWithUUID (trackUuid);
        arguments.insert (0, effectUuid);
        const auto result = index >= 0 ? audioEngine->performTrackAction (address, index, arguments) : ActionResult::fail ("The track was removed");
        if (! result.isOk())
            notify (result.error);
    };
    const auto factory = engine.getFactoryPresets (track, effectUuid);
    const int current = engine.getFactoryPreset (track, effectUuid);
    const bool modified = engine.isPresetModified (track, effectUuid);
    for (int i = 0; i < factory.size(); ++i)
        if (factory[i] != skipName || skipName.isEmpty())
            menu.addItem (factory[i] + (i == current && modified ? " *" : ""), true, i == current,
                          [run, i] { run (ACTION_ADDRESS_TRACK_SET_PLUGIN_PROGRAM, { juce::String (i) }); });
    const auto user = engine.getUserPresets (track, effectUuid);
    const auto chosen = engine.getUserPreset (track, effectUuid);
    if (! user.isEmpty())
    {
        menu.addSectionHeader ("User presets");
        for (const auto& name : user)
            menu.addItem (name + (name == chosen && modified ? " *" : ""), true, name == chosen,
                          [run, name] { run (ACTION_ADDRESS_TRACK_LOAD_PRESET, { name }); });
    }
    menu.addSeparator();
    // Save: a new preset (replacing one of the same name, if confirmed), or the chosen one
    menu.addItem ("Save as new preset...", [this, run, user, suggestion = engine.getPresetLabel (track, effectUuid).upToLastOccurrenceOf (" *", false, false)]
    {
        askText ("Save preset", suggestion.isNotEmpty() ? suggestion : "My preset", {}, [this, run, user] (const juce::String& name)
        {
            if (name.isEmpty())
                return;
            if (user.contains (name))
                askConfirmation ("Replace preset", "There is already a preset " + name + ". Replace it?", "Replace",
                                 [run, name] { run (ACTION_ADDRESS_TRACK_SAVE_PRESET, { name }); });
            else
                run (ACTION_ADDRESS_TRACK_SAVE_PRESET, { name });
        });
    });
    if (chosen.isNotEmpty())
    {
        menu.addItem ("Save to \"" + chosen + "\"", true, false, modified ? std::function<void()> ([run, chosen] { run (ACTION_ADDRESS_TRACK_SAVE_PRESET, { chosen }); }) : nullptr);
        menu.addItem ("Rename \"" + chosen + "\"...", [this, run, chosen]
        {
            askText ("Rename preset", chosen, {}, [run, chosen] (const juce::String& name)
            {
                if (name.isNotEmpty() && name != chosen)
                    run (ACTION_ADDRESS_TRACK_RENAME_PRESET, { chosen, name });
            });
        });
        menu.addItem ("Delete \"" + chosen + "\"...", [this, run, chosen]
        {
            askConfirmation ("Delete preset", "Delete the preset " + chosen + "? It can't be undone.", "Delete",
                             [run, chosen] { run (ACTION_ADDRESS_TRACK_DELETE_PRESET, { chosen }); });
        });
    }
    return menu;
}

void ShepherdUI::showPresetMenu (int track, const juce::String& effectUuid, juce::Rectangle<int> target)
{
    auto menu = makePresetMenu (track, effectUuid);
    showMenu (menu, getLocalArea (nullptr, target));
}

void ShepherdUI::askConfirmation (const juce::String& title, const juce::String& message, const juce::String& button, std::function<void()> onConfirmed,
                                  std::function<void()> onCancelled)
{
    // On the Push if it was asked from it (a menu of two), otherwise on the screen
    if (actingFromPush)
    {
        MenuModel menu;
        menu.addSectionHeader (title);
        menu.addItem ("Cancel", [onCancelled] { if (onCancelled) onCancelled(); });
        menu.addItem (button, std::move (onConfirmed));
        openPushPage (std::make_unique<MenuPage> (menu, message));
        return;
    }
    juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::NoIcon).withTitle (title)
                                      .withMessage (message).withButton (button, 1).withButton ("Cancel", 0),
                                  [onConfirmed, onCancelled] (int result)
                                  {
                                      if (result == 1 && onConfirmed)
                                          onConfirmed();
                                      else if (result != 1 && onCancelled)
                                          onCancelled();
                                  });
}

void ShepherdUI::askText (const juce::String& title, const juce::String& initial, const juce::StringArray& suggestions,
                          std::function<void (const juce::String&)> onDone, bool plainCharacters, std::function<void()> onCancelled)
{
    // On the Push if it was asked from it, otherwise on the screen
    if (actingFromPush)
    {
        auto textPage = std::make_unique<TextPage> (title, initial, suggestions, std::move (onDone), plainCharacters);
        textPage->onCancel = std::move (onCancelled);
        textPage->isShiftHeld = [this] { return push.isButtonPressed (Push2::shift); };
        openPushPage (std::move (textPage));
        return;
    }
    auto* window = new juce::AlertWindow (title, {}, juce::MessageBoxIconType::NoIcon);
    window->addTextEditor ("text", initial);
    window->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    window->enterModalState (true, juce::ModalCallbackFunction::create ([window, onDone, onCancelled] (int result)
    {
        if (result == 1 && onDone)
            onDone (window->getTextEditorContents ("text").trim());
        else if (result != 1 && onCancelled)
            onCancelled();
    }), true);
}

void ShepherdUI::stopSceneClips (int scene)
{
    const auto all = ShepherdModel::getTracks (state());
    for (int t = 0; t < (int) all.size(); ++t)
    {
        const auto clip = ClipInfo::fromState (ShepherdModel::getClip (state(), t, scene));
        if (clip.playing || clip.cuedToPlay)
            clipAction (ACTION_ADDRESS_CLIP_STOP, t, scene);
    }
}

void ShepherdUI::stopTrackClips (int track)
{
    const auto tracks = ShepherdModel::getTracks (state());
    if (! juce::isPositiveAndBelow (track, (int) tracks.size()))
        return;
    const auto clips = ShepherdModel::getClips (tracks[(size_t) track]);
    for (int s = 0; s < (int) clips.size(); ++s)
    {
        const auto clip = ClipInfo::fromState (clips[(size_t) s]);
        if (clip.playing || clip.cuedToPlay)
            clipAction (ACTION_ADDRESS_CLIP_STOP, track, s);
    }
}

void ShepherdUI::clearSceneClips (int scene)
{
    askConfirmation ("Clear scene", "Clear the clips of scene " + juce::String (scene + 1) + "?", "Clear",
                     [safe = juce::Component::SafePointer<ShepherdUI> (this), scene]
    {
        if (safe == nullptr)
            return;
        const auto all = ShepherdModel::getTracks (safe->state());
        for (int t = 0; t < (int) all.size(); ++t)
            if (! ClipInfo::fromState (ShepherdModel::getClip (safe->state(), t, scene)).isEmpty())
                safe->clipAction (ACTION_ADDRESS_CLIP_CLEAR, t, scene);
        safe->notify ("Cleared scene " + juce::String (scene + 1));
    });
}

void ShepherdUI::showMenu (juce::PopupMenu& menu, juce::Rectangle<int> target)
{
    ShepherdMenus::show (menu, juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (target)).withParentComponent (this));
}

void ShepherdUI::showClipMenu (int track, int scene)
{
    const auto clipState = ShepherdModel::getClip (state(), track, scene);
    if (! clipState.isValid())
        return;
    const auto clip = ClipInfo::fromState (clipState);
    const auto name = juce::String (track + 1) + "-" + juce::String (scene + 1);
    const bool hasNotes = ! clip.isEmpty();
    MenuModel menu;
    menu.addSectionHeader ("Clip " + name);
    const bool playing = clip.playing || clip.cuedToPlay;
    menu.addItem (playing ? "Stop" : "Play", [this, track, scene] { clipAction (ACTION_ADDRESS_CLIP_PLAY_STOP, track, scene); });
    menu.addItem ("Edit", [this, track, scene] { openClipEditor (track, scene); });
    menu.addItem (clip.recording || clip.cuedToRecord ? "Stop recording" : "Record", [this, track, scene]
    {
        toggleClipRecording (track, scene);
        update();
    });
    menu.addSeparator();
    menu.addItem ("Double", hasNotes && ! clip.frozen, false, [this, track, scene, name] { clipAction (ACTION_ADDRESS_CLIP_DOUBLE, track, scene); notify ("Doubled clip: " + name); });
    MenuModel quantize;
    const std::pair<double, const char*> steps[] = { { 0.0, "No quantization" }, { 0.25, "16th notes" }, { 0.5, "8th notes" }, { 1.0, "4th notes" } };
    for (const auto& [step, label] : steps)
    {
        const juce::String text (label);
        quantize.addItem (text, true, clip.quantizationStep == step, [this, track, scene, name, step = step, text]
        {
            clipAction (ACTION_ADDRESS_CLIP_QUANTIZE, track, scene, { juce::String (step) });
            notify ("Quantized clip " + name + ": " + text.toLowerCase());
        });
    }
    menu.addSubMenu ("Quantize", quantize, hasNotes && ! clip.frozen);
    if (audioEngine != nullptr && ! audioEngine->isAudioTrack (track))  // Audio clips are as frozen ones already
        menu.addItem (clip.freezing ? "Cancel freezing" : clip.frozen ? "Unfreeze" : "Freeze", clip.frozen || clip.freezing || hasNotes, false,
                      [this, track, scene] { toggleFreeze (track, scene); });
    menu.addItem ("Undo", [this, track, scene, name] { clipAction (ACTION_ADDRESS_CLIP_UNDO, track, scene); notify ("Undo clip: " + name); });
    menu.addSeparator();
    menu.addItem ("Cut", hasNotes && ! clip.recording && ! clip.cuedToRecord, false, [this, track, scene, name]
    {
        clipAction (ACTION_ADDRESS_CLIP_COPY, track, scene);
        clipAction (ACTION_ADDRESS_CLIP_CLEAR, track, scene);
        notify ("Cut clip: " + name);
    });
    menu.addItem ("Copy", hasNotes, false, [this, track, scene, name] { if (clipAction (ACTION_ADDRESS_CLIP_COPY, track, scene).isOk()) notify ("Copied clip: " + name); });
    menu.addItem ("Paste", sequencer.hasCopiedClip() && ! clip.recording && ! clip.cuedToRecord, false, [this, track, scene, name]
    {
        if (clipAction (ACTION_ADDRESS_CLIP_PASTE, track, scene).isOk())
            notify ("Pasted clip: " + name);
    });
    menu.addItem ("Clear", hasNotes, false, [this, track, scene, name] { clipAction (ACTION_ADDRESS_CLIP_CLEAR, track, scene); notify ("Cleared clip: " + name); });
    showMenu (menu, grid.padBounds (track, juce::jlimit (0, 7, scene - firstScene)).toNearestInt() + grid.getPosition());
}

void ShepherdUI::moveClip (int fromTrack, int fromScene, int toTrack, int toScene, bool copy)
{
    // As cut and paste (copy: copy and paste), without changing what is copied
    const auto from = ClipInfo::fromState (ShepherdModel::getClip (state(), fromTrack, fromScene));
    const auto toState = ShepherdModel::getClip (state(), toTrack, toScene);
    if (! toState.isValid() || from.isEmpty())
        return;
    const auto to = ClipInfo::fromState (toState);
    const auto fromName = juce::String (fromTrack + 1) + "-" + juce::String (fromScene + 1);
    const auto toName = juce::String (toTrack + 1) + "-" + juce::String (toScene + 1);
    if (to.recording || to.cuedToRecord || (! copy && (from.recording || from.cuedToRecord)))
    {
        notify ("Can't move a clip that records, or into one");
        return;
    }
    const auto toTrackUuid = ShepherdModel::getTracks (state())[(size_t) toTrack].getProperty (ShepherdIDs::uuid).toString();
    if (! clipAction (ACTION_ADDRESS_CLIP_COPY_TO, fromTrack, fromScene, { toTrackUuid, toState.getProperty (ShepherdIDs::uuid).toString() }).isOk())
        return;
    if (! copy)
        clipAction (ACTION_ADDRESS_CLIP_CLEAR, fromTrack, fromScene);
    notify ((copy ? "Copied clip " : "Moved clip ") + fromName + " to " + toName);
    if (auto* editor = getClipEditor())
        editor->update();
}

void ShepherdUI::toggleFreeze (int track, int scene, bool confirmed)
{
    // Freezing: the clip plays (if it isn't) and its instrument is recorded for one cycle; frozen: it plays MIDI again
    const auto clipState = ShepherdModel::getClip (state(), track, scene);
    if (audioEngine == nullptr || ! clipState.isValid())
        return;
    if (audioEngine->isAudioTrack (track))
    {
        notify ("Audio clips can't be frozen (they play audio already)");
        return;
    }
    const auto clip = ClipInfo::fromState (clipState);
    const auto name = juce::String (track + 1) + "-" + juce::String (scene + 1);
    if (clip.freezing)
    {
        if (clipAction (ACTION_ADDRESS_CLIP_CANCEL_FREEZE, track, scene).isOk())
            notify ("Cancelled freezing clip: " + name);
    }
    else if (clip.frozen)
    {
        if (clipAction (ACTION_ADDRESS_CLIP_UNFREEZE, track, scene).isOk())
            notify ("Unfrozen clip: " + name);
    }
    else if (clip.isEmpty())
    {
        notify ("The clip is empty");
    }
    else if (clip.polymeter && ! confirmed && clip.playLength > 32.0 * juce::jmax (1, (int) ShepherdModel::getSession (state()).getProperty (ShepherdIDs::meter, 4)))
    {
        // A long polymeter cycle: freezing it plays all of it
        const double bars = clip.playLength / juce::jmax (1, (int) ShepherdModel::getSession (state()).getProperty (ShepherdIDs::meter, 4));
        askConfirmation ("Freeze clip " + name, "The clip is " + juce::String (bars, bars == std::round (bars) ? 0 : 1) + " bars long (its polymeter cycle): "
                         "freezing it plays all of it, which will take a long time. A maximum length makes it shorter.", "Freeze",
                         [safe = juce::Component::SafePointer<ShepherdUI> (this), track, scene]
        {
            if (safe != nullptr)
                safe->toggleFreeze (track, scene, true);
        });
    }
    else if (! clipAction (ACTION_ADDRESS_CLIP_FREEZE, track, scene).isError())  // Plays the clip (and the transport) if needed
    {
        // (The other tracks' modulators that move this track's parameters are in the frozen audio as they move now)
        const bool modulatedFromOthers = audioEngine != nullptr && audioEngine->isModulatedByOtherTracks (track);
        notify ("Freezing clip " + name + ": one cycle" + (modulatedFromOthers ? " (with the modulation from other tracks as it plays now)" : ""));
    }
}

void ShepherdUI::showTrackMenu (int track)
{
    const auto tracks = ShepherdModel::getTracks (state());
    if (! juce::isPositiveAndBelow (track, (int) tracks.size()))
        return;
    const bool monitoring = tracks[(size_t) track].getProperty (ShepherdIDs::inputMonitoring, false);
    MenuModel menu;
    const auto name = tracks[(size_t) track].getProperty (ShepherdIDs::name).toString();
    menu.addSectionHeader ((name.isNotEmpty() ? name : "Track " + juce::String (track + 1)) + (actingFromPush ? ": settings" : ""));
    if (actingFromPush && audioEngine != nullptr)
    {
        // On the Push (Shift + track button, a panel of Track view): its source and MPE too
        menu.addItem ("Source", [this, track] { DevicePage::showSourceMenu (*this, track); });
        menu.items.back().keepOpen = true;
        const auto source = TrackControllers::sourceOf (*audioEngine, track);
        if (source == "plugin")
        {
            const bool mpe = audioEngine->getInstrumentMpe (track);
            menu.addItem ("MPE", true, mpe, [this, track, mpe] { audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_SET_INSTRUMENT_MPE, track, { mpe ? "0" : "1" }); });
        }
        else if (const auto device = tracks[(size_t) track].getProperty (ShepherdIDs::outputHardwareDeviceName).toString(); source == "device" && device.isNotEmpty())
        {
            const bool mpe = sequencer.isOutputDeviceMpe (device);
            menu.addItem ("MPE (" + device + ")", true, mpe, [this, device, mpe] { sequencer.performAction (ACTION_ADDRESS_DEVICE_SET_MPE, { device, mpe ? "0" : "1" }); });
        }
    }
    else
        menu.addItem ("Open track panel", [this, track] { selectTrack (track); openTrackPanel (track); });
    menu.addItem ("Rename...", [this, track] { renameTrack (track); });
    menu.items.back().keepOpen = true;
    menu.addItem ("Input monitoring", true, monitoring, [this, track] { trackButtons[(size_t) track].onLongPress(); });
    if (! actingFromPush && audioEngine != nullptr)
    {
        const auto slot = audioEngine->getInstrumentSlot (track);
        const bool hasPlugin = audioEngine->getTrackAudioState (track, false).getProperty (TrackAudioIDs::source).toString() == "plugin"
                               && slot != nullptr && slot->instance != nullptr;
        menu.addItem ("Show plugin UI", hasPlugin, false, [this, track, slot]
        {
            showPluginEditor (slot, "Track " + juce::String (track + 1) + ": " + slot->description.name);
        });
    }
    {
        // The keyboard layout that the track uses (the Keys button shows it when the track is selected)
        MenuModel layouts;
        const auto current = tracks[(size_t) track].getProperty (ShepherdIDs::keyboardLayout).toString();
        const std::pair<const char*, const char*> options[] = { { "", "None (the last one used)" }, { "keys", "Piano" }, { "4x4", "4x4 pads" }, { "grid", "Grid" } };
        for (const auto& [id, label] : options)
            layouts.addItem (label, true, current == id, [this, track, id = juce::String (id), label = juce::String (label)]
            {
                if (! trackAction (ACTION_ADDRESS_TRACK_SET_KEYBOARD_LAYOUT, track, { id }).isOk())  // Saved with the session
                    return;
                if (track == selectedTrack)
                    applyTrackKeyboardLayout();
                notify ("Track " + juce::String (track + 1) + " keyboard: " + label);
            });
        menu.addSubMenu ("Keyboard layout", layouts);
    }
    showMenu (menu, trackButtons[(size_t) track].getBounds());
}

void ShepherdUI::renameTrack (int track)
{
    const auto tracks = ShepherdModel::getTracks (state());
    if (! juce::isPositiveAndBelow (track, (int) tracks.size()))
        return;
    auto trackState = tracks[(size_t) track];
    if (actingFromPush)
    {
        const auto current = trackState.getProperty (ShepherdIDs::name).toString();
        askText ("Rename track " + juce::String (track + 1), current.isNotEmpty() ? current : "Track " + juce::String (track + 1), { "Track " + juce::String (track + 1) },
                 [safe = juce::Component::SafePointer<ShepherdUI> (this), track] (const juce::String& name)
        {
            if (safe != nullptr && name.isNotEmpty())
                safe->trackAction (ACTION_ADDRESS_TRACK_SET_NAME, track, { name });
        });
        return;
    }
    auto* window = new juce::AlertWindow ("Rename track", {}, juce::MessageBoxIconType::NoIcon);
    const auto current = trackState.getProperty (ShepherdIDs::name).toString();
    window->addTextEditor ("name", current.isNotEmpty() ? current : "Track " + juce::String (track + 1), "Name");
    window->addButton ("Rename", 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    window->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<ShepherdUI> (this), window, track] (int result)
    {
        if (safe == nullptr || result != 1)
            return;
        const auto name = window->getTextEditorContents ("name").trim();
        if (name.isNotEmpty())
            safe->trackAction (ACTION_ADDRESS_TRACK_SET_NAME, track, { name });  // Saved with the session
        safe->update();
    }), true);
}

void ShepherdUI::renameScene (int scene)
{
    if (actingFromPush)
    {
        const auto current = sequencer.getSceneName (scene);
        askText ("Rename scene " + juce::String (scene + 1), current.isNotEmpty() ? current : "Scene " + juce::String (scene + 1),
                 { "Scene " + juce::String (scene + 1), "Intro", "Verse", "Chorus", "Bridge", "Break", "Drop", "Outro" },
                 [safe = juce::Component::SafePointer<ShepherdUI> (this), scene] (juce::String name)
        {
            if (safe == nullptr)
                return;
            if (name == "Scene " + juce::String (scene + 1))
                name = {};
            safe->action (ACTION_ADDRESS_SCENE_SET_NAME, { juce::String (scene), name });
        });
        return;
    }
    auto* window = new juce::AlertWindow ("Rename scene", {}, juce::MessageBoxIconType::NoIcon);
    const auto current = sequencer.getSceneName (scene);
    window->addTextEditor ("name", current.isNotEmpty() ? current : "Scene " + juce::String (scene + 1), "Name");
    window->addButton ("Rename", 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    window->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<ShepherdUI> (this), window, scene] (int result)
    {
        if (safe == nullptr || result != 1)
            return;
        auto name = window->getTextEditorContents ("name").trim();
        if (name == "Scene " + juce::String (scene + 1))
            name = {};  // The default name
        safe->action (ACTION_ADDRESS_SCENE_SET_NAME, { juce::String (scene), name });  // Saved with the session
        safe->update();
    }), true);
}

void ShepherdUI::showSessionRecordMenu()
{
    if (audioEngine == nullptr)
        return;
    auto& recorder = audioEngine->getSessionRecorder();
    juce::PopupMenu menu;
    menu.addSectionHeader ("Session recording");
    const bool armed = recorder.isArmed();
    menu.addItem (armed ? "Stop recording (disarm)" : "Arm (records while the session plays)", [this, armed]
    {
        sequencer.performAction (ACTION_ADDRESS_RECORDING_ARM, { armed ? "0" : "1" });
    });
    menu.addItem ("Include multitrack (a file per track)", true, recorder.isMultitrack(), [this, multitrack = recorder.isMultitrack()]
    {
        sequencer.performAction (ACTION_ADDRESS_RECORDING_SET_MULTITRACK, { multitrack ? "0" : "1" });
    });
    menu.addSeparator();
    const auto folder = recorder.getFolder();
    menu.addItem ("Folder: " + folder.getFullPathName(), false, false, nullptr);
   #if ! JUCE_IOS
    menu.addItem ("Choose folder...", [this, folder]
    {
        recordingFolderChooser = std::make_unique<juce::FileChooser> ("Where to save the session recordings", folder);
        recordingFolderChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                                             [safe = juce::Component::SafePointer<ShepherdUI> (this)] (const juce::FileChooser& chooser)
        {
            if (safe == nullptr || chooser.getResult() == juce::File())
                return;
            auto result = safe->sequencer.performAction (ACTION_ADDRESS_RECORDING_SET_FOLDER, { chooser.getResult().getFullPathName() });
            if (result.isError())
                safe->notify (result.error);
        });
    });
   #endif
    menu.addItem ("Use the default folder", ! recorder.usesDefaultFolder(), false, [this]
    {
        sequencer.performAction (ACTION_ADDRESS_RECORDING_SET_FOLDER, { "" });
    });
   #if JUCE_MAC
    menu.addItem ("Show the folder", [folder]
    {
        folder.createDirectory();
        folder.revealToUser();
    });
   #endif
    const auto lastFiles = recorder.getLastFiles();
    if (! lastFiles.isEmpty())
    {
        menu.addSeparator();
        menu.addItem ("Last: " + lastFiles[0].getFileName(), false, false, nullptr);
    }
    showMenu (menu, sessionRecordButton.getBounds());
}

void ShepherdUI::showSceneMenu (int scene)
{
    MenuModel menu;
    const int count = numScenes();
    menu.addSectionHeader (sceneName (scene));
    menu.addItem ("Play", [this, scene] { sceneTapped (scene); });
    menu.addItem ("Rename...", [this, scene] { renameScene (scene); });
    // Its length: then the next scene plays after it
    {
        const int meter = juce::jmax (1, (int) session().getProperty (ShepherdIDs::meter, 4));
        const double length = sequencer.getSceneLength (scene);
        MenuModel lengthMenu;
        lengthMenu.addItem ("None (plays until another scene plays)", true, length <= 0.0, [this, scene] { setSceneLength (scene, 0.0); });
        lengthMenu.addSeparator();
        bool listed = length <= 0.0;
        for (int bars : { 1, 2, 4, 8, 16, 32 })
        {
            const double beats = bars * meter;
            listed = listed || std::abs (beats - length) < 1.0e-6;
            lengthMenu.addItem (ClipInfo::barsAndBeatsLabel (beats, meter), true, std::abs (beats - length) < 1.0e-6,
                                [this, scene, beats] { setSceneLength (scene, beats); });
        }
        lengthMenu.addSeparator();
        lengthMenu.addItem (listed ? juce::String ("Other...") : "Other (" + ClipInfo::barsAndBeatsLabel (length, meter) + ")...", true, ! listed,
                            [this, scene] { askSceneLength (scene); });
        menu.addSubMenu (length > 0.0 ? "Length: " + ClipInfo::barsAndBeatsLabel (length, meter) : juce::String ("Length: none"), lengthMenu);
    }
    menu.addItem ("Stop its clips", [this, scene] { stopSceneClips (scene); });
    menu.addItem ("Duplicate", count < MAX_NUM_SCENES, false, [this, scene] { duplicateScene (scene); });
    // Moving it: up, down, or before or after another scene
    {
        MenuModel moveMenu, beforeMenu, afterMenu;
        moveMenu.addItem ("Up", scene > 0, false, [this, scene] { moveScene (scene, scene - 1); });
        moveMenu.addItem ("Down", scene < count - 1, false, [this, scene] { moveScene (scene, scene + 1); });
        for (int other = 0; other < count; ++other)
        {
            if (other == scene)
                continue;
            const auto label = juce::String (other + 1) + ": " + sceneName (other);
            // The position it takes (the others move up when it leaves its place)
            const int before = other > scene ? other - 1 : other;
            const int after = other > scene ? other : other + 1;
            beforeMenu.addItem (label, before != scene, false, [this, scene, before] { moveScene (scene, before); });
            afterMenu.addItem (label, after != scene, false, [this, scene, after] { moveScene (scene, after); });
        }
        moveMenu.addSeparator();
        moveMenu.addSubMenu ("Before scene...", beforeMenu, count > 1);
        moveMenu.addSubMenu ("After scene...", afterMenu, count > 1);
        menu.addSubMenu ("Move...", moveMenu, count > 1);
    }
    menu.addSeparator();
    const auto sceneLabel = sequencer.getSceneName (scene).isNotEmpty() ? sequencer.getSceneName (scene) : "scene " + juce::String (scene + 1);
    menu.addItem ("Copy clips", [this, scene, sceneLabel] { if (action (ACTION_ADDRESS_SCENE_COPY, { juce::String (scene) }).isOk()) notify ("Copied the clips of " + sceneLabel); });
    menu.addItem ("Paste clips", sequencer.hasCopiedSceneClips(), false, [this, scene, sceneLabel]
    {
        if (action (ACTION_ADDRESS_SCENE_PASTE, { juce::String (scene) }).isOk())
            notify ("Pasted clips in " + sceneLabel);
    });
    menu.addSeparator();
    menu.addItem ("Clear its clips", [this, scene] { clearSceneClips (scene); });
    menu.addItem ("Remove scene", count > 1, false, [this, scene] { removeScene (scene); });
    const int row = scene - firstScene;
    showMenu (menu, juce::isPositiveAndBelow (row, 8) ? sceneButtons[(size_t) row].getBounds() : grid.getBounds());
}

juce::String ShepherdUI::sceneName (int scene) const
{
    const auto name = sequencer.getSceneName (scene);
    return name.isNotEmpty() ? name : "Scene " + juce::String (scene + 1);
}

int ShepherdUI::numScenes() const
{
    return sequencer.getNumScenes();
}

int ShepherdUI::visibleSceneRows() const
{
    // The sheet covers the rows below the first 3 (all of them when expanded: then it doesn't matter)
    return sheet != nullptr && ! sheet->isExpanded() ? 3 : 8;
}

void ShepherdUI::scrollScenesTo (int newFirstScene, bool updateNow)
{
    newFirstScene = juce::jlimit (0, juce::jmax (0, numScenes() - visibleSceneRows()), newFirstScene);
    if (newFirstScene == firstScene)
        return;
    firstScene = newFirstScene;
    repaint();  // The scroll indicator
    if (updateNow)
        update();
}

void ShepherdUI::showScene (int scene, bool updateNow)
{
    if (scene < firstScene)
        scrollScenesTo (scene, updateNow);
    else if (scene >= firstScene + visibleSceneRows())
        scrollScenesTo (scene - visibleSceneRows() + 1, updateNow);
}

void ShepherdUI::sceneDragged (float deltaY, bool ended)
{
    // Dragged up: the scenes below come up (by whole rows)
    if (! sceneDragging)
    {
        sceneDragging = true;
        sceneDragStart = firstScene;
    }
    const float rowHeight = juce::jmax (1.0f, (float) grid.getHeight() / 8.0f);
    scrollScenesTo (sceneDragStart - (int) std::round (deltaY / rowHeight));
    if (ended)
        sceneDragging = false;
}

void ShepherdUI::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    // Over the grid or the scene buttons (the trackpad: a row for a bit of scrolling)
    const auto position = e.getEventRelativeTo (this).position.toInt();
    const auto area = grid.getBounds().getUnion (sceneButtons.front().getBounds()).getUnion (sceneButtons.back().getBounds());
    if (! area.contains (position))
        return;
    wheelScenes -= wheel.deltaY * (wheel.isReversed ? -1.0f : 1.0f) * 8.0f;
    const int rows = (int) wheelScenes;
    if (rows != 0)
    {
        wheelScenes -= (float) rows;
        scrollScenesTo (firstScene + rows);
    }
}

void ShepherdUI::addScene()
{
    if (action (ACTION_ADDRESS_SCENE_ADD).isOk())
    {
        const int scene = numScenes() - 1;
        showScene (scene);
        notify ("Added scene " + juce::String (scene + 1));
        update();
    }
}

void ShepherdUI::removeScene (int scene)
{
    auto remove = [safe = juce::Component::SafePointer<ShepherdUI> (this), scene]
    {
        if (safe == nullptr)
            return;
        const auto name = safe->sceneName (scene);
        if (auto* editor = safe->getClipEditor(); editor != nullptr && editor->getScene() >= scene)
        {
            // The clip edited is removed or moves up
            if (editor->getScene() == scene)
                safe->closeSheet();
            else
                safe->openClipEditor (editor->getTrack(), editor->getScene() - 1);
        }
        if (safe->action (ACTION_ADDRESS_SCENE_REMOVE, { juce::String (scene) }).isOk())
        {
            if (safe->selectedScene > scene)
                safe->selectedScene--;
            safe->notify ("Removed " + name);
            safe->update();
        }
    };
    // With clips: asked first
    bool hasClips = false;
    const auto all = ShepherdModel::getTracks (state());
    for (int t = 0; t < (int) all.size(); ++t)
        hasClips = hasClips || ! ClipInfo::fromState (ShepherdModel::getClip (state(), t, scene)).isEmpty();
    if (! hasClips)
    {
        remove();
        return;
    }
    askConfirmation ("Remove scene", "Remove " + sceneName (scene) + " and its clips? (Undo brings it back.)", "Remove", remove);
}

void ShepherdUI::moveScene (int scene, int newPosition)
{
    if (! action (ACTION_ADDRESS_SCENE_MOVE, { juce::String (scene), juce::String (newPosition) }).isOk())
        return;
    // What was selected or edited goes with its scene
    auto movedTo = [scene, newPosition] (int index)
    {
        if (index == scene)
            return newPosition;
        if (scene < index && newPosition >= index)
            return index - 1;
        if (scene > index && newPosition <= index)
            return index + 1;
        return index;
    };
    selectedScene = movedTo (selectedScene);
    if (auto* editor = getClipEditor(); editor != nullptr && movedTo (editor->getScene()) != editor->getScene())
        openClipEditor (editor->getTrack(), movedTo (editor->getScene()));
    showScene (newPosition);
    notify (sceneName (newPosition) + " is now scene " + juce::String (newPosition + 1));
    update();
}

void ShepherdUI::setSceneLength (int scene, double beats)
{
    if (! action (ACTION_ADDRESS_SCENE_SET_LENGTH, { juce::String (scene), juce::String (beats) }).isOk())
        return;
    const int meter = juce::jmax (1, (int) session().getProperty (ShepherdIDs::meter, 4));
    notify (beats > 0.0 ? sceneName (scene) + " plays for " + ClipInfo::barsAndBeatsLabel (beats, meter)
                              + (scene + 1 < numScenes() ? ", then the next scene" : ", then its clips stop")
                        : sceneName (scene) + " has no length");
    update();
}

void ShepherdUI::askSceneLength (int scene)
{
    if (actingFromPush)
    {
        // Its page on the Push (the length on an encoder)
        openPushPage (std::make_unique<ScenePage> (*this, scene));
        return;
    }
    const int meter = juce::jmax (1, (int) session().getProperty (ShepherdIDs::meter, 4));
    const double length = sequencer.getSceneLength (scene);
    const int bars = (int) std::floor (length / meter + 1.0e-9);
    const double beats = length - bars * meter;
    auto* window = new juce::AlertWindow ("Length of " + sceneName (scene),
                                          "It plays for this long, then the next scene plays (after the last scene, the clips stop). 0 bars and 0 beats: no length.",
                                          juce::MessageBoxIconType::NoIcon);
    window->addTextEditor ("bars", juce::String (bars), "Bars");
    window->addTextEditor ("beats", juce::String (beats, beats == std::floor (beats) ? 0 : 2), "Beats (" + juce::String (meter) + " in a bar)");
    for (const auto* name : { "bars", "beats" })
        if (auto* editor = window->getTextEditor (name))
            editor->setInputRestrictions (8, "0123456789.");
    window->addButton ("Set", 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    window->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<ShepherdUI> (this), window, scene, meter] (int result)
    {
        if (safe == nullptr || result != 1)
            return;
        const double newLength = window->getTextEditorContents ("bars").getIntValue() * meter
                                 + juce::jmax (0.0, window->getTextEditorContents ("beats").getDoubleValue());
        safe->setSceneLength (scene, newLength);
    }), true);
}

ActionResult ShepherdUI::clipAction (const juce::String& address, int track, int scene, juce::StringArray extra)
{
    const auto tracks = ShepherdModel::getTracks (state());
    const auto clip = ShepherdModel::getClip (state(), track, scene);
    if (! clip.isValid())
        return ActionResult::fail ("No clip");
    juce::StringArray parameters { tracks[(size_t) track].getProperty (ShepherdIDs::uuid).toString(), clip.getProperty (ShepherdIDs::uuid).toString() };
    parameters.addArray (extra);
    return action (address, parameters);
}

ActionResult ShepherdUI::trackAction (const juce::String& address, int track, juce::StringArray extra)
{
    const auto tracks = ShepherdModel::getTracks (state());
    if (! juce::isPositiveAndBelow (track, (int) tracks.size()))
        return ActionResult::fail ("No track");
    extra.insert (0, tracks[(size_t) track].getProperty (ShepherdIDs::uuid).toString());
    return action (address, extra);
}

ActionResult ShepherdUI::action (const juce::String& address, const juce::StringArray& parameters)
{
    auto result = sequencer.performAction (address, parameters);
    if (result.isError())
        notify (result.error);
    return result;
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
            toggleClipRecording (track, scene);
            break;
        case Modifier::clear:
            if (! clip.isEmpty())
            {
                clipAction (ACTION_ADDRESS_CLIP_CLEAR, track, scene);
                notify ("Cleared clip: " + name);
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
        case Modifier::none:
            clipAction (ACTION_ADDRESS_CLIP_PLAY_STOP, track, scene);
            break;
    }
    if (modifier != Modifier::none)
        modifierUsed();
    update();
}

void ShepherdUI::duplicateScene (int scene)
{
    // Into a new scene after it (which is selected)
    if (! juce::isPositiveAndBelow (scene, numScenes()))
        return;
    if (! action (ACTION_ADDRESS_SCENE_DUPLICATE, { juce::String (scene) }).isOk())
        return;
    if (auto* editor = getClipEditor(); editor != nullptr && editor->getScene() > scene)
        openClipEditor (editor->getTrack(), editor->getScene() + 1);
    selectedScene = scene + 1;
    showScene (selectedScene);
    notify ("Duplicated scene " + juce::String (scene + 1) + " into a new scene " + juce::String (scene + 2));
    update();
}

void ShepherdUI::sceneTapped (int scene)
{
    if (duplicateButton.isPressed() && duplicateButton.isPressedByTouch())
    {
        duplicateScene (scene);
        return;
    }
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
    if (track != selectedTrack)
    {
        releasePushPanelPads();
        auto& trackPages = pushPageStacks[(size_t) PushView::track];
        if (trackPages.size() > 1)
            trackPages.erase (trackPages.begin() + 1, trackPages.end());
    }
    selectedTrack = track;
    for (int t = 0; t < (int) tracks.size(); ++t)
        sequencer.performAction (ACTION_ADDRESS_TRACK_SET_INPUT_MONITORING, { tracks[(size_t) t].getProperty (ShepherdIDs::uuid).toString(), t == track ? "1" : "0" });
    sequencer.performAction (ACTION_ADDRESS_TRACK_SET_ACTIVE_UI_NOTES_MONITORING_TRACK, { tracks[(size_t) track].getProperty (ShepherdIDs::uuid).toString() });
    applyTrackKeyboardLayout();
    // The pads playing notes take the layout of the track's device definition (as the Python controller)
    if (pushPlaysNotes() && deviceDefinitions != nullptr && selectedTrackUsesDevice())
    {
        const auto layout = deviceDefinitions->forDevice (deviceDefinitions->getTrackDeviceName (track)).defaultLayout;
        if (layout == "lmelodic") setPushPadMode (PushPadMode::melodic);
        else if (layout == "lrhythmic") setPushPadMode (PushPadMode::rhythmic);
        else if (layout == "lslices") setPushPadMode (PushPadMode::slices);
    }
    update();
}

//==============================================================================
// The selected track's instrument on the knobs

bool ShepherdUI::instrumentControlsActive() const
{
    // (The instrument's controls are in Track view now: the knobs of Session view stay the clips')
    return false;
}

bool ShepherdUI::showsClipsOnPushDisplay() const
{
    if (sessionPeek)
        return true;
    if (currentPushPage() != nullptr)
        return false;
    return pushView == PushView::session;
}

bool ShepherdUI::selectedTrackUsesDevice() const
{
    return getSelectedTrackSource() == "device";
}

juce::String ShepherdUI::getSelectedTrackSource() const
{
    if (audioEngine == nullptr)
        return "device";
    return audioEngine->getTrackAudioState (selectedTrack, false).getProperty (TrackAudioIDs::source, "device").toString();
}

std::shared_ptr<PluginSlot> ShepherdUI::getSelectedInstrumentPlugin() const
{
    if (audioEngine == nullptr)
        return nullptr;
    const auto audio = audioEngine->getTrackAudioState (selectedTrack, false);
    if (audio.getProperty (TrackAudioIDs::source, "device").toString() != "plugin")
        return nullptr;
    auto slot = audioEngine->getInstrumentSlot (selectedTrack);
    return slot != nullptr && slot->instance != nullptr ? slot : nullptr;
}

std::array<PushDisplay::KnobInfo, 8> ShepherdUI::getInstrumentKnobs() const
{
    std::array<PushDisplay::KnobInfo, 8> knobInfo {};
    const auto colour = ShepherdColours::trackColour (selectedTrack);
    if (auto slot = getSelectedInstrumentPlugin())
    {
        // The plugin parameters shown in the track panel
        const auto& parameters = slot->instance->getParameters();
        int k = 0;
        for (auto index : audioEngine->getShownInstrumentParameters (selectedTrack))
        {
            if (k >= 8 || ! juce::isPositiveAndBelow (index, parameters.size()))
                continue;
            auto* parameter = parameters[index];
            const auto label = parameter->getLabel();
            knobInfo[(size_t) k++] = { parameter->getName (14).toUpperCase(), parameter->getCurrentValueAsText() + (label.isNotEmpty() ? " " + label : juce::String()),
                                       colour, parameter->getValue() };
        }
        return knobInfo;
    }
    if (! selectedTrackUsesDevice())
        return knobInfo;
    // The MIDI CCs of the page shown of the device's definition
    const auto device = deviceDefinitions->getTrackDeviceName (selectedTrack);
    const auto controls = deviceDefinitions->getPageControls (device);
    for (size_t k = 0; k < juce::jmin ((size_t) 8, controls.size()); ++k)
    {
        const int value = deviceDefinitions->getValue (device, controls[k]->cc);
        knobInfo[k] = { controls[k]->name.toUpperCase(), controls[k]->labelFor (value), colour, (float) value / 127.0f };
    }
    return knobInfo;
}

void ShepherdUI::instrumentKnobIncrement (int knob, int increment)
{
    if (auto slot = getSelectedInstrumentPlugin())
    {
        const auto& parameters = slot->instance->getParameters();
        const auto shown = audioEngine->getShownInstrumentParameters (selectedTrack);
        int k = 0;
        for (auto index : shown)
        {
            if (! juce::isPositiveAndBelow (index, parameters.size()))
                continue;
            if (k++ == knob)
            {
                auto* parameter = parameters[index];
                const int steps = parameter->getNumSteps();
                const float step = steps > 1 && steps < 128 ? 1.0f / (float) (steps - 1) : 0.01f;
                audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_SET_PARAMETER, selectedTrack, { "param:" + juce::String (index), juce::String (juce::jlimit (0.0f, 1.0f, parameter->getValue() + step * (float) increment), 6) });
                return;
            }
        }
        return;
    }
    if (! selectedTrackUsesDevice())
        return;
    const auto device = deviceDefinitions->getTrackDeviceName (selectedTrack);
    const auto controls = deviceDefinitions->getPageControls (device);
    if (! juce::isPositiveAndBelow (knob, (int) controls.size()))
        return;
    const int cc = controls[(size_t) knob]->cc;
    deviceDefinitions->sendValue (device, cc, deviceDefinitions->getValue (device, cc) + increment);
}

juce::String ShepherdUI::instrumentControlsText() const
{
    if (auto slot = getSelectedInstrumentPlugin())
    {
        const int pages = audioEngine->getNumPluginParameterPages (selectedTrack, {});
        return slot->description.name + (pages > 1 ? " (" + juce::String (audioEngine->getPluginParameterPage (selectedTrack, {}) + 1) + "/" + juce::String (pages) + ")" : juce::String());
    }
    if (! selectedTrackUsesDevice())
        return "No instrument";
    const auto device = deviceDefinitions->getTrackDeviceName (selectedTrack);
    const auto& definition = deviceDefinitions->forDevice (device);
    const auto view = deviceDefinitions->getView (device);
    const int pages = deviceDefinitions->getNumPages (device);
    return (definition.isGeneric() ? juce::String ("Generic CCs") : definition.name) + ": " + definition.sections[view.section]
           + (pages > 1 ? " (" + juce::String (view.page + 1) + "/" + juce::String (pages) + ")" : juce::String());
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
    const bool stopped = stopRecordingClips();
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

void ShepherdUI::recordTappedOnScreen()
{
    if (stopRecordingClips())
    {
        notify ("Stop recording");
        update();
        return;
    }
    // The clip the selected track plays (while playing), or else its clip in the selected scene
    int scene = selectedScene;
    if ((bool) ShepherdModel::getSession (state()).getProperty (ShepherdIDs::playing, false))
    {
        const auto tracks = ShepherdModel::getTracks (state());
        if (juce::isPositiveAndBelow (selectedTrack, (int) tracks.size()))
        {
            const auto clips = ShepherdModel::getClips (tracks[(size_t) selectedTrack]);
            for (int s = 0; s < (int) clips.size(); ++s)
                if (ClipInfo::fromState (clips[(size_t) s]).playing)
                {
                    scene = s;
                    break;
                }
        }
    }
    toggleClipRecording (selectedTrack, scene);
    update();
}

void ShepherdUI::toggleClipRecording (int track, int scene)
{
    const auto clipState = ShepherdModel::getClip (state(), track, scene);
    if (! clipState.isValid())
        return;
    const auto clip = ClipInfo::fromState (clipState);
    const auto name = juce::String (track + 1) + "-" + juce::String (scene + 1);
    const bool stopping = clip.recording || clip.cuedToRecord;
    if (! stopping)
        stopRecordingClips (track, scene);  // One clip records at a time
    // Record on/off in the clip; its track is selected so that it plays the input while recording
    clipAction (ACTION_ADDRESS_CLIP_RECORD_ON_OFF, track, scene);
    if (track != selectedTrack)
        selectTrack (track);
    notify ((stopping ? "Stop recording clip: " : "Record clip: ") + name);
}

bool ShepherdUI::stopRecordingClips (int exceptTrack, int exceptScene)
{
    bool stopped = false;
    const auto tracks = ShepherdModel::getTracks (state());
    for (int t = 0; t < (int) tracks.size(); ++t)
    {
        const auto clips = ShepherdModel::getClips (tracks[(size_t) t]);
        for (int s = 0; s < (int) clips.size(); ++s)
        {
            const auto clip = ClipInfo::fromState (clips[(size_t) s]);
            if ((clip.recording || clip.cuedToRecord) && ! clip.cuedToStopRecording && ! (t == exceptTrack && s == exceptScene))
            {
                clipAction (ACTION_ADDRESS_CLIP_RECORD_ON_OFF, t, s);
                stopped = true;
            }
        }
    }
    return stopped;
}

std::optional<KeyboardPanel::Layout> ShepherdUI::trackKeyboardLayout (int track) const
{
    const auto tracks = ShepherdModel::getTracks (state());
    if (! juce::isPositiveAndBelow (track, (int) tracks.size()))
        return {};
    const auto layout = tracks[(size_t) track].getProperty (ShepherdIDs::keyboardLayout).toString();
    if (layout == "keys") return KeyboardPanel::Layout::keys;
    if (layout == "4x4") return KeyboardPanel::Layout::pads4x4;
    if (layout == "grid") return KeyboardPanel::Layout::pads16x8;
    return {};
}

void ShepherdUI::applyTrackKeyboardLayout()
{
    // The selected track's layout, if it has one (the keyboard is shown)
    const auto layout = trackKeyboardLayout (selectedTrack);
    if (! layout.has_value() || keyboardPanel == nullptr || keyboardPanel->getLayout() == *layout)
        return;
    keyboardPanel->setLayout (*layout);
    keyboardLayout = *layout;
    resized();
}

void ShepherdUI::showKeyboard (bool shouldShow)
{
    if (shouldShow == (keyboardPanel != nullptr))
        return;
    if (shouldShow)
    {
        closeSheet();  // One panel at a time (the keyboard is one of them)
        if (const auto layout = trackKeyboardLayout (selectedTrack))
            keyboardLayout = *layout;
        keyboardPanel = std::make_unique<KeyboardPanel> (keyboardLayout, keyboardMpe);
        keyboardPanel->onMpeChanged = [this] (bool mpe)
        {
            keyboardMpe = mpe;
            notify (mpe ? "Keyboard: MPE (drag for pressure, bend, slide)" : "Keyboard: standard MIDI");
        };
        keyboardPanel->onLayoutChanged = [this]
        {
            // Its height changes
            keyboardLayout = keyboardPanel->getLayout();
            resized();
            for (auto& panel : floatingPanels)
                panel->toFront (false);
        };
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
    auto panel = std::make_unique<TrackPanel> (sequencer, *audioEngine, track, deviceDefinitions);
    panel->showPluginEditor = [this] (std::shared_ptr<PluginSlot> slot, const juce::String& title) { showPluginEditor (slot, title); };
    panel->showPresetMenu = [this] (int track, const juce::String& effectUuid, juce::Rectangle<int> target) { showPresetMenu (track, effectUuid, target); };
    panel->closePluginEditor = [this] (PluginSlot* slot)
    {
        for (auto& floating : floatingPanels)
            if (floating->getSlot() == slot)
                return closeFloatingPanel (floating.get());
        for (auto& window : pluginWindows)
            if (window->getSlot() == slot)
                return closePluginWindow (window.get());
    };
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
    for (auto& window : pluginWindows)
    {
        if (window->getSlot() == slot.get())
        {
            window->setMinimised (false);
            window->toFront (true);
            return;
        }
    }
    std::unique_ptr<juce::Component> editor;
    if (BundledInstrumentEditor::supports (slot->description) && audioEngine != nullptr)
    {
        const auto tracks = ShepherdModel::getTracks (state());
        for (size_t t = 0; t < tracks.size(); ++t)
        {
            if (audioEngine->getInstrumentSlot ((int) t) != slot)
                continue;
            const auto uuid = tracks[t].getProperty (ShepherdIDs::uuid).toString();
            auto send = [this, uuid, expected = std::weak_ptr<PluginSlot> (slot)]
                        (const juce::String& address, juce::StringArray arguments)
            {
                const int trackIndex = sequencer.getTrackIndexWithUUID (uuid);
                const auto opened = expected.lock();
                if (audioEngine != nullptr && trackIndex >= 0 && opened != nullptr
                    && audioEngine->getInstrumentSlot (trackIndex) == opened)
                    audioEngine->performTrackAction (address, trackIndex, std::move (arguments));
            };
            editor = std::make_unique<BundledInstrumentEditor> (*slot->instance, slot->description,
                [send] (int parameter, float value)
                {
                    send (ACTION_ADDRESS_TRACK_SET_PARAMETER, { "param:" + juce::String (parameter), juce::String (value, 4) });
                },
                [this, uuid] (juce::Component& button)
                {
                    // The preset menu, in the editor's window
                    const int trackIndex = sequencer.getTrackIndexWithUUID (uuid);
                    if (audioEngine != nullptr && trackIndex >= 0)
                        ShepherdMenus::show (makePresetMenu (trackIndex, {}).toPopupMenu(), juce::PopupMenu::Options().withTargetComponent (&button));
                });
            static_cast<BundledInstrumentEditor*> (editor.get())->presetLabel = [this, uuid]
            {
                const int trackIndex = sequencer.getTrackIndexWithUUID (uuid);
                return audioEngine != nullptr && trackIndex >= 0 ? audioEngine->getPresetLabel (trackIndex, {}) : juce::String();
            };
            break;
        }
    }
    else if (slot->instance->hasEditor())
        editor.reset (slot->instance->createEditorIfNeeded());
    if (editor == nullptr)
        editor = std::make_unique<juce::GenericAudioProcessorEditor> (*slot->instance);
    if (editor->getWidth() <= 0 || editor->getHeight() <= 0)
        editor->setSize (480, 320);
   #if JUCE_MAC
    // In a window of its own (native views can't be clipped or overlapped inside the main window)
    auto window = std::make_unique<PluginWindow> (title, std::move (editor), slot);
    auto* raw = window.get();
    window->onClose = [this, raw] { closePluginWindow (raw); };
    pluginWindows.push_back (std::move (window));
   #else
    showFloatingPanel (title, std::move (editor), slot);
   #endif
}

void ShepherdUI::closePluginWindow (PluginWindow* window)
{
    // Deleted asynchronously (this is called from its close button)
    juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<ShepherdUI> (this), window]
    {
        if (safe == nullptr)
            return;
        auto& windows = safe->pluginWindows;
        windows.erase (std::remove_if (windows.begin(), windows.end(), [window] (const auto& w) { return w.get() == window; }), windows.end());
    });
}

juce::Image ShepherdUI::createSnapshot (float scale)
{
    return createComponentSnapshot (getLocalBounds(), true, scale);
}

void ShepherdUI::debugStressStep (juce::Random& random)
{
    const int track = random.nextInt (8), scene = random.nextInt (4);
    switch (random.nextInt (17))
    {
        case 0:
            if (random.nextBool())
                clipAction (ACTION_ADDRESS_CLIP_PLAY_STOP, track, scene);
            else
                clipAction (ACTION_ADDRESS_CLIP_PLAY_FROM, track, scene, { juce::String (random.nextInt (32) * 0.25) });  // Play from here
            break;
        case 1:
            // The tempo, or the keyboard's notes with note repeat and fixed velocity
            if (random.nextBool())
                sequencer.performAction (ACTION_ADDRESS_TRANSPORT_SET_BPM, { juce::String (80 + random.nextInt (80)) });
            else
            {
                const int note = 48 + random.nextInt (12);
                sequencer.addOnScreenKeyboardMessage (random.nextBool() ? juce::MidiMessage::noteOn (1, note, (juce::uint8) 90)
                                                                        : juce::MidiMessage::noteOff (1, note));
                sequencer.setNoteRepeat (random.nextBool() ? noteRepeatSteps[(size_t) random.nextInt (8)] : 0.0);
                if (random.nextInt (8) == 0)
                    sequencer.performAction (ACTION_ADDRESS_SETTINGS_FIXED_VELOCITY, { random.nextBool() ? "127" : "-1" });
            }
            break;
        case 2:
            // The length, or polymeter (on/off, a row's length, the maximum length)
            switch (random.nextInt (4))
            {
                case 0: clipAction (ACTION_ADDRESS_CLIP_SET_PROPERTY, track, scene, { "polymeter", random.nextBool() ? "1" : "0" }); break;
                case 1: clipAction (ACTION_ADDRESS_CLIP_SET_STEP_ROW_LENGTH, track, scene, { juce::String (36 + random.nextInt (16)), juce::String (random.nextInt (8)) }); break;
                case 2: clipAction (ACTION_ADDRESS_CLIP_SET_PROPERTY, track, scene, { "maxClipLengthInBeats", juce::String ((random.nextInt (3) + 1) * 4) }); break;
                default: clipAction (ACTION_ADDRESS_CLIP_SET_LENGTH, track, scene, { juce::String (1 + random.nextInt (16)) }); break;
            }
            break;
        case 3:
        {
            auto* eventData = new juce::DynamicObject();
            eventData->setProperty ("type", (int) SequenceEventType::note);
            eventData->setProperty ("midiNote", 36 + random.nextInt (36));  // Some in the step sequencer's rows (polymeter)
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
        case 7:
        {
            // Scenes: played (some with a length, then the next one plays), added, removed (keeping 4 at least), moved
            const int count = numScenes();
            switch (random.nextInt (6))
            {
                case 0: sequencer.performAction (ACTION_ADDRESS_SCENE_SET_LENGTH, { juce::String (scene), juce::String (random.nextInt (3) * 2) }); break;
                case 1: if (count < 12) sequencer.performAction (ACTION_ADDRESS_SCENE_ADD, { juce::String (random.nextInt (count + 1)) }); break;
                case 2: if (count > 4) sequencer.performAction (ACTION_ADDRESS_SCENE_REMOVE, { juce::String (random.nextInt (count)) }); break;
                case 3: sequencer.performAction (ACTION_ADDRESS_SCENE_MOVE, { juce::String (random.nextInt (count)), juce::String (random.nextInt (count)) }); break;
                default: sequencer.performAction (ACTION_ADDRESS_SCENE_PLAY, { juce::String (scene) }); break;
            }
            break;
        }
        case 8:
            if (random.nextInt (20) == 0)
                sequencer.performAction (ACTION_ADDRESS_TRANSPORT_PLAY_STOP, {});
            else if (random.nextInt (10) == 0 && audioEngine != nullptr)  // Session recording: armed or not, multitrack
                audioEngine->getSessionRecorder().setArmed (random.nextInt (4) != 0);
            else if (random.nextInt (20) == 0 && audioEngine != nullptr)
                audioEngine->getSessionRecorder().setMultitrack (random.nextBool());
            break;
        case 9:
            if (audioEngine != nullptr)
                audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_SET_GAIN, track, { juce::String (-24 + random.nextInt (24)) });
            sequencer.previewNote (track, 48 + random.nextInt (24), 0.8f, random.nextInt (8) * 0.25);  // The clip editor's preview
            break;
        case 10:
            if (audioEngine != nullptr && random.nextInt (4) == 0)
            {
                auto types = BuiltInEffects::getTypes();
                types.addArray (MidiEffects::getTypes());  // Also MIDI effects
                audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_ADD_EFFECT, track, { types[random.nextInt (types.size())] });
            }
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
                        case 0: audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_REMOVE_EFFECT, track, { uuid }); break;
                        case 1: audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_MOVE_EFFECT, track, { uuid, random.nextBool() ? "1" : "-1" }); break;
                        case 2: audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_SET_EFFECT_BYPASSED, track, { uuid, random.nextBool() ? "1" : "0" }); break;
                        default:
                            if (! specs.empty())
                            {
                                const auto& spec = specs[(size_t) random.nextInt ((int) specs.size())];
                                audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_SET_PARAMETER, track, { "fx:" + uuid + ":" + spec.id, juce::String (random.nextFloat()) });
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
                    audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_SET_INSTRUMENT, track, { plugins[(size_t) random.nextInt ((int) plugins.size())].createIdentifierString() });
                else if (random.nextBool())
                    audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_SET_SOURCE, track, { random.nextBool() ? "device" : "plugin" });
                else
                {
                    // An audio track that records another track (its clips record when the default case records them)
                    const auto tracks = ShepherdModel::getTracks (state());
                    audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_SET_SOURCE, track, { "audio" });
                    audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_SET_AUDIO_INPUT, track,
                                                     { "track:" + tracks[(size_t) random.nextInt ((int) tracks.size())].getProperty (ShepherdIDs::uuid).toString() });
                }
            }
            break;
        case 13: selectTrack (track); break;
        case 14: if (random.nextInt (150) == 0) sequencer.performAction (ACTION_ADDRESS_SETTINGS_LOAD_SESSION, { "0" }); break;
        case 15:
            if (audioEngine != nullptr)
            {
                // Modulators: a slot's type, a target (a parameter of the track or another) added, changed or removed, or a
                // modulator's parameter
                const int slot = random.nextInt (Modulators::numSlots);
                const auto slotText = juce::String (slot + 1);
                const int type = audioEngine->getModulatorType (track, slot);
                // (A third of the targets: a parameter of another track)
                const int numTracks = (int) ShepherdModel::getTracks (state()).size();
                const int targetTrack = numTracks > 1 && random.nextInt (3) == 0 ? random.nextInt (numTracks) : track;
                const auto groups = TrackControllers::getModulatable (*audioEngine, deviceDefinitions, targetTrack);
                const auto targets = audioEngine->getModulations (track, slot);
                if (type == Modulators::none || random.nextInt (12) == 0)
                    audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_SET_MODULATOR_TYPE, track,
                                                     { slotText, random.nextInt (5) == 0 ? juce::String ("none") : Modulators::types()[random.nextInt (Modulators::types().size())] });
                else if (random.nextInt (3) == 0 && ! targets.empty())
                    audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_REMOVE_MODULATION, track, { slotText, targets[(size_t) random.nextInt ((int) targets.size())].first });
                else if (random.nextBool() && ! groups.empty())
                {
                    const auto& group = groups[(size_t) random.nextInt ((int) groups.size())].second;
                    if (! group.isEmpty())
                        audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_SET_MODULATION, track,
                                                         { slotText, audioEngine->modulationTargetKey (track, targetTrack, group[random.nextInt (group.size())]),
                                                           juce::String (random.nextFloat() * 2.0f - 1.0f, 2) });
                }
                else
                {
                    const auto specs = Modulators::getParameters (type);
                    const auto& spec = specs[(size_t) random.nextInt ((int) specs.size())];
                    audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_SET_MODULATOR_PARAMETER, track,
                                                     { slotText, spec.id, juce::String (spec.minimum + random.nextFloat() * (spec.maximum - spec.minimum), 2) });
                }
            }
            break;
        default: clipAction (ACTION_ADDRESS_CLIP_RECORD_ON_OFF, track, scene); break;
    }
}

namespace
{
    /** Debug hooks: a track playing Macro Oscillator (a bundled instrument). */
    void playBundledSynth (TrackAudioEngine& engine, int track)
    {
        for (const auto& description : BundledInstruments::descriptions())
            if (BundledInstruments::kindOf (description) == BundledInstruments::Kind::macroOscillator)
                engine.performTrackAction (ACTION_ADDRESS_TRACK_SET_INSTRUMENT, track, { description.createIdentifierString() });
    }
}

void ShepherdUI::debugOpenPushPage (const juce::String& name)
{
    const juce::ScopedValueSetter<bool> fromPush (actingFromPush, true);
    if (name == "clip" || name == "emptyclip" || name == "generate")
    {
        // Clip view of clip 1-1 (emptyclip: 1-8; generate: its generator's panel)
        selectTrack (0);
        selectedScene = name == "emptyclip" ? juce::jmin (numScenes() - 1, 7) : 0;
        showPushView (PushView::clip);
        if (auto* editor = getClipEditor(); editor != nullptr && name == "generate")
            editor->getUpperRowButtons()[7]->press(), editor->getUpperRowButtons()[7]->release();
    }
    else if (name == "trackmenu")
    {
        selectTrack (0);
        showPushView (PushView::track);
        showTrackMenu (0);
    }
    else if (name == "source")
    {
        selectTrack (0);
        showPushView (PushView::track);
        if (audioEngine != nullptr)
            DevicePage::showSourceMenu (*this, selectedTrack);
    }
    else if (name == "session") showPushView (PushView::session);
    else if (name == "scene")
    {
        showPushView (PushView::session);
        openPushPage (std::make_unique<ScenePage> (*this, 0));
    }
    else if (name == "confirm") { showPushView (PushView::session); clearSceneClips (0); }
    else if (name.startsWith ("settings") || name.startsWith ("setup")) showPushView (PushView::settings, juce::jmax (0, SetupPage::tabNames().indexOf (name.fromFirstOccurrenceOf (":", false, false), true)));
    else if (name == "text") { showPushView (PushView::session); renameScene (1); }
    else if (name == "notes") { showPushView (PushView::session); setPushPadMode (PushPadMode::melodic); }
    else if (name == "grid") { showPushView (PushView::session); pushSessionGrid = true; }  // The session as the grid of clips
    else if (name == "browse" || name == "freesound")
    {
        if (audioEngine != nullptr)
            audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_SET_SOURCE, 0, { "audio" });
        selectTrack (0);
        selectedScene = 0;
        showPushView (PushView::clip);
        if (name == "browse")
            openPushPage (std::make_unique<BrowsePage> (*this, 0, 0));
        else
            openPushPage (std::make_unique<FreesoundPage> (*this, 0, 0));
    }
    else if (name == "mix" || name == "mixer") showPushView (PushView::mix);
    else if (name == "audioinput" && audioEngine != nullptr)
    {
        // Track 2 an audio track that records track 1 (with Macro Oscillator): its Record track menu
        playBundledSynth (*audioEngine, 0);
        audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_SET_SOURCE, 1, { "audio" });
        const auto firstTrack = ShepherdModel::getTracks (state())[0].getProperty (ShepherdIDs::uuid).toString();
        audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_SET_AUDIO_INPUT, 1, { "track:" + firstTrack });
        selectTrack (1);
        showPushView (PushView::track);  // Its record input and mode on the knobs
    }
    else if (name == "deviceui" && audioEngine != nullptr)
    {
        // The device page of track 1's instrument plugin (e.g. with SHEPHERD_DEBUG_TRACK_PANEL=1 and
        // SHEPHERD_DEBUG_TRACK_INSTRUMENT=<plugin>): once the plugin is loaded (tries for 15 s)
        auto tries = std::make_shared<int> (0);
        auto tryOpening = std::make_shared<std::function<void()>>();
        *tryOpening = [safe = juce::Component::SafePointer<ShepherdUI> (this), tries, tryOpening]
        {
            if (safe == nullptr)
                return;
            if (DeviceUIPage::hasPage (*safe, 0, {}))
            {
                safe->closeSheet();
                safe->openDeviceUIPage (0, {});
                // SHEPHERD_DEBUG_PUSH_UI_TEST=knobs|lists|menu|text|confirm: a second later, as if from the Push: knob
                // 5 up by 20, knob 4 up by 12 and upper row button 3 (knobs), knob 8 and the jog wheel (lists), or lower row button 1, 2
                // or 3 (the demo page: a menu, a text, a confirmation)
                const auto test = juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_PUSH_UI_TEST", {});
                if (test.isNotEmpty())
                    juce::Timer::callAfterDelay (1000, [safe, test]
                    {
                        auto* page = safe != nullptr ? dynamic_cast<DeviceUIPage*> (safe->currentPushPage()) : nullptr;
                        if (page == nullptr)
                            return;
                        const juce::ScopedValueSetter<bool> fromPush (safe->actingFromPush, true);
                        if (test == "knobs")
                        {
                            page->knobIncrement (4, 20);
                            page->knobIncrement (3, 12);
                            page->upperRowPressed (2);
                        }
                        else if (test == "lists")
                        {
                            page->knobIncrement (7, 12);  // (demo-drawn: 6 items down the list)
                            page->jogIncrement (5);       // and 5 tiles on
                        }
                        else
                            page->lowerRowPressed (juce::jmax (0, juce::StringArray { "menu", "text", "confirm" }.indexOf (test)));
                        safe->update();
                    });
                *tryOpening = nullptr;  // (it holds itself: last, it destroys this lambda)
            }
            else if (++*tries < 30)
                juce::Timer::callAfterDelay (500, *tryOpening);
            else
                *tryOpening = nullptr;
        };
        (*tryOpening)();
    }
    else if (name == "addeffect" && audioEngine != nullptr)
    {
        // Track 1 with Macro Oscillator, and its + Add effect list
        playBundledSynth (*audioEngine, 0);
        selectTrack (0);
        showPushView (PushView::track);
        currentPushPage()->upperRowPressed (1);
    }
    else if (name.startsWith ("modulators") && audioEngine != nullptr)
    {
        // Track 1 with Macro Oscillator, an arpeggiator and a filter: an LFO on the filter's cutoff and Morph, steps on
        // the filter's resonance and the arpeggiator's on/off; the modulators shown (modulators:<page>[:<slot>[:<type>]],
        // from 1: the slot's pages; type: the slot's)
        playBundledSynth (*audioEngine, 0);
        const auto arp = audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_ADD_EFFECT, 0, { "arpeggiator" }).result.getProperty ("effect", "").toString();
        const auto uuid = audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_ADD_EFFECT, 0, { "filter" }).result.getProperty ("effect", "").toString();
        audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_SET_MODULATOR_TYPE, 0, { "1", "lfo" });
        audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_SET_MODULATION, 0, { "1", "fx:" + uuid + ":cutoff", "0.4" });
        audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_SET_MODULATION, 0, { "1", "param:3", "-0.3" });
        audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_SET_MODULATOR_PARAMETER, 0, { "1", "rate", "7" });
        audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_SET_MODULATOR_TYPE, 0, { "2", "envelope" });
        audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_SET_MODULATOR_TYPE, 0, { "3", "steps" });
        audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_SET_MODULATION, 0, { "3", "fx:" + uuid + ":resonance", "0.5" });
        audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_SET_MODULATION, 0, { "3", "fx:" + arp + ":on", "-1" });
        audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_SET_MODULATOR_PARAMETER, 0, { "3", "steps", "12" });
        selectTrack (0);
        showPushView (PushView::track);
        currentPushPage()->upperRowPressed (0);  // Mod, Arpeggiator, Macro Oscillator, Filter
        const auto parts = juce::StringArray::fromTokens (name, ":", "");
        if (parts[3].isNotEmpty())  // modulators:<page>:<slot>:<type>: that slot's type
            audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_SET_MODULATOR_TYPE, 0, { parts[2], parts[3] });
        if (parts[2].getIntValue() > 1)
            currentPushPage()->lowerRowPressed (parts[2].getIntValue() - 1);
        for (int p = 1; p < parts[1].getIntValue(); ++p)
            currentPushPage()->buttonPressed (Push2::pageRight, false);
    }
    else if ((name == "track" || name == "device") && audioEngine != nullptr)
    {
        // Track 1 with Macro Oscillator, a filter and a compressor; the filter selected (with
        // SHEPHERD_DEBUG_TRACK_INSTRUMENT: the track's own devices, the instrument selected)
        const bool ownDevices = juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_TRACK_INSTRUMENT", {}).isNotEmpty();
        if (! ownDevices)
        {
            playBundledSynth (*audioEngine, 0);
            for (const auto* type : { "filter", "compressor" })
                audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_ADD_EFFECT, 0, { type });
        }
        selectTrack (0);
        showPushView (PushView::track);
        if (! ownDevices && name == "device")
            currentPushPage()->upperRowPressed (1);  // The filter's controls
    }
    update();
}

void ShepherdUI::setUpDebugHooks()
{
    // Debug hooks (environment variables, for development on the Mac):
    //  SHEPHERD_DEBUG_DATA_LOCATION=<folder>  another data folder (sessions, settings), e.g. a copy (Sequencer)
    //  SHEPHERD_DEBUG_DEMO=1           fills some clips with notes, plays scene 1 and starts the transport
    //  SHEPHERD_DEBUG_PAGE=setup       shows the setup page
    //  SHEPHERD_DEBUG_SNAPSHOT=<png>   saves a snapshot of the UI after SHEPHERD_DEBUG_SNAPSHOT_DELAY ms (default 3000)
    //                                  with SHEPHERD_DEBUG_SNAPSHOT_SCALE (default 1) and quits
    //  SHEPHERD_DEBUG_EDIT_CLIP=<t>,<s>  opens the clip editor (track and scene, from 1)
    //  SHEPHERD_DEBUG_TRACK_PANEL=<t>    opens the track panel (track, from 1)
    //  SHEPHERD_DEBUG_TRACK_MODULATOR=<m>  with it, opens the card of modulator m (from 1)
    //  SHEPHERD_DEBUG_MIXER=1            opens the mixer
    //  SHEPHERD_DEBUG_PUSH_SIMULATOR=1   opens the Push 2 simulator (macOS); with SHEPHERD_DEBUG_SNAPSHOT, the Push 2
    //                                    display is also saved, next to the snapshot (<name>-push2.png)
    //  SHEPHERD_DEBUG_PLUGIN_UI=1        also shows the plugin UI of the track's instrument (with the track panel),
    //                                    sized SHEPHERD_DEBUG_PLUGIN_UI_SIZE=<w>x<h> (resized as with its corner)
    // SHEPHERD_DEBUG_MENU=clip|track|scene|tempo  opens the menu of clip 1-1, track 1 or scene 1 (as a long press), or
    //                                             the tempo popup; =record: the session recording menu; =assign: with the track panel, the master knob menu
    //                                             of its 2nd parameter knob (after 5 s)
    // SHEPHERD_DEBUG_DEFINITION_EDITOR=<device>: edits the device's definition (as Setup > Edit > Edit controls)
    // SHEPHERD_DEBUG_ABOUT=1: opens the About panel
    // SHEPHERD_DEBUG_SCENES=<n>[,<first>]: adds (or removes) scenes at the end until there are n, gives scene 1 a length
    //                                     of 2 bars and scene 2 of 1 bar, and shows them from scene <first> (from 1)
    if (const auto scenes = juce::StringArray::fromTokens (juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_SCENES", {}), ",", {});
        scenes.size() >= 1 && scenes[0].getIntValue() > 0)
        juce::Timer::callAfterDelay (1500, [safe = juce::Component::SafePointer<ShepherdUI> (this), scenes]
        {
            if (safe == nullptr)
                return;
            const int count = scenes[0].getIntValue();
            while (safe->numScenes() < count && safe->action (ACTION_ADDRESS_SCENE_ADD).isOk()) {}
            while (safe->numScenes() > count && safe->action (ACTION_ADDRESS_SCENE_REMOVE, { juce::String (safe->numScenes() - 1) }).isOk()) {}
            const int meter = juce::jmax (1, (int) safe->session().getProperty (ShepherdIDs::meter, 4));
            safe->action (ACTION_ADDRESS_SCENE_SET_LENGTH, { "0", juce::String (2 * meter) });
            safe->action (ACTION_ADDRESS_SCENE_SET_LENGTH, { "1", juce::String (meter) });
            safe->scrollScenesTo (scenes[1].getIntValue() - 1);
            safe->update();
        });
    if (juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_ABOUT", {}) == "1")
        juce::Timer::callAfterDelay (1500, [safe = juce::Component::SafePointer<ShepherdUI> (this)]
        {
            if (safe != nullptr)
                safe->showAbout();
        });
    const auto definitionDevice = juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_DEFINITION_EDITOR", {});
    if (definitionDevice.isNotEmpty())
        juce::Timer::callAfterDelay (800, [safe = juce::Component::SafePointer<ShepherdUI> (this), definitionDevice]
        {
            if (safe != nullptr)
                safe->showDefinitionEditor (definitionDevice);
        });
    // SHEPHERD_DEBUG_PUSH_PAGE=session|grid|notes|scene|confirm|text|mix|track|device|modulators[:<page>[:<slot>[:<type>]]]|addeffect|deviceui|source|trackmenu|audioinput|clip|emptyclip|generate|browse|freesound|settings[:<tab>]:
    //                             opens that Push view or panel (as if asked from the Push) after 1.5 s, for snapshots of
    //                             the Push display (device: Track view of track 1 with Macro Oscillator, a filter and a
    //                             compressor, the filter's controls; source: its source menu; trackmenu: its settings;
    //                             audioinput: track 2 an audio track; text: renaming scene 2; freesound: searches "drum
    //                             loop"; setup:Devices opens that tab; grid: the grid of clips; notes: the note pads;
    //                             deviceui: the device page of track 1's instrument plugin; clip: Clip view of clip 1-1)
    const auto debugPushPage = juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_PUSH_PAGE", {});
    if (debugPushPage.isNotEmpty())
        juce::Timer::callAfterDelay (1500, [safe = juce::Component::SafePointer<ShepherdUI> (this), debugPushPage]
        {
            if (safe != nullptr)
                safe->debugOpenPushPage (debugPushPage);
        });
    const auto debugMenu = juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_MENU", {});
    if (debugMenu.isNotEmpty())
        juce::Timer::callAfterDelay (1200, [safe = juce::Component::SafePointer<ShepherdUI> (this), debugMenu]
        {
            if (safe == nullptr)
                return;
            juce::Process::makeForegroundProcess();  // Menus close when the app isn't in front
            if (debugMenu == "clip") safe->showClipMenu (0, 0);
            else if (debugMenu == "track") safe->showTrackMenu (0);
            else if (debugMenu == "scene") safe->showSceneMenu (0);
            else if (debugMenu == "tempo") safe->showTempoPopup();
            else if (debugMenu == "record") safe->showSessionRecordMenu();
            else if (debugMenu == "assign")
                juce::Timer::callAfterDelay (4000, [safe]
                {
                    juce::Process::makeForegroundProcess();
                    if (safe != nullptr)
                        if (auto* panel = dynamic_cast<TrackPanel*> (safe->sheet.get()))
                            panel->debugShowAssignMenu (1);
                });
        });
    if (juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_PAGE", {}) == "setup")
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<ShepherdUI> (this)] { if (safe != nullptr) safe->toggleSetup(); });
    // SHEPHERD_DEBUG_AUDIO_FILE=<path>: track 1 becomes an audio track, clip 1-1 gets the file (and plays it, stretched
    // SHEPHERD_DEBUG_AUDIO_STRETCH=<x>); track 2 too, and its clip 2-1 records 4 s of the input. Prints AUDIOTEST lines.
    const auto debugAudioFile = juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_AUDIO_FILE", {});
    if (debugAudioFile.isNotEmpty())
        juce::Timer::callAfterDelay (300, [safe = juce::Component::SafePointer<ShepherdUI> (this), debugAudioFile]
        {
            if (safe == nullptr || safe->audioEngine == nullptr)
                return;
            auto* engine = safe->audioEngine;
            engine->setSource (0, "audio");
            engine->setSource (1, "audio");
            std::cerr << "AUDIOTEST loaded=" << (int) engine->loadAudioFile (0, 0, juce::File (debugAudioFile)) << std::endl;
            const auto stretch = juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_AUDIO_STRETCH", {});
            if (stretch.isNotEmpty())
                ShepherdModel::getClip (safe->state(), 0, 0).setProperty (AudioClipIDs::audioStretch, stretch.getDoubleValue(), nullptr);
            safe->clipAction (ACTION_ADDRESS_CLIP_PLAY_STOP, 0, 0);
            safe->sequencer.performAction (ACTION_ADDRESS_TRANSPORT_PLAY, {});
            safe->sequencer.getClipAt (1, 0)->clearClip();
            safe->clipAction (ACTION_ADDRESS_CLIP_RECORD_ON_OFF, 1, 0);
            juce::Timer::callAfterDelay (4500, [safe]
            {
                if (safe != nullptr)
                    safe->clipAction (ACTION_ADDRESS_CLIP_RECORD_ON_OFF, 1, 0);
            });
            for (int delay : { 2000, 4000, 8000 })
                juce::Timer::callAfterDelay (delay, [safe, delay]
                {
                    if (safe == nullptr)
                        return;
                    for (int t = 0; t < 2; ++t)
                    {
                        auto* clip = safe->sequencer.getClipAt (t, 0);
                        const auto playback = clip->audioPlayback;
                        const auto peaks = safe->audioEngine->getAndResetPeakLevels (t);
                        std::cerr << "AUDIOTEST " << delay << " ms clip " << (t + 1) << "-1: file=" << clip->state.getProperty (AudioClipIDs::audioFile).toString()
                                  << " length=" << clip->getLengthInBeats() << " playing=" << (int) clip->isPlaying() << " recording=" << (int) clip->isRecording()
                                  << " hasAudio=" << (int) clip->hasAudio.load()
                                  << " audio=" << (playback != nullptr && playback->source != nullptr ? playback->source->audio->getNumSamples() : -1)
                                  << " stretch=" << (playback != nullptr && playback->source != nullptr ? playback->source->stretch : 0.0f)
                                  << " peak=" << peaks.first << std::endl;
                    }
                });
        });
    // SHEPHERD_DEBUG_FREESOUND=<query>: track 1 an audio track, the Freesound panel of clip 1-1 searching for the query;
    // after 4 s it plays the first result's preview and (SHEPHERD_DEBUG_FREESOUND_SELECT=1) selects it (=random: picks a
    // random sound). FREESOUNDTEST lines at 8 s and 20 s.
    const auto freesoundQuery = juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_FREESOUND", {});
    if (freesoundQuery.isNotEmpty())
        juce::Timer::callAfterDelay (600, [safe = juce::Component::SafePointer<ShepherdUI> (this), freesoundQuery]
        {
            if (safe == nullptr || safe->audioEngine == nullptr)
                return;
            safe->audioEngine->setSource (0, "audio");
            safe->openClipEditor (0, 0);
            safe->showFreesoundPanel (0, 0);
            safe->freesoundPanel->searchFor (freesoundQuery);
            juce::Timer::callAfterDelay (4000, [safe]
            {
                if (safe == nullptr || safe->freesoundPanel == nullptr)
                    return;
                safe->freesoundPanel->debugPreview (0);
                const auto select = juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_FREESOUND_SELECT", {});
                if (select == "1")
                    safe->freesoundPanel->debugSelect (0);
                else if (select == "random")
                    safe->freesoundPanel->debugPickRandom();
            });
            for (int delay : { 8000, 20000 })
            juce::Timer::callAfterDelay (delay, [safe]
            {
                if (safe == nullptr)
                    return;
                std::cerr << "FREESOUNDTEST preview playing=" << (int) safe->audioEngine->isPreviewPlaying()
                          << " panel=" << (int) (safe->freesoundPanel != nullptr)
                          << " clip file=" << ShepherdModel::getClip (safe->state(), 0, 0).getProperty (AudioClipIDs::audioFile).toString()
                          << " attribution=" << ShepherdModel::getClip (safe->state(), 0, 0).getProperty ("audioAttribution").toString()
                          << " audioBpm=" << ShepherdModel::getClip (safe->state(), 0, 0).getProperty (AudioClipIDs::audioBpm).toString()
                          << " downloading=" << (safe->freesoundDownloads.empty() ? -1.0f : safe->freesoundDownloads.begin()->second.second) << std::endl;
            });
        });
    const auto editClip = juce::StringArray::fromTokens (juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_EDIT_CLIP", {}), ",", "");
    if (editClip.size() == 2)
        juce::Timer::callAfterDelay (500, [safe = juce::Component::SafePointer<ShepherdUI> (this), editClip]
        {
            if (safe == nullptr)
                return;
            safe->openClipEditor (editClip[0].getIntValue() - 1, editClip[1].getIntValue() - 1);
            // SHEPHERD_DEBUG_EDIT_CLIP_NOTE=1: with its first note selected (all: all its notes, then moved up a semitone
            // and a step later, as with the arrow keys)
            if (juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_EDIT_CLIP_NOTE", {}) == "1")
                if (auto* editor = safe->getClipEditor())
                    editor->selectFirstNote();
            if (juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_EDIT_CLIP_NOTE", {}) == "all")
                if (auto* editor = safe->getClipEditor())
                {
                    editor->selectAllNotes();
                    editor->handleKey (juce::KeyPress (juce::KeyPress::upKey));
                    editor->handleKey (juce::KeyPress (juce::KeyPress::rightKey));
                }
            // SHEPHERD_DEBUG_EDIT_CLIP_STEPS=1: in the step sequencer view
            if (juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_EDIT_CLIP_STEPS", {}) == "1")
                if (auto* editor = safe->getClipEditor())
                    editor->debugStepsMode();
            // SHEPHERD_DEBUG_EDIT_CLIP_GENERATOR=<n>: opens the generator (Rnd+) and generates n times;
            // SHEPHERD_DEBUG_EDIT_CLIP_ALGORITHM=<name>[,<pattern>] uses that algorithm (and drum pattern, from 0)
            const int generations = juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_EDIT_CLIP_GENERATOR", "-1").getIntValue();
            if (generations >= 0)
                if (auto* editor = safe->getClipEditor())
                    editor->debugGenerate (generations, juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_EDIT_CLIP_ALGORITHM", {}).upToFirstOccurrenceOf (",", false, false),
                                           juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_EDIT_CLIP_ALGORITHM", {}).fromFirstOccurrenceOf (",", false, false).getIntValue());
            // SHEPHERD_DEBUG_EDIT_CLIP_FX_NOTES=<type>,<type>...: adds those MIDI effects to the clip's track (it plays
            // Macro Oscillator) and shows the notes they play
            const auto fxNotes = juce::StringArray::fromTokens (juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_EDIT_CLIP_FX_NOTES", {}), ",", "");
            if (! fxNotes.isEmpty() && safe->audioEngine != nullptr)
            {
                playBundledSynth (*safe->audioEngine, editClip[0].getIntValue() - 1);
                for (const auto& type : fxNotes)
                    safe->audioEngine->addEffect (editClip[0].getIntValue() - 1, type);
                if (auto* editor = safe->getClipEditor())
                    editor->debugShowEffectNotes();
            }
        });
    const auto trackPanel = juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_TRACK_PANEL", {}).getIntValue();
    if (trackPanel > 0)  // (after the Push's page, with SHEPHERD_DEBUG_TRACK_MODULATOR: it may set the modulators)
        juce::Timer::callAfterDelay (juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_TRACK_MODULATOR", {}).isNotEmpty() ? 2000 : 500,
                                     [safe = juce::Component::SafePointer<ShepherdUI> (this), trackPanel]
        {
            if (safe == nullptr)
                return;
            // SHEPHERD_DEBUG_TRACK_EFFECTS=<type>,<type>... adds effects (built-in types, or "plugin:<name>")
            // SHEPHERD_DEBUG_TRACK_INSTRUMENT=<name> plays the first instrument plugin whose name contains it (synth: Macro Oscillator;
            // device:<name>: that MIDI device)
            if (auto* engine = safe->audioEngine)
            {
                const auto instrument = juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_TRACK_INSTRUMENT", {});
                if (instrument == "synth")
                    playBundledSynth (*engine, trackPanel - 1);
                if (instrument.startsWith ("device:"))  // device:<name>: that MIDI device (with its definition's knobs)
                {
                    engine->performTrackAction (ACTION_ADDRESS_TRACK_SET_SOURCE, trackPanel - 1, { "device" });
                    safe->sequencer.performAction (ACTION_ADDRESS_TRACK_SET_HARDWARE_DEVICE,
                                                   { ShepherdModel::getTracks (safe->state())[(size_t) (trackPanel - 1)].getProperty (ShepherdIDs::uuid).toString(),
                                                     instrument.fromFirstOccurrenceOf (":", false, false) });
                }
                for (const auto& description : engine->getInstrumentPlugins())
                    if (instrument.isNotEmpty() && instrument != "synth" && description.name.containsIgnoreCase (instrument))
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
            // SHEPHERD_DEBUG_TRACK_MODULATOR=<slot> (from 1) opens that modulator's card
            const int modulator = juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_TRACK_MODULATOR", {}).getIntValue();
            if (auto* panel = dynamic_cast<TrackPanel*> (safe->sheet.get()); panel != nullptr && modulator > 0)
                panel->debugOpenModulator (modulator - 1);
        });
    if (juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_PUSH_SIMULATOR", {}) == "1")
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<ShepherdUI> (this)] { if (safe != nullptr) safe->showPushSimulator (true); });
   #if JUCE_MAC && JUCE_WEB_BROWSER
    // SHEPHERD_DEBUG_PUSH_TEST=1 (with SHEPHERD_DEBUG_PUSH_SIMULATOR=1): checks the link with the simulator from its page,
    // printing what it shows (colours of some pads and buttons, the display) and pressing some of its buttons
    if (juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_PUSH_TEST", {}) == "cc")
    {
        // The selected track's device controls on the knobs (pads playing notes)
        auto step = [safe = juce::Component::SafePointer<ShepherdUI> (this)] (int delay, juce::String script, juce::String label)
        {
            juce::Timer::callAfterDelay (delay, [safe, script, label]
            {
                if (safe == nullptr)
                    return;
                auto log = [safe, label] (const juce::String& result)
                {
                    if (safe == nullptr)
                        return;
                    juce::String knobs;
                    for (const auto& knob : safe->getKnobs())
                        knobs << knob.title << "=" << knob.value << "  ";
                    std::cerr << "PUSHTEST " << label << ": " << result << " | " << safe->instrumentControlsText() << " | " << knobs << std::endl;
                };
                if (auto* window = dynamic_cast<Push2SimulatorWindow*> (safe->pushSimulator.get()))
                    window->runScript (script, log);
            });
        };
        auto pressButton = [] (const char* trigger) { return juce::String ("(() => { const e = document.getElementById('") + trigger + "'); press(buttonsCurrentlyPressed, '" + trigger + "', e); release(buttonsCurrentlyPressed, '" + trigger + "', e); return 'pressed " + trigger + "'; })()"; };
        step (4000, pressButton ("cc50"), "Note");
        step (4600, "(() => { sendMidi([0xB0, 71, 5]); return 'encoder 1 +5'; })()", "Encoder 1");
        step (5200, pressButton ("cc103"), "Upper row 2");
        step (5800, pressButton ("cc63"), "Page right");
        step (6400, "(() => [...Array(8).keys()].map(i => document.getElementById('cc' + (102 + i)).style.backgroundColor).join(' '))()", "Upper row LEDs");
    }
    if (juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_PUSH_TEST", {}) == "editor")
    {
        // With SHEPHERD_DEBUG_EDIT_CLIP: the clip editor's step editor on the pads
        const juce::String padsProbe = R"JS((() => {
            const rows = [];
            for (let i = 0; i < 8; i++) {
                let row = '';
                for (let j = 0; j < 8; j++) {
                    const e = document.getElementById('nn' + (92 + j - 8 * i));
                    const bg = e.style.backgroundColor;
                    row += bg === 'transparent' || bg === '' ? '.' : bg === 'rgb(255, 255, 255)' ? (e.classList.contains('pulse') ? 'S' : 'W') : bg === 'rgb(255, 140, 0)' ? 'N' : 'n';
                }
                rows.push(row);
            }
            return rows.join(' ') + ' | up: ' + document.getElementById('cc46').style.backgroundColor + ', clip: ' + document.getElementById('cc113').style.backgroundColor;
        })())JS";
        auto padScript = [] (int note, bool down, bool up)
        {
            juce::String script = "(() => { const t = 'nn" + juce::String (note) + "', e = document.getElementById(t);";
            if (down) script << " press(padsCurrentlyPressed, t, e);";
            if (up) script << " release(padsCurrentlyPressed, t, e);";
            return script + " return 'pad " + juce::String (note) + "'; })()";
        };
        auto run = [safe = juce::Component::SafePointer<ShepherdUI> (this)] (int delay, juce::String script, juce::String label)
        {
            juce::Timer::callAfterDelay (delay, [safe, script, label]
            {
                if (safe == nullptr)
                    return;
                if (auto* window = dynamic_cast<Push2SimulatorWindow*> (safe->pushSimulator.get()))
                    window->runScript (script, [safe, label] (const juce::String& result)
                    {
                        if (safe == nullptr)
                            return;
                        const auto notes = ClipInfo::getNoteEvents (ShepherdModel::getClip (safe->state(), 0, 0));
                        std::cerr << "PUSHTEST " << label << ": " << result << " | notes in clip 1-1: " << notes.size() << std::endl;
                    });
            });
        };
        // Pad (column 7, top row) is note lowest+7 at step 7; nn36 is the bottom-left pad (lowest note, step 0)
        run (4000, padsProbe, "pads");
        run (4500, padScript (99, true, true), "tap empty top-right pad");
        run (5200, padsProbe, "after adding");
        run (5700, padScript (99, true, true), "tap it again");
        run (6400, padsProbe, "after removing");
        run (6900, padScript (36, true, false), "hold bottom-left pad");
        run (7900, padScript (36, false, true), "release it");
        run (8400, padsProbe, "after long press");
        run (8900, "(() => { const e = document.getElementById('cc46'); press(buttonsCurrentlyPressed, 'cc46', e); release(buttonsCurrentlyPressed, 'cc46', e); return 'Up'; })()", "Up");
        run (9500, padsProbe, "after Up");
    }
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
                                  << ", clip 1-2: " << (safe != nullptr ? (ClipInfo::fromState (ShepherdModel::getClip (safe->state(), 0, 1)).cuedToPlay ? "cued to play" : "not cued") : "")
                                  << ", clip 1-1: " << (safe != nullptr ? (ClipInfo::fromState (ShepherdModel::getClip (safe->state(), 0, 0)).cuedToPlay ? "cued to play" : ClipInfo::fromState (ShepherdModel::getClip (safe->state(), 0, 0)).playing ? "playing" : "stopped") : "")
                                  << ", pad notes held: " << (safe != nullptr ? (int) safe->pushPadNotesPlaying.size() : 0) << std::endl;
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
        const juce::String notesProbe = R"JS((() => {
            const c = (id) => { const e = document.getElementById(id); return e ? e.style.backgroundColor + (e.classList.contains('pulse') ? ' pulse' : '') : null; };
            return { pad_t1s8_root: c('nn36'), pad_t2s8: c('nn37'), pad_t2s7: c('nn45'), pad_t1s1: c('nn92'), note: c('cc50'), session: c('cc51'),
                     octaveUp: c('cc55'), upper1: c('cc102'), upper2: c('cc103') };
        })())JS";
        run (9000, press ("cc30"), "Setup (back to session)");
        run (9500, press ("cc50"), "Note");
        run (10000, notesProbe, "melodic pads");
        run (10500, "(() => { press(padsCurrentlyPressed, 'nn45', document.getElementById('nn45')); return 'holding pad nn45'; })()", "Hold pad");
        run (11000, notesProbe, "while holding");
        run (11500, "(() => { release(padsCurrentlyPressed, 'nn45', document.getElementById('nn45')); return 'released nn45'; })()", "Release pad");
        run (12000, press ("cc51"), "Session");
        run (12500, notesProbe, "clip pads again");
        run (13000, press ("cc102"), "Upper row 1");
        run (13800, notesProbe, "after upper row 1");
    }
   #endif
    // SHEPHERD_DEBUG_KEYBOARD=keys|4x4|16x8: shows the on-screen keyboard with that layout
    if (const auto keys = juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_KEYBOARD", {}); keys.isNotEmpty())
    {
        keyboardLayout = keys == "4x4" ? KeyboardPanel::Layout::pads4x4 : keys == "16x8" ? KeyboardPanel::Layout::pads16x8 : KeyboardPanel::Layout::keys;
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<ShepherdUI> (this)] { if (safe != nullptr) safe->showKeyboard (true); });
    }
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
            if (size.size() == 2 && ! safe->pluginWindows.empty())
                safe->pluginWindows.back()->setSize (size[0].getIntValue(), size[1].getIntValue());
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
                if (! ClipInfo::fromState (ShepherdModel::getClip (safe->state(), track, scene)).frozen)  // (a frozen clip refuses notes)
                    safe->clipAction (ACTION_ADDRESS_CLIP_SET_SEQUENCE, track, scene, { makeSequence (length, lowest, range, numNotes, noteLength) });
            safe->sequencer.performAction (ACTION_ADDRESS_SCENE_PLAY, { "0" });
            safe->sequencer.performAction (ACTION_ADDRESS_TRANSPORT_PLAY, {});
        });
    }
    // SHEPHERD_DEBUG_UNDO_TEST=1 (with SHEPHERD_DEBUG_DEMO=1): doubles clip 1-1, undoes twice and redoes, printing the clip
    if (juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_UNDO_TEST", {}) == "1")
    {
        auto count = [safe = juce::Component::SafePointer<ShepherdUI> (this)] (juce::String label)
        {
            if (safe == nullptr) return;
            std::cerr << "UNDOTEST " << label << ": notes 1-1=" << ClipInfo::getNoteEvents (ShepherdModel::getClip (safe->state(), 0, 0)).size()
                      << " len=" << ClipInfo::fromState (ShepherdModel::getClip (safe->state(), 0, 0)).length
                      << " playing=" << (int) ClipInfo::fromState (ShepherdModel::getClip (safe->state(), 0, 0)).playing
                      << " canUndo=" << safe->sequencer.canUndo() << " canRedo=" << safe->sequencer.canRedo()
                      << " modified=" << safe->sequencer.isSessionModified() << " title=" << safe->sessionTitle() << std::endl;
        };
        juce::Timer::callAfterDelay (1500, [count] { count ("after demo"); });
        juce::Timer::callAfterDelay (1600, [this, count] { clipAction (ACTION_ADDRESS_CLIP_DOUBLE, 0, 0); count ("doubled"); });
        juce::Timer::callAfterDelay (2400, [this, count] { undo(); count ("undo 1"); });
        juce::Timer::callAfterDelay (2600, [this, count] { undo(); count ("undo 2"); });
        juce::Timer::callAfterDelay (2800, [this, count] { redo(); count ("redo"); });
        juce::Timer::callAfterDelay (3600, [count] { count ("later"); });
        auto scenes = [safe = juce::Component::SafePointer<ShepherdUI> (this)] (juce::String label)
        {
            if (safe == nullptr) return;
            const auto a = ClipInfo::fromState (ShepherdModel::getClip (safe->state(), 0, 0));
            const auto b = ClipInfo::fromState (ShepherdModel::getClip (safe->state(), 0, 1));
            const auto c = ClipInfo::fromState (ShepherdModel::getClip (safe->state(), 0, 2));
            std::cerr << "UNDOTEST " << label << ": 1-1 playing=" << a.playing << " pos=" << a.playhead << " len=" << a.length
                      << " | 1-2 playing=" << b.playing << " pos=" << b.playhead << " len=" << b.length
                      << " | 1-3 len=" << c.length << " scene1=" << safe->sequencer.getSceneName (0) << " scene2=" << safe->sequencer.getSceneName (1) << " raw=" << safe->state().getChildWithName (ShepherdIDs::SESSION).getProperty (ShepherdIDs::sceneNames).toString() << std::endl;
        };
        juce::Timer::callAfterDelay (3700, [this, scenes] { sequencer.setSceneName (0, "Intro"); scenes ("before duplicate"); sequencer.performAction (ACTION_ADDRESS_SCENE_DUPLICATE, { "0" }); scenes ("right after"); });
        juce::Timer::callAfterDelay (3800, [scenes] { scenes ("100 ms after"); });
    }
    // SHEPHERD_DEBUG_FREEZE_TEST=1 (with SHEPHERD_DEBUG_DEMO=1): freezes clip 1-1 and prints its state and the levels
    if (juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_FREEZE_TEST", {}) == "1")
    {
        auto print = [safe = juce::Component::SafePointer<ShepherdUI> (this)] (juce::String label)
        {
            if (safe == nullptr || safe->audioEngine == nullptr) return;
            const auto clip = ShepherdModel::getClip (safe->state(), 0, 0);
            const auto [left, right] = safe->audioEngine->getAndResetPeakLevels (0);
            auto* c = safe->sequencer.getClipAt (0, 0);
            std::cerr << "FREEZETEST " << label << ": freezing=" << (int) clip.getProperty (ShepherdIDs::freezing, false)
                      << " file=" << clip.getProperty (ShepherdIDs::frozenAudioFile).toString()
                      << " progress=" << safe->audioEngine->getFreezeProgress (0)
                      << " start=" << [&] { float start = 0.0f; safe->audioEngine->getFreezeProgress (0, &start); return start; }()
                      << " audio=" << (c != nullptr && c->frozenAudio != nullptr ? c->frozenAudio->getNumSamples() : 0)
                      << " peak=" << juce::jmax (left, right) << " canUndo=" << safe->sequencer.canUndo() << std::endl;
        };
        juce::Timer::callAfterDelay (500, [this] { if (audioEngine != nullptr) playBundledSynth (*audioEngine, 0); });
        juce::Timer::callAfterDelay (1500, [this, print] { print ("before"); toggleFreeze (0, 0); print ("started"); });
        for (int i = 1; i <= 12; ++i)
            juce::Timer::callAfterDelay (1500 + i * 500, [print, i] { print ("t+" + juce::String (i * 0.5)); });
        juce::Timer::callAfterDelay (8200, [this, print] { sequencer.undo(); print ("undo"); });
        juce::Timer::callAfterDelay (8600, [print] { print ("after undo"); });
        juce::Timer::callAfterDelay (8700, [this, print] { sequencer.redo(); print ("redo"); });
        juce::Timer::callAfterDelay (9100, [print] { print ("after redo"); });
        // Copy and paste: frozen in the same track, a normal clip in another track
        juce::Timer::callAfterDelay (10000, [safe = juce::Component::SafePointer<ShepherdUI> (this)]
        {
            if (safe == nullptr) return;
            safe->sequencer.copyClip (0, 0);
            safe->sequencer.pasteClip (0, 5);
            safe->sequencer.pasteClip (1, 5);
            safe->sequencer.copySceneClips (0);
            safe->sequencer.pasteSceneClips (6);
        });
        juce::Timer::callAfterDelay (10500, [safe = juce::Component::SafePointer<ShepherdUI> (this)]
        {
            if (safe == nullptr) return;
            for (auto [t, c] : { std::pair<int, int> { 0, 5 }, { 1, 5 }, { 0, 6 }, { 1, 6 }, { 1, 0 } })
            {
                auto* clip = safe->sequencer.getClipAt (t, c);
                const auto clipState = ShepherdModel::getClip (safe->state(), t, c);
                std::cerr << "FREEZETEST pasted clip " << (t + 1) << "-" << (c + 1) << ": events=" << clipState.getNumChildren()
                          << " length=" << (double) clipState.getProperty (ShepherdIDs::clipLengthInBeats)
                          << " file=" << clipState.getProperty (ShepherdIDs::frozenAudioFile).toString()
                          << " audio=" << (clip != nullptr && clip->frozenAudio != nullptr ? clip->frozenAudio->getNumSamples() : 0) << std::endl;
            }
        });
        // Duplicating the scene: the copy is frozen too
        juce::Timer::callAfterDelay (9300, [this] { sequencer.performAction (ACTION_ADDRESS_SCENE_DUPLICATE, { "0" }); });
        juce::Timer::callAfterDelay (9800, [safe = juce::Component::SafePointer<ShepherdUI> (this)]
        {
            if (safe == nullptr) return;
            for (int c = 0; c < 3; ++c)
            {
                auto* clip = safe->sequencer.getClipAt (0, c);
                std::cerr << "FREEZETEST duplicated clip 1-" << (c + 1) << ": file="
                          << ShepherdModel::getClip (safe->state(), 0, c).getProperty (ShepherdIDs::frozenAudioFile).toString()
                          << " audio=" << (clip != nullptr && clip->frozenAudio != nullptr ? clip->frozenAudio->getNumSamples() : 0) << std::endl;
            }
        });
    }
    // SHEPHERD_DEBUG_AUTOMATION_TEST=1 (with SHEPHERD_DEBUG_DEMO=1): records a sweep of Macro Oscillator's harmonics in clip 1-1,
    // then prints its lane and the value that the automation plays
    if (juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_AUTOMATION_TEST", {}) == "1")
    {
        juce::Timer::callAfterDelay (500, [this] { if (audioEngine != nullptr) playBundledSynth (*audioEngine, 0); });
        juce::Timer::callAfterDelay (1200, [this] { clipAction (ACTION_ADDRESS_CLIP_RECORD_ON_OFF, 0, 0); });
        for (int i = 0; i < 40; ++i)
            juce::Timer::callAfterDelay (3000 + i * 50, [this, i] { if (audioEngine != nullptr) audioEngine->setControllerValue (0, "param:1", (float) i / 40.0f); });
        juce::Timer::callAfterDelay (5200, [this] { clipAction (ACTION_ADDRESS_CLIP_RECORD_ON_OFF, 0, 0); });
        for (int i = 0; i < 12; ++i)
            juce::Timer::callAfterDelay (5600 + i * 400, [safe = juce::Component::SafePointer<ShepherdUI> (this), i]
            {
                if (safe == nullptr || safe->audioEngine == nullptr) return;
                const auto clip = ShepherdModel::getClip (safe->state(), 0, 0);
                juce::String lanes;
                for (const auto& event : clip)
                    if ((int) event.getProperty (ShepherdIDs::type, -1) == SequenceEventType::automation)
                        lanes << event.getProperty (ShepherdIDs::controller).toString() << "=" << event.getProperty (ShepherdIDs::points).toString().substring (0, 80) << "... ";
                std::cerr << "AUTOTEST " << i << " recording=" << (int) clip.getProperty (ShepherdIDs::recording, false)
                          << " pos=" << (double) clip.getProperty (ShepherdIDs::playheadPositionInBeats, 0.0)
                          << " harmonics=" << [&] { const auto slot = safe->audioEngine->getInstrumentSlot (0);
                                                    return slot != nullptr && slot->instance != nullptr ? slot->instance->getParameters()[1]->getValue() : -1.0f; }() << " lanes: " << lanes << std::endl;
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
        // The session recordings it makes go to a temporary folder (not kept in the settings)
        if (audioEngine != nullptr)
            audioEngine->getSessionRecorder().setFolder (juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Shepherd stress recordings"));
        timer->callback = [this, random = std::make_shared<juce::Random> (juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_STRESS_SEED", "7").getLargeIntValue())] { debugStressStep (*random); };
        timer->startTimer (20);
        debugStressTimer = std::move (timer);
    }
    const auto snapshotPath = juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_SNAPSHOT", {});
    if (snapshotPath.isNotEmpty())
    {
        snapshotting = true;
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
            // (update gave it what to show)
            juce::File pushFile (file.getSiblingFile (file.getFileNameWithoutExtension() + "-push2.png"));
            pushFile.deleteFile();
            juce::FileOutputStream pushStream (pushFile);
            juce::PNGImageFormat().writeImageToStream (safe->pushDisplay.render(), pushStream);
            juce::JUCEApplicationBase::quit();
        });
    }
}
