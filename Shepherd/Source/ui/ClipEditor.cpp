/*
  ==============================================================================

    ClipEditor.cpp

  ==============================================================================
*/

#include "ClipEditor.h"
#include "PushPages.h"
#include "AudioFilePicker.h"
#include "ClipGenerators.h"
#include "../MidiEffects.h"

namespace
{
   #if SHEPHERD_SPECTRAL_STRETCH
    constexpr std::array stretchFactors { 2, 4, 8, 16, 32, 64, 128 };
    constexpr std::array stretchWindows { 50, 125, 250, 500, 1000 };
    const juce::Colour spectralBlue (0xffa4acf4), spectralGreen (0xff82ddc9);
   #endif

    juce::String quantizationLabel (double step)
    {
        if (step == 0.25) return "16th note";
        if (step == 0.5) return "8th note";
        if (step == 1.0) return "4th note";
        if (step == 0.125) return "32nd note";
        return step > 0.0 ? juce::String (step, 3) : juce::String ("-");
    }

    juce::String snapLabel (double step)
    {
        if (step == 0.0625) return "1/64";
        if (step == 0.125) return "1/32";
        if (step == 0.25) return "1/16";
        if (step == 0.5) return "1/8";
        if (step == 1.0) return "1/4";
        if (step == 2.0) return "1/2";
        if (step == 4.0) return "1/1";
        return step > 0.0 ? juce::String (step, 3) + " beats" : juce::String ("Off");
    }

    juce::String noteName (int note) { return juce::MidiMessage::getMidiNoteName (note, true, true, 3); }

    bool isBlackKey (int note) { const int n = note % 12; return n == 1 || n == 3 || n == 6 || n == 8 || n == 10; }

    juce::String multiplierLabel (double multiplier)
    {
        auto text = juce::String (multiplier, 3);
        while (text.containsChar ('.') && (text.endsWithChar ('0') || text.endsWithChar ('.')))
            text = text.dropLastCharacters (1);
        return "x" + text;
    }

    juce::String lengthLabel (double beats, int meter)
    {
        const auto text = juce::String (beats, beats == std::round (beats) ? 0 : 2) + (beats == 1.0 ? " beat" : " beats");
        const double bars = beats / juce::jmax (1, meter);
        return bars == std::round (bars) ? text + " (" + juce::String ((int) bars) + (bars == 1.0 ? " bar)" : " bars)") : text;
    }

    /** "2 bars", or "6 beats" if it isn't whole bars. */
    juce::String barsLabel (double beats, int meter)
    {
        const double bars = beats / juce::jmax (1, meter);
        if (bars == std::round (bars))
            return juce::String ((int) bars) + (bars == 1.0 ? " bar" : " bars");
        return juce::String (beats, beats == std::round (beats) ? 0 : 2) + (beats == 1.0 ? " beat" : " beats");
    }

    constexpr double maxUTime = 0.5;  // Beats, either way (the note controls' range)

    // The step sequencer's settings, in the clip
    const juce::Identifier& editorViewId = ShepherdIDs::editorView, & stepRowsId = ShepherdIDs::stepRows, & stepBaseNoteId = ShepherdIDs::stepBaseNote,
                          & stepSizeId = ShepherdIDs::stepSize, & stepDrumNamesId = ShepherdIDs::stepDrumNames,
                          & stepRowNamesId = ShepherdIDs::stepRowNames, & stepPluginNamesId = ShepherdIDs::stepPluginNames;
    const juce::StringArray rowNamesValues { "notes", "numbers", "drums" }, rowNamesLabels { "Note names", "Note numbers", "Drum names" };

    // General MIDI drum names (35..81)
    juce::String drumName (int note)
    {
        static const char* names[] = { "Kick 2", "Kick", "Rim", "Snare", "Clap", "Snare 2", "Low tom 2", "Closed hat", "Low tom",
                                       "Pedal hat", "Mid tom 2", "Open hat", "Mid tom", "High tom 2", "Crash", "High tom", "Ride",
                                       "China", "Ride bell", "Tambourine", "Splash", "Cowbell", "Crash 2", "Vibraslap", "Ride 2",
                                       "Hi bongo", "Low bongo", "Mute conga", "Open conga", "Low conga", "High timbale", "Low timbale",
                                       "High agogo", "Low agogo", "Cabasa", "Maracas", "Short whistle", "Long whistle", "Short guiro",
                                       "Long guiro", "Claves", "Hi wood block", "Low wood block", "Mute cuica", "Open cuica",
                                       "Mute triangle", "Open triangle" };
        return note >= 35 && note <= 81 ? juce::String (names[note - 35]) : juce::String();
    }

    // Classic drum patterns: 16 steps (16th notes) per instrument (General MIDI notes), "x" a hit
    struct DrumPattern { const char* name; std::vector<std::pair<int, const char*>> parts; };
    const std::vector<DrumPattern>& drumPatterns()
    {
        static const std::vector<DrumPattern> patterns {
            { "Four on the floor (house)", { { 36, "x...x...x...x..." }, { 39, "....x.......x..." }, { 46, "..x...x...x...x." }, { 42, "x.x.x.x.x.x.x.x." } } },
            { "Rock", { { 36, "x.......x.x....." }, { 38, "....x.......x..." }, { 42, "x.x.x.x.x.x.x.x." } } },
            { "Boom bap (hip hop)", { { 36, "x......x..x....." }, { 38, "....x.......x..." }, { 42, "x.x.x.x.x.x.x.x." } } },
            { "Disco", { { 36, "x...x...x...x..." }, { 38, "....x.......x..." }, { 46, "..x...x...x...x." }, { 42, "x...x...x...x..." } } },
            { "Techno", { { 36, "x...x...x...x..." }, { 39, "....x.......x..." }, { 46, "..x...x...x...x." }, { 42, "xxxxxxxxxxxxxxxx" } } },
            { "Trap (half time)", { { 36, "x......x.x......" }, { 38, "........x......." }, { 42, "xxxxxxxxxxxxxxxx" } } },
            { "Breakbeat", { { 36, "x.x.......xx...." }, { 38, "....x..x.x..x..x" }, { 42, "x.x.x.x.x.x.x.x." } } },
            { "Drum & bass (two step)", { { 36, "x.........x....." }, { 38, "....x.......x..." }, { 42, "x.x.x.x.x.x.x.x." } } },
            { "Funk", { { 36, "x.x...x...x..x.." }, { 38, "....x..x.x..x..." }, { 42, "xxxxxxxxxxxxxxxx" } } },
            { "Reggaeton (dembow)", { { 36, "x...x...x...x..." }, { 37, "...x..x....x..x." }, { 42, "x.x.x.x.x.x.x.x." } } },
            { "Bossa nova", { { 36, "x..xx..xx..xx..x" }, { 37, "x..x..x...x..x.." }, { 42, "xxxxxxxxxxxxxxxx" } } },
            { "Electro", { { 36, "x.....x...x.x..." }, { 39, "....x.......x..." }, { 42, "x.x.x.x.x.x.x.x." } } },
            { "Shuffle", { { 36, "x.....x.x.....x." }, { 38, "....x.......x..." }, { 42, "x.xx.xx.xx.xx.xx" } } },
            // Full kits (the 16 pads of a drum rack, 36..51: kick, rim, snare, clap, snare 2, low tom 2, closed hat, low tom,
            // pedal hat, mid tom 2, open hat, mid tom, high tom 2, crash, high tom, ride); 32 steps: two bars
            { "Rock, tom fill (kit)", { { 49, "X..............................." }, { 36, "x.......x.x.....x.......x.x....." },
                                        { 38, "....X.......X.......X..........." }, { 42, "x.x.x.x.x.x.x.x.x.x.x.x........." },
                                        { 50, "........................xx......" }, { 47, "..........................xx...." },
                                        { 43, "............................xx.x" }, { 40, "......................xx........" } } },
            { "Funk, ghost notes (kit)", { { 36, "X.x...x...x..x..X.x...x..x...x.." }, { 38, "....X..o.o..X..o....X..o.o..X.o." },
                                           { 42, "x.xxx.x.x.xxx.x.x.xxx.x.x.xxx..." }, { 46, "..............................x." },
                                           { 44, "....x.......x.......x.......x..." }, { 37, "......................x........." } } },
            { "House, full (kit)", { { 49, "X..............................." }, { 36, "X...x...x...x...X...x...x...x..." },
                                     { 39, "....x.......x.......x.......x..x" }, { 42, "x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.x." },
                                     { 46, "..x...x...x...x...x...x...x...x." }, { 37, "...x..x....x.......x..x....x.x.." },
                                     { 51, "x...x...x...x...x...x...x...x..." }, { 45, "..............x..............xx." } } },
            { "Samba (kit)", { { 36, "x..x...xx..x...xx..x...xx..x...x" }, { 43, "...x.......x.......x.......x...." },
                               { 37, "x.x..x.x..x.x.x.x.x..x.x..x.x.x." }, { 44, "x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.x." },
                               { 50, ".x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.x" }, { 39, "....x.......x.......x.......x..." },
                               { 49, "X..............................." } } },
            { "Songo (afro-cuban kit)", { { 36, "...x..x....x..x....x..x....x..x." }, { 37, "..x..x....x..x....x..x....x..x.." },
                                          { 38, "....o..o.o..o..x....o..o.o..o..x" }, { 51, "x.xxx.xxx.xxx.xxx.xxx.xxx.xxx.xx" },
                                          { 44, "....x.......x.......x.......x..." }, { 47, "...........x...............x...." },
                                          { 43, "..............x...............x." }, { 50, ".......x...............x........" } } },
            { "Afrobeat (kit)", { { 36, "x...x.....x.x...x...x.....x.x..." }, { 38, "....x..o.o..x.......x..o.o..x..o" },
                                  { 42, "x.xxx.xxx.xxx.xxx.xxx.xxx.xxx.xx" }, { 46, "..............x...............x." },
                                  { 47, "...x.......x.......x.......x...." }, { 43, ".........x..............x......." },
                                  { 37, "x..x..x...x..x..x..x..x...x..x.." } } },
            { "Jungle (amen kit)", { { 36, "x.x.......xx....x.x.......x....." }, { 38, "....x..o.o..x..o....x..o.o....x." },
                                     { 40, "...............................x" }, { 51, "x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.x." },
                                     { 49, "..........................X....." }, { 42, ".x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.x" } } },
            { "Trap, rolls (kit)", { { 36, "x......x.x........x.....x..x...." }, { 39, "........X...............X......." },
                                     { 42, "x.x.x.x.xxxxx.x.x.x.x.x.x.xxxxxx" }, { 46, "......x...............x........." },
                                     { 37, "...........x.......x...........x" }, { 48, "............................x.x." },
                                     { 45, ".............................x.x" }, { 49, "X..............................." } } },
            { "Disco, toms (kit)", { { 36, "x...x...x...x...x...x...x...x..." }, { 38, "....x.......x.......x.......x..." },
                                     { 39, "....x.......x.......x.......x..." }, { 46, "..x...x...x...x...x...x...x...x." },
                                     { 42, "x...x...x...x...x...x...x...x..." }, { 48, "........................x.x....." },
                                     { 45, "..........................x.x..." }, { 41, "............................x.x." },
                                     { 49, "X..............................." } } },
            { "Electro, 16 pads", { { 36, "x.....x...x.x...x.....x...x..x.." }, { 37, "..x.....x.....x...x.....x....x.." },
                                    { 38, "....x.......x.......x.......x..." }, { 39, "....x.......x.......x.......x..x" },
                                    { 40, "...............o...............o" }, { 41, "...........................x...." },
                                    { 42, "x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.x." }, { 43, ".........x.................x...." },
                                    { 44, ".x...x...x...x...x...x...x...x.." }, { 45, "...........x...........x........" },
                                    { 46, "..............x...............x." }, { 47, "......x...............x........." },
                                    { 48, "...............x..............x." }, { 49, "X..............................." },
                                    { 50, "..x............................." }, { 51, "x...x...x...x...x...x...x...x..." } } },
        };
        return patterns;
    }
}

void ClipEditor::NoteValueControl::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (juce::Colours::black.withAlpha (0.8f));
    g.fillRoundedRectangle (b, 5.0f);
    g.setColour (colour.withAlpha (0.8f));
    g.drawRoundedRectangle (b, 5.0f, 1.5f);
    // The value as a bar at the bottom
    const float position = getPosition ? juce::jlimit (0.0f, 1.0f, getPosition()) : 0.0f;
    auto bar = b.reduced (6.0f, 4.0f).removeFromBottom (3.0f);
    g.setColour (ShepherdColours::white.withAlpha (0.15f));
    g.fillRoundedRectangle (bar, 1.5f);
    g.setColour (colour);
    g.fillRoundedRectangle (bar.withWidth (juce::jmax (3.0f, bar.getWidth() * position)), 1.5f);
    auto text = b.reduced (8.0f, 0.0f).withTrimmedBottom (6.0f);
    g.setColour (ShepherdColours::dimText);
    g.setFont (juce::Font (juce::FontOptions (12.0f, juce::Font::bold)));
    g.drawText (title.toUpperCase(), text, juce::Justification::centredLeft);
    g.setColour (ShepherdColours::white);
    g.setFont (juce::Font (juce::FontOptions (15.0f, juce::Font::bold)));
    g.drawText (getText ? getText() : juce::String(), text, juce::Justification::centredRight);
}

ClipEditor::ClipEditor (Sequencer& sequencerToUse) : sequencer (sequencerToUse)
{
    playButton.onTap = [this] { clipAction (ACTION_ADDRESS_CLIP_PLAY_STOP); };
    recordButton.onTap = [this] { clipAction (ACTION_ADDRESS_CLIP_RECORD_ON_OFF); };
    quantizeButton.onTap = [this]
    {
        // No quantization -> 16th -> 8th -> 4th notes -> no quantization
        const double step = clipInfo().quantizationStep;
        const double next = step == 0.0 ? 0.25 : step == 0.25 ? 0.5 : step == 0.5 ? 1.0 : 0.0;
        clipAction (ACTION_ADDRESS_CLIP_QUANTIZE, { juce::String (next) });
        if (notify) notify ("Quantization: " + quantizationLabel (next));
    };
    doubleButton.onTap = [this] { clipAction (ACTION_ADDRESS_CLIP_DOUBLE); if (notify) notify ("Doubled clip"); };
    clearButton.onTap = [this]
    {
        // The selected notes, if any; otherwise all the clip
        if (deleteSelectedNotes())
            return;
        clipAction (ACTION_ADDRESS_CLIP_CLEAR);
        selectNote ({});
        if (notify) notify ("Cleared clip");
    };
    undoButton.onTap = [this] { if (notify) notify ((bool) sequencer.performAction (ACTION_ADDRESS_SESSION_UNDO, {}).result["done"] ? "Undo" : "Nothing to undo"); };
    freezeButton.onTap = [this] { if (onFreeze) onFreeze (track, scene); };
    deleteNoteButton.onTap = [this] { deleteSelectedNotes(); };
    generateButton.onTap = [this] { setGeneratorShown (mode != Mode::generator); };
    pushPanelBackButton.onTap = [this] { goBack(); };
    pushPageButton.onTap = [this] { setPushClipPage (1 - pushClipPage); };
    pushRowDefaultButton.onTap = [this] { if (polymeter() && ! refuseIfFrozen()) setRowLength (pushRowNote, 0); };
    pushClearRowButton.onTap = [this] { if (! refuseIfFrozen()) { clearRow (pushRowNote); update(); } };
    pushSelectAllButton.onTap = [this] { if (! refuseIfFrozen()) { selectAllNotes(); update(); } };
    pushTrimButton.onTap = [this] { if (! refuseIfFrozen() && selectedNote.isNotEmpty()) showPushPanel (PushPanel::trimStart); };
    pushPlayFromButton.onTap = [this] { showPushPanel (PushPanel::playFrom); };
    pushWaveformButton.onTap = [this] { showPushPanel (PushPanel::waveform); };
    pushWaveformFitButton.onTap = [this] { pushAudioRange = {}; };
    noteBackButton.onTap = [this] { goBack(); };
    generatorBackButton.onTap = [this] { goBack(); };
    runGeneratorButton.onTap = [this] { generateSequence(); };
    pushAutoApplyButton.onTap = [this] { setClipProperty (ShepherdIDs::generatorAutoApply, ! generatorAutoApply()); generatorPanel.refresh(); };
    pushPatternButton.onTap = [this]
    {
        MenuModel menu;
        menu.addSectionHeader ("Drum patterns");
        for (int i = 0; i < (int) drumPatterns().size(); ++i)
            menu.addItem (drumPatterns()[(size_t) i].name, true, patternIndex == i, [this, i]
            {
                patternIndex = i;
                generatorPanel.refresh();
                generatorChanged();
            });
        if (showMenuOnPush)
            showMenuOnPush (menu, true);
    };
    copyButton.onTap = [this]
    {
        if (clipInfo().isEmpty())
        {
            if (notify) notify ("The clip is empty");
            return;
        }
        clipAction (ACTION_ADDRESS_CLIP_COPY);
        if (notify) notify ("Copied clip " + juce::String (track + 1) + "-" + juce::String (scene + 1));
    };
    pasteButton.onTap = [this]
    {
        if (! sequencer.hasCopiedClip())
        {
            if (notify) notify ("No clip copied: Copy one first");
            return;
        }
        clipAction (ACTION_ADDRESS_CLIP_PASTE);
        if (notify) notify ("Pasted in clip " + juce::String (track + 1) + "-" + juce::String (scene + 1));
    };
    // The step's length (the step sequencer's; the piano roll snaps to 16th notes)
    gridButton.onTap = [this]
    {
        if (! stepsMode())
        {
            snapIndex = (snapIndex + 1) % (int) snaps.size();
            return;
        }
        const double current = stepSize();
        double next = snaps[1];
        for (size_t i = 1; i < snaps.size(); ++i)
            if (snaps[i] == current)
                next = snaps[i + 1 < snaps.size() ? i + 1 : 1];
        setClipProperty (stepSizeId, next);
        update();
    };
    viewButton.onTap = [this] { setStepsMode (! stepsMode()); };
    stepRowsButton.onTap = [this] { showStepRowsMenu(); };
    polymeterButton.onTap = [this]
    {
        const bool on = ! polymeter();
        setClipProperty (ShepherdIDs::polymeter, on);
        viewScale = 0.0;  // Fit the clip's new length
        update();
        if (notify) notify (on ? "Polymeter: each row loops at its length (long press a row to set it)" : "Polymeter off: all rows loop at the clip's length");
    };
    maxLengthButton.onTap = [this] { showMaxLengthMenu(); };
    closeButton.onTap = [this] { if (onClose) onClose(); };
    expressionButton.onTap = [this] { showExpressionMenu(); };
    lanesButton.onTap = [this] { showLanesMenu(); };
    expandButton.onTap = [this]
    {
        expanded = ! expanded;
        update();
        if (onLayoutChanged)
            onLayoutChanged();
    };
    bpmMultiplierButton.onTap = [this]
    {
        const double current = clipInfo().bpmMultiplier;
        juce::PopupMenu menu;
        menu.addSectionHeader ("BPM multiplier");
        for (double multiplier : { 0.25, 0.5, 0.75, 1.0, 1.5, 2.0, 3.0, 4.0 })
            menu.addItem (multiplierLabel (multiplier), true, std::abs (current - multiplier) < 0.0005, [safe = juce::Component::SafePointer<ClipEditor> (this), multiplier]
            {
                if (safe == nullptr)
                    return;
                safe->clipAction (ACTION_ADDRESS_CLIP_SET_BPM_MULTIPLIER, { juce::String (multiplier) });
                if (safe->notify)
                    safe->notify ("BPM multiplier: " + multiplierLabel (multiplier));
            });
        menu.addSeparator();
        menu.addItem ("Other value...", [safe = juce::Component::SafePointer<ClipEditor> (this), current]
        {
            if (safe == nullptr)
                return;
            auto* window = new juce::AlertWindow ("BPM multiplier", "The clip plays at the session's tempo multiplied by this value (0.01 to 16)", juce::MessageBoxIconType::NoIcon);
            window->addTextEditor ("value", multiplierLabel (current).substring (1), "Multiplier");
            window->addButton ("Set", 1, juce::KeyPress (juce::KeyPress::returnKey));
            window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            window->enterModalState (true, juce::ModalCallbackFunction::create ([safe, window] (int result)
            {
                if (safe == nullptr || result != 1)
                    return;
                const auto text = window->getTextEditorContents ("value").trim().trimCharactersAtStart ("xX");
                const double value = text.getDoubleValue();
                if (value < 0.01 || value > 16.0)
                {
                    if (safe->notify) safe->notify ("The BPM multiplier must be between 0.01 and 16");
                    return;
                }
                safe->clipAction (ACTION_ADDRESS_CLIP_SET_BPM_MULTIPLIER, { juce::String (value, 4) });
                if (safe->notify)
                    safe->notify ("BPM multiplier: " + multiplierLabel (value));
            }), true);
        });
        ShepherdMenus::show (menu, juce::PopupMenu::Options().withTargetComponent (&bpmMultiplierButton));
    };
    zoomInButton.onTap = [this] { if (audioMode()) audioView.zoom (0.5); else zoom (0.5); update(); };
    zoomOutButton.onTap = [this] { if (audioMode()) audioView.zoom (2.0); else zoom (2.0); update(); };
    zoomFitButton.onTap = [this] { if (audioMode()) audioView.fit(); viewScale = 0.0; viewStart = 0.0; update(); };

    // Audio clips: the file, gain, speed, stretch and pitch
    loadAudioButton.onTap = [this] { loadAudioFile(); };
   #if SHEPHERD_SPECTRAL_STRETCH
    spectralStretchButton.onTap = [this] { showSpectralStretch(); };
    pushSpectralButton.onTap = [this] { showPushPanel (PushPanel::spectralStretch); };
    renderSpectralButton.setLed (ShepherdColours::green);
    renderSpectralButton.onTap = [this]
    {
        renderSpectralStretch (stretchFactors[(size_t) stretchFactorIndex], stretchWindows[(size_t) stretchWindowIndex]);
    };
    addChildComponent (spectralStretchButton);
   #endif
    automateButton.onTap = [this] { toggleAutomate(); };
    freesoundButton.onTap = [this] { if (onImportFromFreesound) onImportFromFreesound (track, scene); };
    auto clipValue = [this] (const juce::Identifier& id, double defaultValue) { return (double) clipState().getProperty (id, defaultValue); };
    gainControl.getText = [clipValue] { const double db = clipValue (AudioClipIDs::audioGain, 0.0); return (db > 0.0 ? "+" : "") + juce::String (db, 1) + " dB"; };
    gainControl.getPosition = [clipValue] { return (float) ((clipValue (AudioClipIDs::audioGain, 0.0) + 60.0) / 72.0); };
    gainControl.onDrag = [this, clipValue] (float pixels)
    {
        setClipProperty (AudioClipIDs::audioGain, juce::jlimit (-60.0, 12.0, clipValue (AudioClipIDs::audioGain, 0.0) + pixels * 0.1));
    };
    gainControl.onReset = [this] { setClipProperty (AudioClipIDs::audioGain, 0.0); };
    speedControl.getText = [clipValue] { return "x" + juce::String (clipValue (AudioClipIDs::audioSpeed, 1.0), 3); };
    speedControl.getPosition = [clipValue] { return (float) (0.5 + std::log2 (clipValue (AudioClipIDs::audioSpeed, 1.0)) / 4.0); };
    speedControl.onDrag = [this, clipValue] (float pixels)
    {
        setClipProperty (AudioClipIDs::audioSpeed, juce::jlimit (0.25, 4.0, clipValue (AudioClipIDs::audioSpeed, 1.0) * std::pow (2.0, pixels / 600.0)));
    };
    speedControl.onReset = [this] { setClipProperty (AudioClipIDs::audioSpeed, 1.0); };
    auto stretchValue = [this, clipValue] { return pendingStretch > 0.0f ? (double) pendingStretch : clipValue (AudioClipIDs::audioStretch, 1.0); };
    stretchControl.getText = [stretchValue] { return "x" + juce::String (stretchValue(), 3); };
    stretchControl.getPosition = [stretchValue] { return (float) (0.5 + std::log2 (stretchValue()) / 4.0); };
    stretchControl.onDrag = [this, stretchValue] (float pixels) { pendingStretch = (float) juce::jlimit (0.25, 4.0, stretchValue() * std::pow (2.0, pixels / 600.0)); };
    stretchControl.onRelease = [this]
    {
        if (pendingStretch > 0.0f)
            setClipProperty (AudioClipIDs::audioStretch, std::round (pendingStretch * 1000.0f) / 1000.0f);
        pendingStretch = -1.0f;
    };
    stretchControl.onReset = [this] { pendingStretch = -1.0f; setClipProperty (AudioClipIDs::audioStretch, 1.0); };
    auto pitchValue = [this, clipValue] { return pendingPitch > -50.0f ? (double) pendingPitch : clipValue (AudioClipIDs::audioPitch, 0.0); };
    pitchControl.getText = [pitchValue] { const double st = pitchValue(); return (st > 0.0 ? "+" : "") + juce::String (st, 1) + " st"; };
    pitchControl.getPosition = [pitchValue] { return (float) ((pitchValue() + 24.0) / 48.0); };
    pitchControl.onDrag = [this, pitchValue] (float pixels) { pendingPitch = (float) juce::jlimit (-24.0, 24.0, pitchValue() + pixels * 0.05); };
    pitchControl.onRelease = [this]
    {
        if (pendingPitch > -50.0f)
            setClipProperty (AudioClipIDs::audioPitch, std::round (pendingPitch * 10.0f) / 10.0f);
        pendingPitch = -100.0f;
    };
    pitchControl.onReset = [this] { pendingPitch = -100.0f; setClipProperty (AudioClipIDs::audioPitch, 0.0); };
    // The tempo of the audio, and whether the clip follows the tempo (its audio stretched by audio BPM / tempo)
    auto clipTempo = [this] { return clipInfo().tempo (clipState()); };
    auto audioBpmValue = [this, clipValue, clipTempo] { return pendingAudioBpm > 0.0f ? (double) pendingAudioBpm : clipValue (AudioClipIDs::audioBpm, clipTempo()); };
    audioBpmControl.getText = [audioBpmValue] { return juce::String (audioBpmValue(), 1); };
    audioBpmControl.getPosition = [audioBpmValue] { return (float) juce::jlimit (0.0, 1.0, (audioBpmValue() - 40.0) / 200.0); };
    audioBpmControl.onDrag = [this, audioBpmValue] (float pixels) { pendingAudioBpm = (float) juce::jlimit (10.0, 999.0, audioBpmValue() + pixels * 0.1); };
    audioBpmControl.onRelease = [this]
    {
        if (pendingAudioBpm > 0.0f)
            setClipProperty (AudioClipIDs::audioBpm, std::round (pendingAudioBpm * 10.0f) / 10.0f);
        pendingAudioBpm = -1.0f;
    };
    audioBpmControl.onReset = [this, clipTempo] { pendingAudioBpm = -1.0f; setClipProperty (AudioClipIDs::audioBpm, std::round (clipTempo() * 100.0) / 100.0); };  // The tempo now
    followTempoButton.onTap = [this, clipValue]
    {
        const bool follow = ! (bool) clipState().getProperty (AudioClipIDs::audioFollowTempo, false);
        setClipProperty (AudioClipIDs::audioFollowTempo, follow);
        if (notify) notify (follow ? "The audio follows the tempo (it was " + juce::String (clipValue (AudioClipIDs::audioBpm, 0.0), 1) + " BPM)" : "The audio doesn't follow the tempo");
    };

    // Frozen clips: what would need them frozen again can't be changed
    for (auto* button : { &recordButton, &quantizeButton, &doubleButton, &generateButton, &expressionButton, &lanesButton, &deleteNoteButton,
                          &polymeterButton, &maxLengthButton })
    {
        auto tap = button->onTap;
        button->onTap = [this, tap] { if (! refuseIfFrozen() && tap) tap(); };
    }

    // The selected notes' velocity, chance and micro time (all get the value of the one shown)
    auto editSelected = [this] (const char* property, juce::var value)
    {
        for (const auto& uuid : selectedNotes)
        {
            juce::DynamicObject::Ptr properties = new juce::DynamicObject();
            properties->setProperty (property, value);
            editNote (uuid, properties);
        }
    };
    velocityControl.getText = [this] { const auto note = getNote (selectedNote); return note ? juce::String (juce::roundToInt (note->velocity * 127.0f)) : juce::String(); };
    velocityControl.getPosition = [this] { const auto note = getNote (selectedNote); return note ? note->velocity : 0.0f; };
    velocityControl.onDrag = [this, editSelected] (float pixels)
    {
        if (const auto note = getNote (selectedNote))
        {
            lastVelocity = juce::jlimit (1.0f / 127.0f, 1.0f, note->velocity + pixels * 0.5f / 127.0f);  // New notes too
            editSelected ("midiVelocity", lastVelocity);
        }
    };
    velocityControl.onReset = [this, editSelected] { lastVelocity = 100.0f / 127.0f; editSelected ("midiVelocity", lastVelocity); };
    chanceControl.getText = [this] { const auto note = getNote (selectedNote); return note ? juce::String (juce::roundToInt (note->chance * 100.0f)) + "%" : juce::String(); };
    chanceControl.getPosition = [this] { const auto note = getNote (selectedNote); return note ? note->chance : 0.0f; };
    chanceControl.onDrag = [this, editSelected] (float pixels)
    {
        if (const auto note = getNote (selectedNote))
            editSelected ("chance", juce::jlimit (0.0f, 1.0f, note->chance + pixels * 0.004f));
    };
    chanceControl.onReset = [editSelected] { editSelected ("chance", 1.0f); };
    uTimeControl.getText = [this]
    {
        const auto note = getNote (selectedNote);
        return note ? (note->uTime > 0.0 ? "+" : "") + juce::String (note->uTime, 3) : juce::String();
    };
    uTimeControl.getPosition = [this] { const auto note = getNote (selectedNote); return note ? (float) (0.5 + note->uTime / (2.0 * maxUTime)) : 0.5f; };
    uTimeControl.onDrag = [this, editSelected] (float pixels)
    {
        if (const auto note = getNote (selectedNote))
            editSelected ("utime", juce::jlimit (-maxUTime, maxUTime, note->uTime + (double) pixels * 0.001));
    };
    uTimeControl.onReset = [editSelected] { editSelected ("utime", 0.0); };

    for (auto* button : { &playButton, &recordButton, &quantizeButton, &doubleButton, &clearButton, &undoButton,
                          &freezeButton, &generateButton, &gridButton, &bpmMultiplierButton, &expressionButton, &lanesButton, &expandButton, &closeButton,
                          &viewButton, &stepRowsButton, &polymeterButton })
        addAndMakeVisible (button);
    addChildComponent (effectNotesButton);
    effectNotesButton.onTap = [this] { setEffectNotesShown (! showEffectNotes); };
    addChildComponent (maxLengthButton);
    addChildComponent (loadAudioButton);
    addChildComponent (followTempoButton);
    addChildComponent (freesoundButton);
    addChildComponent (deleteNoteButton);  // Only for the Push 2
    addAndMakeVisible (roll);
    addChildComponent (audioView);
    timeScrollBar.setAutoHide (false);
    timeScrollBar.addListener (this);
    timeScrollBar.setColour (juce::ScrollBar::thumbColourId, ShepherdColours::grayLight.withAlpha (0.6f));
    timeScrollBar.setColour (juce::ScrollBar::trackColourId, ShepherdColours::control.withAlpha (0.5f));
    addChildComponent (timeScrollBar);
    addChildComponent (inputMeter);
    for (auto* control : { &gainControl, &speedControl, &stretchControl, &pitchControl, &audioBpmControl })
        addChildComponent (control);
    // Over the piano roll
    for (auto* button : { &zoomOutButton, &zoomFitButton, &zoomInButton })
        addAndMakeVisible (button);
    for (auto* control : { &velocityControl, &chanceControl, &uTimeControl })
        addChildComponent (control);
    addChildComponent (generatorPanel);
}

//==============================================================================
// Step sequencer

bool ClipEditor::stepsMode() const { return clipState().getProperty (editorViewId).toString() == "steps"; }
int ClipEditor::stepRows() const { return juce::jlimit (1, 64, (int) clipState().getProperty (stepRowsId, 16)); }
int ClipEditor::stepBaseNote() const { return juce::jlimit (0, 127, (int) clipState().getProperty (stepBaseNoteId, 36)); }
double ClipEditor::stepSize() const { return juce::jlimit (0.0625, 4.0, (double) clipState().getProperty (stepSizeId, 0.25)); }
ClipEditor::RowNames ClipEditor::stepRowNames() const
{
    // Clips from before stepRowNames: drum names or note names (stepDrumNames)
    const auto state = clipState();
    if (! state.hasProperty (stepRowNamesId))
        return (bool) state.getProperty (stepDrumNamesId, true) ? RowNames::drums : RowNames::notes;
    return (RowNames) juce::jmax (0, rowNamesValues.indexOf (state.getProperty (stepRowNamesId).toString()));
}
bool ClipEditor::stepPluginNames() const { return clipState().getProperty (stepPluginNamesId, true); }

void ClipEditor::setClipProperty (const juce::Identifier& id, const juce::var& value)
{
    // With /clip/setProperty (see Sequencer::clipPropertyValue): the value as text
    const auto text = value.isBool() ? juce::String ((bool) value ? "1" : "0") : value.isDouble() ? juce::String ((double) value, 6) : value.toString();
    clipAction (ACTION_ADDRESS_CLIP_SET_PROPERTY, { id.toString(), text });
}

void ClipEditor::clampLowestNote()
{
    // Below the lowest row, empty rows, so the note controls at the bottom can be scrolled clear of the notes
    const int lowest = stepsMode() ? stepBaseNote() : 0, highest = stepsMode() ? stepBaseNote() + stepRows() : 128;
    lowestNote = juce::jlimit (lowest - roll.bottomSpaceRows(), juce::jmax (lowest, highest - roll.numVisibleRows()), lowestNote);
}

juce::String ClipEditor::rowName (int note) const
{
    // The instrument's name (with the plugin names on), then the drum name, the note's name or its number
    if (stepPluginNames() && getInstrumentNoteName != nullptr)
        if (const auto name = getInstrumentNoteName (track, note); name.isNotEmpty())
            return name;
    const auto names = stepRowNames();
    if (names == RowNames::numbers)
        return juce::String (note);
    const auto drum = names == RowNames::drums ? drumName (note) : juce::String();
    return drum.isNotEmpty() ? drum : noteName (note);
}

void ClipEditor::setStepsMode (bool steps)
{
    setClipProperty (editorViewId, steps ? juce::var ("steps") : juce::var ("roll"));
    selectNote ({});
    const auto algorithms = availableAlgorithms();
    if (std::find (algorithms.begin(), algorithms.end(), algorithm) == algorithms.end())
        algorithm = algorithms.front();
    viewScale = 0.0;
    viewStart = 0.0;
    if (steps)
        lowestNote = stepBaseNote();
    else
        centreViewOnNotes();
    clampPushPadRows();
    padsBeatOffset = 0.0;
    resized();
    generatorPanel.refresh();
    update();
    if (notify)
        notify (steps ? "Step sequencer" : "Piano roll");
}

void ClipEditor::clearRow (int midiNote)
{
    juce::Array<juce::var> uuids;
    for (const auto& note : ClipInfo::getNoteEvents (clipState()))
        if (note.midiNote == midiNote)
            uuids.add (note.uuid);
    if (uuids.isEmpty())
        return;
    if (auto selected = getNote (selectedNote); selected.has_value() && selected->midiNote == midiNote)
        selectNote ({});
    auto* data = new juce::DynamicObject();
    data->setProperty ("action", "removeEvents");
    data->setProperty ("eventUUIDs", uuids);
    clipAction (ACTION_ADDRESS_CLIP_EDIT_SEQUENCE, { juce::JSON::toString (juce::var (data), true) });
}

void ClipEditor::showStepRowsMenu (int rowNote, juce::Point<int> screenPosition)
{
    juce::PopupMenu menu;
    auto safe = juce::Component::SafePointer<ClipEditor> (this);
    if (rowNote >= 0)
    {
        bool hasNotes = false;
        for (const auto& note : ClipInfo::getNoteEvents (clipState()))
            hasNotes = hasNotes || note.midiNote == rowNote;
        menu.addSectionHeader ("Row " + rowName (rowNote));
        menu.addItem ("Clear row", hasNotes, false, [safe, rowNote] { if (safe != nullptr) { safe->clearRow (rowNote); safe->update(); } });
        if (polymeter())
        {
            // Polymeter: the row's length (the clip's length if it has none)
            const int steps = Polymeter::rowSteps (clipState(), rowNote);
            const int defaultSteps = (int) std::round (length() / stepSize());
            juce::PopupMenu lengths;
            lengths.addItem ("Clip's length (" + juce::String (defaultSteps) + ")", true, steps == 0, [safe, rowNote] { if (safe != nullptr) safe->setRowLength (rowNote, 0); });
            for (int n : { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 24, 32, 48, 64 })
                lengths.addItem (juce::String (n), true, steps == n, [safe, rowNote, n] { if (safe != nullptr) safe->setRowLength (rowNote, n); });
            lengths.addItem ("Other...", [safe, rowNote, steps, defaultSteps]
            {
                if (safe == nullptr)
                    return;
                auto* window = new juce::AlertWindow ("Row length", "The row's length in steps (1 to 1024; 0: the clip's length)", juce::MessageBoxIconType::NoIcon);
                window->addTextEditor ("steps", juce::String (steps > 0 ? steps : defaultSteps), "Steps");
                window->addButton ("Set", 1, juce::KeyPress (juce::KeyPress::returnKey));
                window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
                window->enterModalState (true, juce::ModalCallbackFunction::create ([safe, window, rowNote] (int result)
                {
                    if (safe != nullptr && result == 1)
                        safe->setRowLength (rowNote, juce::jlimit (0, 1024, window->getTextEditorContents ("steps").getIntValue()));
                }), true);
            });
            menu.addSubMenu ("Length: " + juce::String (steps > 0 ? steps : defaultSteps) + " steps" + (steps > 0 ? "" : " (clip's)"), lengths);
        }
        menu.addSeparator();
    }
    juce::PopupMenu rows;
    for (int n : { 4, 8, 12, 16, 24, 32 })
        rows.addItem (juce::String (n), true, stepRows() == n, [safe, n] { if (safe != nullptr) { safe->setClipProperty (stepRowsId, n); safe->clampLowestNote(); safe->update(); } });
    menu.addSubMenu ("Rows: " + juce::String (stepRows()), rows);
    juce::PopupMenu base;
    for (int note = 0; note <= 96; note += 12)
        base.addItem (noteName (note) + (note == 36 ? " (drums)" : ""), true, stepBaseNote() == note,
                      [safe, note] { if (safe != nullptr) { safe->setClipProperty (stepBaseNoteId, note); safe->lowestNote = note; safe->update(); } });
    base.addItem ("Other...", [safe]
    {
        if (safe == nullptr)
            return;
        auto* window = new juce::AlertWindow ("Lowest note", "The MIDI note of the bottom row (0 to 127)", juce::MessageBoxIconType::NoIcon);
        window->addTextEditor ("note", juce::String (safe->stepBaseNote()), "MIDI note");
        window->addButton ("Set", 1, juce::KeyPress (juce::KeyPress::returnKey));
        window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        window->enterModalState (true, juce::ModalCallbackFunction::create ([safe, window] (int result)
        {
            if (safe == nullptr || result != 1)
                return;
            const int note = juce::jlimit (0, 127, window->getTextEditorContents ("note").getIntValue());
            safe->setClipProperty (stepBaseNoteId, note);
            safe->lowestNote = note;
            safe->update();
        }), true);
    });
    menu.addSubMenu ("Lowest note: " + noteName (stepBaseNote()), base);
    juce::PopupMenu names;
    for (int i = 0; i < rowNamesValues.size(); ++i)
        names.addItem (rowNamesLabels[i], true, (int) stepRowNames() == i, [safe, i]
        {
            if (safe != nullptr) { safe->setClipProperty (stepRowNamesId, rowNamesValues[i]); safe->update(); }
        });
    names.addSeparator();
    names.addItem ("Use plugin names when available", true, stepPluginNames(), [safe]
    {
        if (safe != nullptr) { safe->setClipProperty (stepPluginNamesId, ! safe->stepPluginNames()); safe->update(); }
    });
    menu.addSubMenu ("Row names: " + rowNamesLabels[(int) stepRowNames()], names);
    ShepherdMenus::show (menu, rowNote >= 0 ? juce::PopupMenu::Options().withTargetScreenArea (juce::Rectangle<int> (1, 1).withPosition (screenPosition))
                                     : juce::PopupMenu::Options().withTargetComponent (&stepRowsButton));
}

void ClipEditor::setRowLength (int note, int steps)
{
    viewScale = viewLength();  // The view stays (the scroll bar shows the rest of a longer clip)
    clipAction (ACTION_ADDRESS_CLIP_SET_STEP_ROW_LENGTH, { juce::String (note), juce::String (steps) });
    update();
    if (notify)
    {
        const auto info = clipInfo();
        notify ("Row " + rowName (note) + ": " + (steps > 0 ? juce::String (steps) + " steps" : juce::String ("the clip's length"))
                + ". The clip loops every " + lengthLabel (info.playLength, meter()));
    }
}

void ClipEditor::showMaxLengthMenu()
{
    // Polymeter: the clip's length at most (it crops the cycle)
    const double current = clipInfo().maxLength;
    const int beatsPerBar = meter();
    auto safe = juce::Component::SafePointer<ClipEditor> (this);
    auto set = [safe] (double beats)
    {
        if (safe == nullptr)
            return;
        safe->setClipProperty (ShepherdIDs::maxClipLengthInBeats, beats);
        safe->viewScale = 0.0;
        safe->update();
        if (safe->notify)
            safe->notify ("Max length: " + barsLabel (beats, safe->meter()));
    };
    juce::PopupMenu menu;
    menu.addSectionHeader ("Max length (cycle: " + lengthLabel (clipInfo().cycleLength, beatsPerBar) + ")");
    for (int bars : { 1, 2, 4, 8, 16, 32, 64 })
        menu.addItem (barsLabel (bars * beatsPerBar, beatsPerBar), true, std::abs (current - bars * beatsPerBar) < 1.0e-6, [set, bars, beatsPerBar] { set (bars * beatsPerBar); });
    menu.addItem ("Other...", [safe, current, set]
    {
        if (safe == nullptr)
            return;
        auto* window = new juce::AlertWindow ("Max length", "The clip's length at most, in beats", juce::MessageBoxIconType::NoIcon);
        window->addTextEditor ("beats", juce::String (current, current == std::round (current) ? 0 : 2), "Beats");
        window->addButton ("Set", 1, juce::KeyPress (juce::KeyPress::returnKey));
        window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        window->enterModalState (true, juce::ModalCallbackFunction::create ([window, set] (int result)
        {
            if (const double beats = window->getTextEditorContents ("beats").getDoubleValue(); result == 1 && beats > 0.0)
                set (beats);
        }), true);
    });
    ShepherdMenus::show (menu, juce::PopupMenu::Options().withTargetComponent (&maxLengthButton));
}

juce::String ClipEditor::algorithmName (int index)
{
    const char* names[] = { "Rnd", "Rnd+", "Pattern", "Melody", "Arpeggio", "Chords", "Bassline", "Euclidean" };
    return names[juce::jlimit (0, 7, index)];
}

std::vector<int> ClipEditor::availableAlgorithms() const
{
    return stepsMode() ? std::vector<int> { 0, 2, 7 } : std::vector<int> { 0, 1, 3, 4, 5, 6 };
}

std::vector<ClipEditor::GeneratorParam> ClipEditor::generatorParams()
{
    std::vector<GeneratorParam> params;
    params.push_back ({ "Length", [this] { return lengthLabel (generatorLength, meter()); },
                        [this] (int d) { generatorLength = juce::jlimit (1.0, 32.0, generatorLength + d); } });
    if (algorithm == 2)
        return params;  // And the pattern
    if (algorithm != 5)
        params.push_back ({ algorithm == 4 ? "Rate" : "Density",
                            [this] { return algorithm == 4 ? juce::String (generatorDensity > 10 ? "1/32" : generatorDensity > 4 ? "1/16" : "1/8")
                                                           : juce::String (generatorDensity); },
                            [this] (int d) { generatorDensity = juce::jlimit (1, 15, generatorDensity + d); } });
    if (algorithm == 1)
        params.push_back ({ "Max duration", [this] { return juce::String (generatorMaxDuration, 3) + " beats"; },
                            [this] (int d) { generatorMaxDuration = juce::jlimit (0.125, 10.0, generatorMaxDuration + 0.125 * d); } });
    if (algorithm >= 3 && algorithm <= 6)
    {
        params.push_back ({ "Root", [this] { return MidiNoteNames::name (generatorRoot); },
                            [this] (int d) { generatorRoot = juce::jlimit (24, 96, generatorRoot + d); } });
        params.push_back ({ "Scale", [this] { return PadScales::all()[(size_t) generatorScale].name; },
                            [this] (int d) { generatorScale = juce::jlimit (0, (int) PadScales::all().size() - 1, generatorScale + d); } });
        params.push_back ({ "Chords", [this] { return juce::String (ClipGenerators::progressions()[(size_t) generatorProgression].name); },
                            [this] (int d) { generatorProgression = juce::jlimit (0, (int) ClipGenerators::progressions().size() - 1, generatorProgression + d); } });
        if (algorithm == 4 || algorithm == 5)
        {
            params.push_back ({ "Style", [this] { const auto& names = ClipGenerators::styleNames (algorithm); return names[juce::jlimit (0, names.size() - 1, generatorStyle)]; },
                                [this] (int d) { generatorStyle = juce::jlimit (0, ClipGenerators::styleNames (algorithm).size() - 1, generatorStyle + d); } });
            params.push_back ({ "Sevenths", [this] { return juce::String (generatorSevenths ? "On" : "Off"); },
                                [this] (int) { generatorSevenths = ! generatorSevenths; } });
        }
    }
    return params;
}

void ClipEditor::setGeneratorShown (bool shown)
{
    mode = shown ? Mode::generator : (selectedNote.isNotEmpty() ? Mode::note : Mode::clip);
    generatorPanel.refresh();
    layoutOverlays();
    update();
}

//==============================================================================
// Generator panel

ClipEditor::GeneratorPanel::GeneratorPanel (ClipEditor& ownerToUse) : owner (ownerToUse)
{
    for (auto& r : rows)
    {
        auto* row = &r;
        row->minus.onTap = [this, row] { if (row->change) row->change (-1); repaint(); owner.generatorChanged(); };
        row->plus.onTap = [this, row] { if (row->change) row->change (1); repaint(); owner.generatorChanged(); };
        addChildComponent (row->minus);
        addChildComponent (row->plus);
    }
    algorithmButton.onTap = [this]
    {
        juce::PopupMenu menu;
        const char* names[] = { "Rnd (random notes)", "Rnd+ (random notes, max duration)", "Pattern (drum patterns)",
                                "Melody (in the key)", "Arpeggio (chords of the key)", "Chords (progression)",
                                "Bassline (progression)", "Euclidean (rhythms on each row)" };
        for (int i : owner.availableAlgorithms())
            menu.addItem (names[i], true, owner.algorithm == i, [safe = juce::Component::SafePointer<GeneratorPanel> (this), i]
            {
                if (safe == nullptr)
                    return;
                safe->owner.algorithm = i;
                safe->owner.layoutOverlays();  // Its parameters
                safe->refresh();
                safe->owner.generatorChanged();
            });
        ShepherdMenus::show (menu, juce::PopupMenu::Options().withTargetComponent (&algorithmButton));
    };
    patternButton.onTap = [this]
    {
        juce::PopupMenu menu;
        for (int i = 0; i < (int) drumPatterns().size(); ++i)
            menu.addItem (drumPatterns()[(size_t) i].name, true, owner.patternIndex == i, [safe = juce::Component::SafePointer<GeneratorPanel> (this), i]
            {
                if (safe == nullptr)
                    return;
                safe->owner.patternIndex = i;
                safe->refresh();
                safe->owner.generatorChanged();
            });
        ShepherdMenus::show (menu, juce::PopupMenu::Options().withTargetComponent (&patternButton));
    };
    addChildComponent (patternButton);
    // Generate as many times as wanted: each replaces the sequence with a new one
    generateButton.onTap = [this] { owner.generateSequence(); };
    closeButton.onTap = [this] { owner.setGeneratorShown (false); };
    autoApplyButton.onTap = [this] { owner.setClipProperty (ShepherdIDs::generatorAutoApply, ! owner.generatorAutoApply()); refresh(); };
    for (auto* button : { &algorithmButton, &generateButton, &closeButton, &autoApplyButton })
        addAndMakeVisible (button);
    // Refreshed by the editor once it is built (refresh reads the clip)
}

std::vector<ClipEditor::GeneratorPanel::Row*> ClipEditor::GeneratorPanel::visibleRows() const
{
    auto* self = const_cast<GeneratorPanel*> (this);
    std::vector<Row*> visible;
    for (size_t i = 0; i < juce::jmin (rows.size(), owner.generatorParams().size()); ++i)
        visible.push_back (&self->rows[i]);
    return visible;
}

int ClipEditor::GeneratorPanel::getIdealHeight (int numColumns) const
{
    // Title, algorithm, the parameters and Generate
    const int numRows = ((int) visibleRows().size() + numColumns - 1) / numColumns;
    return 10 + 30 + rowHeight + (owner.algorithm == 2 ? rowHeight : 0) + numRows * rowHeight + 8 + 44 + 10;
}

void ClipEditor::GeneratorPanel::refresh()
{
    algorithmButton.setLabel (algorithmName (owner.algorithm));
    patternButton.setLabel (drumPatterns()[(size_t) juce::jlimit (0, (int) drumPatterns().size() - 1, owner.patternIndex)].name);
    patternButton.setVisible (owner.algorithm == 2);
    const auto colour = ShepherdColours::trackColour (owner.track);
    generateButton.setLed (colour.darker (0.3f));
    autoApplyButton.setLed (owner.generatorAutoApply() ? colour.darker (0.3f) : ShepherdColours::control);
    const auto params = owner.generatorParams();
    for (size_t i = 0; i < rows.size(); ++i)
    {
        auto& row = rows[i];
        const bool visible = i < params.size();
        row.title = visible ? params[i].name : juce::String();
        row.getValue = visible ? params[i].value : nullptr;
        row.change = visible ? params[i].change : nullptr;
        row.minus.setVisible (visible);
        row.plus.setVisible (visible);
    }
    resized();
    repaint();
}

void ClipEditor::GeneratorPanel::resized()
{
    auto b = getLocalBounds().reduced (10);
    auto title = b.removeFromTop (30);
    closeButton.setBounds (title.removeFromRight (64).withSizeKeepingCentre (64, 28));
    title.removeFromRight (6);
    autoApplyButton.setBounds (title.removeFromRight (96).withSizeKeepingCentre (96, 28));
    auto algorithmRow = b.removeFromTop (rowHeight);
    algorithmTitleArea = algorithmRow.removeFromLeft (110);
    algorithmButton.setBounds (algorithmRow.reduced (0, 3));
    if (owner.algorithm == 2)
    {
        auto patternRow = b.removeFromTop (rowHeight);
        patternTitleArea = patternRow.removeFromLeft (110);
        patternButton.setBounds (patternRow.reduced (0, 3));
    }
    const auto visible = visibleRows();
    const int perColumn = ((int) visible.size() + columns - 1) / juce::jmax (1, columns);
    auto parameters = b.removeFromTop (perColumn * rowHeight);
    const int columnWidth = (parameters.getWidth() - (columns - 1) * 16) / juce::jmax (1, columns);
    for (int i = 0; i < (int) visible.size(); ++i)
    {
        auto* row = visible[(size_t) i];
        row->area = { parameters.getX() + (i / perColumn) * (columnWidth + 16), parameters.getY() + (i % perColumn) * rowHeight, columnWidth, rowHeight };
        auto controls = row->area;
        row->plus.setBounds (controls.removeFromRight (40).reduced (0, 3));
        controls.removeFromRight (4);
        row->minus.setBounds (controls.removeFromRight (40).reduced (0, 3));
    }
    b.removeFromTop (8);
    generateButton.setBounds (b.removeFromTop (44));
}

void ClipEditor::GeneratorPanel::paint (juce::Graphics& g)
{
    const auto colour = ShepherdColours::trackColour (owner.track);
    auto bounds = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (juce::Colour (0xf0181818));
    g.fillRoundedRectangle (bounds, 8.0f);
    g.setColour (colour.withAlpha (0.8f));
    g.drawRoundedRectangle (bounds, 8.0f, 1.5f);
    auto b = getLocalBounds().reduced (10);
    g.setColour (ShepherdColours::white);
    g.setFont (juce::Font (juce::FontOptions (16.0f, juce::Font::bold)));
    g.drawText ("Generator", b.removeFromTop (30), juce::Justification::centredLeft);
    g.setColour (ShepherdColours::dimText);
    g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
    g.drawText ("ALGORITHM", algorithmTitleArea, juce::Justification::centredLeft);
    if (owner.algorithm == 2)
        g.drawText ("PATTERN", patternTitleArea, juce::Justification::centredLeft);
    for (auto* row : visibleRows())
    {
        auto area = row->area.withTrimmedRight (88);
        g.setColour (ShepherdColours::dimText);
        g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
        g.drawText (row->title.toUpperCase(), area.removeFromLeft (110), juce::Justification::centredLeft);
        g.setColour (ShepherdColours::white);
        g.setFont (juce::Font (juce::FontOptions (15.0f, juce::Font::bold)));
        g.drawText (row->getValue ? row->getValue() : juce::String(), area.reduced (4, 0), juce::Justification::centredRight, true);
    }
}

void ClipEditor::zoom (double factor)
{
    // In time, around the centre of the view
    const double centre = viewStart + viewLength() * 0.5;
    viewScale = juce::jlimit (1.0, 128.0, viewLength() * factor);
    viewStart = juce::jmax (0.0, centre - viewScale * 0.5);
    update();
}

void ClipEditor::updateTimeScrollBar()
{
    // The clip (with the room after its end), and the view if it goes beyond it
    const double shown = viewLength();
    const bool needed = ! audioMode() && (viewStart > 1.0e-6 || shown < fitLength() - 1.0e-6);
    if (needed)
    {
        timeScrollBar.setRangeLimits (0.0, juce::jmax (fitLength(), viewStart + shown), juce::dontSendNotification);
        timeScrollBar.setCurrentRange (viewStart, shown, juce::dontSendNotification);
        timeScrollBar.setSingleStepSize (meter());
    }
    if (needed != timeScrollBar.isVisible())
    {
        timeScrollBar.setVisible (needed);
        resized();  // The piano roll makes room for it
    }
}

void ClipEditor::scrollBarMoved (juce::ScrollBar*, double newRangeStart)
{
    viewStart = juce::jmax (0.0, newRangeStart);
    roll.repaint();
}

void ClipEditor::layoutOverlays()
{
    const auto area = roll.getBounds();
    const int notesBottom = area.getBottom() - (getShownLane().has_value() && ! audioMode() ? (int) PianoRoll::laneHeight : 0);
    auto zoomArea = juce::Rectangle<int> (area.getRight() - 8 - 3 * 44, notesBottom - 8 - 36, 3 * 44, 36);
    for (auto* button : { &zoomOutButton, &zoomFitButton, &zoomInButton })
        button->setBounds (zoomArea.removeFromLeft (44).reduced (2, 0));
    // The generator's panel: below its button, inside the piano roll
    const bool generatorShown = mode == Mode::generator;
    if (generatorShown)
    {
        // The parameters in two columns if they don't fit in one
        generatorPanel.columns = generatorPanel.getIdealHeight (1) > area.getHeight() - 8 ? 2 : 1;
        const int width = juce::jmin (area.getWidth() - 8, 340 * generatorPanel.columns);
        const int x = juce::jlimit (area.getX() + 4, juce::jmax (area.getX() + 4, area.getRight() - width - 4), generateButton.getX());
        generatorPanel.setBounds (x, area.getY() + 4, width, juce::jmin (generatorPanel.getIdealHeight (generatorPanel.columns), area.getHeight() - 8));
    }
    generatorPanel.setVisible (generatorShown);
    const bool audio = audioMode();
    auto audioControls = juce::Rectangle<int> (area.getX() + 8, area.getBottom() - 8 - 40, 5 * 150 + 100, 40);
    for (auto* control : { &gainControl, &speedControl, &stretchControl, &pitchControl, &audioBpmControl })
    {
        control->setBounds (audioControls.removeFromLeft (150).reduced (3, 0));
        control->colour = ShepherdColours::trackColour (track);
        control->setVisible (audio);
        control->repaint();
    }
    followTempoButton.setBounds (audioControls.removeFromLeft (100).reduced (3, 0));
    followTempoButton.setVisible (audio);
    const bool noteSelected = selectedNote.isNotEmpty() && mode != Mode::generator && ! audio;
    auto controls = juce::Rectangle<int> (area.getX() + (int) roll.keyboardWidth() + 8, notesBottom - 8 - 40, 3 * 160, 40);
    for (auto* control : { &velocityControl, &chanceControl, &uTimeControl })
    {
        control->setBounds (controls.removeFromLeft (160).reduced (3, 0));
        control->colour = ShepherdColours::trackColour (track);
        control->setVisible (noteSelected);
        control->repaint();
    }
}

void ClipEditor::setClip (int trackIndex, int sceneIndex)
{
    const bool changed = trackIndex != track || sceneIndex != scene;
    if (changed)
        applyPendingAudioValues (true);
    track = trackIndex;
    scene = sceneIndex;
    if (changed && showEffectNotes)
        setEffectNotesShown (true);  // The new clip's
    if (changed || ! lastState.isValid())
    {
        pushPanel = PushPanel::none;
        pushAudioRange = {};
        padView = PadView::notes;
        selectedNote.clear();
        selectedNotes.clear();
        if (mode == Mode::note)
            mode = Mode::clip;
        viewStart = 0.0;
        viewScale = 0.0;
        needsCentring = true;
        centreViewOnNotes();
        fitPadsToNotes();
    }
    update();
}

//==============================================================================
// Push 2 step editor (Push2Controller's ClipEditMode)

void ClipEditor::clampPushPadRows()
{
    const int first = stepsMode() ? juce::jmin (120, stepBaseNote()) : 0;
    const int last = stepsMode() ? juce::jlimit (first, 120, stepBaseNote() + stepRows() - 8) : 120;
    padsLowestNote = juce::jlimit (first, last, padsLowestNote);
}

void ClipEditor::fitPadsToNotes()
{
    // The clip's notes on the 8 rows (centred if they take fewer; the lowest ones if they take more), from its start
    const auto notes = ClipInfo::getNoteEvents (clipState());
    padsLowestNote = 64;
    if (! notes.empty())
    {
        int lowest = 127, highest = 0;
        for (const auto& note : notes)
        {
            lowest = juce::jmin (lowest, note.midiNote);
            highest = juce::jmax (highest, note.midiNote);
        }
        padsLowestNote = highest - lowest < 8 ? lowest - (7 - (highest - lowest)) / 2 : lowest;
    }
    clampPushPadRows();
    padsBeatOffset = 0.0;
}

void ClipEditor::fitToNotes()
{
    if (audioMode())
        return;
    fitPadsToNotes();
    viewScale = 0.0;
    centreViewOnNotes();
    roll.repaint();
    if (notify)
        notify ("Fit: pads " + noteName (padsLowestNote) + " to " + noteName (padsLowestNote + 7) + ", the whole clip on the screen");
}

void ClipEditor::showNoteOnPads (const NoteEvent& note)
{
    if (note.midiNote < padsLowestNote)
        padsLowestNote = juce::jlimit (0, 120, note.midiNote);
    else if (note.midiNote > padsLowestNote + 7)
        padsLowestNote = juce::jlimit (0, 120, note.midiNote - 7);
    const double step = padStep();
    if (note.timestamp < padsBeatOffset - 1.0e-6 || note.timestamp >= padsBeatOffset + 8 * step - 1.0e-6)
        padsBeatOffset = juce::jmax (0.0, std::floor (note.timestamp / (8 * step) + 1.0e-6) * 8 * step);  // The 8 steps around it
}

bool ClipEditor::usesPageButtons() const
{
    return ! audioMode() && pushPanel == PushPanel::none && padView == PadView::notes && mode != Mode::generator;
}

bool ClipEditor::pagePressed (int direction)
{
    if (! usesPageButtons())
        return false;
    auto notes = ClipInfo::getNoteEvents (clipState());
    if (notes.empty())
        return true;
    std::sort (notes.begin(), notes.end(), [] (const NoteEvent& a, const NoteEvent& b)
    {
        return a.timestamp != b.timestamp ? a.timestamp < b.timestamp : a.midiNote < b.midiNote;
    });
    int index = -1;
    for (int i = 0; i < (int) notes.size(); ++i)
        if (notes[(size_t) i].uuid == selectedNote)
            index = i;
    // None selected: the first (or last) one
    index = index < 0 ? (direction > 0 ? 0 : (int) notes.size() - 1) : juce::jlimit (0, (int) notes.size() - 1, index + direction);
    const auto& note = notes[(size_t) index];
    selectNote (note.uuid);
    showNoteOnPads (note);
    previewNote (note.midiNote, juce::jmin (note.duration, 1.0), note.velocity);
    if (notify)
        notify ("Note " + juce::String (index + 1) + " of " + juce::String ((int) notes.size()) + ": " + noteName (note.midiNote)
                + " at " + juce::String (note.timestamp, 2));
    return true;
}

bool ClipEditor::jogPressed()
{
    if (! usesPageButtons())
        return false;
    if (selectedNote.isNotEmpty())
    {
        selectNote ({});
        return true;
    }
    // The first note on the pads (or the clip's first)
    for (int column = 0; column < 8; ++column)
        for (int row = 7; row >= 0; --row)
            if (const auto found = notesInPad (column, row); ! found.empty())
            {
                selectNote (found.front().uuid);
                return true;
            }
    return pagePressed (1);
}

void ClipEditor::scrollPushTime (int steps)
{
    const double end = stepsMode() && polymeter() ? shownLength() : length();
    const double step = padStep();
    const double last = std::floor (juce::jmax (0.0, end - 1.0e-9) / step) * step;
    padsBeatOffset = juce::jlimit (0.0, last, padsBeatOffset + steps * step);
}

void ClipEditor::incrementPushStepSize (int increment)
{
    if (refuseIfFrozen())
        return;
    constexpr std::array<double, 8> sizes { 0.0625, 0.125, 0.25, 0.5, 1.0, 2.0, 3.0, 4.0 };
    const auto current = stepSize();
    const auto begin = increment > 0 ? std::upper_bound (sizes.begin(), sizes.end(), current)
                                     : std::lower_bound (sizes.begin(), sizes.end(), current);
    const int next = (int) std::distance (sizes.begin(), begin) + (increment > 0 ? increment - 1 : increment);
    const double size = sizes[(size_t) juce::jlimit (0, (int) sizes.size() - 1, next)];
    setClipProperty (stepSizeId, size);
    padsBeatOffset = std::floor (padsBeatOffset / size + 1.0e-6) * size;
    scrollPushTime (0);
}

std::vector<NoteEvent> ClipEditor::notesInPad (int column, int row) const
{
    const int midiNote = padsLowestNote + (7 - row);
    const double beat = padsBeatOffset + column * padStep();
    const double start = beat, end = start + padStep();
    if (stepsMode() && polymeter() && beat >= rowLength (midiNote) - 1.0e-9)
        return {};  // Past the row's length
    std::vector<NoteEvent> found;
    for (const auto& note : ClipInfo::getNoteEvents (clipState()))
        if (note.midiNote == midiNote && note.timestamp >= start - 1.0e-6 && note.timestamp < end - 1.0e-6)
            found.push_back (note);
    return found;
}

std::array<std::array<BottomSheet::PadLed, 8>, 8> ClipEditor::getPads()
{
    if (audioMode())
        return getAudioPads();
    if (pushPanel == PushPanel::none && padView == PadView::expression && getNote (selectedNote).has_value())
        return getCurvePads();
    if (pushPanel == PushPanel::none && padView == PadView::lane && getShownLane().has_value())
        return getCurvePads();
    std::array<std::array<PadLed, 8>, 8> pads {};
    const auto info = clipInfo();
    const auto trackColour = ShepherdColours::trackColour (track);
    const double step = padStep();
    if (pushPanel == PushPanel::playFrom)
    {
        for (int column = 0; column < 8; ++column)
            if (padsBeatOffset + column * step < info.playLength)
                for (auto& row : pads)
                    row[(size_t) column].colour = trackColour;
        return pads;
    }
    if (stepsMode())
    {
        const auto notes = ClipInfo::getNoteEvents (clipState());
        for (int row = 0; row < 8; ++row)
        {
            const int note = padsLowestNote + 7 - row;
            if (note < stepBaseNote() || note >= stepBaseNote() + stepRows())
                continue;
            const double loop = rowLength (note);
            const double head = info.polymeter && loop > 0.0 ? std::fmod (info.playhead, loop) : info.playhead;
            for (int column = 0; column < 8; ++column)
            {
                const double beat = padsBeatOffset + column * step;
                auto& pad = pads[(size_t) row][(size_t) column];
                if (pushStepsPage())
                    pad.colour = note == pushRowNote ? ShepherdColours::grayDark : ShepherdColours::black;  // The row the knobs set
                if (info.polymeter && beat >= loop - 1.0e-9)
                    continue;  // Past the row's length (polymeter: its repeats are not shown)
                const double start = beat;
                for (const auto& event : notes)
                {
                    if (event.midiNote != note || event.timestamp < start - 1.0e-6 || event.timestamp >= start + step - 1.0e-6)
                        continue;
                    if (isSelected (event.uuid))
                    {
                        pad = { ShepherdColours::white, false };
                        break;
                    }
                    pad.colour = trackColour;
                }
                if (info.playing && head >= start && head < start + step)
                    pad.colour = ShepherdColours::white;
            }
        }
        return pads;
    }
    struct Shown { int row, column, numPads; bool selected; };
    std::vector<Shown> shown;
    for (const auto& note : ClipInfo::getNoteEvents (clipState()))
    {
        if (note.midiNote < padsLowestNote || note.midiNote >= padsLowestNote + 8)
            continue;
        double duration = note.duration;
        if (duration < 0.0)
            duration += info.length;
        shown.push_back ({ 7 - (note.midiNote - padsLowestNote), (int) std::floor ((note.timestamp - padsBeatOffset) / step + 1.0e-6),
                           juce::jmax (1, (int) std::ceil (duration / step - 1.0e-6)), isSelected (note.uuid) });
    }
    // The rest of each note first (darker), then the first pads on top (so that overlapping notes show where they start)
    for (const auto& note : shown)
        for (int i = 1; i < note.numPads; ++i)
            if (juce::isPositiveAndBelow (note.column + i, 8))
                pads[(size_t) note.row][(size_t) (note.column + i)] = { note.selected ? ShepherdColours::grayDark : ShepherdColours::darker1 (trackColour), false };
    for (const auto& note : shown)
        if (juce::isPositiveAndBelow (note.column, 8))
            pads[(size_t) note.row][(size_t) note.column] = { note.selected ? ShepherdColours::white : trackColour, note.selected };
    // The playhead
    if (info.playing && info.length > 0.0)
    {
        const int column = (int) std::floor ((info.playhead - padsBeatOffset) / step);
        if (juce::isPositiveAndBelow (column, 8))
            for (auto& row : pads)
                row[(size_t) column] = { ShepherdColours::white, false };
    }
    return pads;
}

void ClipEditor::padPressed (int column, int row, int velocity, bool longPress)
{
    if (audioMode())
    {
        audioPadPressed (column, row, longPress);
        return;
    }
    if (pushPanel == PushPanel::playFrom)
    {
        if (longPress)
            return;
        const double beat = padsBeatOffset + column * padStep();
        if (playLength() > 0.0 && beat < playLength())
        {
            clipAction (ACTION_ADDRESS_CLIP_PLAY_FROM, { juce::String (beat, 6) });
            goBack();
        }
        return;
    }
    if (pushPanel != PushPanel::none)
        return;

    if ((padView == PadView::expression && getNote (selectedNote).has_value()) || (padView == PadView::lane && getShownLane().has_value()))
    {
        curvePadPressed (column, row, longPress);
        update();
        return;
    }
    const auto notes = notesInPad (column, row);
    if (! notes.empty())
    {
        if (longPress)
            selectNote (selectedNote == notes.front().uuid ? juce::String() : notes.front().uuid);  // Edit the note (knobs)
        else if (mode == Mode::note)
            selectNote ({});  // Leave the note's edition
        else
            for (const auto& note : notes)
                removeNote (note.uuid);
    }
    else if (mode == Mode::note)
    {
        selectNote ({});
    }
    else
    {
        const int midiNote = padsLowestNote + (7 - row);
        if (stepsMode() && (midiNote < stepBaseNote() || midiNote >= stepBaseNote() + stepRows()))
            return;
        const double beat = padsBeatOffset + column * padStep();
        if (stepsMode() && polymeter() && beat >= rowLength (midiNote) - 1.0e-9)
            return;  // Past the row's length
        const double start = beat;
        const float strength = (float) juce::jlimit (1, 127, velocity) / 127.0f;
        const bool usesClipLength = ! stepsMode() || ! polymeter() || Polymeter::rowSteps (clipState(), midiNote) == 0;
        addNote (midiNote, start, padStep(), strength, usesClipLength);
        previewNote (midiNote, padStep(), strength);
    }
    update();
}

bool ClipEditor::arrowPressed (int dx, int dy, bool shift)
{
    if (audioMode())
        return false;
    if (dy != 0)
    {
        padsLowestNote += dy * (shift ? 1 : 7);
        clampPushPadRows();
        if (notify)
            notify ("Pads: notes " + noteName (padsLowestNote) + " to " + noteName (padsLowestNote + 7));
    }
    if (dx != 0)
    {
        scrollPushTime (dx);
        if (notify)
            notify ("Pads: beats " + juce::String (padsBeatOffset, 2) + " to " + juce::String (padsBeatOffset + 8 * padStep(), 2));
    }
    roll.repaint();
    return true;
}

LedButton* ClipEditor::getPushActionButton (const juce::String& name)
{
    if (name == "double") return &doubleButton;
    if (name == "quantize") return &quantizeButton;
    if (name == "delete") return &clearButton;  // The selected notes, or else the clip
    if (name == "record") return &recordButton;
    if (name == "automate") return audioMode() || mode == Mode::generator || pushPanel != PushPanel::none ? nullptr : &automateButton;
    if (name == "layout") return audioMode() || mode == Mode::generator || pushPanel != PushPanel::none ? nullptr : &viewButton;
    return nullptr;
}

void ClipEditor::togglePadSelection (int column, int row)
{
    if (audioMode() || padView != PadView::notes || pushPanel != PushPanel::none)
        return;
    const auto notes = notesInPad (column, row);
    if (notes.empty())
        return;
    auto selection = selectedNotes;
    const auto uuid = notes.front().uuid;
    if (selection.contains (uuid))
        selection.removeString (uuid);
    else
        selection.add (uuid);
    setSelection (selection, selection.contains (selectedNote) ? selectedNote : selection[selection.size() - 1]);
    if (notify)
        notify (juce::String (selection.size()) + (selection.size() == 1 ? " note selected" : " notes selected"));
}

void ClipEditor::toggleAutomate()
{
    // Notes -> the selected note's expression (or the lane) -> notes
    if (padView != PadView::notes)
        padView = PadView::notes;
    else if (selectedNote.isNotEmpty())
        padView = PadView::expression;
    else
    {
        if (shownLane.isEmpty())
        {
            const auto lanes = ClipInfo::getAutomationLanes (clipState());
            if (lanes.empty())
            {
                showLanesMenu (true);  // A lane to add first
                return;
            }
            shownLane = lanes.front().controller;
            resized();
        }
        padView = PadView::lane;
    }
    if (notify)
        notify (padView == PadView::notes ? juce::String ("Pads: notes")
                : padView == PadView::expression ? "Pads: the note's " + ClipExpression::name (expressionDimension).toLowerCase() + " (the knob EXPRESSION picks it)"
                : "Pads: the " + ClipExpression::controllerName (shownLane) + " lane");
    update();
}

std::array<std::array<BottomSheet::PadLed, 8>, 8> ClipEditor::getCurvePads()
{
    // A column per point (the note's: along it; the lane's: the pads' steps), lit up to its value
    std::array<std::array<PadLed, 8>, 8> pads {};
    const auto colour = ShepherdColours::trackColour (track);
    ClipExpression::Curve curve;
    float minimum = 0.0f, maximum = 1.0f, neutral = 0.0f;
    std::function<double (int)> timeOf;
    if (padView == PadView::expression)
    {
        const auto note = getNote (selectedNote);
        if (! note.has_value())
            return pads;
        curve = ClipExpression::parse (note->expression[(size_t) expressionDimension]);
        minimum = ClipExpression::minimum (expressionDimension);
        maximum = ClipExpression::maximum (expressionDimension);
        neutral = ClipExpression::neutral (expressionDimension);
        const double duration = note->duration;
        timeOf = [duration] (int column) { return duration * column / 7.0; };
    }
    else
    {
        const auto lane = getShownLane();
        if (! lane.has_value())
            return pads;
        curve = ClipExpression::parse (lane->points);
        minimum = ClipExpression::controllerMinimum (lane->controller);
        neutral = minimum < 0.0f ? 0.0f : minimum;
        timeOf = [this] (int column) { return padsBeatOffset + column * padStep(); };
    }
    for (int column = 0; column < 8; ++column)
    {
        const float value = ClipExpression::valueAt (curve, timeOf (column), neutral);
        const int level = juce::jlimit (0, 7, juce::roundToInt ((value - minimum) / (maximum - minimum) * 7.0f));
        bool hasPoint = false;
        for (const auto& point : curve)
            hasPoint = hasPoint || std::abs (point.time - timeOf (column)) < 1.0e-4;
        for (int row = 0; row < 8; ++row)
        {
            const int rowLevel = 7 - row;
            if (rowLevel < level)
                pads[(size_t) row][(size_t) column] = { ShepherdColours::darker1 (colour), false };
            else if (rowLevel == level)
                pads[(size_t) row][(size_t) column] = { hasPoint ? ShepherdColours::white : colour, false };
        }
    }
    return pads;
}

void ClipEditor::curvePadPressed (int column, int row, bool longPress)
{
    // A tap: a point at the column (the row's value); a long press: the column's point removed
    const float level = (float) (7 - row) / 7.0f;
    auto edit = [column, longPress, level] (ClipExpression::Curve curve, double time, float minimum, float maximum)
    {
        curve.erase (std::remove_if (curve.begin(), curve.end(), [time] (const auto& point) { return std::abs (point.time - time) < 1.0e-4; }), curve.end());
        if (! longPress)
            curve.push_back ({ time, minimum + level * (maximum - minimum) });
        std::sort (curve.begin(), curve.end(), [] (const auto& a, const auto& b) { return a.time < b.time; });
        juce::ignoreUnused (column);
        return curve;
    };
    if (padView == PadView::expression)
    {
        const auto note = getNote (selectedNote);
        if (! note.has_value())
            return;
        const auto curve = ClipExpression::parse (note->expression[(size_t) expressionDimension]);
        setNoteExpression (selectedNote, expressionDimension, edit (curve, note->duration * column / 7.0,
                                                                     ClipExpression::minimum (expressionDimension), ClipExpression::maximum (expressionDimension)));
    }
    else if (const auto lane = getShownLane())
    {
        const auto curve = ClipExpression::parse (lane->points);
        setLanePoints (lane->uuid, edit (curve, padsBeatOffset + column * padStep(), ClipExpression::controllerMinimum (lane->controller), 1.0f));
    }
}

juce::ValueTree ClipEditor::clipState() const
{
    return ShepherdModel::getClip (sequencer.getState(), track, scene);
}

int ClipEditor::meter() const
{
    return juce::jmax (1, (int) ShepherdModel::getSession (sequencer.getState()).getProperty (ShepherdIDs::meter, 4));
}

void ClipEditor::clipAction (const juce::String& action, juce::StringArray extra)
{
    const auto tracks = ShepherdModel::getTracks (sequencer.getState());
    const auto clip = clipState();
    if (! clip.isValid() || ! juce::isPositiveAndBelow (track, (int) tracks.size()))
        return;
    juce::StringArray parameters { tracks[(size_t) track].getProperty (ShepherdIDs::uuid).toString(), clip.getProperty (ShepherdIDs::uuid).toString() };
    parameters.addArray (extra);
    const auto result = sequencer.performAction (action, parameters);
    if (result.isError() && notify)
        notify (result.error);
}

bool ClipEditor::refuseIfFrozen()
{
    if (! isFrozen())
        return false;
    if (notify) notify ("The clip is frozen: unfreeze it to change it");
    return true;
}

void ClipEditor::editNote (const juce::String& uuid, juce::DynamicObject::Ptr properties)
{
    auto* data = new juce::DynamicObject();
    data->setProperty ("action", "editEvent");
    data->setProperty ("eventUUID", uuid);
    data->setProperty ("eventData", juce::var (properties.get()));
    clipAction (ACTION_ADDRESS_CLIP_EDIT_SEQUENCE, { juce::JSON::toString (juce::var (data), true) });
}

void ClipEditor::removeNote (const juce::String& uuid)
{
    auto* data = new juce::DynamicObject();
    data->setProperty ("action", "removeEvent");
    data->setProperty ("eventUUID", uuid);
    clipAction (ACTION_ADDRESS_CLIP_EDIT_SEQUENCE, { juce::JSON::toString (juce::var (data), true) });
    if (isSelected (uuid))
    {
        auto rest = selectedNotes;
        rest.removeString (uuid);
        setSelection (rest, selectedNote);
    }
}

void ClipEditor::removeNotes (const juce::StringArray& uuids)
{
    auto* data = new juce::DynamicObject();
    data->setProperty ("action", "removeEvents");
    juce::Array<juce::var> list;
    for (const auto& uuid : uuids)
        list.add (uuid);
    data->setProperty ("eventUUIDs", list);
    clipAction (ACTION_ADDRESS_CLIP_EDIT_SEQUENCE, { juce::JSON::toString (juce::var (data), true) });
    auto rest = selectedNotes;
    for (const auto& uuid : uuids)
        rest.removeString (uuid);
    setSelection (rest, selectedNote);
}

bool ClipEditor::deleteSelectedNotes()
{
    if (selectedNotes.isEmpty())
        return false;
    const int count = selectedNotes.size();
    removeNotes (selectedNotes);
    if (notify) notify (count == 1 ? juce::String ("Deleted note") : "Deleted " + juce::String (count) + " notes");
    return true;
}

void ClipEditor::previewNote (int midiNote, double duration, float velocity)
{
    sequencer.previewNote (track, midiNote, velocity, juce::jmin (duration, (double) meter()));
}

juce::String ClipEditor::addNote (int midiNote, double timestamp, double duration, float velocity, bool extendClip)
{
    // The sequencer creates the event's UUID: find the new event after adding it
    juce::StringArray before;
    for (const auto& note : ClipInfo::getNoteEvents (clipState()))
        before.add (note.uuid);

    auto* eventData = new juce::DynamicObject();
    eventData->setProperty ("type", (int) SequenceEventType::note);
    eventData->setProperty ("midiNote", midiNote);
    eventData->setProperty ("midiVelocity", velocity);
    eventData->setProperty ("timestamp", timestamp);
    eventData->setProperty ("duration", duration);
    eventData->setProperty ("utime", 0.0);
    eventData->setProperty ("chance", 1.0);
    auto* data = new juce::DynamicObject();
    data->setProperty ("action", "addEvent");
    data->setProperty ("eventData", juce::var (eventData));
    clipAction (ACTION_ADDRESS_CLIP_EDIT_SEQUENCE, { juce::JSON::toString (juce::var (data), true) });

    // Adding a note beyond the end of the clip makes it longer (whole bars)
    if (extendClip && timestamp + duration > length())
        setLength (std::ceil ((timestamp + duration) / meter()) * meter());

    for (const auto& note : ClipInfo::getNoteEvents (clipState()))
        if (! before.contains (note.uuid))
            return note.uuid;
    return {};
}

std::optional<NoteEvent> ClipEditor::getNote (const juce::String& uuid) const
{
    if (uuid.isEmpty())
        return {};
    for (const auto& note : ClipInfo::getNoteEvents (clipState()))
        if (note.uuid == uuid)
            return note;
    return {};
}

void ClipEditor::selectNote (const juce::String& uuid)
{
    setSelection (uuid.isEmpty() ? juce::StringArray() : juce::StringArray (uuid), uuid);
}

void ClipEditor::setSelection (const juce::StringArray& uuids, const juce::String& primary)
{
    selectedNotes = uuids;
    selectedNotes.removeDuplicates (false);
    selectedNotes.removeEmptyStrings();
    selectedNote = selectedNotes.contains (primary) ? primary : selectedNotes[selectedNotes.size() - 1];
    if (mode != Mode::generator)
        mode = selectedNote.isNotEmpty() ? Mode::note : Mode::clip;
    if (selectedNote.isEmpty() && padView == PadView::expression)
        padView = PadView::notes;
    layoutOverlays();
    update();
    roll.repaint();
}

void ClipEditor::toggleSelected (const juce::String& uuid)
{
    auto uuids = selectedNotes;
    if (uuids.contains (uuid))
    {
        uuids.removeString (uuid);
        setSelection (uuids, selectedNote);
    }
    else
    {
        uuids.add (uuid);
        setSelection (uuids, uuid);
    }
}

void ClipEditor::selectAllNotes()
{
    if (refuseIfFrozen())
        return;
    juce::StringArray uuids;
    for (const auto& note : ClipInfo::getNoteEvents (clipState()))
        if (! stepsMode() || (note.midiNote >= stepBaseNote() && note.midiNote < stepBaseNote() + stepRows()))
            uuids.add (note.uuid);
    setSelection (uuids, selectedNote);
    if (notify && ! uuids.isEmpty()) notify ("Selected " + juce::String (uuids.size()) + (uuids.size() == 1 ? " note" : " notes"));
}

std::vector<NoteEvent> ClipEditor::getSelectedNotes() const
{
    std::vector<NoteEvent> notes;
    for (const auto& note : ClipInfo::getNoteEvents (clipState()))
        if (isSelected (note.uuid))
            notes.push_back (note);
    return notes;
}

void ClipEditor::moveSelectedNotes (double beats, int semitones)
{
    const auto notes = getSelectedNotes();
    if (notes.empty())
        return;
    // As far as the notes can go: none before the clip's start, none out of the notes (or the rows)
    double earliest = notes.front().timestamp;
    int lowest = notes.front().midiNote, highest = lowest;
    for (const auto& note : notes)
    {
        earliest = juce::jmin (earliest, note.timestamp);
        lowest = juce::jmin (lowest, note.midiNote);
        highest = juce::jmax (highest, note.midiNote);
    }
    const int bottom = stepsMode() ? stepBaseNote() : 0, top = stepsMode() ? stepBaseNote() + stepRows() - 1 : 127;
    beats = juce::jmax (beats, -earliest);
    semitones = juce::jlimit (juce::jmin (0, bottom - lowest), juce::jmax (0, top - highest), semitones);
    if (std::abs (beats) < 1.0e-9 && semitones == 0)
        return;
    double end = 0.0;
    for (const auto& note : notes)
    {
        juce::DynamicObject::Ptr properties = new juce::DynamicObject();
        properties->setProperty ("timestamp", std::round ((note.timestamp + beats) * 1.0e6) / 1.0e6);
        properties->setProperty ("midiNote", note.midiNote + semitones);
        editNote (note.uuid, properties);
        end = juce::jmax (end, note.end() + beats);
        if (semitones != 0 && note.uuid == selectedNote)
            previewNote (note.midiNote + semitones, note.duration, note.velocity);
    }
    // Beyond the end of the clip: the clip gets longer (whole bars)
    if (end > length())
        setLength (std::ceil (end / meter()) * meter());
}

bool ClipEditor::handleKey (const juce::KeyPress& key)
{
    if (audioMode())
        return false;
    const auto mods = key.getModifiers();
    if (mods.isCommandDown() && key.getKeyCode() == 'A')
    {
        selectAllNotes();
        return true;
    }
    if (selectedNotes.isEmpty())
        return false;
    if (key.isKeyCode (juce::KeyPress::escapeKey))
    {
        selectNote ({});
        return true;
    }
    if (key.isKeyCode (juce::KeyPress::backspaceKey) || key.isKeyCode (juce::KeyPress::deleteKey))
        return deleteSelectedNotes();
    const double step = snapStep() > 0.0 ? snapStep() : 0.25;
    if (key.isKeyCode (juce::KeyPress::upKey) || key.isKeyCode (juce::KeyPress::downKey))
    {
        const int direction = key.isKeyCode (juce::KeyPress::upKey) ? 1 : -1;
        moveSelectedNotes (0.0, direction * (mods.isShiftDown() && ! stepsMode() ? 12 : 1));
        return true;
    }
    if (key.isKeyCode (juce::KeyPress::leftKey) || key.isKeyCode (juce::KeyPress::rightKey))
    {
        const int direction = key.isKeyCode (juce::KeyPress::rightKey) ? 1 : -1;
        moveSelectedNotes (direction * (mods.isShiftDown() ? (double) meter() : step), 0);
        return true;
    }
    return false;
}

void ClipEditor::setLength (double newLength)
{
    clipAction (ACTION_ADDRESS_CLIP_SET_LENGTH, { juce::String (juce::jmax (1.0, newLength)) });
}

double ClipEditor::viewLength() const
{
    return viewScale > 0.0 ? viewScale : fitLength();
}

double ClipEditor::fitLength() const
{
    // The clip, with room after its end to make it longer (at least 2 bars; polymeter: its polymeter length)
    const double bars = juce::jmax (2.0, std::ceil ((shownLength() + 1.0) / meter()));
    return bars * meter();
}

void ClipEditor::centreViewOnNotes()
{
    if (roll.getHeight() <= 0)
        return;
    needsCentring = false;
    if (stepsMode())
    {
        lowestNote = stepBaseNote();
        clampLowestNote();
        return;
    }
    const auto notes = ClipInfo::getNoteEvents (clipState());
    if (notes.empty())
    {
        lowestNote = 48;
        return;
    }
    int lowest = 127, highest = 0;
    for (const auto& note : notes)
    {
        lowest = juce::jmin (lowest, note.midiNote);
        highest = juce::jmax (highest, note.midiNote);
    }
    const int rows = roll.numVisibleRows();
    lowestNote = juce::jlimit (0, juce::jmax (0, 128 - rows), (lowest + highest) / 2 - rows / 2);
}

bool ClipEditor::generatorAutoApply() const { return (bool) clipState().getProperty (ShepherdIDs::generatorAutoApply, false); }

void ClipEditor::generatorChanged (bool fromKnob)
{
    if (! generatorAutoApply())
        return;
    if (! fromKnob)
        return generateSequence();
    // A knob: once it stops turning (each detent would be a new sequence and an undo step)
    autoApplyTimer.callback = [this] { autoApplyTimer.stopTimer(); if (mode == Mode::generator) generateSequence(); };
    autoApplyTimer.startTimer (400);
}

bool ClipEditor::trackHasMidiEffects() const
{
    const auto tracks = ShepherdModel::getTracks (sequencer.getState());
    if (! juce::isPositiveAndBelow (track, (int) tracks.size()))
        return false;
    for (const auto& effect : tracks[(size_t) track].getChildWithName (TrackAudioIDs::TRACK_AUDIO))
        if (effect.hasType (TrackAudioIDs::AUDIO_EFFECT) && MidiEffects::isMidiType (effect.getProperty (TrackAudioIDs::effectType).toString())
            && ! (bool) effect.getProperty (TrackAudioIDs::bypassed, false))
            return true;
    return false;
}

void ClipEditor::setEffectNotesShown (bool shown)
{
    showEffectNotes = shown;
    effectNotes.clear();
    sequencer.watchPlayedNotes (shown ? track : -1, shown ? scene : -1);
    Sequencer::PlayedNote note;
    while (sequencer.pullPlayedNote (note)) {}  // (Of another clip)
    if (shown)
    {
        effectNotesTimer.callback = [this] { updateEffectNotes(); };
        effectNotesTimer.startTimerHz (30);
    }
    else
        effectNotesTimer.stopTimer();
    update();
}

void ClipEditor::updateEffectNotes()
{
    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    Sequencer::PlayedNote played;
    bool changed = false;
    while (sequencer.pullPlayedNote (played))
    {
        changed = true;
        // A note off ends the note playing (the last one of that pitch); a note on starts one
        for (auto it = effectNotes.rbegin(); it != effectNotes.rend(); ++it)
            if (it->note == played.note && it->length < 0.0)
            {
                it->length = played.beat >= it->start ? played.beat - it->start : length() - it->start;  // (Wrapped: to the end)
                it->time = now;
                break;
            }
        if (played.on)
            effectNotes.push_back ({ played.note, played.beat, -1.0, played.velocity, now });
    }
    // Forget the ones faded out (and the notes left playing for longer than that)
    const auto size = effectNotes.size();
    effectNotes.erase (std::remove_if (effectNotes.begin(), effectNotes.end(), [now] (const EffectNote& n) { return now - n.time > effectNotesSeconds * (n.length < 0.0 ? 4.0 : 1.0); }),
                       effectNotes.end());
    if (changed || size != effectNotes.size() || ! effectNotes.empty())
        roll.repaint();
}

void ClipEditor::generateTonal()
{
    ClipGenerators::Settings settings;
    settings.length = generatorLength;
    settings.beatsPerBar = meter();
    settings.density = generatorDensity;
    settings.key = generatorRoot % 12;
    settings.octave = generatorRoot / 12 - 2;
    settings.scale = generatorScale;
    settings.progression = generatorProgression;
    settings.style = juce::jlimit (0, ClipGenerators::styleNames (algorithm).size() - 1, generatorStyle);
    settings.sevenths = generatorSevenths;
    juce::Random random;
    const auto notes = algorithm == 3 ? ClipGenerators::melody (settings, random) : algorithm == 4 ? ClipGenerators::arpeggio (settings, random)
                     : algorithm == 5 ? ClipGenerators::chords (settings, random) : ClipGenerators::bassline (settings, random);
    juce::Array<juce::var> events;
    for (const auto& note : notes)
    {
        auto* event = new juce::DynamicObject();
        event->setProperty ("type", (int) SequenceEventType::note);
        event->setProperty ("midiNote", juce::jlimit (0, 127, note.midiNote));
        event->setProperty ("midiVelocity", note.velocity);
        event->setProperty ("timestamp", note.timestamp);
        event->setProperty ("duration", note.duration);
        events.add (juce::var (event));
    }
    auto* sequence = new juce::DynamicObject();
    sequence->setProperty ("clipLength", generatorLength);
    sequence->setProperty ("sequenceEvents", events);
    clipAction (ACTION_ADDRESS_CLIP_SET_SEQUENCE, { juce::JSON::toString (juce::var (sequence), true) });
    selectNote ({});
    centreViewOnNotes();
    fitPadsToNotes();
    if (notify)
        notify (algorithmName (algorithm) + " in " + MidiNoteNames::pitchClass (generatorRoot) + " " + PadScales::all()[(size_t) generatorScale].name);
}

void ClipEditor::generateEuclidean()
{
    // Each row (from the bottom, up to 8 of them) its hits spread evenly, rotated; more hits higher up and with the density
    juce::Random random;
    const int base = stepBaseNote(), numRows = juce::jmin (stepRows(), 8);
    const double step = stepSize();
    const int numSteps = juce::jmax (1, (int) std::floor (generatorLength / step));
    juce::Array<juce::var> events;
    for (int row = 0; row < numRows; ++row)
    {
        if (row > 1 && random.nextInt (15) >= generatorDensity + 3)
            continue;  // Fewer rows at low densities
        const int note = base + row;
        const int rowSteps = polymeter() ? Polymeter::rowSteps (clipState(), note) : 0;
        const int n = juce::jmin (16, rowSteps > 0 ? rowSteps : numSteps);
        const double fraction = juce::jlimit (0.05, 0.9, (0.08 + 0.04 * generatorDensity) * (row == 0 ? 0.6 : 1.0) + 0.15 * random.nextDouble());
        const int hits = juce::jlimit (1, n, juce::roundToInt (n * fraction));
        const auto pattern = ClipGenerators::euclidean (hits, n, row == 0 ? 0 : random.nextInt (n));
        for (int s = 0; s < (rowSteps > 0 ? rowSteps : numSteps); ++s)
        {
            if (! pattern[(size_t) (s % n)])
                continue;
            auto* event = new juce::DynamicObject();
            event->setProperty ("type", (int) SequenceEventType::note);
            event->setProperty ("midiNote", note);
            event->setProperty ("midiVelocity", s % 4 == 0 ? 0.95 : 0.7 + 0.15 * random.nextDouble());
            event->setProperty ("timestamp", s * step);
            event->setProperty ("duration", step);
            events.add (juce::var (event));
        }
    }
    auto* sequence = new juce::DynamicObject();
    sequence->setProperty ("clipLength", numSteps * step);
    sequence->setProperty ("sequenceEvents", events);
    clipAction (ACTION_ADDRESS_CLIP_SET_SEQUENCE, { juce::JSON::toString (juce::var (sequence), true) });
    selectNote ({});
    fitPadsToNotes();
    if (notify)
        notify ("Generated Euclidean rhythms");
}

void ClipEditor::generateSequence()
{
    if (algorithm == 2 && stepsMode())
        return generatePattern();
    if (algorithm == 7 && stepsMode())
        return generateEuclidean();
    if (algorithm >= 3 && algorithm <= 6 && ! stepsMode())
        return generateTonal();
    // Random notes (Push2Controller's RandomGeneratorAlgorithm and RandomGeneratorAlgorithmPlus); in the step
    // sequencer, a step long, on the steps and the rows
    juce::Random random;
    juce::Array<juce::var> events;
    const int numNotes = juce::jmax (1, generatorDensity + random.nextInt (5) - 2);
    const bool steps = stepsMode();
    const double step = stepSize();
    const int numSteps = juce::jmax (1, (int) std::floor (generatorLength / step));
    std::set<std::pair<int, int>> used;  // Step sequencer: (step, note), a note per step and row
    for (int i = 0; i < numNotes; ++i)
    {
        auto* event = new juce::DynamicObject();
        event->setProperty ("type", (int) SequenceEventType::note);
        if (steps)
        {
            int stepIndex = 0, note = 0;
            for (int attempt = 0; attempt < 20; ++attempt)
            {
                // Polymeter: in the row's length
                note = stepBaseNote() + random.nextInt (stepRows());
                const int rowSteps = polymeter() ? Polymeter::rowSteps (clipState(), note) : 0;
                stepIndex = random.nextInt (rowSteps > 0 ? rowSteps : numSteps);
                if (used.insert ({ stepIndex, note }).second)
                    break;
            }
            event->setProperty ("midiNote", note);
            event->setProperty ("midiVelocity", 0.6 + 0.4 * random.nextDouble());
            event->setProperty ("timestamp", stepIndex * step);
            event->setProperty ("duration", step);
        }
        else
        {
            event->setProperty ("midiNote", 64 + random.nextInt (22));
            event->setProperty ("midiVelocity", 1.0);
            event->setProperty ("timestamp", (generatorLength - 0.5) * random.nextDouble());
            event->setProperty ("duration", algorithm == 0 ? random.nextDouble() * 1.5 + 0.01 : juce::jmax (0.1, random.nextDouble() * generatorMaxDuration));
        }
        events.add (juce::var (event));
    }
    auto* sequence = new juce::DynamicObject();
    sequence->setProperty ("clipLength", generatorLength);
    sequence->setProperty ("sequenceEvents", events);
    clipAction (ACTION_ADDRESS_CLIP_SET_SEQUENCE, { juce::JSON::toString (juce::var (sequence), true) });
    selectNote ({});
    centreViewOnNotes();
    fitPadsToNotes();
    if (notify)
        notify ("Generated a new sequence");
}

void ClipEditor::generatePattern()
{
    // A classic drum pattern (16 steps), repeated over the length; each instrument in its row (General MIDI notes; if
    // the rows don't have it, the instruments go to the rows from the bottom)
    const auto& pattern = drumPatterns()[(size_t) juce::jlimit (0, (int) drumPatterns().size() - 1, patternIndex)];
    const int base = stepBaseNote(), rows = stepRows();
    const double step = stepSize();
    const int numSteps = juce::jmax (1, (int) std::floor (generatorLength / step));
    juce::Array<juce::var> events;
    for (size_t part = 0; part < pattern.parts.size(); ++part)
    {
        const auto [gmNote, hits] = pattern.parts[part];
        const int note = gmNote >= base && gmNote < base + rows ? gmNote : base + juce::jmin ((int) part, rows - 1);
        const bool hat = gmNote == 42 || gmNote == 46;
        const int rowSteps = polymeter() ? Polymeter::rowSteps (clipState(), note) : 0;  // Polymeter: the row's length
        for (int s = 0; s < (rowSteps > 0 ? rowSteps : numSteps); ++s)
        {
            const int patternSteps = (int) std::strlen (hits);
            const char hit = hits[s % patternSteps];
            if (hit == '.')
                continue;
            auto* event = new juce::DynamicObject();
            event->setProperty ("type", (int) SequenceEventType::note);
            event->setProperty ("midiNote", note);
            // Hats softer off the beat
            // X accented, o a ghost note
            event->setProperty ("midiVelocity", hit == 'X' ? 1.0 : hit == 'o' ? 0.35 : hat ? (s % 4 == 0 ? 0.8 : 0.6) : (s % 4 == 0 ? 0.95 : 0.8));
            event->setProperty ("timestamp", s * step);
            event->setProperty ("duration", step);
            events.add (juce::var (event));
        }
    }
    auto* sequence = new juce::DynamicObject();
    sequence->setProperty ("clipLength", numSteps * step);
    sequence->setProperty ("sequenceEvents", events);
    clipAction (ACTION_ADDRESS_CLIP_SET_SEQUENCE, { juce::JSON::toString (juce::var (sequence), true) });
    selectNote ({});
    fitPadsToNotes();
    if (notify)
        notify (juce::String ("Pattern: ") + pattern.name);
}

//==============================================================================
// Expression of the notes and automation lanes

void ClipEditor::setNoteExpression (const juce::String& uuid, ClipExpression::Dimension dimension, const ClipExpression::Curve& curve)
{
    juce::DynamicObject::Ptr properties = new juce::DynamicObject();
    properties->setProperty (ClipExpression::identifier (dimension), ClipExpression::toString (curve));  // Empty: no curve
    editNote (uuid, properties);
}

std::optional<AutomationLane> ClipEditor::getShownLane() const
{
    if (shownLane.isEmpty())
        return {};
    for (const auto& lane : ClipInfo::getAutomationLanes (clipState()))
        if (lane.controller == shownLane)
            return lane;
    return {};
}

void ClipEditor::setLanePoints (const juce::String& uuid, const ClipExpression::Curve& curve)
{
    auto* eventData = new juce::DynamicObject();
    eventData->setProperty ("points", ClipExpression::toString (curve));
    auto* data = new juce::DynamicObject();
    data->setProperty ("action", "editEvent");
    data->setProperty ("eventUUID", uuid);
    data->setProperty ("eventData", juce::var (eventData));
    clipAction (ACTION_ADDRESS_CLIP_EDIT_SEQUENCE, { juce::JSON::toString (juce::var (data), true) });
}

void ClipEditor::addLane (const juce::String& controller, bool forPads)
{
    shownLane = controller;
    if (forPads)
        padView = PadView::lane;  // Added for the pads (Automate)
    for (const auto& lane : ClipInfo::getAutomationLanes (clipState()))
        if (lane.controller == controller)
            return update();
    auto* eventData = new juce::DynamicObject();
    eventData->setProperty ("type", (int) SequenceEventType::automation);
    eventData->setProperty ("controller", controller);
    eventData->setProperty ("points", "");
    auto* data = new juce::DynamicObject();
    data->setProperty ("action", "addEvent");
    data->setProperty ("eventData", juce::var (eventData));
    clipAction (ACTION_ADDRESS_CLIP_EDIT_SEQUENCE, { juce::JSON::toString (juce::var (data), true) });
    update();
    resized();
}

void ClipEditor::showExpressionMenu (bool forPads)
{
    MenuModel menu;
    menu.addSectionHeader ("Edit the expression of the selected note");
    for (int d = 0; d < ClipExpression::numDimensions; ++d)
    {
        const auto dimension = (ClipExpression::Dimension) d;
        menu.addItem (ClipExpression::name (dimension), true, dimension == expressionDimension, [this, dimension, forPads]
        {
            expressionDimension = dimension;
            if (forPads)
                padView = PadView::expression;
            update();
        });
    }
    const auto note = getNote (selectedNote);
    menu.addSeparator();
    const bool hasCurve = note.has_value() && note->expression[(size_t) expressionDimension].isNotEmpty();
    menu.addItem ("Clear the note's " + ClipExpression::name (expressionDimension).toLowerCase(), hasCurve, false, [this]
    {
        if (selectedNote.isNotEmpty())
            setNoteExpression (selectedNote, expressionDimension, {});
    });
    bool hasAny = false;
    if (note.has_value())
        for (const auto& curve : note->expression)
            hasAny = hasAny || curve.isNotEmpty();
    menu.addItem ("Clear all the note's expression", hasAny, false, [this]
    {
        for (int d = 0; d < ClipExpression::numDimensions; ++d)
            if (selectedNote.isNotEmpty())
                setNoteExpression (selectedNote, (ClipExpression::Dimension) d, {});
    });
    if (showMenuOnPush && showMenuOnPush (menu, false))
        return;
    ShepherdMenus::show (menu.toPopupMenu(), juce::PopupMenu::Options().withTargetComponent (expressionButton).withParentComponent (getTopLevelComponent()));
}

void ClipEditor::showLanesMenu (bool forPads)
{
    MenuModel menu;
    menu.addSectionHeader ("Automation lane shown");
    const auto lanes = ClipInfo::getAutomationLanes (clipState());
    menu.addItem ("None", true, shownLane.isEmpty(), [this] { shownLane.clear(); if (padView == PadView::lane) padView = PadView::notes; update(); resized(); });
    for (const auto& lane : lanes)
    {
        const auto controller = lane.controller;
        menu.addItem (ClipExpression::controllerName (controller), true, controller == shownLane, [this, controller, forPads]
        {
            shownLane = controller;
            if (forPads)
                padView = PadView::lane;
            update();
            resized();
        });
    }
    MenuModel add, otherCcs;
    for (const auto& [controller, name] : std::vector<std::pair<juce::String, juce::String>> {
             { "pitchBend", "Pitch bend" }, { "channelPressure", "Channel pressure" }, { "cc1", "CC 1 (modulation)" }, { "cc7", "CC 7 (volume)" },
             { "cc10", "CC 10 (pan)" }, { "cc11", "CC 11 (expression)" }, { "cc64", "CC 64 (sustain)" }, { "cc71", "CC 71 (resonance)" },
             { "cc74", "CC 74 (brightness)" } })
        add.addItem (name, [this, controller = controller, forPads] { addLane (controller, forPads); });
    for (int cc = 0; cc < 128; ++cc)
        otherCcs.addItem ("CC " + juce::String (cc), [this, cc, forPads] { addLane ("cc" + juce::String (cc), forPads); });
    add.addSubMenu ("Other CC", otherCcs);
    menu.addSeparator();
    menu.addSubMenu ("Add a lane", add);
    if (const auto lane = getShownLane())
    {
        const auto uuid = lane->uuid;
        menu.addItem ("Delete the " + ClipExpression::controllerName (lane->controller) + " lane", [this, uuid]
        {
            auto* data = new juce::DynamicObject();
            data->setProperty ("action", "removeEvent");
            data->setProperty ("eventUUID", uuid);
            clipAction (ACTION_ADDRESS_CLIP_EDIT_SEQUENCE, { juce::JSON::toString (juce::var (data), true) });
            shownLane.clear();
            if (padView == PadView::lane)
                padView = PadView::notes;
            update();
            resized();
        });
    }
    if (showMenuOnPush && showMenuOnPush (menu, false))
        return;
    ShepherdMenus::show (menu.toPopupMenu(), juce::PopupMenu::Options().withTargetComponent (lanesButton).withParentComponent (getTopLevelComponent()).withMaximumNumColumns (8));
}

void ClipEditor::update()
{
    const auto clip = clipState();
    if (! clip.isValid())
        return;
    applyPendingAudioValues();
    lastState = clip;
    const auto info = ClipInfo::fromState (clip);
    if (! selectedNotes.isEmpty())
    {
        // Notes removed (undo, another client...) are no longer selected
        juce::StringArray existing;
        for (const auto& note : ClipInfo::getNoteEvents (clip))
            if (isSelected (note.uuid))
                existing.add (note.uuid);
        if (existing.size() != selectedNotes.size())
        {
            setSelection (existing, selectedNote);
            return;  // setSelection updates
        }
    }

    const auto colour = ShepherdColours::trackColour (track);
    playButton.setLabel (info.playing || info.cuedToStop ? "Stop" : "Play");
    playButton.setIcon (info.playing || info.cuedToStop ? Icon::stop : Icon::play);
    expandButton.setIcon (expanded ? Icon::collapse : Icon::expand);
    expandButton.setLabel (expanded ? "Collapse" : "Expand");
    playButton.setLed (info.playing ? ShepherdColours::green : ShepherdColours::control, info.cuedToPlay || info.cuedToStop);
    recordButton.setLed (info.recording ? ShepherdColours::red : ShepherdColours::control, info.cuedToRecord || info.cuedToStopRecording);
    // As in the main buttons: their colour in the icon, or in the whole button when active
    playButton.setLabelColour (info.playing ? ShepherdColours::white : ShepherdColours::green);
    recordButton.setLabelColour (info.recording ? ShepherdColours::white : ShepherdColours::red);
    quantizeButton.setLabel ("Quantize\n" + (info.quantizationStep > 0.0 ? quantizationLabel (info.quantizationStep) : juce::String ("Off")));
    const bool steps = stepsMode();
    gridButton.setLabel ("Step\n" + snapLabel (stepSize()));
    viewButton.setLabel (steps ? "Steps" : "Notes");  // The piano roll or the step sequencer
    viewButton.setLed (steps ? colour.darker (0.3f) : ShepherdColours::control);
    stepRowsButton.setLabel ("Rows\n" + juce::String (stepRows()));
    polymeterButton.setLabel (juce::String ("Polym.\n") + (info.polymeter ? "On" : "Off"));
    polymeterButton.setLed (info.polymeter ? colour.darker (0.3f) : ShepherdColours::control);
    maxLengthButton.setLabel ("Max\n" + barsLabel (info.maxLength, meter()));
    maxLengthButton.setLed (colour.darker (0.3f));  // Always on
    // Each view's buttons (audio clips: their own)
    const bool audio = audioMode();
   #if SHEPHERD_SPECTRAL_STRETCH
    const bool showSpectral = audio && clipState().getProperty (AudioClipIDs::audioFile).toString().isNotEmpty();
    const bool spectralVisibilityChanged = spectralStretchButton.isVisible() != showSpectral;
    spectralStretchButton.setVisible (showSpectral);
   #endif
    if (audio && mode == Mode::generator)
        setGeneratorShown (false);
    bool visibilityChanged = false;
   #if SHEPHERD_SPECTRAL_STRETCH
    visibilityChanged = spectralVisibilityChanged;
   #endif
    for (auto [component, visible] : std::initializer_list<std::pair<juce::Component*, bool>> {
             { &gridButton, ! audio && steps }, { &stepRowsButton, ! audio && steps }, { &expressionButton, ! audio && ! steps },
             { &polymeterButton, ! audio && steps }, { &maxLengthButton, ! audio && steps && info.polymeter },
             { &viewButton, ! audio }, { &quantizeButton, ! audio }, { &doubleButton, ! audio && ! info.polymeter }, { &undoButton, ! audio },
             { &freezeButton, ! audio }, { &generateButton, ! audio }, { &lanesButton, ! audio }, { &loadAudioButton, audio }, { &freesoundButton, audio },
             { &bpmMultiplierButton, ! audio }, { &effectNotesButton, ! audio && trackHasMidiEffects() },
             { &roll, ! audio }, { &audioView, audio } })
    {
        if (component->isVisible() != visible)
        {
            component->setVisible (visible);
            visibilityChanged = true;
        }
    }
    if (visibilityChanged)
        resized();
    clampLowestNote();
    expressionButton.setLabel ("Expr.\n" + ClipExpression::name (expressionDimension));
    const auto lane = getShownLane();
    if (! lane.has_value())
        shownLane.clear();
    effectNotesButton.setLabel (juce::String ("FX notes\n") + (showEffectNotes ? "On" : "Off"));
    effectNotesButton.setLed (showEffectNotes ? colour.darker (0.3f) : ShepherdColours::control);
    lanesButton.setLabel ("Lanes\n" + (lane.has_value() ? ClipExpression::controllerName (lane->controller) : juce::String ("Off")));
    lanesButton.setLed (lane.has_value() ? colour.darker (0.3f) : ShepherdColours::control);
    automateButton.setLed (padView != PadView::notes ? colour : ShepherdColours::grayDark);
    deleteNoteButton.setEnabledLook (selectedNote.isNotEmpty());
    // Frozen: with how much faster or slower than when frozen it plays (its audio stretched)
    const auto frozenRatio = ClipInfo::ratioLabel (info.frozenTempoRatio (clipState()));
    freezeButton.setLabel (info.freezing ? "Freezing" : info.frozen ? (frozenRatio.isEmpty() ? juce::String ("Unfreeze") : "Unfreeze\n" + frozenRatio) : "Freeze");
    for (auto* button : { &recordButton, &quantizeButton, &doubleButton, &generateButton, &expressionButton, &lanesButton, &polymeterButton, &maxLengthButton })
        button->setEnabledLook (! info.frozen);
    if (info.frozen && ! selectedNotes.isEmpty())
    {
        selectNote ({});  // Its notes can't be changed
        return;
    }
    if (info.frozen && mode == Mode::generator)
        setGeneratorShown (false);
    freezeButton.setLed (info.frozen ? ShepherdColours::frozen : ShepherdColours::control, info.freezing);
    freezeButton.setEnabledLook (info.frozen || ! info.isEmpty());
    clearButton.setLabel (selectedNotes.size() > 1 ? "Delete notes" : selectedNote.isNotEmpty() ? "Delete note" : "Clear");  // Delete: the selected notes, or all the clip
    generateButton.setLed (mode == Mode::generator ? colour.darker (0.3f) : ShepherdColours::control);
    bpmMultiplierButton.setLabel ("BPM\n" + multiplierLabel (info.bpmMultiplier));
    bpmMultiplierButton.setLed (std::abs (info.bpmMultiplier - 1.0) > 0.0005 ? colour.darker (0.3f) : ShepherdColours::control);
    zoomFitButton.setLed ((audio ? ! audioView.isFit() : viewScale > 0.0) ? ShepherdColours::control : colour.darker (0.3f));
    if (audio)
    {
        clearButton.setLabel ("Clear");
        // Following the tempo: how much faster or slower than the audio's tempo it plays
        const bool follow = clipState().getProperty (AudioClipIDs::audioFollowTempo, false);
        const double audioBpm = clipState().getProperty (AudioClipIDs::audioBpm, 0.0);
        const auto followRatio = follow && audioBpm > 0.0 ? ClipInfo::ratioLabel (info.tempo (clipState()) / audioBpm) : juce::String();
        followTempoButton.setLabel ("Follow\ntempo" + (followRatio.isNotEmpty() ? " " + followRatio : juce::String()));
        followTempoButton.setLed (follow ? colour.darker (0.3f) : ShepherdColours::control);
        audioBpmControl.setAlpha (follow ? 1.0f : 0.5f);
        const bool loading = isAudioLoading != nullptr && isAudioLoading (track, scene);
        loadAudioButton.setLed (loading ? colour.darker (0.3f) : ShepherdColours::control, loading);
        // The input meter: only while the clip records or is armed
        const bool recordingOrArmed = info.recording || info.cuedToRecord || info.cuedToStopRecording;
        if (recordingOrArmed != meterShown)
        {
            meterShown = recordingOrArmed;
            resized();
        }
        inputMeter.setLevel (getInputLevel != nullptr ? getInputLevel (track) : 0.0f, recordingOrArmed);
        recordedPeaks = getRecordedPeaks != nullptr ? getRecordedPeaks (track, scene) : decltype (recordedPeaks) {};
        audioView.repaint();
    }
    updateTimeScrollBar();
    layoutOverlays();
    if (generatorPanel.isVisible())
        generatorPanel.refresh();  // Also its values changed with the Push 2's knobs
    roll.repaint();
    repaint (getLocalBounds().removeFromTop (44));
}

std::array<LedButton*, 8> ClipEditor::getPushUpperRowButtons (bool shift)
{
    switch (pushPanel)
    {
        case PushPanel::waveform: return { &pushPanelBackButton, &pushWaveformFitButton,
           #if SHEPHERD_SPECTRAL_STRETCH
            spectralStretchButton.isVisible() ? &pushSpectralButton : nullptr
           #endif
        };
        case PushPanel::spectralStretch:
           #if SHEPHERD_SPECTRAL_STRETCH
            return { &pushPanelBackButton, &renderSpectralButton };
           #else
            return { &pushPanelBackButton };
           #endif
        case PushPanel::playFrom:
        case PushPanel::trimStart: return { &pushPanelBackButton };
        case PushPanel::none: break;
    }
    if (mode == Mode::generator)
    {
        pushAutoApplyButton.setLed (generatorAutoApply() ? ShepherdColours::trackColour (track).darker (0.3f) : ShepherdColours::control);
        return { &generatorBackButton, &runGeneratorButton, &pushAutoApplyButton, algorithm == 2 ? &pushPatternButton : nullptr };
    }
    if (audioMode())
        return { &playButton, &recordButton, &loadAudioButton, &freesoundButton, &followTempoButton, &pushWaveformButton, &copyButton, &pasteButton };
    if (mode == Mode::note)
        return { &noteBackButton, shift ? &pushPlayFromButton : &playButton, &recordButton, stepsMode() ? &pushSelectAllButton : &pushTrimButton,
                 &copyButton, &pasteButton, &freezeButton, &generateButton };
    // The clip: two pages, the last button turns them
    if (pushClipPage == 1)
        return { &pushPlayFromButton, &generateButton, stepsMode() ? &pushClearRowButton : nullptr,
                 stepsMode() && polymeter() ? &pushRowDefaultButton : nullptr, nullptr, nullptr, nullptr, &pushPageButton };
    return { shift ? &pushPlayFromButton : &playButton, &recordButton, &viewButton, &pushSelectAllButton,
             &copyButton, &pasteButton, &freezeButton, &pushPageButton };
}

#if SHEPHERD_SPECTRAL_STRETCH
void ClipEditor::renderSpectralStretch (int factor, int milliseconds)
{
    const auto clip = clipState();
    const auto tracks = ShepherdModel::getTracks (sequencer.getState());
    if (! clip.isValid() || ! juce::isPositiveAndBelow (track, (int) tracks.size()))
        return;
    const auto result = sequencer.performAction (ACTION_ADDRESS_CLIP_SPECTRAL_STRETCH,
        { tracks[(size_t) track].getProperty (ShepherdIDs::uuid).toString(),
          clip.getProperty (ShepherdIDs::uuid).toString(), juce::String (factor), juce::String (milliseconds * 0.001, 3) });
    if (notify)
        notify (result.isError() ? result.error : juce::String ("Rendering Spectral Stretch"));
}

void ClipEditor::showSpectralStretch()
{
    MenuModel menu;
    menu.addSectionHeader ("Spectral Stretch to an empty slot");
    for (const int factor : { 2, 4, 8, 16, 32, 64, 128 })
    {
        MenuModel windows;
        for (const int milliseconds : { 50, 125, 250, 500, 1000 })
            windows.addItem (juce::String (milliseconds) + " ms window", true, false,
                             [safe = juce::Component::SafePointer<ClipEditor> (this), factor, milliseconds]
            {
                if (safe != nullptr)
                    safe->renderSpectralStretch (factor, milliseconds);
            });
        menu.addSubMenu (juce::String (factor) + "×", windows);
    }
    if (showMenuOnPush && showMenuOnPush (menu, false))
        return;
    ShepherdMenus::show (menu.toPopupMenu(), juce::PopupMenu::Options().withTargetComponent (&spectralStretchButton));
}
#endif

void ClipEditor::showPushPanel (PushPanel panel)
{
    pushPanel = panel;
}

void ClipEditor::setPushClipPage (int page)
{
    pushClipPage = juce::jlimit (0, 1, page);
    pushPageButton.setLabel (pushClipPage == 0 ? "Page 2 >" : "< Page 1");
    if (pushClipPage == 1)
    {
        // The row of the selected note, or the lowest of the pads
        const auto note = getNote (selectedNote);
        pushRowNote = juce::jlimit (stepBaseNote(), juce::jmin (127, stepBaseNote() + stepRows() - 1),
                                    note.has_value() ? note->midiNote : padsLowestNote);
    }
    update();
}

std::array<PushDisplay::KnobInfo, 8> ClipEditor::getPushStepsKnobs()
{
    // The step sequencer's settings, then a row (chosen with knob 6) and its length
    const auto colour = ShepherdColours::trackColour (track);
    const auto info = clipInfo();
    const int steps = Polymeter::rowSteps (clipState(), pushRowNote);
    return {{ { "ROWS", juce::String (stepRows()), colour },
              { "BASE NOTE", noteName (stepBaseNote()), colour },
              { "ROW NAMES", juce::StringArray { "Notes", "Numbers", "Drums" } [(int) stepRowNames()] + (stepPluginNames() ? " + plugin" : ""), colour },
              { "POLYMETER", info.polymeter ? "On" : "Off", colour },
              info.polymeter ? PushDisplay::KnobInfo { "MAX LENGTH", barsLabel (info.maxLength, meter()), colour } : PushDisplay::KnobInfo {},
              { "ROW", rowName (pushRowNote), colour },
              info.polymeter ? PushDisplay::KnobInfo { "ROW LENGTH", steps > 0 ? juce::String (steps) + " steps" : juce::String ("Clip length"), colour }
                             : PushDisplay::KnobInfo {},
              info.polymeter ? PushDisplay::KnobInfo { "CYCLE", barsLabel (info.cycleLength, meter()), colour } : PushDisplay::KnobInfo {} }};
}

void ClipEditor::pushStepsKnobIncrement (int knob, int increment)
{
    if (knob == 5)
    {
        // The row: the pads scroll to show it
        pushRowNote = juce::jlimit (stepBaseNote(), juce::jmin (127, stepBaseNote() + stepRows() - 1), pushRowNote + increment);
        if (pushRowNote < padsLowestNote || pushRowNote > padsLowestNote + 7)
        {
            padsLowestNote = pushRowNote - (increment > 0 ? 7 : 0);
            clampPushPadRows();
        }
        update();
        return;
    }
    if (refuseIfFrozen())
        return;
    switch (knob)
    {
        case 0: setClipProperty (stepRowsId, juce::jlimit (1, juce::jmin (64, 128 - stepBaseNote()), stepRows() + increment)); break;
        case 1:
            setClipProperty (stepBaseNoteId, juce::jlimit (0, 127, stepBaseNote() + increment));
            padsLowestNote = lowestNote = stepBaseNote();
            break;
        case 2:
        {
            // Through the names, each with and without the plugin's: notes + plugin, notes, numbers + plugin...
            const int now = (int) stepRowNames() * 2 + (stepPluginNames() ? 0 : 1);
            const int next = juce::jlimit (0, 5, now + (increment > 0 ? 1 : -1));
            if (next / 2 != (int) stepRowNames()) setClipProperty (stepRowNamesId, rowNamesValues[next / 2]);
            if ((next % 2 == 0) != stepPluginNames()) setClipProperty (stepPluginNamesId, next % 2 == 0);
            break;
        }
        case 3: setClipProperty (ShepherdIDs::polymeter, increment > 0); break;
        case 4:
            if (polymeter())
                setClipProperty (ShepherdIDs::maxClipLengthInBeats, juce::jmax (1.0, clipInfo().maxLength + increment));
            break;
        case 6:
            if (polymeter())
            {
                const int steps = Polymeter::rowSteps (clipState(), pushRowNote);
                const int current = steps > 0 ? steps : (int) std::round (length() / stepSize());
                setRowLength (pushRowNote, juce::jlimit (1, 1024, current + increment));
            }
            break;
        default: break;
    }
    pushRowNote = juce::jlimit (stepBaseNote(), juce::jmin (127, stepBaseNote() + stepRows() - 1), pushRowNote);
    clampPushPadRows();
    scrollPushTime (0);
    update();
}

bool ClipEditor::showPushAutomationMenu()
{
    if (audioMode() || mode == Mode::generator || pushPanel != PushPanel::none || refuseIfFrozen())
        return false;
    if (selectedNote.isNotEmpty())
        showExpressionMenu (true);
    else
        showLanesMenu (true);
    return true;
}

std::array<PushDisplay::KnobInfo, 8> ClipEditor::getPushPanelKnobs()
{
    const auto colour = ShepherdColours::trackColour (track);
    switch (pushPanel)
    {
        case PushPanel::trimStart:
            if (const auto note = getNote (selectedNote))
                return {{ { "TRIM START", juce::String (note->timestamp, 3) + " beats", colour },
                          { "END", juce::String (note->end(), 3) + " beats", colour } }};
            return {};
        case PushPanel::playFrom:
            return {{ { "SCROLL H", juce::String (padsBeatOffset, 2) + " beats", colour } }};
        case PushPanel::waveform:
        {
            const auto audio = getAudioPosition();
            const auto range = pushWaveformRange (audio);
            const double stretch = audio.playback != nullptr ? audio.playback->source->stretch : 1.0;
            const double end = (audio.start + length() * audio.secondsPerBeat) / juce::jmax (0.01, stretch);
            return {{ { "ZOOM", juce::String (range.getLength(), 2) + " s", colour },
                      { "SCROLL", juce::String (range.getStart(), 2) + " s", colour },
                      { "START", juce::String ((double) clipState().getProperty (AudioClipIDs::audioStart, 0.0), 3) + " s", colour },
                      { "END", juce::String (end, 3) + " s", colour } }};
        }
        case PushPanel::spectralStretch:
           #if SHEPHERD_SPECTRAL_STRETCH
            return {{ { "FACTOR", juce::String (stretchFactors[(size_t) stretchFactorIndex]) + "×", spectralBlue, (float) stretchFactorIndex / 6.0f },
                      { "WINDOW", juce::String (stretchWindows[(size_t) stretchWindowIndex]) + " ms", spectralGreen, (float) stretchWindowIndex / 4.0f } }};
           #else
            return {};
           #endif
        case PushPanel::none: break;
    }
    return {};
}

void ClipEditor::trimSelectedNoteStarts (double delta)
{
    for (const auto& note : getSelectedNotes())
    {
        const double end = note.timestamp + note.duration + (note.duration < 0.0 ? length() : 0.0);
        const double start = juce::jlimit (0.0, juce::jmax (0.0, juce::jmin (end - 0.01, length() - 0.001)), note.timestamp + delta);
        juce::DynamicObject::Ptr properties = new juce::DynamicObject();
        properties->setProperty ("timestamp", start);
        properties->setProperty ("duration", end - start);
        editNote (note.uuid, properties);
    }
    if (const auto note = getNote (selectedNote))
        showNoteOnPads (*note);
}

void ClipEditor::pushPanelKnobIncrement (int knob, int increment)
{
   #if SHEPHERD_SPECTRAL_STRETCH
    if (pushPanel == PushPanel::spectralStretch)
    {
        if (knob == 0)
            stretchFactorIndex = juce::jlimit (0, (int) stretchFactors.size() - 1, stretchFactorIndex + increment);
        if (knob == 1)
            stretchWindowIndex = juce::jlimit (0, (int) stretchWindows.size() - 1, stretchWindowIndex + increment);
        return;
    }
   #endif
    if (pushPanel == PushPanel::playFrom)
    {
        if (knob == 0)
            scrollPushTime (increment);
        return;
    }
    if (pushPanel == PushPanel::waveform)
    {
        if (knob == 0)
            changeWaveformRange (std::pow (0.85, increment), 0);
        else if (knob == 1)
            changeWaveformRange (1.0, increment);
        else if (knob == 2 || knob == 3)
            audioKnobIncrement (knob == 2 ? 2 : 1, increment);
        return;
    }
    if (refuseIfFrozen())
        return;
    if (pushPanel == PushPanel::trimStart && knob == 0)
        trimSelectedNoteStarts (increment * padStep());
}

std::array<PushDisplay::KnobInfo, 8> ClipEditor::getKnobs()
{
    if (pushPanel != PushPanel::none)
        return getPushPanelKnobs();
    if (audioMode() && mode != Mode::generator)
        return getAudioKnobs();
    if (pushStepsPage())
        return getPushStepsKnobs();
    const auto info = clipInfo();
    const auto colour = ShepherdColours::trackColour (track);
    if (mode == Mode::generator)
    {
        std::array<PushDisplay::KnobInfo, 8> knobs {{ { "ALGORITHM", algorithmName (algorithm), colour } }};
        const auto params = generatorParams();
        for (size_t i = 0; i < params.size() && i < 7; ++i)
            knobs[i + 1] = { params[i].name.toUpperCase(), params[i].value() };
        if (algorithm == 2)
            knobs[2] = { "PATTERN", drumPatterns()[(size_t) patternIndex].name, colour };
        return knobs;
    }
    if (mode == Mode::note)
    {
        if (const auto note = getNote (selectedNote))
        {
            return {{
                { "NOTE", noteName (note->midiNote) + " (" + juce::String (note->midiNote) + ")", colour, (float) note->midiNote / 127.0f },
                { "START", juce::String (note->timestamp, 3), colour, info.length > 0.0 ? (float) (note->timestamp / info.length) : 0.0f },
                { "DURATION", juce::String (note->duration, 3) },
                { "uTIME", juce::String (note->uTime, 3) },
                { "CHANCE", juce::String (juce::roundToInt (note->chance * 100.0f)) + "%", colour, note->chance },
                { "VELOCITY", juce::String (juce::roundToInt (note->velocity * 127.0f)), colour, note->velocity },
                { "EXPRESSION", ClipExpression::name (expressionDimension), colour, (float) expressionDimension / 2.0f },
                polymeter() ? PushDisplay::KnobInfo { "ROW LENGTH", Polymeter::rowSteps (clipState(), note->midiNote) > 0
                                                                       ? juce::String (Polymeter::rowSteps (clipState(), note->midiNote)) + " steps" : juce::String ("Clip's"), colour }
                            : PushDisplay::KnobInfo { "SCROLL V", noteName (padsLowestNote) },
            }};
        }
    }
    return {{
        { "CLIP", juce::String (track + 1) + "-" + juce::String (scene + 1), colour },
        { "LENGTH", juce::String (info.length, 1), colour, (float) juce::jmin (1.0, info.length / 64.0) },
        { "QUANTIZATION", quantizationLabel (info.quantizationStep) },
        { "BPM MULTIPLIER", juce::String (info.bpmMultiplier, 3) },
        {},
        stepsMode() ? PushDisplay::KnobInfo { "STEP SIZE", snapLabel (stepSize()), colour }
                    : PushDisplay::KnobInfo { "GRID", snapLabel (snapStep()), colour, (float) snapIndex / (float) (snaps.size() - 1) },
        { "SCROLL H", juce::String (padsBeatOffset, 2) + " beats", colour, info.length > 0.0 ? (float) (padsBeatOffset / info.length) : 0.0f },
        { "SCROLL V", stepsMode() ? rowName (padsLowestNote) : noteName (padsLowestNote), colour, (float) padsLowestNote / 120.0f },
    }};
}

void ClipEditor::knobIncrement (int knob, int increment)
{
    if (pushPanel != PushPanel::none)
    {
        pushPanelKnobIncrement (knob, increment);
        return;
    }
    if (pushStepsPage())
    {
        pushStepsKnobIncrement (knob, increment);
        return;
    }
    if (knob == 0 && mode == Mode::clip)
    {
        const auto trackState = ShepherdModel::getTracks (sequencer.getState());
        if (juce::isPositiveAndBelow (track, (int) trackState.size()))
        {
            const auto clips = ShepherdModel::getClips (trackState[(size_t) track]);
            if (! clips.empty())
                setClip (track, juce::jlimit (0, (int) clips.size() - 1, scene + increment));
        }
        return;
    }
    if (audioMode() && mode != Mode::generator)
    {
        audioKnobIncrement (knob, increment);
        return;
    }
    if (knob == 7 && mode == Mode::note && polymeter())
    {
        // Polymeter: the length of the selected note's row, in steps (0: the clip's)
        if (const auto note = getNote (selectedNote))
            setRowLength (note->midiNote, juce::jlimit (0, 1024, Polymeter::rowSteps (clipState(), note->midiNote) + (increment > 0 ? 1 : -1)));
        return;
    }
    if (knob == 7 && mode != Mode::generator)
    {
        // The lowest note of the pads (the frame on the display and the piano roll follow)
        padsLowestNote += increment;
        clampPushPadRows();
        if (padsLowestNote < lowestNote || padsLowestNote + 7 >= lowestNote + roll.numVisibleRows())
        {
            lowestNote = padsLowestNote;
            clampLowestNote();
        }
        roll.repaint();
        return;
    }
    if (mode == Mode::generator)
    {
        switch (knob)
        {
            case 0:
            {
                // The next of the view's algorithms
                const auto algorithms = availableAlgorithms();
                auto it = std::find (algorithms.begin(), algorithms.end(), algorithm);
                algorithm = it == algorithms.end() || it + 1 == algorithms.end() ? algorithms.front() : *(it + 1);
                layoutOverlays();
                generatorPanel.refresh();
                generatorChanged (true);
                break;
            }
            default:
                if (algorithm == 2 && knob == 2)
                {
                    patternIndex = juce::jlimit (0, (int) drumPatterns().size() - 1, patternIndex + increment);
                }
                else
                {
                    auto params = generatorParams();
                    if (juce::isPositiveAndBelow (knob - 1, (int) params.size()))
                        params[(size_t) knob - 1].change (increment > 0 ? 1 : -1);
                }
                generatorPanel.refresh();
                generatorChanged (true);
                break;
        }
        return;
    }
    if (mode == Mode::note)
    {
        if (knob == 6)
        {
            expressionDimension = (ClipExpression::Dimension) juce::jlimit (0, 2, (int) expressionDimension + (increment > 0 ? 1 : -1));
            update();
            return;
        }
        if (knob == 0 || knob == 1)
        {
            if (! refuseIfFrozen())
            {
                moveSelectedNotes (knob == 1 ? increment * padStep() : 0.0, knob == 0 ? increment : 0);
                if (const auto note = getNote (selectedNote))
                    showNoteOnPads (*note);
            }
            return;
        }
        for (const auto& selected : getSelectedNotes())
        {
            const auto* note = &selected;
            juce::DynamicObject::Ptr properties = new juce::DynamicObject();
            switch (knob)
            {
                case 2: properties->setProperty ("duration", juce::jmax (0.05, std::round ((note->duration + increment * padStep() * 0.5) * 1000.0) / 1000.0)); break;
                case 3: properties->setProperty ("utime", note->uTime + increment * 0.005); break;
                case 4: properties->setProperty ("chance", juce::jlimit (0.0f, 1.0f, note->chance + 0.05f * (float) increment)); break;
                case 5: properties->setProperty ("midiVelocity", juce::jlimit (1.0f / 127.0f, 1.0f, note->velocity + 2.0f * (float) increment / 127.0f)); break;
                default: return;
            }
            editNote (note->uuid, properties);
        }
        return;
    }
    const auto info = clipInfo();
    switch (knob)
    {
        case 1: setLength (info.length + increment); break;
        case 2:
        {
            static constexpr std::array<double, 4> steps { 0.0, 0.25, 0.5, 1.0 };
            int index = 0;
            for (int i = 0; i < (int) steps.size(); ++i)
                if (steps[(size_t) i] == info.quantizationStep)
                    index = i;
            clipAction (ACTION_ADDRESS_CLIP_QUANTIZE, { juce::String (steps[(size_t) juce::jlimit (0, 3, index + increment)]) });
            break;
        }
        case 3: clipAction (ACTION_ADDRESS_CLIP_SET_BPM_MULTIPLIER, { juce::String (juce::jmax (0.001, info.bpmMultiplier + increment * 0.001)) }); break;
        case 5:
            if (stepsMode())
                incrementPushStepSize (increment);
            else
                snapIndex = juce::jlimit (0, (int) snaps.size() - 1, snapIndex + increment);
            break;
        case 6: scrollPushTime (increment); break;
        default: break;
    }
    roll.repaint();
}

void ClipEditor::knobTapped (int knob)
{
    if (pushPanel != PushPanel::none || pushStepsPage())
        return;
    if (audioMode() && mode != Mode::generator)
    {
        audioKnobTapped (knob);
        return;
    }
    if (mode == Mode::clip && knob == 0)
        clipAction (ACTION_ADDRESS_CLIP_PLAY_STOP);
    else if (mode == Mode::clip && knob == 7)
        fitToNotes();  // The pads and the piano roll
}

void ClipEditor::paint (juce::Graphics& g)
{
    BottomSheet::paint (g);
    // Title: the clip, in the track's colour
    const auto colour = ShepherdColours::trackColour (track);
    auto header = getLocalBounds().reduced (10, 6).removeFromTop (38);
    g.setColour (colour);
    g.fillRoundedRectangle (header.removeFromLeft (8).toFloat(), 3.0f);
    g.setFont (juce::Font (juce::FontOptions (18.0f, juce::Font::bold)));
    g.drawText ("Clip " + juce::String (track + 1) + "-" + juce::String (scene + 1), header.withTrimmedLeft (8).withWidth (110), juce::Justification::centredLeft);
}

void ClipEditor::resized()
{
    auto b = getLocalBounds().reduced (10, 6);
    auto header = b.removeFromTop (38);
    b.removeFromTop (6);
    header.removeFromLeft (126);
    closeButton.setBounds (header.removeFromRight (80));
    header.removeFromRight (4);
    expandButton.setBounds (header.removeFromRight (48));
    header.removeFromRight (10);
    std::vector<LedButton*> buttons;
    // The view, and next to it the step sequencer's rows, polymeter and maximum length
    for (auto* button : { &playButton, &recordButton, &viewButton, &stepRowsButton, &polymeterButton, &maxLengthButton, &quantizeButton,
                          &doubleButton, &clearButton, &undoButton, &freezeButton, &generateButton, &gridButton, &loadAudioButton, &freesoundButton, &bpmMultiplierButton, &expressionButton, &lanesButton, &effectNotesButton })
        if (button->isVisible())
            buttons.push_back (button);
   #if SHEPHERD_SPECTRAL_STRETCH
    if (spectralStretchButton.isVisible())
        buttons.push_back (&spectralStretchButton);
   #endif
    const int width = juce::jmin (100, header.getWidth() / juce::jmax (1, (int) buttons.size()));
    roll.repaint();
    for (auto* button : buttons)
        button->setBounds (header.removeFromLeft (width).reduced (2, 0));
    // Audio clips: the input meter in the right of the record button's place
    inputMeter.setVisible (loadAudioButton.isVisible() && meterShown);
    if (inputMeter.isVisible())
    {
        auto recordArea = recordButton.getBounds();
        inputMeter.setBounds (recordArea.removeFromRight (12));
        recordButton.setBounds (recordArea.withTrimmedRight (3));
    }
    audioView.setBounds (b);
    if (timeScrollBar.isVisible())
    {
        // Below the notes (and the lanes), as wide as them
       #if JUCE_IOS
        auto bar = b.removeFromBottom (18);
       #else
        auto bar = b.removeFromBottom (12);
       #endif
        b.removeFromBottom (2);
        timeScrollBar.setBounds (bar.withTrimmedLeft (juce::roundToInt (roll.keyboardWidth())));
    }
    roll.setBounds (b);
    layoutOverlays();
    if (needsCentring)
        centreViewOnNotes();
}

//==============================================================================
// PianoRoll

float ClipEditor::PianoRoll::keyboardWidth() const
{
    return owner.stepsMode() ? 96.0f : 46.0f;
}

float ClipEditor::PianoRoll::rowHeight() const
{
    // The step sequencer's rows fit the height (at least 16 pixels each, then it scrolls)
    if (owner.stepsMode())
        return juce::jmax (16.0f, (notesHeight() - rulerHeight) / (float) owner.stepRows());
    return 18.0f;
}

juce::Rectangle<float> ClipEditor::PianoRoll::lengthHandle() const
{
    const float x = xForBeat (owner.length());
    return { x - 9.0f, 1.0f, 18.0f, rulerHeight - 2.0f };
}

void ClipEditor::PianoRoll::drawRuler (juce::Graphics& g, const ClipInfo& info, juce::Colour colour) const
{
    // Above the notes: the bar numbers, the beats, and the handle that changes the clip's length (not for frozen
    // clips). Polymeter: the handle sets the length of the rows that have none of their own
    const auto area = rollArea();
    const auto ruler = juce::Rectangle<float> (0.0f, 0.0f, (float) getWidth(), rulerHeight);
    g.setColour (juce::Colour (0xff141414));
    g.fillRect (ruler);
    g.setColour (juce::Colour (0xff303030));
    g.drawHorizontalLine ((int) rulerHeight - 1, 0.0f, (float) getWidth());
    juce::Graphics::ScopedSaveState saved (g);
    g.reduceClipRegion (ruler.withLeft (area.getX()).toNearestInt());
    const int meter = owner.meter();
    const double viewEnd = owner.viewStart + owner.viewLength();
    g.setFont (juce::Font (juce::FontOptions (11.0f)));
    for (double beat = std::ceil (owner.viewStart); beat < viewEnd; beat += 1.0)
    {
        const bool bar = ((int) beat) % meter == 0;
        const float x = xForBeat (beat);
        g.setColour (bar ? juce::Colour (0xff5a5a5a) : juce::Colour (0xff363636));
        g.drawVerticalLine ((int) x, bar ? 0.0f : rulerHeight * 0.6f, rulerHeight - 1.0f);
        if (bar)
        {
            g.setColour (ShepherdColours::dimText);
            g.drawText (juce::String ((int) beat / meter + 1), juce::Rectangle<float> (x + 3.0f, 2.0f, 30.0f, rulerHeight - 4.0f), juce::Justification::centredLeft);
        }
    }
    const double shownEnd = owner.shownLength();
    if (shownEnd < viewEnd)
    {
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        const float x = juce::jmax (area.getX(), xForBeat (shownEnd));
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (x, 0.0f, area.getRight(), rulerHeight - 1.0f));
        if (info.polymeter)
        {
            // The polymeter length, in the first free space: after its end, between the clip's length handle and
            // the end, or before the handle (over the bar numbers there); shorter if it doesn't fit
            juce::String text = "Polymeter: " + lengthLabel (info.playLength, meter);
            juce::StringArray texts;
            if (info.maxLength > 0.0 && info.maxLength < info.cycleLength)
                texts.add (text + " (max; cycle " + lengthLabel (info.cycleLength, meter) + ")");
            texts.add (text);
            const auto handle = info.frozen ? juce::Rectangle<float>() : lengthHandle();
            const float handleLeft = handle.isEmpty() ? x : juce::jmin (x, handle.getX());
            const float handleRight = handle.isEmpty() ? area.getX() : juce::jmin (x, handle.getRight());
            juce::Rectangle<float> box;
            for (const auto& candidate : texts)
            {
                const float width = (float) juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), candidate) + 4.0f;
                if (area.getRight() - x - 10.0f >= width)
                    box = { x + 6.0f, 1.0f, width, rulerHeight - 3.0f };
                else if (x - juce::jmax (area.getX(), handleRight) - 10.0f >= width)
                    box = { x - 6.0f - width, 1.0f, width, rulerHeight - 3.0f };
                else if (handleLeft - area.getX() - 10.0f >= width)
                    box = { handleLeft - 6.0f - width, 1.0f, width, rulerHeight - 3.0f };
                if (! box.isEmpty())
                {
                    text = candidate;
                    break;
                }
            }
            if (! box.isEmpty())
            {
                g.setColour (juce::Colour (0xff141414));
                g.fillRect (box.expanded (2.0f, 0.0f));
                g.setColour (ShepherdColours::dimText);
                g.drawText (text, box, juce::Justification::centred, false);
            }
        }
    }
    if (! info.frozen)
    {
        const auto handle = lengthHandle();
        g.setColour (drag == Drag::clipLength ? ShepherdColours::white : colour);
        g.fillRoundedRectangle (handle, 4.0f);
        g.setColour (ShepherdColours::black.withAlpha (0.6f));
        for (float dx : { -3.0f, 0.0f, 3.0f })
            g.drawVerticalLine ((int) (handle.getCentreX() + dx), handle.getY() + 4.0f, handle.getBottom() - 4.0f);
    }
}

float ClipEditor::PianoRoll::xForBeat (double beat) const
{
    const auto area = rollArea();
    return area.getX() + (float) ((beat - owner.viewStart) / owner.viewLength()) * area.getWidth();
}

double ClipEditor::PianoRoll::beatForX (float x) const
{
    const auto area = rollArea();
    return owner.viewStart + (double) ((x - area.getX()) / area.getWidth()) * owner.viewLength();
}

float ClipEditor::PianoRoll::yForNote (int note) const
{
    return notesHeight() - (float) (note - owner.lowestNote + 1) * rowHeight();
}

int ClipEditor::PianoRoll::noteForY (float y) const
{
    return owner.lowestNote + (int) std::floor ((notesHeight() - y) / rowHeight());
}

juce::Rectangle<float> ClipEditor::PianoRoll::noteBounds (const NoteEvent& note) const
{
    // Where it plays: quantized, if the clip is (as the clips of the grid)
    const bool quantized = owner.clipInfo().quantizationStep > 0.0 && note.renderedStart >= 0.0;
    const double start = quantized ? note.renderedStart : note.timestamp;
    if (owner.stepsMode())
    {
        // A step (with a gap)
        const float x1 = xForBeat (start), x2 = xForBeat (start + owner.stepSize());
        return juce::Rectangle<float> (x1, yForNote (note.midiNote), juce::jmax (4.0f, x2 - x1), rowHeight()).reduced (1.5f, 2.0f);
    }
    const float x1 = xForBeat (start), x2 = juce::jmax (x1 + 4.0f, xForBeat (start + note.duration));
    return { x1, yForNote (note.midiNote) + 1.0f, x2 - x1, rowHeight() - 2.0f };
}

juce::Rectangle<float> ClipEditor::PianoRoll::originalNoteBounds (const NoteEvent& note) const
{
    const float x1 = xForBeat (note.timestamp), x2 = juce::jmax (x1 + 4.0f, xForBeat (note.end()));
    return { x1, yForNote (note.midiNote) + 1.0f, x2 - x1, rowHeight() - 2.0f };
}

const NoteEvent* ClipEditor::PianoRoll::noteAt (juce::Point<float> position) const
{
    static thread_local std::vector<NoteEvent> notes;
    if (position.y < rulerHeight)
        return nullptr;
    notes = ClipInfo::getNoteEvents (owner.clipState());
    if (owner.stepsMode())
    {
        // Only the notes of the rows
        const int base = owner.stepBaseNote(), rows = owner.stepRows();
        notes.erase (std::remove_if (notes.begin(), notes.end(), [&] (const NoteEvent& n) { return n.midiNote < base || n.midiNote >= base + rows; }), notes.end());
    }
    // The selected note first, then the others (the last drawn is on top); polymeter: or one of its repeats
    auto contains = [&] (const NoteEvent& note) { return noteBounds (note).expanded (2.0f, 0.0f).contains (position); };
    for (const auto& note : notes)
        if (owner.isSelected (note.uuid) && contains (note))
            return &note;
    for (auto it = notes.rbegin(); it != notes.rend(); ++it)
        if (contains (*it))
            return &(*it);
    return nullptr;
}

juce::Rectangle<float> ClipEditor::PianoRoll::rowLengthHandle (int note) const
{
    // A small tab on the row's end line, in the row
    const float x = xForBeat (owner.rowLength (note));
    return { x - 5.0f, yForNote (note) + 2.0f, 10.0f, rowHeight() - 4.0f };
}

int ClipEditor::PianoRoll::rowLengthHandleAt (juce::Point<float> position) const
{
    if (! owner.stepsMode() || ! owner.polymeter() || position.x < rollArea().getX())
        return -1;
    const int note = noteForY (position.y);
    if (note < owner.stepBaseNote() || note >= owner.stepBaseNote() + owner.stepRows())
        return -1;
    return rowLengthHandle (note).expanded (3.0f, 0.0f).contains (position) ? note : -1;
}

double ClipEditor::PianoRoll::repeatLength (const NoteEvent& note) const
{
    const auto info = owner.clipInfo();
    if (! info.polymeter)
        return 0.0;
    const double rowEnd = owner.rowLength (note.midiNote);
    return rowEnd > 0.0 && rowEnd < info.playLength && note.timestamp < rowEnd ? rowEnd : 0.0;
}

//==============================================================================
// PianoRoll: expression of the notes and the automation lane

bool ClipEditor::PianoRoll::editsExpression() const
{
    return owner.mode == Mode::note && ! owner.stepsMode() && owner.selectedNotes.size() == 1 && owner.getNote (owner.selectedNote).has_value();
}

juce::Rectangle<float> ClipEditor::PianoRoll::expressionBand (const NoteEvent& note) const
{
    const auto bounds = noteBounds (note);
    const float height = rowHeight() * (float) expressionBandRows;
    return { bounds.getX(), yForNote (note.midiNote) - height, bounds.getWidth(), height };
}

juce::Point<float> ClipEditor::PianoRoll::expressionPosition (const NoteEvent& note, ClipExpression::Dimension dimension, const ClipExpression::Point& point) const
{
    const float x = xForBeat (note.timestamp + point.time);
    if (dimension == ClipExpression::glide)
        return { x, yForNote (note.midiNote) + rowHeight() * 0.5f - point.value * rowHeight() };
    const auto band = expressionBand (note).reduced (0.0f, handleRadius);
    return { x, band.getBottom() - point.value * band.getHeight() };
}

ClipExpression::Point ClipEditor::PianoRoll::expressionPointAt (const NoteEvent& note, juce::Point<float> position) const
{
    const auto dimension = owner.expressionDimension;
    const double time = juce::jlimit (0.0, juce::jmax (0.0, note.duration - 1.0e-3), beatForX (position.x) - note.timestamp);
    float value;
    if (dimension == ClipExpression::glide)
    {
        value = (yForNote (note.midiNote) + rowHeight() * 0.5f - position.y) / rowHeight();
        // Snap to whole semitones (the notes' rows) when close, unless the grid is off
        if (owner.snapStep() > 0.0 && std::abs (value - std::round (value)) < 0.2f)
            value = std::round (value);
    }
    else
    {
        const auto band = expressionBand (note).reduced (0.0f, handleRadius);
        value = (band.getBottom() - position.y) / band.getHeight();
    }
    return { std::round (time * 10000.0) / 10000.0, juce::jlimit (ClipExpression::minimum (dimension), ClipExpression::maximum (dimension), value) };
}

bool ClipEditor::PianoRoll::isInExpressionArea (const NoteEvent& note, juce::Point<float> position) const
{
    // Next to the note (not on it, which moves it): on the band above it, or, for glide, on its time span
    const auto bounds = noteBounds (note);
    if (bounds.expanded (2.0f, 0.0f).contains (position) || position.x < bounds.getX() || position.x > bounds.getRight())
        return false;
    if (owner.expressionDimension == ClipExpression::glide)
        return position.y < notesHeight();
    return expressionBand (note).contains (position);
}

template <typename PositionOf>
int ClipEditor::PianoRoll::handleAt (const ClipExpression::Curve& curve, juce::Point<float> position, PositionOf positionOf) const
{
    int found = -1;
    float best = handleRadius * 2.6f;  // Easy to touch
    for (int i = 0; i < (int) curve.size(); ++i)
    {
        const float distance = positionOf (curve[(size_t) i]).getDistanceFrom (position);
        if (distance < best)
        {
            best = distance;
            found = i;
        }
    }
    return found;
}

juce::Point<float> ClipEditor::PianoRoll::lanePosition (const juce::String& controller, const ClipExpression::Point& point) const
{
    const auto area = laneArea().reduced (0.0f, handleRadius + 4.0f).withTrimmedTop (6.0f);
    const float minimum = ClipExpression::controllerMinimum (controller);
    return { xForBeat (point.time), area.getBottom() - (point.value - minimum) / (1.0f - minimum) * area.getHeight() };
}

ClipExpression::Point ClipEditor::PianoRoll::lanePointAt (const juce::String& controller, juce::Point<float> position) const
{
    const auto area = laneArea().reduced (0.0f, handleRadius + 4.0f).withTrimmedTop (6.0f);
    const float minimum = ClipExpression::controllerMinimum (controller);
    float value = minimum + (area.getBottom() - position.y) / area.getHeight() * (1.0f - minimum);
    if (ClipExpression::controllerKind (controller) == ClipExpression::ControllerKind::pitchBend && std::abs (value) < 0.03f)
        value = 0.0f;  // Centre
    const double time = juce::jlimit (0.0, juce::jmax (0.0, owner.playLength() - 1.0e-3), beatForX (position.x));
    return { std::round (time * 10000.0) / 10000.0, juce::jlimit (minimum, 1.0f, value) };
}

juce::String ClipEditor::PianoRoll::valueText (float value) const
{
    if (drag == Drag::lanePoint)
    {
        if (const auto lane = owner.getShownLane())
        {
            const auto kind = ClipExpression::controllerKind (lane->controller);
            if (kind == ClipExpression::ControllerKind::pitchBend)
                return juce::String (ClipExpression::controllerMidiValue (kind, value) - 8192);
            return juce::String (ClipExpression::controllerMidiValue (kind, value));
        }
        return {};
    }
    if (owner.expressionDimension == ClipExpression::glide)
        return (value >= 0.0f ? "+" : "") + juce::String (value, 2) + " st";
    return juce::String (juce::roundToInt (value * 127.0f));
}

void ClipEditor::PianoRoll::movePoint (juce::Point<float> position)
{
    if (dragPoint < 0 || dragPoint >= (int) dragCurve.size())
        return;
    auto curve = dragCurve;
    ClipExpression::Point point;
    if (drag == Drag::lanePoint)
    {
        const auto lane = owner.getShownLane();
        if (! lane.has_value())
            return;
        point = lanePointAt (lane->controller, position);
    }
    else
    {
        const auto note = owner.getNote (owner.selectedNote);
        if (! note.has_value())
            return;
        point = expressionPointAt (*note, position);
    }
    // Between its neighbours
    const double previous = dragPoint > 0 ? curve[(size_t) dragPoint - 1].time + 1.0e-3 : 0.0;
    const double next = dragPoint + 1 < (int) curve.size() ? curve[(size_t) dragPoint + 1].time - 1.0e-3 : 1.0e9;
    point.time = juce::jlimit (previous, juce::jmax (previous, next), point.time);
    curve[(size_t) dragPoint] = point;
    dragText = valueText (point.value);
    dragTextPosition = position;
    if (drag == Drag::lanePoint)
    {
        if (const auto lane = owner.getShownLane())
            owner.setLanePoints (lane->uuid, curve);
    }
    else
    {
        owner.setNoteExpression (owner.selectedNote, owner.expressionDimension, curve);
    }
}

void ClipEditor::PianoRoll::drawExpression (juce::Graphics& g, const NoteEvent& note, bool selected) const
{
    const auto bounds = noteBounds (note);
    const auto trackColour = ShepherdColours::trackColour (owner.track);
    auto curvePath = [&] (const ClipExpression::Curve& curve, ClipExpression::Dimension dimension, auto positionOf)
    {
        juce::Path path;
        const double end = juce::jmax (0.0, note.duration);
        path.startNewSubPath (positionOf ({ 0.0, ClipExpression::valueAt (curve, 0.0, ClipExpression::neutral (dimension)) }));
        for (const auto& point : curve)
            if (point.time > 0.0 && point.time < end)
                path.lineTo (positionOf (point));
        path.lineTo (positionOf ({ end, ClipExpression::valueAt (curve, end, ClipExpression::neutral (dimension)) }));
        return path;
    };
    // Pressure and slide: lines inside the note
    for (auto dimension : { ClipExpression::pressure, ClipExpression::slide })
    {
        const auto curve = ClipExpression::parse (note.expression[(size_t) dimension]);
        if (curve.empty())
            continue;
        const auto inside = bounds.reduced (0.0f, 2.0f);
        g.setColour ((dimension == ClipExpression::pressure ? ShepherdColours::white : ShepherdColours::cyan).withAlpha (0.75f));
        g.strokePath (curvePath (curve, dimension, [&] (const ClipExpression::Point& p)
        {
            return juce::Point<float> (xForBeat (note.timestamp + p.time), inside.getBottom() - p.value * inside.getHeight());
        }), juce::PathStrokeType (1.2f));
    }
    // Glide: where the pitch goes
    const auto glide = ClipExpression::parse (note.expression[(size_t) ClipExpression::glide]);
    if (! glide.empty())
    {
        g.setColour (ShepherdColours::white.withAlpha (0.85f));
        g.strokePath (curvePath (glide, ClipExpression::glide, [&] (const ClipExpression::Point& p) { return expressionPosition (note, ClipExpression::glide, p); }),
                      juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    if (! selected || ! editsExpression())
        return;

    // The selected note: the curve being edited, with its handles
    const auto dimension = owner.expressionDimension;
    const auto curve = ClipExpression::parse (note.expression[(size_t) dimension]);
    if (dimension != ClipExpression::glide)
    {
        const auto band = expressionBand (note);
        g.setColour (juce::Colours::black.withAlpha (0.7f));
        g.fillRect (band);
        g.setColour (trackColour.withAlpha (0.5f));
        g.drawRect (band, 1.0f);
        g.setFont (juce::Font (juce::FontOptions (10.0f)));
        g.setColour (ShepherdColours::dimText);
        g.drawText (ClipExpression::name (dimension), band.reduced (3.0f, 1.0f), juce::Justification::topLeft);
    }
    else
    {
        // The note's centre line
        g.setColour (trackColour.withAlpha (0.4f));
        const float y = yForNote (note.midiNote) + rowHeight() * 0.5f;
        g.drawHorizontalLine ((int) y, bounds.getX(), bounds.getRight());
    }
    auto positionOf = [&] (const ClipExpression::Point& p) { return expressionPosition (note, dimension, p); };
    if (! curve.empty())
    {
        g.setColour (trackColour.brighter (0.4f));
        g.strokePath (curvePath (curve, dimension, positionOf), juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    for (const auto& point : curve)
    {
        const auto position = positionOf (point);
        g.setColour (ShepherdColours::white);
        g.fillEllipse (juce::Rectangle<float> (handleRadius * 2.0f, handleRadius * 2.0f).withCentre (position));
        g.setColour (ShepherdColours::black);
        g.drawEllipse (juce::Rectangle<float> (handleRadius * 2.0f, handleRadius * 2.0f).withCentre (position), 1.0f);
    }
}

void ClipEditor::PianoRoll::drawLane (juce::Graphics& g) const
{
    const auto lane = owner.getShownLane();
    if (! lane.has_value())
        return;
    const auto area = laneArea();
    const auto colour = ShepherdColours::trackColour (owner.track);
    g.setColour (juce::Colour (0xff161616));
    g.fillRect (area);
    g.setColour (juce::Colour (0xff202020));
    g.fillRect (juce::Rectangle<float> (0.0f, area.getY(), keyboardWidth() - 2.0f, area.getHeight()));
    g.setColour (ShepherdColours::grayDark);
    g.drawHorizontalLine ((int) area.getY(), 0.0f, area.getRight());
    g.setColour (ShepherdColours::dimText);
    g.setFont (juce::Font (juce::FontOptions (10.0f)));
    g.drawFittedText (ClipExpression::controllerName (lane->controller), juce::Rectangle<int> (2, (int) area.getY() + 4, (int) keyboardWidth() - 6, (int) area.getHeight() - 8),
                      juce::Justification::centred, 3);

    juce::Graphics::ScopedSaveState saved (g);
    g.reduceClipRegion (area.toNearestInt());
    // Beats
    for (double beat = std::ceil (owner.viewStart); beat < owner.viewStart + owner.viewLength(); beat += 1.0)
    {
        g.setColour (((int) beat) % owner.meter() == 0 ? juce::Colour (0xff3a3a3a) : juce::Colour (0xff262626));
        g.drawVerticalLine ((int) xForBeat (beat), area.getY(), area.getBottom());
    }
    // Pitch bend: the centre
    if (ClipExpression::controllerKind (lane->controller) == ClipExpression::ControllerKind::pitchBend)
    {
        g.setColour (juce::Colour (0xff333333));
        g.drawHorizontalLine ((int) lanePosition (lane->controller, { 0.0, 0.0f }).y, area.getX(), area.getRight());
    }
    const auto curve = ClipExpression::parse (lane->points);
    auto positionOf = [&] (const ClipExpression::Point& p) { return lanePosition (lane->controller, p); };
    if (! curve.empty())
    {
        const double end = owner.playLength();
        juce::Path path;
        path.startNewSubPath (positionOf ({ 0.0, ClipExpression::valueAt (curve, 0.0, 0.0f) }));
        for (const auto& point : curve)
            if (point.time > 0.0 && point.time < end)
                path.lineTo (positionOf (point));
        path.lineTo (positionOf ({ end, ClipExpression::valueAt (curve, end, 0.0f) }));
        juce::Path fill (path);
        fill.lineTo (xForBeat (end), area.getBottom());
        fill.lineTo (xForBeat (0.0), area.getBottom());
        fill.closeSubPath();
        g.setColour (colour.withAlpha (0.18f));
        g.fillPath (fill);
        g.setColour (colour);
        g.strokePath (path, juce::PathStrokeType (1.8f));
        for (const auto& point : curve)
        {
            const auto position = positionOf (point);
            g.setColour (ShepherdColours::white);
            g.fillEllipse (juce::Rectangle<float> (handleRadius * 2.0f, handleRadius * 2.0f).withCentre (position));
            g.setColour (ShepherdColours::black);
            g.drawEllipse (juce::Rectangle<float> (handleRadius * 2.0f, handleRadius * 2.0f).withCentre (position), 1.0f);
        }
    }
    else
    {
        g.setColour (ShepherdColours::dimText);
        g.drawText ("Tap to add points", area, juce::Justification::centred);
    }
    // After the end of the clip: shaded
    if (owner.playLength() < owner.viewStart + owner.viewLength())
    {
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (juce::jmax (area.getX(), xForBeat (owner.playLength())), area.getY(), area.getRight(), area.getBottom()));
    }
}

void ClipEditor::PianoRoll::paint (juce::Graphics& g)
{
    const auto clip = owner.clipState();
    const auto info = ClipInfo::fromState (clip);
    const auto colour = ShepherdColours::trackColour (owner.track);
    const auto area = rollArea();
    const int meter = owner.meter();
    g.setColour (ShepherdColours::black);
    g.fillRect (getLocalBounds());

    const bool steps = owner.stepsMode();
    const int stepsBase = owner.stepBaseNote(), stepsRows = owner.stepRows();
    if (steps)
    {
        // Step sequencer: the rows (their names on the left), every other beat lighter
        for (int note = juce::jmax (stepsBase, owner.lowestNote); note < owner.lowestNote + numVisibleRows() && note < stepsBase + stepsRows; ++note)
        {
            const float y = yForNote (note);
            const auto row = juce::Rectangle<float> (area.getX(), y, area.getWidth(), rowHeight());
            g.setColour ((note - stepsBase) % 2 == 0 ? juce::Colour (0xff1c1c1c) : juce::Colour (0xff181818));
            g.fillRect (row);
            const double viewEnd = owner.viewStart + owner.viewLength();
            for (double beat = std::floor (owner.viewStart); beat < viewEnd; beat += 1.0)
                if (((int) beat) % 2 == 1)
                {
                    g.setColour (juce::Colours::white.withAlpha (0.025f));
                    g.fillRect (juce::Rectangle<float>::leftTopRightBottom (juce::jmax (area.getX(), xForBeat (beat)), y, juce::jmin (area.getRight(), xForBeat (beat + 1.0)), y + rowHeight()));
                }
            g.setColour (juce::Colour (0xff262626));
            g.drawHorizontalLine ((int) (y + rowHeight()) - 1, area.getX(), area.getRight());
            if (info.polymeter)
            {
                // Polymeter: past the row's length, its repeats (darker; the handle at its end is drawn over the notes)
                const double rowEnd = owner.rowLength (note), shownEnd = owner.shownLength();
                if (rowEnd < juce::jmin (shownEnd, viewEnd))
                {
                    const float x = juce::jmax (area.getX(), xForBeat (rowEnd));
                    g.setColour (juce::Colours::black.withAlpha (0.3f));
                    g.fillRect (juce::Rectangle<float>::leftTopRightBottom (x, y, juce::jmin (area.getRight(), xForBeat (shownEnd)), y + rowHeight() - 1.0f));
                }
            }
            auto label = juce::Rectangle<float> (2.0f, y + 1.0f, keyboardWidth() - 6.0f, rowHeight() - 2.0f);
            g.setColour (juce::Colour (0xff2a2a2a));
            g.fillRoundedRectangle (label, 3.0f);
            g.setColour (ShepherdColours::white);
            g.setFont (juce::Font (juce::FontOptions (juce::jlimit (10.0f, 13.0f, rowHeight() * 0.55f), juce::Font::bold)));
            g.drawText (owner.rowName (note), label.reduced (5.0f, 0.0f), juce::Justification::centredLeft, true);
        }
    }
    // Rows (black keys darker) and the keyboard
    for (int note = juce::jmax (0, owner.lowestNote); ! steps && note < owner.lowestNote + numVisibleRows() && note < 128; ++note)
    {
        const float y = yForNote (note);
        g.setColour (isBlackKey (note) ? juce::Colour (0xff141414) : juce::Colour (0xff1e1e1e));
        g.fillRect (area.getX(), y, area.getWidth(), rowHeight());
        g.setColour (isBlackKey (note) ? juce::Colour (0xff202020) : juce::Colour (0xffd8d8d8));
        g.fillRect (0.0f, y, keyboardWidth() - 2.0f, rowHeight() - 1.0f);
        if (note % 12 == 0)
        {
            g.setColour (ShepherdColours::black);
            g.setFont (juce::Font (juce::FontOptions (11.0f)));
            g.drawText (noteName (note), juce::Rectangle<float> (2.0f, y, keyboardWidth() - 6.0f, rowHeight()), juce::Justification::centredRight);
            g.setColour (juce::Colour (0xff2c2c2c));
            g.drawHorizontalLine ((int) (y + rowHeight()) - 1, area.getX(), area.getRight());
        }
    }

    // Beat grid: grid steps, beats and bars
    const double viewEnd = owner.viewStart + owner.viewLength();
    const double gridStep = owner.snapStep() > 0.0 ? owner.snapStep() : 0.25;
    if (area.getWidth() / (float) (owner.viewLength() / gridStep) > 6.0f)
    {
        g.setColour (juce::Colour (0xff262626));
        for (double beat = std::ceil (owner.viewStart / gridStep) * gridStep; beat < viewEnd; beat += gridStep)
            g.drawVerticalLine ((int) xForBeat (beat), area.getY(), area.getBottom());
    }
    for (double beat = std::ceil (owner.viewStart); beat < viewEnd; beat += 1.0)
    {
        const bool bar = ((int) beat) % meter == 0;
        g.setColour (bar ? juce::Colour (0xff5a5a5a) : juce::Colour (0xff363636));
        g.drawVerticalLine ((int) xForBeat (beat), area.getY(), area.getBottom());
    }

    // After the end of the clip: shaded. Polymeter: after its polymeter length (greyed out, it can't be changed
    // there), and the clip's length (the length of the rows without their own, with the handle) a line
    if (owner.shownLength() < viewEnd)
    {
        const float x = juce::jmax (area.getX(), xForBeat (owner.shownLength()));
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (x, area.getY(), area.getRight(), area.getBottom()));
        g.setColour (info.polymeter ? ShepherdColours::dimText : colour);
        g.drawVerticalLine ((int) x, area.getY(), area.getBottom());
    }
    if (info.polymeter && info.length < viewEnd && info.length > owner.viewStart && std::abs (info.length - owner.shownLength()) > 1.0e-6)
    {
        g.setColour (colour.withAlpha (0.6f));
        g.drawVerticalLine ((int) xForBeat (info.length), area.getY(), area.getBottom());
    }

    // Notes (velocity: opacity; chance below 100%: outlined)
    {
        juce::Graphics::ScopedSaveState saved (g);
        g.reduceClipRegion (area.toNearestInt());
        const auto notes = ClipInfo::getNoteEvents (clip);
        if (info.quantizationStep > 0.0)
        {
            // Quantized: where the notes were (before quantization), faint, behind them
            for (const auto& note : notes)
            {
                const auto original = originalNoteBounds (note);
                if (std::abs (original.getX() - noteBounds (note).getX()) < 1.0f)
                    continue;
                g.setColour (colour.withAlpha (0.18f));
                g.fillRoundedRectangle (original, 3.0f);
                g.setColour (colour.withAlpha (0.35f));
                g.drawRoundedRectangle (original.reduced (0.5f), 3.0f, 1.0f);
            }
        }
        for (const auto& note : notes)
        {
            if (steps && (note.midiNote < stepsBase || note.midiNote >= stepsBase + stepsRows))
                continue;
            const auto bounds = noteBounds (note);
            const bool selected = owner.isSelected (note.uuid);
            const double rowEnd = info.polymeter ? owner.rowLength (note.midiNote) : info.length;
            const bool outside = note.timestamp >= rowEnd;  // Not played (polymeter: past its row's length)
            auto noteColour = outside ? ShepherdColours::grayDark : colour;
            noteColour = noteColour.withAlpha (0.45f + 0.55f * note.velocity);
            if (owner.showEffectNotes)
                noteColour = noteColour.withMultipliedAlpha (0.5f);
            g.setColour (note.chance < 1.0f ? noteColour.withMultipliedAlpha (0.5f) : noteColour);
            g.fillRoundedRectangle (bounds, 3.0f);
            if (note.chance < 1.0f)
            {
                g.setColour (noteColour);
                g.drawRoundedRectangle (bounds.reduced (0.5f), 3.0f, 1.5f);
            }
            if (selected)
            {
                g.setColour (ShepherdColours::white);
                g.drawRoundedRectangle (bounds.expanded (1.0f), 3.0f, 2.0f);
                // Handles to change the start and the end (the step sequencer's notes are a step long)
                if (! steps)
                {
                    g.fillRect (bounds.withWidth (3.0f).reduced (0.0f, 3.0f));
                    g.fillRect (bounds.withLeft (bounds.getRight() - 3.0f).reduced (0.0f, 3.0f));
                }
            }
            drawExpression (g, note, false);
        }
        // What the track played (after its MIDI effects), outlined over the notes, fading out
        if (owner.showEffectNotes)
        {
            const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
            const double playhead = info.length > 0.0 ? std::fmod (info.playhead, info.length) : 0.0;
            for (const auto& note : owner.effectNotes)
            {
                if (steps && (note.note < stepsBase || note.note >= stepsBase + stepsRows))
                    continue;
                // Playing: up to the playhead (or the clip's end, if it went round)
                const double end = note.length >= 0.0 ? note.start + note.length : (playhead >= note.start ? playhead : info.length);
                const float fade = note.length >= 0.0 ? (float) juce::jlimit (0.0, 1.0, 1.0 - (now - note.time) / effectNotesSeconds) : 1.0f;
                const auto bounds = juce::Rectangle<float>::leftTopRightBottom (xForBeat (note.start), yForNote (note.note) + 1.0f,
                                                                                juce::jmax (xForBeat (note.start) + 3.0f, xForBeat (end) - 1.0f),
                                                                                yForNote (note.note) + rowHeight() - 1.0f);
                g.setColour (ShepherdColours::white.withAlpha (fade * (0.1f + 0.15f * note.velocity)));
                g.fillRoundedRectangle (bounds, 3.0f);
                g.setColour (ShepherdColours::white.withAlpha (fade * (0.45f + 0.45f * note.velocity)));
                g.drawRoundedRectangle (bounds.reduced (0.5f), 3.0f, 1.2f);
            }
        }
        // The expression of the selected note, on top
        if (const auto note = owner.getNote (owner.selectedNote); note.has_value() && owner.selectedNotes.size() == 1)
            drawExpression (g, *note, true);
    }

    // Polymeter: the handles at the end of the rows, to drag their lengths (dimmer on rows with the clip's length)
    if (steps && info.polymeter)
    {
        juce::Graphics::ScopedSaveState saved (g);
        g.reduceClipRegion (area.toNearestInt());
        for (int note = juce::jmax (stepsBase, owner.lowestNote); note < owner.lowestNote + numVisibleRows() && note < stepsBase + stepsRows; ++note)
        {
            const double rowEnd = owner.rowLength (note);
            if (rowEnd <= owner.viewStart || rowEnd > viewEnd)
                continue;
            const bool own = Polymeter::rowSteps (clip, note) > 0;
            const bool dragging = drag == Drag::rowLength && dragRow == note;
            const auto handle = rowLengthHandle (note);
            g.setColour (dragging ? ShepherdColours::white : own ? colour : colour.withAlpha (0.45f));
            g.fillRoundedRectangle (handle, 3.0f);
            g.setColour (ShepherdColours::black.withAlpha (0.6f));
            for (float dx : { -1.5f, 1.5f })
                g.drawVerticalLine ((int) (handle.getCentreX() + dx), handle.getY() + 3.0f, handle.getBottom() - 3.0f);
        }
    }

    drawLane (g);

    // Playhead. Polymeter (step sequencer): one per row, at the clip's position in the row's length
    if (info.playing && info.polymeter && steps && info.playLength > 0.0)
    {
        g.setColour (ShepherdColours::white);
        for (int note = juce::jmax (stepsBase, owner.lowestNote); note < owner.lowestNote + numVisibleRows() && note < stepsBase + stepsRows; ++note)
        {
            const double rowEnd = owner.rowLength (note);
            const float x = xForBeat (rowEnd > 0.0 ? std::fmod (info.playhead, rowEnd) : info.playhead);
            if (x >= area.getX() && x <= area.getRight())
                g.fillRect (x - 1.0f, yForNote (note), 2.0f, rowHeight());
        }
    }
    else if (info.playing && info.playLength > 0.0)
    {
        const float x = xForBeat (info.playhead);
        if (x >= area.getX() && x <= area.getRight())
        {
            g.setColour (ShepherdColours::white);
            g.fillRect (x - 1.0f, area.getY(), 2.0f, (float) getHeight());
        }
    }

    // Frozen: its tempo then, and how much faster or slower it plays now
    if (info.frozen)
    {
        auto text = juce::String ("Frozen");
        if (info.frozenBpm > 0.0)
            text << " at " << juce::String (info.frozenBpm * 1.0, 1) << " BPM";
        if (const auto ratio = ClipInfo::ratioLabel (info.frozenTempoRatio (owner.clipState())); ratio.isNotEmpty())
            text << ", stretched to " << ratio;
        text << ": unfreeze to edit";
        g.setFont (juce::Font (juce::FontOptions (12.0f, juce::Font::bold)));
        const auto box = juce::Rectangle<float> ((float) juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), text) + 16.0f, 20.0f)
                             .withPosition (area.getX() + 8.0f, area.getY() + rulerHeight + 8.0f);
        g.setColour (juce::Colours::black.withAlpha (0.7f));
        g.fillRoundedRectangle (box, 4.0f);
        g.setColour (ShepherdColours::frozen);
        g.drawText (text, box, juce::Justification::centred);
    }

    // Shift + drag: the rectangle that selects the notes
    if (drag == Drag::select && ! selectionRect.isEmpty())
    {
        g.setColour (ShepherdColours::white.withAlpha (0.08f));
        g.fillRect (selectionRect);
        g.setColour (ShepherdColours::white.withAlpha (0.6f));
        g.drawRect (selectionRect, 1.0f);
    }

    drawRuler (g, info, colour);

    // The value of the point being moved
    if ((drag == Drag::expressionPoint || drag == Drag::lanePoint || drag == Drag::clipLength || drag == Drag::rowLength) && dragged && dragText.isNotEmpty())
    {
        g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
        const auto box = juce::Rectangle<float> (70.0f, 20.0f).withCentre (dragTextPosition.translated (0.0f, -28.0f)).constrainedWithin (getLocalBounds().toFloat());
        g.setColour (juce::Colours::black.withAlpha (0.8f));
        g.fillRoundedRectangle (box, 4.0f);
        g.setColour (ShepherdColours::white);
        g.drawText (dragText, box, juce::Justification::centred);
    }

    // With a Push 2: the area its pads show (8 notes by 8 grid steps)
    if (owner.pushConnected)
    {
        const float x1 = xForBeat (owner.padsBeatOffset), x2 = xForBeat (owner.padsBeatOffset + 8.0 * owner.padStep());
        const float y1 = yForNote (owner.padsLowestNote + 7), y2 = yForNote (owner.padsLowestNote - 1);
        const auto area = juce::Rectangle<float>::leftTopRightBottom (juce::jmax (x1, rollArea().getX()), y1, x2, y2);
        g.setColour (ShepherdColours::white.withAlpha (0.06f));
        g.fillRect (area);
        g.setColour (ShepherdColours::white.withAlpha (0.5f));
        const float dashes[] = { 4.0f, 3.0f };
        for (const auto& line : { juce::Line<float> (area.getTopLeft(), area.getTopRight()), juce::Line<float> (area.getTopRight(), area.getBottomRight()),
                                  juce::Line<float> (area.getBottomRight(), area.getBottomLeft()), juce::Line<float> (area.getBottomLeft(), area.getTopLeft()) })
            g.drawDashedLine (line, dashes, 2, 1.0f);
    }
}

void ClipEditor::PianoRoll::mouseDown (const juce::MouseEvent& e)
{
    dragged = false;
    if (e.getNumberOfClicks() == 1)
        lastAddedNote.clear();
    dragViewStart = owner.viewStart;
    dragLowestNote = owner.lowestNote;
    drag = Drag::scroll;
    addOnTap = Add::none;
    dragPoint = -1;
    dragText.clear();
    rowPress = 0;
    if (e.position.y < rulerHeight)
    {
        // The ruler: the clip's length handle, else it moves the view
        if (! owner.isFrozen() && lengthHandle().expanded (6.0f, 4.0f).contains (e.position))
        {
            drag = Drag::clipLength;
            lengthDragWasFit = owner.viewScale <= 0.0;
            owner.viewScale = owner.viewLength();  // The view stays while dragging
            repaint();
        }
        return;
    }
    if (e.position.x < keyboardWidth())
    {
        // The step sequencer: a long press (or right click) on a row's name, its menu
        const int note = noteForY (e.position.y);
        if (owner.stepsMode() && note >= owner.stepBaseNote() && note < owner.stepBaseNote() + owner.stepRows())
        {
            const auto screenPosition = localPointToGlobal (e.position).roundToInt();
            if (e.mods.isPopupMenu())
            {
                drag = Drag::none;
                owner.showStepRowsMenu (note, screenPosition);
                return;
            }
            static int pressCount = 0;
            const int press = rowPress = ++pressCount;
            juce::Timer::callAfterDelay ((int) (LedButton::longPressSeconds * 1000.0),
                                         [safe = juce::Component::SafePointer<PianoRoll> (this), press, note, screenPosition]
            {
                if (safe != nullptr && safe->rowPress == press && ! safe->dragged)
                {
                    safe->rowPress = 0;
                    safe->drag = Drag::none;
                    safe->owner.showStepRowsMenu (note, screenPosition);
                }
            });
        }
        return;
    }
    // A right click in the notes: Play from here
    if (e.mods.isPopupMenu())
    {
        drag = Drag::none;
        owner.showPlayFromMenu (beatForX (e.position.x), localPointToGlobal (e.position).roundToInt(), noteForY (e.position.y));
        return;
    }
    // A frozen clip: the view moves, and a long press shows Play from here (its notes can't be changed)
    const bool frozen = owner.isFrozen();
    // Polymeter: the handle at the end of a row
    if (const int row = frozen ? -1 : rowLengthHandleAt (e.position); row >= 0)
    {
        drag = Drag::rowLength;
        dragRow = row;
        owner.viewScale = owner.viewLength();  // The view stays while dragging
        repaint();
        return;
    }
    // The automation lane: move a point, or add one with a tap
    if (const auto lane = owner.getShownLane(); ! frozen && lane.has_value() && laneArea().contains (e.position))
    {
        dragCurve = ClipExpression::parse (lane->points);
        dragPoint = handleAt (dragCurve, e.position, [&] (const ClipExpression::Point& p) { return lanePosition (lane->controller, p); });
        if (dragPoint >= 0)
            drag = Drag::lanePoint;
        else
            addOnTap = Add::lanePoint;
        return;
    }
    // The expression of the selected note: move a point, or add one with a tap next to the note
    if (! frozen && editsExpression())
    {
        const auto note = owner.getNote (owner.selectedNote);
        dragCurve = ClipExpression::parse (note->expression[(size_t) owner.expressionDimension]);
        dragPoint = handleAt (dragCurve, e.position, [&] (const ClipExpression::Point& p) { return expressionPosition (*note, owner.expressionDimension, p); });
        if (dragPoint >= 0)
        {
            drag = Drag::expressionPoint;
            return;
        }
        if (isInExpressionArea (*note, e.position))
        {
            addOnTap = Add::expressionPoint;
            return;
        }
    }
    selectionBeforePress = owner.selectedNotes;
    juce::String pressedNote;
    if (const auto* note = frozen ? nullptr : noteAt (e.position))
    {
        // Cmd or Shift + click: the note is added to the selection, or taken out of it
        if (e.mods.isCommandDown() || e.mods.isShiftDown())
        {
            drag = Drag::none;
            owner.toggleSelected (note->uuid);
            return;
        }
        dragNote = *note;
        pressedNote = note->uuid;
        tappedSelectedNote = owner.isSelected (note->uuid) ? note->uuid : juce::String();
        const auto bounds = noteBounds (*note);
        const float edge = juce::jmin (edgeWidth, bounds.getWidth() / 3.0f);
        drag = owner.stepsMode() ? Drag::move
             : e.position.x >= bounds.getRight() - edge ? Drag::resizeEnd
             : e.position.x <= bounds.getX() + edge ? Drag::resizeStart : Drag::move;
        // A note of the selection: the selection stays (and moves with it); another note: only it
        if (owner.isSelected (note->uuid))
            owner.setSelection (owner.selectedNotes, note->uuid);
        else
            owner.selectNote (note->uuid);
        dragNotes = owner.getSelectedNotes();
    }
    else if (! frozen && (e.mods.isShiftDown() || e.mods.isCommandDown()))
    {
        // Shift + drag on the empty area: a rectangle selects the notes (Cmd: added to the selection)
        drag = Drag::select;
        selectionStart = e.position;
        selectionRect = {};
        selectionBeforeRect = e.mods.isCommandDown() ? owner.selectedNotes : juce::StringArray();
        return;
    }
    // A long press on a note: the note is added to the selection (or taken out of it). Elsewhere: Play from here
    static int pressCount = 0;
    const int press = rollPress = ++pressCount;
    const auto position = e.position;
    juce::Timer::callAfterDelay ((int) (LedButton::longPressSeconds * 1000.0), [safe = juce::Component::SafePointer<PianoRoll> (this), press, position, pressedNote]
    {
        if (safe != nullptr && safe->rollPress == press && ! safe->dragged)
        {
            safe->rollPress = 0;
            safe->drag = Drag::none;
            if (pressedNote.isNotEmpty())
            {
                auto uuids = safe->selectionBeforePress;
                if (uuids.contains (pressedNote))
                    uuids.removeString (pressedNote);
                else
                    uuids.add (pressedNote);
                safe->owner.setSelection (uuids, pressedNote);
                return;
            }
            safe->owner.showPlayFromMenu (safe->beatForX (position.x), safe->localPointToGlobal (position).roundToInt(), safe->noteForY (position.y));
        }
    });
}

void ClipEditor::PianoRoll::mouseDrag (const juce::MouseEvent& e)
{
    if (e.getDistanceFromDragStart() > 3)
        dragged = true;
    if (! dragged)
        return;
    const double beatsPerPixel = owner.viewLength() / (double) rollArea().getWidth();
    const double deltaBeats = (double) e.getOffsetFromDragStart().x * beatsPerPixel;
    const int deltaRows = (int) std::round ((float) -e.getOffsetFromDragStart().y / rowHeight());
    const double minDuration = owner.snapStep() > 0.0 ? owner.snapStep() : 0.05;
    juce::DynamicObject::Ptr properties = new juce::DynamicObject();
    const auto current = owner.getNote (dragNote.uuid);
    switch (drag)
    {
        case Drag::expressionPoint:
        case Drag::lanePoint:
            movePoint (e.position);
            repaint();
            return;
        case Drag::select:
        {
            selectionRect = juce::Rectangle<float> (selectionStart, e.position).getIntersection (rollArea());
            auto uuids = selectionBeforeRect;
            for (const auto& note : ClipInfo::getNoteEvents (owner.clipState()))
                if (noteBounds (note).intersects (selectionRect)
                    && (! owner.stepsMode() || (note.midiNote >= owner.stepBaseNote() && note.midiNote < owner.stepBaseNote() + owner.stepRows())))
                    uuids.addIfNotAlreadyThere (note.uuid);
            if (uuids != owner.selectedNotes)
                owner.setSelection (uuids, owner.selectedNote);
            repaint();
            return;
        }
        case Drag::scroll:
            // The content follows the finger
            owner.viewStart = juce::jmax (0.0, dragViewStart - deltaBeats);
            owner.lowestNote = dragLowestNote - deltaRows;
            owner.clampLowestNote();
            owner.updateTimeScrollBar();
            repaint();
            return;
        case Drag::rowLength:
        {
            // Whole steps, at least 1 (applied while dragging: the notes past it stop playing)
            const double step = owner.stepSize();
            const int steps = juce::jlimit (1, 1024, (int) std::round (beatForX (e.position.x) / step));
            if (steps != Polymeter::rowSteps (owner.clipState(), dragRow))
                owner.clipAction (ACTION_ADDRESS_CLIP_SET_STEP_ROW_LENGTH, { juce::String (dragRow), juce::String (steps) });
            dragText = juce::String (steps) + " steps";
            dragTextPosition = { xForBeat (steps * step), yForNote (dragRow) };
            repaint();
            return;
        }
        case Drag::clipLength:
        {
            // Whole beats, at least 1
            const double newLength = juce::jmax (1.0, std::round (beatForX (e.position.x)));
            if (newLength != owner.length())
                owner.setLength (newLength);
            dragText = lengthLabel (newLength, owner.meter());
            dragTextPosition = { xForBeat (newLength), rollArea().getY() + 60.0f };
            repaint();
            return;
        }
        case Drag::move:
        {
            if (dragNotes.size() > 1)
            {
                moveNotes (deltaBeats, deltaRows);
                return;
            }
            const double start = juce::jmax (0.0, owner.snap (dragNote.timestamp + deltaBeats));
            int note = juce::jlimit (0, 127, dragNote.midiNote + deltaRows);
            if (owner.stepsMode())
                note = juce::jlimit (owner.stepBaseNote(), owner.stepBaseNote() + owner.stepRows() - 1, note);
            if (current.has_value() && (current->timestamp != start || current->midiNote != note))
            {
                properties->setProperty ("timestamp", start);
                properties->setProperty ("midiNote", note);
                if (owner.stepsMode())
                    properties->setProperty ("duration", owner.stepSize());  // A step long
                if (current->midiNote != note)
                    owner.previewNote (note, owner.stepsMode() ? owner.stepSize() : current->duration, current->velocity);
            }
            break;
        }
        case Drag::resizeEnd:
        {
            const double end = owner.snap (dragNote.end() + deltaBeats);
            const double duration = juce::jmax (minDuration, end - dragNote.timestamp);
            if (current.has_value() && current->duration != duration)
                properties->setProperty ("duration", duration);
            break;
        }
        case Drag::resizeStart:
        {
            const double start = juce::jlimit (0.0, dragNote.end() - minDuration, owner.snap (dragNote.timestamp + deltaBeats));
            if (current.has_value() && current->timestamp != start)
            {
                properties->setProperty ("timestamp", start);
                properties->setProperty ("duration", dragNote.end() - start);
            }
            break;
        }
        case Drag::none:
            return;
    }
    if (! properties->getProperties().isEmpty())
    {
        owner.editNote (dragNote.uuid, properties);
        repaint();
    }
}

void ClipEditor::PianoRoll::mouseUp (const juce::MouseEvent& e)
{
    rowPress = 0;
    rollPress = 0;
    const auto finishedDrag = drag;
    drag = Drag::none;
    if (finishedDrag == Drag::scroll && e.mouseDownPosition.y < rulerHeight)
        return;  // The view moved (a tap in the ruler adds nothing)
    if (finishedDrag == Drag::select)
    {
        selectionRect = {};
        repaint();
        return;
    }
    if (finishedDrag == Drag::rowLength)
    {
        dragText.clear();  // The view stays as it was while dragging (the scroll bar shows the rest of a longer clip)
        if (dragged && owner.notify)
            owner.notify ("Row " + owner.rowName (dragRow) + ": " + juce::String (Polymeter::rowSteps (owner.clipState(), dragRow))
                          + " steps. The clip loops every " + lengthLabel (owner.playLength(), owner.meter()));
        dragRow = -1;
        owner.update();
        return;
    }
    if (finishedDrag == Drag::clipLength)
    {
        if (lengthDragWasFit)
            owner.viewScale = 0.0;  // Fit the clip again (with its new length)
        dragText.clear();
        owner.update();
        return;
    }
    if (finishedDrag == Drag::expressionPoint || finishedDrag == Drag::lanePoint)
    {
        repaint();  // Without the value
        return;
    }
    if (! dragged && addOnTap != Add::none)
    {
        // Tap: a new point
        if (addOnTap == Add::lanePoint)
        {
            if (const auto lane = owner.getShownLane())
            {
                auto curve = ClipExpression::parse (lane->points);
                curve.push_back (lanePointAt (lane->controller, e.position));
                std::stable_sort (curve.begin(), curve.end(), [] (const ClipExpression::Point& a, const ClipExpression::Point& b) { return a.time < b.time; });
                owner.setLanePoints (lane->uuid, curve);
            }
        }
        else if (const auto note = owner.getNote (owner.selectedNote))
        {
            auto curve = ClipExpression::parse (note->expression[(size_t) owner.expressionDimension]);
            curve.push_back (expressionPointAt (*note, e.position));
            std::stable_sort (curve.begin(), curve.end(), [] (const ClipExpression::Point& a, const ClipExpression::Point& b) { return a.time < b.time; });
            owner.setNoteExpression (owner.selectedNote, owner.expressionDimension, curve);
        }
        addOnTap = Add::none;
        repaint();
        return;
    }
    addOnTap = Add::none;
    if (dragged)
    {
        // Moving notes beyond the end of the clip makes the clip longer
        if (finishedDrag != Drag::scroll)
        {
            double end = 0.0;
            auto usesClipLength = [this] (int note) { return ! owner.polymeter() || ! Polymeter::isRow (owner.clipState(), note) || Polymeter::rowSteps (owner.clipState(), note) == 0; };
            for (const auto& note : finishedDrag == Drag::move ? owner.getSelectedNotes() : std::vector<NoteEvent>())
                if (note.timestamp < owner.viewStart + owner.viewLength() && usesClipLength (note.midiNote))
                    end = juce::jmax (end, note.end());
            if (const auto note = owner.getNote (dragNote.uuid))
                if (note->timestamp < owner.viewStart + owner.viewLength() && usesClipLength (note->midiNote))
                    end = juce::jmax (end, note->end());
            if (end > owner.length())
                owner.setLength (std::ceil (end / owner.meter()) * owner.meter());
        }
        return;
    }
    if (owner.isFrozen())
        return;  // No notes added
    if (owner.stepsMode())
    {
        // As the piano roll: a tap on a note selects it (on the selected one: unselects it), a double tap removes it
        if (finishedDrag == Drag::move)
        {
            if (e.getNumberOfClicks() == 1 && dragNote.uuid == tappedSelectedNote)
                owner.selectNote (owner.selectedNotes.size() > 1 ? dragNote.uuid : juce::String());
            repaint();
            return;
        }
        if (finishedDrag == Drag::scroll && e.position.x >= keyboardWidth())
        {
            // An empty step of a row: a note of a step
            const int note = noteForY (e.position.y);
            if (note < owner.stepBaseNote() || note >= owner.stepBaseNote() + owner.stepRows())
                return;
            const double step = owner.stepSize();
            const double tapped = juce::jmax (0.0, std::floor (beatForX (e.position.x) / step) * step);
            double start = tapped;
            const double rowEnd = owner.rowLength (note);
            if (owner.polymeter() && rowEnd > 0.0 && start >= rowEnd - 1.0e-9)
                return;  // Polymeter: past the row's length
            lastAddedNote = owner.addNote (note, start, step, owner.lastVelocity);
            owner.previewNote (note, step, owner.lastVelocity);
            owner.selectNote (lastAddedNote);
            repaint();
        }
        return;
    }
    if (finishedDrag != Drag::scroll && finishedDrag != Drag::none && e.getNumberOfClicks() == 1 && dragNote.uuid == tappedSelectedNote)
    {
        // Tap on the selected note: unselect it (one of several selected: only it stays selected)
        owner.selectNote (owner.selectedNotes.size() > 1 ? dragNote.uuid : juce::String());
        return;
    }
    if (finishedDrag == Drag::scroll && e.position.x >= keyboardWidth())
    {
        // Tap on an empty cell: a new note of the grid's length
        const double step = owner.snapStep() > 0.0 ? owner.snapStep() : 0.25;
        const double start = juce::jmax (0.0, owner.snapStep() > 0.0 ? std::floor (beatForX (e.position.x) / step) * step : beatForX (e.position.x));
        const int note = noteForY (e.position.y);
        if (! juce::isPositiveAndBelow (note, 128))
            return;
        lastAddedNote = owner.addNote (note, start, step, owner.lastVelocity);
        owner.previewNote (note, step, owner.lastVelocity);
        owner.selectNote (lastAddedNote);
    }
}

void ClipEditor::PianoRoll::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (owner.isFrozen())
        return;
    // Double tap on a point of the lane or of the selected note's expression: delete it
    if (const auto lane = owner.getShownLane(); lane.has_value() && laneArea().contains (e.position))
    {
        auto curve = ClipExpression::parse (lane->points);
        const int index = handleAt (curve, e.position, [&] (const ClipExpression::Point& p) { return lanePosition (lane->controller, p); });
        if (index >= 0)
        {
            curve.erase (curve.begin() + index);
            owner.setLanePoints (lane->uuid, curve);
        }
        return;
    }
    if (editsExpression())
    {
        const auto note = owner.getNote (owner.selectedNote);
        auto curve = ClipExpression::parse (note->expression[(size_t) owner.expressionDimension]);
        const int index = handleAt (curve, e.position, [&] (const ClipExpression::Point& p) { return expressionPosition (*note, owner.expressionDimension, p); });
        if (index >= 0)
        {
            curve.erase (curve.begin() + index);
            owner.setNoteExpression (owner.selectedNote, owner.expressionDimension, curve);
            return;
        }
        if (isInExpressionArea (*note, e.position))
            return;
    }
    // Double tap on a note: delete it
    if (const auto* note = noteAt (e.position))
        if (note->uuid != lastAddedNote)
            owner.removeNote (note->uuid);
}

void ClipEditor::PianoRoll::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    // As a Viewport (the deltas already follow the system's scrolling direction): the content moves wheelPixels per
    // unit of delta; the rows by whole rows, with what is left for the next event (small trackpad deltas add up)
    const auto delta = wheelDeltas.next (wheel);
    const double beatsPerPixel = owner.viewLength() / (double) juce::jmax (1.0f, rollArea().getWidth());
    owner.viewStart = juce::jmax (0.0, owner.viewStart - (double) delta.x * wheelPixels * beatsPerPixel);
    wheelRows += delta.y * wheelPixels / rowHeight();
    const int rows = (int) wheelRows;  // Towards zero
    wheelRows -= (float) rows;
    owner.lowestNote += rows;
    owner.clampLowestNote();
    owner.updateTimeScrollBar();
    repaint();
}

void ClipEditor::PianoRoll::moveNotes (double deltaBeats, int deltaRows)
{
    // The selected notes, from where they were when the drag started (the note dragged snaps to the grid), as far as
    // they can go: none before the clip's start, none out of the notes (or the step sequencer's rows)
    double shift = owner.snap (dragNote.timestamp + deltaBeats) - dragNote.timestamp;
    double earliest = dragNotes.front().timestamp;
    int lowest = dragNotes.front().midiNote, highest = lowest;
    for (const auto& note : dragNotes)
    {
        earliest = juce::jmin (earliest, note.timestamp);
        lowest = juce::jmin (lowest, note.midiNote);
        highest = juce::jmax (highest, note.midiNote);
    }
    const bool steps = owner.stepsMode();
    const int bottom = steps ? owner.stepBaseNote() : 0, top = steps ? owner.stepBaseNote() + owner.stepRows() - 1 : 127;
    // Polymeter: the notes that repeat (their row is shorter than the clip) go round their row's length; the others
    // can't go before the clip's start
    earliest = -1.0;
    for (const auto& note : dragNotes)
        if (repeatLength (note) <= 0.0)
            earliest = earliest < 0.0 ? note.timestamp : juce::jmin (earliest, note.timestamp);
    if (earliest >= 0.0)
        shift = juce::jmax (shift, -earliest);
    deltaRows = juce::jlimit (juce::jmin (0, bottom - lowest), juce::jmax (0, top - highest), deltaRows);
    for (const auto& note : dragNotes)
    {
        const auto current = owner.getNote (note.uuid);
        if (! current.has_value())
            continue;
        const int midiNote = note.midiNote + deltaRows;
        double start = note.timestamp + shift;
        if (const double repeat = repeatLength (note); repeat > 0.0)
        {
            const double rowEnd = owner.rowLength (midiNote);  // The row it goes to
            start = rowEnd > 0.0 && rowEnd < owner.playLength() ? std::fmod (start, rowEnd) : juce::jmax (0.0, start);
            if (start < 0.0)
                start += rowEnd;
        }
        start = std::round (start * 1.0e6) / 1.0e6;
        if (std::abs (current->timestamp - start) < 1.0e-9 && current->midiNote == midiNote)
            continue;
        juce::DynamicObject::Ptr properties = new juce::DynamicObject();
        properties->setProperty ("timestamp", start);
        properties->setProperty ("midiNote", midiNote);
        if (steps)
            properties->setProperty ("duration", owner.stepSize());  // A step long
        owner.editNote (note.uuid, properties);
        if (current->midiNote != midiNote && note.uuid == dragNote.uuid)
            owner.previewNote (midiNote, steps ? owner.stepSize() : note.duration, note.velocity);
    }
    repaint();
}

juce::Point<float> ClipEditor::PianoRoll::WheelDeltas::next (const juce::MouseWheelDetails& wheel)
{
   #if JUCE_IOS
    // A new gesture (after a pause, starting near zero again) or the same one going on
    const juce::Point<float> newTotal { wheel.deltaX, wheel.deltaY };
    const double now = juce::Time::getMillisecondCounterHiRes();
    if (now - lastTime > 150.0 && newTotal.getDistanceFrom (total) > newTotal.getDistanceFromOrigin())
        total = {};
    lastTime = now;
    const auto delta = newTotal - total;
    total = newTotal;
    return delta;
   #else
    return { wheel.deltaX, wheel.deltaY };
   #endif
}

void ClipEditor::PianoRoll::mouseMagnify (const juce::MouseEvent& e, float scaleFactor)
{
    // Zoom in time around the pinch position
    const double anchor = beatForX (e.position.x);
    const double newLength = juce::jlimit (1.0, 128.0, owner.viewLength() / (double) scaleFactor);
    const double fraction = (anchor - owner.viewStart) / owner.viewLength();
    owner.viewScale = newLength;
    owner.viewStart = juce::jmax (0.0, anchor - fraction * newLength);
    owner.updateTimeScrollBar();
    repaint();
}

//==============================================================================
// Audio clips

void ClipEditor::loadAudioFile()
{
    if (onBrowseAudioFile && onBrowseAudioFile (track, scene))
        return;
   #if JUCE_IOS
    // The system's picker (audio files, a copy in the app's sandbox)
    AudioFilePicker::pick ([safe = juce::Component::SafePointer<ClipEditor> (this)] (const juce::File& file)
    {
        if (safe == nullptr || ! file.existsAsFile() || safe->onLoadAudioFile == nullptr)
            return;
        safe->onLoadAudioFile (safe->track, safe->scene, juce::URL (file));
        file.deleteFile();  // The picker's copy (the clip has its own)
        safe->audioView.fit();
        safe->update();
    });
    return;
   #endif
   #if JUCE_IOS
    const juce::String patterns ("*");  // All the files (iOS's document picker by extension can show none)
   #else
    const juce::String patterns ("*.wav;*.aif;*.aiff;*.flac;*.mp3;*.m4a;*.caf;*.ogg");
   #endif
    fileChooser = std::make_unique<juce::FileChooser> ("Load an audio file", juce::File(), patterns);
    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safe = juce::Component::SafePointer<ClipEditor> (this)] (const juce::FileChooser& chooser)
    {
        if (safe == nullptr)
            return;
        const auto url = chooser.getURLResult();
        if (! url.isEmpty() && safe->onLoadAudioFile)
        {
            safe->onLoadAudioFile (safe->track, safe->scene, url);
            safe->audioView.fit();
            safe->update();
        }
    });
}

ClipEditor::AudioView::Geometry ClipEditor::AudioView::geometry() const
{
    Geometry g;
    g.area = getLocalBounds().toFloat().withTrimmedTop (46.0f).withTrimmedBottom (56.0f);  // The info and the handles above
    const auto audio = owner.getAudioPosition();
    g.playback = audio.playback;
    g.length = owner.length();
    g.secondsPerBeat = audio.secondsPerBeat;
    g.total = audio.total;
    g.startPosition = audio.start;
    if (viewTo > viewFrom)
    {
        g.from = viewFrom;
        g.to = viewTo;
    }
    else
    {
        const auto extent = owner.audioExtent (audio);
        g.from = extent.getStart();
        g.to = extent.getEnd();
    }
    return g;
}

void ClipEditor::AudioView::paint (juce::Graphics& g)
{
    const auto geo = geometry();
    const auto colour = ShepherdColours::trackColour (owner.track);
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillRect (geo.area);
    const auto state = owner.clipState();
    const auto file = state.getProperty (AudioClipIDs::audioFile).toString();
    const auto info = ClipInfo::fromState (state);
    g.setFont (juce::Font (juce::FontOptions (13.0f)));
    const auto& recorded = owner.recordedPeaks;
    const int meter = juce::jmax (1, owner.meter());
    if (const auto download = owner.getDownload != nullptr ? owner.getDownload (owner.track, owner.scene) : std::nullopt)
    {
        // A sound downloading into the clip: its progress bar where the waveform will be
        const auto [name, progress] = *download;
        auto bar = geo.area.withSizeKeepingCentre (juce::jmin (geo.area.getWidth() - 40.0f, 520.0f), 14.0f);
        g.setColour (ShepherdColours::dimText);
        g.setFont (juce::Font (juce::FontOptions (16.0f)));
        g.drawText ("Downloading \"" + name + "\"" + (progress > 0.0f ? "  " + juce::String (juce::roundToInt (progress * 100.0f)) + "%" : juce::String()),
                    bar.translated (0.0f, -30.0f).withHeight (24.0f).expanded (200.0f, 0.0f), juce::Justification::centred);
        g.setColour (ShepherdColours::white.withAlpha (0.12f));
        g.fillRoundedRectangle (bar, 4.0f);
        g.setColour (colour);
        g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * juce::jlimit (0.0f, 1.0f, progress)), 4.0f);
        return;
    }
    if ((geo.playback == nullptr || geo.total <= 0.0) && ! recorded.empty())
    {
        // The first take, as it records: in beats, up to the next bar
        double end = 0.0;
        for (const auto& [beats, peak] : recorded)
            end = juce::jmax (end, beats.getEnd());
        const double shown = juce::jmax ((double) meter, std::ceil (end / meter) * meter);
        auto xFor = [&] (double beat) { return geo.area.getX() + (float) (beat / shown) * geo.area.getWidth(); };
        for (int beat = 0; beat <= (int) shown; ++beat)
        {
            g.setColour (ShepherdColours::white.withAlpha (beat % meter == 0 ? 0.4f : 0.12f));
            g.fillRect (xFor (beat), geo.area.getY(), 1.0f, geo.area.getHeight());
        }
        owner.drawRecordedPeaks (g, geo.area, xFor, 0.0);
        g.setColour (ShepherdColours::dimText);
        g.setFont (juce::Font (juce::FontOptions (12.0f)));
        g.drawText ("Recording...  " + lengthLabel (end, meter), getLocalBounds().toFloat().removeFromTop (20.0f).reduced (8.0f, 0.0f), juce::Justification::centredLeft);
        return;
    }
    if (geo.playback == nullptr || geo.total <= 0.0)
    {
        g.setColour (ShepherdColours::dimText);
        const bool loading = owner.isAudioLoading != nullptr && owner.isAudioLoading (owner.track, owner.scene);
        g.setFont (juce::Font (juce::FontOptions (16.0f)));
        g.drawText (info.recording ? "Recording the audio input..."
                    : loading || file.isNotEmpty() ? "Loading the audio..."
                    : "No audio: load an audio file, or record the audio input (Rec)",
                    geo.area, juce::Justification::centred);
        return;
    }

    // The waveform (the part the clip plays brighter)
    const auto& source = *geo.playback->source;
    const float centre = geo.area.getCentreY(), halfHeight = geo.area.getHeight() * 0.48f;
    const double clipStart = geo.positionOf (0.0), clipEnd = geo.positionOf (geo.length);
    const float gain = geo.playback->gain;
    for (int px = (int) geo.area.getX(); px < (int) geo.area.getRight(); ++px)
    {
        const double a = geo.seconds ((float) px), b = geo.seconds ((float) px + 1.0f);
        if (b < 0.0 || a > geo.total)
            continue;
        const int first = juce::jmax (0, (int) std::floor (a * source.sampleRate / AudioClipSource::peakBlock));
        const int last = juce::jmin ((int) source.peaks.size() - 1, (int) std::ceil (b * source.sampleRate / AudioClipSource::peakBlock));
        float peak = 0.0f;
        for (int i = first; i <= last; ++i)
            peak = juce::jmax (peak, source.peaks[(size_t) i]);
        peak = juce::jmin (1.0f, peak * gain);
        const bool inClip = a >= clipStart && a < clipEnd;
        g.setColour (inClip ? colour : colour.withAlpha (0.3f));
        const float h = juce::jmax (0.5f, peak * halfHeight);
        g.fillRect ((float) px, centre - h, 1.0f, 2.0f * h);
    }
    // Outside the clip: shaded
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillRect (geo.area.withRight (juce::jlimit (geo.area.getX(), geo.area.getRight(), geo.x (clipStart))));
    g.fillRect (geo.area.withLeft (juce::jlimit (geo.area.getX(), geo.area.getRight(), geo.x (clipEnd))));

    // What is being recorded over it (at its place in the clip)
    if (! recorded.empty() && geo.length > 0.0)
        owner.drawRecordedPeaks (g, geo.area, [&] (double beat) { return geo.x (geo.positionOf (beat)); }, geo.length);

    // Beats and bars (from the clip's start, at its tempo): where the audio should be on the beat
    const float beatWidth = (float) (geo.secondsPerBeat / (geo.to - geo.from)) * geo.area.getWidth();
    const int firstBeat = (int) std::floor ((geo.from - geo.startPosition) / geo.secondsPerBeat);
    const int lastBeat = (int) std::ceil ((geo.to - geo.startPosition) / geo.secondsPerBeat);
    for (int beat = firstBeat; beat <= lastBeat && lastBeat - firstBeat < 20000; ++beat)
    {
        const bool bar = beat % meter == 0;
        if (! bar && beatWidth < 5.0f)
            continue;
        const float x = geo.x (geo.positionOf (beat));
        const bool inClip = beat >= 0 && beat <= geo.length;
        g.setColour (ShepherdColours::white.withAlpha (bar ? (inClip ? 0.45f : 0.15f) : (inClip ? 0.18f : 0.06f)));
        g.fillRect (x, geo.area.getY(), bar ? 1.5f : 1.0f, geo.area.getHeight());
        if (bar && inClip && beatWidth * meter > 24.0f)
        {
            g.setColour (ShepherdColours::dimText);
            g.setFont (juce::Font (juce::FontOptions (11.0f)));
            g.drawText (juce::String (beat / meter + 1), juce::Rectangle<float> (x + 3.0f, geo.area.getY() + 2.0f, 30.0f, 14.0f), juce::Justification::centredLeft);
        }
    }

    // The clip's start and end (handles at the top), and the playhead
    for (auto [seconds, isEnd] : { std::pair<double, bool> { clipStart, false }, { clipEnd, true } })
    {
        const float x = geo.x (seconds);
        g.setColour (ShepherdColours::white);
        g.fillRect (x - 1.0f, geo.area.getY() - 22.0f, 2.0f, geo.area.getHeight() + 22.0f);
        auto handle = juce::Rectangle<float> (isEnd ? x - 39.0f : x - 1.0f, geo.area.getY() - 24.0f, 40.0f, 20.0f);  // Inside the clip
        g.fillRoundedRectangle (handle, 4.0f);
        g.setColour (ShepherdColours::black);
        g.setFont (juce::Font (juce::FontOptions (11.0f, juce::Font::bold)));
        g.drawText (isEnd ? "End" : "Start", handle, juce::Justification::centred);
    }
    if (info.playing && geo.length > 0.0)
    {
        const float x = geo.x (geo.positionOf (std::fmod (info.playhead, geo.length)));
        g.setColour (ShepherdColours::white.withAlpha (0.8f));
        g.fillRect (x, geo.area.getY(), 1.5f, geo.area.getHeight());
    }

    // What it plays
    g.setColour (ShepherdColours::dimText);
    g.setFont (juce::Font (juce::FontOptions (12.0f)));
    const auto attribution = state.getProperty ("audioAttribution").toString();
    const auto text = (attribution.isNotEmpty() ? attribution : file) + "   " + juce::String (source.originalSeconds, 2) + " s   start " + juce::String (geo.playback->start, 3) + " s   "
                    + lengthLabel (geo.length, meter) + " = " + juce::String (geo.length * geo.secondsPerBeat / juce::jmax (0.001, geo.playback->speed), 2) + " s";
    g.drawText (text, getLocalBounds().toFloat().removeFromTop (20.0f).reduced (8.0f, 0.0f), juce::Justification::centredLeft);
    if (owner.isAudioLoading != nullptr && owner.isAudioLoading (owner.track, owner.scene))
        g.drawText ("Stretching...", getLocalBounds().toFloat().removeFromTop (20.0f).reduced (8.0f, 0.0f), juce::Justification::centredRight);
}

void ClipEditor::drawRecordedPeaks (juce::Graphics& g, juce::Rectangle<float> area, const std::function<float (double)>& xFor, double wrapLength) const
{
    // Red, from the centre (wrapped at the clip's length, if it has one)
    g.setColour (ShepherdColours::red.withAlpha (0.85f));
    const float centre = area.getCentreY(), halfHeight = area.getHeight() * 0.48f;
    for (const auto& [beats, peak] : recordedPeaks)
    {
        double start = beats.getStart();
        if (wrapLength > 0.0)
            start = std::fmod (start, wrapLength);
        const float x0 = xFor (start), x1 = xFor (start + beats.getLength());
        const float h = juce::jmax (0.5f, juce::jmin (1.0f, peak) * halfHeight);
        g.fillRect (juce::jmin (x0, x1), centre - h, juce::jmax (1.0f, std::abs (x1 - x0)), 2.0f * h);
    }
}

void ClipEditor::AudioView::mouseDown (const juce::MouseEvent& e)
{
    const auto geo = geometry();
    drag = Drag::none;
    if (geo.playback == nullptr || geo.total <= 0.0)
        return;
    dragViewFrom = geo.from;
    dragViewTo = geo.to;
    const float startX = geo.x (geo.positionOf (0.0)), endX = geo.x (geo.positionOf (geo.length));
    const float x = e.position.x;
    // In the part the clip plays: a right click or a long press, Play from here
    if (x > startX && x < endX && geo.length > 0.0)
    {
        const auto screenPosition = localPointToGlobal (e.position).roundToInt();
        if (e.mods.isPopupMenu())
        {
            owner.showPlayFromMenu (beatAt (x), screenPosition);
            return;
        }
        static int pressCount = 0;
        const int thisPress = press = ++pressCount;
        juce::Timer::callAfterDelay ((int) (LedButton::longPressSeconds * 1000.0), [safe = juce::Component::SafePointer<AudioView> (this), thisPress, x, screenPosition]
        {
            if (safe != nullptr && safe->press == thisPress)
            {
                safe->press = 0;
                safe->drag = Drag::none;
                safe->owner.showPlayFromMenu (safe->beatAt (x), screenPosition);
            }
        });
    }
    const bool onHandles = e.position.y < geo.area.getY();
    if (std::abs (x - endX) < 16.0f || (onHandles && x > endX - 42.0f && x < endX + 4.0f))
        drag = Drag::end;
    else if (std::abs (x - startX) < 16.0f || (x > startX && x < endX))
        drag = Drag::slide;
    else
        drag = Drag::scroll;
    dragStart = geo.playback->start;
}

void ClipEditor::AudioView::mouseDrag (const juce::MouseEvent& e)
{
    if (e.getDistanceFromDragStart() > 3)
        press = 0;  // Not a long press
    auto geo = geometry();
    if (geo.playback == nullptr)
        return;
    // In the view of when the drag started (it doesn't move while dragging)
    geo.from = dragViewFrom;
    geo.to = dragViewTo;
    const double secondsPerPixel = (geo.to - geo.from) / juce::jmax (1.0f, geo.area.getWidth());
    const double delta = e.getDistanceFromDragStartX() * secondsPerPixel;
    if (drag == Drag::scroll)
    {
        viewFrom = dragViewFrom - delta;
        viewTo = dragViewTo - delta;
    }
    else if (drag == Drag::slide)
    {
        // The clip's start in the file (the audio's seconds before stretching)
        const double stretch = geo.playback->source->stretch;
        const double start = juce::jlimit (0.0, geo.playback->source->originalSeconds, dragStart + delta / stretch);
        owner.setClipProperty (AudioClipIDs::audioStart, start);
    }
    else if (drag == Drag::end)
    {
        // Whole beats
        const double beats = (geo.seconds (e.position.x) - geo.startPosition) / geo.secondsPerBeat;
        const double newLength = juce::jlimit (1.0, 1024.0, std::round (beats));
        if (newLength != geo.length)
            owner.setLength (newLength);
    }
    repaint();
}

void ClipEditor::AudioView::mouseUp (const juce::MouseEvent&)
{
    press = 0;
    drag = Drag::none;
    owner.update();
}

void ClipEditor::AudioView::zoom (double factor)
{
    const auto geo = geometry();
    const double centre = (geo.from + geo.to) * 0.5, half = juce::jlimit (0.01, 3600.0, (geo.to - geo.from) * factor * 0.5);
    viewFrom = centre - half;
    viewTo = centre + half;
    repaint();
}

void ClipEditor::AudioView::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    const auto geo = geometry();
    const auto delta = wheelDeltas.next (wheel);
    const double shift = -(double) (delta.x != 0.0f ? delta.x : delta.y) * PianoRoll::wheelPixels
                       * (geo.to - geo.from) / (double) juce::jmax (1.0f, geo.area.getWidth());
    viewFrom = geo.from + shift;
    viewTo = geo.to + shift;
    repaint();
}

void ClipEditor::AudioView::mouseMagnify (const juce::MouseEvent& e, float scaleFactor)
{
    const auto geo = geometry();
    const double anchor = geo.seconds (e.position.x);
    const double newLength = juce::jlimit (0.02, 7200.0, (geo.to - geo.from) / (double) scaleFactor);
    const double fraction = (anchor - geo.from) / (geo.to - geo.from);
    viewFrom = anchor - fraction * newLength;
    viewTo = viewFrom + newLength;
    repaint();
}

void ClipEditor::InputMeter::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (ShepherdColours::control);
    g.fillRoundedRectangle (b, 3.0f);
    if (! active)
        return;
    const float db = juce::Decibels::gainToDecibels (level, -60.0f);
    const float fraction = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
    auto bar = b.reduced (2.0f);
    bar = bar.removeFromBottom (bar.getHeight() * fraction);
    g.setColour (level >= 0.99f ? ShepherdColours::red : db > -6.0f ? juce::Colours::orange : ShepherdColours::green);
    g.fillRoundedRectangle (bar, 2.0f);
}

double ClipEditor::AudioView::beatAt (float x) const
{
    const auto geo = geometry();
    return geo.secondsPerBeat > 0.0 ? (geo.seconds (x) - geo.startPosition) / geo.secondsPerBeat : 0.0;
}

void ClipEditor::showPlayFromMenu (double beat, juce::Point<int> screenPosition, int rowNote)
{
    const double position = juce::jlimit (0.0, juce::jmax (0.0, playLength() - 0.001), snap (beat));
    juce::PopupMenu menu;
    menu.addItem ("Play from here", [safe = juce::Component::SafePointer<ClipEditor> (this), position]
    {
        if (safe != nullptr)
            safe->clipAction (ACTION_ADDRESS_CLIP_PLAY_FROM, { juce::String (position) });
    });
    if (! audioMode())
    {
        // Selecting notes without a keyboard
        menu.addItem ("Select all notes", ! ClipInfo::getNoteEvents (clipState()).empty(), false,
                      [safe = juce::Component::SafePointer<ClipEditor> (this)] { if (safe != nullptr) safe->selectAllNotes(); });
        if (! selectedNotes.isEmpty())
            menu.addItem ("Unselect notes", [safe = juce::Component::SafePointer<ClipEditor> (this)] { if (safe != nullptr) safe->selectNote ({}); });
        // Polymeter: the row ends after the step there
        if (stepsMode() && polymeter() && rowNote >= stepBaseNote() && rowNote < stepBaseNote() + stepRows() && ! isFrozen())
        {
            const int steps = juce::jlimit (1, 1024, (int) std::floor (juce::jmax (0.0, beat) / stepSize()) + 1);
            menu.addItem ("Set row length here (" + juce::String (steps) + " steps)", [safe = juce::Component::SafePointer<ClipEditor> (this), rowNote, steps]
            {
                if (safe != nullptr)
                    safe->setRowLength (rowNote, steps);
            });
        }
    }
    ShepherdMenus::show (menu, juce::PopupMenu::Options().withTargetScreenArea (juce::Rectangle<int> (1, 1).withPosition (screenPosition)));
}

//==============================================================================
// Audio clips on the Push

ClipEditor::AudioPosition ClipEditor::getAudioPosition() const
{
    AudioPosition position;
    auto* clip = sequencer.getClipAt (track, scene);
    if (clip == nullptr)
        return position;
    position.playback = clip->audioPlayback;
    const double speed = position.playback != nullptr ? position.playback->speed : (double) clipState().getProperty (AudioClipIDs::audioSpeed, 1.0);
    position.secondsPerBeat = 60.0 / juce::jmax (1.0, clip->getClipBpm()) * speed;
    if (position.playback != nullptr && position.playback->source != nullptr && position.playback->source->audio != nullptr)
    {
        const auto& source = *position.playback->source;
        position.total = source.audio->getNumSamples() / source.sampleRate;
        position.start = position.playback->start * source.stretch;
    }
    return position;
}

juce::Range<double> ClipEditor::audioExtent (const AudioPosition& audio) const
{
    const double from = juce::jmin (0.0, audio.start);
    const double to = juce::jmax (0.02, audio.total, audio.start + length() * audio.secondsPerBeat);
    return { from, to + (to - from) * 0.02 };
}

juce::Range<double> ClipEditor::pushWaveformRange (const AudioPosition& audio) const
{
    const auto extent = audioExtent (audio);
    const double span = pushAudioRange.getLength();
    if (span <= 0.0 || span >= extent.getLength())
        return extent;
    const double start = juce::jlimit (extent.getStart(), extent.getEnd() - span, pushAudioRange.getStart());
    return { start, start + span };
}

juce::Range<double> ClipEditor::audioPadRange (const AudioPosition& audio) const
{
    if (pushPanel == PushPanel::waveform)
        return pushWaveformRange (audio);
    return { audio.start, audio.start + length() * audio.secondsPerBeat };
}

void ClipEditor::changeWaveformRange (double zoom, int scroll)
{
    const auto audio = getAudioPosition();
    if (audio.playback == nullptr)
        return;
    const auto extent = audioExtent (audio);
    const auto current = pushWaveformRange (audio);
    const double span = juce::jlimit (0.02, extent.getLength(), current.getLength() * zoom);
    const double start = juce::jlimit (extent.getStart(), extent.getEnd() - span, current.getStart() + (current.getLength() - span) * 0.5 + scroll * span / 16.0);
    pushAudioRange = { start, start + span };
}

std::array<PushDisplay::KnobInfo, 8> ClipEditor::getAudioKnobs()
{
    const auto state = clipState();
    const auto info = clipInfo();
    const auto colour = ShepherdColours::trackColour (track);
    auto value = [&state] (const juce::Identifier& id, double defaultValue) { return (double) state.getProperty (id, defaultValue); };
    const double gain = value (AudioClipIDs::audioGain, 0.0), speed = value (AudioClipIDs::audioSpeed, 1.0);
    const double stretch = pendingStretch > 0.0f ? (double) pendingStretch : value (AudioClipIDs::audioStretch, 1.0);
    const double pitch = pendingPitch > -50.0f ? (double) pendingPitch : value (AudioClipIDs::audioPitch, 0.0);
    const double bpm = pendingAudioBpm > 0.0f ? (double) pendingAudioBpm : value (AudioClipIDs::audioBpm, info.tempo (state));
    const bool follow = state.getProperty (AudioClipIDs::audioFollowTempo, false);
    const auto audio = getAudioPosition();
    const double start = value (AudioClipIDs::audioStart, 0.0);
    const double fileSeconds = audio.playback != nullptr ? audio.playback->source->originalSeconds : 0.0;
    return {{
        { "CLIP", juce::String (track + 1) + "-" + juce::String (scene + 1), colour },
        { "LENGTH", std::fmod (info.length, (double) juce::jmax (1, meter())) == 0.0 ? juce::String ((int) (info.length / juce::jmax (1, meter()))) + " bars"
                                                                                  : juce::String (info.length, 1) + " beats",
          colour, (float) juce::jmin (1.0, info.length / 64.0) },
        { "START", juce::String (start, 2) + " s", colour, fileSeconds > 0.0 ? (float) (start / fileSeconds) : 0.0f },
        { "GAIN", (gain > 0.0 ? "+" : "") + juce::String (gain, 1) + " dB", colour, (float) ((gain + 60.0) / 72.0) },
        { "SPEED", "x" + juce::String (speed, 3), ShepherdColours::white, (float) (0.5 + std::log2 (speed) / 4.0) },
        { "STRETCH", "x" + juce::String (stretch, 3), ShepherdColours::white, (float) (0.5 + std::log2 (stretch) / 4.0) },
        { "PITCH", (pitch > 0.0 ? "+" : "") + juce::String (pitch, 1) + " st", ShepherdColours::white, (float) ((pitch + 24.0) / 48.0) },
        { "AUDIO BPM", juce::String (bpm, 1), follow ? colour : ShepherdColours::white },
    }};
}

void ClipEditor::audioKnobIncrement (int knob, int increment)
{
    const auto state = clipState();
    auto value = [&state] (const juce::Identifier& id, double defaultValue) { return (double) state.getProperty (id, defaultValue); };
    switch (knob)
    {
        case 2:
        {
            // A 400th of the file per step (the audio's seconds before stretching)
            const auto audio = getAudioPosition();
            if (audio.playback == nullptr)
                return;
            const double fileSeconds = audio.playback->source->originalSeconds;
            const double editSeconds = pushPanel == PushPanel::waveform
                                       ? pushWaveformRange (audio).getLength() / juce::jmax (0.01, (double) audio.playback->source->stretch)
                                       : fileSeconds;
            setClipProperty (AudioClipIDs::audioStart, juce::jlimit (0.0, fileSeconds, value (AudioClipIDs::audioStart, 0.0) + increment * editSeconds / 400.0));
            break;
        }
        case 1:
            if (! refuseIfFrozen())
                setLength (juce::jlimit (1.0, 1024.0, clipInfo().length + increment));
            break;
        case 3: setClipProperty (AudioClipIDs::audioGain, juce::jlimit (-60.0, 12.0, value (AudioClipIDs::audioGain, 0.0) + 0.5 * increment)); break;
        case 4: setClipProperty (AudioClipIDs::audioSpeed, juce::jlimit (0.25, 4.0, std::round (value (AudioClipIDs::audioSpeed, 1.0) * std::pow (2.0, increment / 96.0) * 1000.0) / 1000.0)); break;
        // Stretch, pitch and audio BPM take a while to apply (the audio is stretched again): applied when they stop
        case 5:
            pendingStretch = (float) juce::jlimit (0.25, 4.0, (pendingStretch > 0.0f ? (double) pendingStretch : value (AudioClipIDs::audioStretch, 1.0)) * std::pow (2.0, increment / 96.0));
            lastPushAudioTurn = juce::Time::getMillisecondCounterHiRes() * 0.001;
            break;
        case 6:
            pendingPitch = (float) juce::jlimit (-24.0, 24.0, (pendingPitch > -50.0f ? (double) pendingPitch : value (AudioClipIDs::audioPitch, 0.0)) + 0.1 * increment);
            lastPushAudioTurn = juce::Time::getMillisecondCounterHiRes() * 0.001;
            break;
        case 7:
            pendingAudioBpm = (float) juce::jlimit (10.0, 999.0, (pendingAudioBpm > 0.0f ? (double) pendingAudioBpm : value (AudioClipIDs::audioBpm, clipInfo().tempo (state))) + 0.1 * increment);
            lastPushAudioTurn = juce::Time::getMillisecondCounterHiRes() * 0.001;
            break;
        default: break;
    }
    audioView.repaint();
}

void ClipEditor::audioKnobTapped (int knob)
{
    // Shift + touch: back to the default (audio BPM: the tempo now)
    switch (knob)
    {
        case 0: clipAction (ACTION_ADDRESS_CLIP_PLAY_STOP); break;
        case 2: setClipProperty (AudioClipIDs::audioStart, 0.0); break;
        case 3: gainControl.onReset(); break;
        case 4: speedControl.onReset(); break;
        case 5: stretchControl.onReset(); break;
        case 6: pitchControl.onReset(); break;
        case 7: audioBpmControl.onReset(); break;
        default: break;
    }
    audioView.repaint();
}

void ClipEditor::applyPendingAudioValues (bool immediately)
{
    if (lastPushAudioTurn <= 0.0 || (! immediately && juce::Time::getMillisecondCounterHiRes() * 0.001 - lastPushAudioTurn < 0.6))
        return;
    lastPushAudioTurn = 0.0;
    if (pendingStretch > 0.0f)
        stretchControl.onRelease();
    if (pendingPitch > -50.0f)
        pitchControl.onRelease();
    if (pendingAudioBpm > 0.0f)
        audioBpmControl.onRelease();
}

std::array<std::array<BottomSheet::PadLed, 8>, 8> ClipEditor::getAudioPads()
{
    // 64 points along the clip (from the top left), as bright as the audio there; the playhead white
    std::array<std::array<PadLed, 8>, 8> pads {};
    const auto info = clipInfo();
    const auto audio = getAudioPosition();
    const auto colour = ShepherdColours::trackColour (track);
    if (audio.playback == nullptr || info.length <= 0.0)
        return pads;
    const auto range = audioPadRange (audio);
    const double playhead = audio.start + std::fmod (info.playhead, info.length) * audio.secondsPerBeat;
    const int playheadPad = info.playing && range.contains (playhead)
                           ? (int) std::floor ((playhead - range.getStart()) / range.getLength() * 64.0) : -1;
    for (int i = 0; i < 64; ++i)
    {
        const double from = range.getStart() + range.getLength() * i / 64.0;
        const double to = from + range.getLength() / 64.0;
        const float peak = audio.playback->peakBetween ((from - audio.start) / audio.playback->speed, (to - audio.start) / audio.playback->speed);
        auto& pad = pads[(size_t) (i / 8)][(size_t) (i % 8)];
        pad.colour = i == playheadPad ? ShepherdColours::white
                   : peak > 0.5f ? colour : peak > 0.12f ? ShepherdColours::darker1 (colour) : ShepherdColours::darker2 (colour);
    }
    return pads;
}

void ClipEditor::audioPadPressed (int column, int row, bool longPress)
{
    if (pushPanel == PushPanel::spectralStretch)
        return;
    const auto info = clipInfo();
    if (info.length <= 0.0)
        return;
    const auto audio = getAudioPosition();
    if (audio.playback == nullptr)
        return;
    const auto range = audioPadRange (audio);
    const double seconds = range.getStart() + range.getLength() * (row * 8 + column) / 64.0;
    const double beat = (seconds - audio.start) / audio.secondsPerBeat;
    if (! longPress)
    {
        if (beat >= 0.0 && beat < info.length)
            clipAction (ACTION_ADDRESS_CLIP_PLAY_FROM, { juce::String (beat, 6) });
        return;
    }
    // Source positions are stored before stretching.
    const double stretch = juce::jmax (0.01, (double) audio.playback->source->stretch);
    const double start = juce::jlimit (0.0, audio.playback->source->originalSeconds, seconds / stretch);
    setClipProperty (AudioClipIDs::audioStart, start);
    if (notify)
        notify ("Clip starts at " + juce::String (start, 2) + " s");
    audioView.repaint();
}

void ClipEditor::drawPushNotes (juce::Graphics& g)
{
    // Below the knobs: the whole clip, its notes (the selected ones white), its bars, the pads' area and the playhead
    const juce::Rectangle<float> area (6.0f, 90.0f, 948.0f, 46.0f);
    const auto colour = ShepherdColours::trackColour (track);
    const auto info = clipInfo();
    const bool showRows = stepsMode() && info.polymeter;
    const double clipLength = juce::jmax (0.25, showRows ? shownLength() : info.length);  // Polymeter: up to the longest row
    const auto notes = ClipInfo::getNoteEvents (clipState());
    // The pitches: the notes' and the pads', at least an octave
    int lowest = padsLowestNote, highest = padsLowestNote + 7;
    for (const auto& note : notes)
    {
        lowest = juce::jmin (lowest, note.midiNote);
        highest = juce::jmax (highest, note.midiNote);
    }
    if (highest - lowest < 12)
        lowest = juce::jmax (0, highest - 12);
    const float rowHeight = area.getHeight() / (float) (highest - lowest + 1);
    auto x = [&] (double beat) { return area.getX() + (float) (beat / clipLength) * area.getWidth(); };
    auto y = [&] (int midiNote) { return area.getBottom() - (float) (midiNote - lowest + 1) * rowHeight; };
    g.setColour (ShepherdColours::control.withAlpha (0.5f));
    g.fillRect (area);
    const int meterBeats = juce::jmax (1, meter());
    const double beatStride = clipLength > area.getWidth()
                            ? std::ceil (clipLength / (area.getWidth() * (float) meterBeats)) * meterBeats : 1.0;
    for (double beat = 0.0; beat < clipLength; beat += beatStride)
    {
        g.setColour (std::fmod (beat, meterBeats) == 0.0 ? ShepherdColours::grayDark : ShepherdColours::control);
        g.fillRect (x (beat), area.getY(), 1.0f, area.getHeight());
    }
    for (const auto& note : notes)
    {
        const double duration = note.duration < 0.0 ? note.duration + info.length : note.duration;
        const double loop = showRows ? rowLength (note.midiNote) : 0.0;
        const float top = y (note.midiNote);
        const auto paintNote = [&] (double beat, juce::Colour ink)
        {
            if (beat >= clipLength)
                return;
            const float left = x (beat);
            const float width = juce::jmax (1.0f, x (beat + duration) - left - 1.0f);
            g.setColour (ink);
            g.fillRect (left, top, juce::jmin (width, area.getRight() - left), juce::jmax (1.0f, rowHeight - 0.5f));
        };
        const auto ink = isSelected (note.uuid) ? ShepherdColours::white : colour.withMultipliedAlpha (0.4f + 0.6f * note.velocity);
        paintNote (note.timestamp, showRows && loop > 0.0 && note.timestamp >= loop ? ink.withMultipliedAlpha (0.3f) : ink);
    }
    if (showRows)
    {
        for (int row = 0; row < 8; ++row)
        {
            const int note = padsLowestNote + row;
            if (note < stepBaseNote() || note >= stepBaseNote() + stepRows())
                continue;
            const double loop = rowLength (note);
            if (loop <= 0.0)
                continue;
            if (loop < clipLength)
            {
                g.setColour (colour);
                g.fillRect (x (loop) - 0.5f, y (note), 1.0f, rowHeight);
            }
            if (info.playing)
            {
                g.setColour (ShepherdColours::white);
                g.fillRect (x (std::fmod (info.playhead, loop)), y (note), 1.5f, rowHeight);
            }
        }
        PushDrawing::text (g, "Cycle " + lengthLabel (info.cycleLength, meter()) + "  |  Loop " + lengthLabel (info.playLength, meter()),
                           area.withTrimmedRight (4.0f).removeFromTop (12.0f), 11.0f, ShepherdColours::grayLight,
                           juce::Justification::centredRight);
    }
    // The pads' area (8 notes by 8 steps), in the track's colour
    g.setColour (colour.brighter (0.3f));
    const float padsLeft = juce::jmin (area.getRight(), x (padsBeatOffset)), padsRight = juce::jmin (area.getRight(), x (padsBeatOffset + 8 * padStep()));
    g.drawRect (juce::Rectangle<float>::leftTopRightBottom (padsLeft, juce::jmax (area.getY(), y (padsLowestNote + 7)) - 1.0f,
                                                             padsRight, juce::jmin (area.getBottom(), y (padsLowestNote - 1)) + 1.0f), 1.0f);
    if (! showRows && info.playing && info.length > 0.0)
    {
        g.setColour (ShepherdColours::white);
        g.fillRect (x (std::fmod (info.playhead, clipLength)) - 0.5f, area.getY(), 1.5f, area.getHeight());
    }
}

void ClipEditor::drawPushCurve (juce::Graphics& g)
{
    // Automate: the curve the pads edit (the selected note's expression, or the lane), with the pads' 8 columns
    const juce::Rectangle<float> area (6.0f, 90.0f, 948.0f, 46.0f);
    const auto colour = ShepherdColours::trackColour (track);
    ClipExpression::Curve curve;
    float minimum = 0.0f, maximum = 1.0f, neutral = 0.0f;
    double from = 0.0, to = 1.0;                  // The time shown
    std::vector<double> columns;                  // The pads' columns (times)
    juce::String title;
    if (padView == PadView::expression)
    {
        const auto note = getNote (selectedNote);
        if (! note.has_value())
            return;
        curve = ClipExpression::parse (note->expression[(size_t) expressionDimension]);
        minimum = ClipExpression::minimum (expressionDimension);
        maximum = ClipExpression::maximum (expressionDimension);
        neutral = ClipExpression::neutral (expressionDimension);
        to = juce::jmax (0.01, note->duration);
        for (int c = 0; c < 8; ++c)
            columns.push_back (note->duration * c / 7.0);
        title = ClipExpression::name (expressionDimension) + " of " + noteName (note->midiNote) + " (" + juce::String (note->timestamp, 2) + ")";
    }
    else
    {
        const auto lane = getShownLane();
        if (! lane.has_value())
            return;
        curve = ClipExpression::parse (lane->points);
        minimum = ClipExpression::controllerMinimum (lane->controller);
        neutral = minimum < 0.0f ? 0.0f : minimum;
        to = juce::jmax (0.25, length());
        for (int c = 0; c < 8; ++c)
            columns.push_back (padsBeatOffset + c * padStep());
        title = ClipExpression::controllerName (lane->controller);
    }
    auto x = [&] (double time) { return area.getX() + (float) ((time - from) / (to - from)) * area.getWidth(); };
    auto y = [&] (float value) { return area.getBottom() - (value - minimum) / (maximum - minimum) * area.getHeight(); };
    g.setColour (ShepherdColours::control.withAlpha (0.5f));
    g.fillRect (area);
    // The pads' columns, and the neutral value
    for (const auto time : columns)
    {
        g.setColour (ShepherdColours::grayDark);
        g.fillRect (x (time) - 0.5f, area.getY(), 1.0f, area.getHeight());
    }
    g.setColour (ShepherdColours::grayLight.withAlpha (0.6f));
    g.fillRect (area.getX(), y (neutral) - 0.5f, area.getWidth(), 1.0f);
    // The curve (as it plays: between its points), then its points
    juce::Path path;
    constexpr int steps = 240;
    for (int i = 0; i <= steps; ++i)
    {
        const double time = from + (to - from) * i / steps;
        const juce::Point<float> point (x (time), juce::jlimit (area.getY(), area.getBottom(), y (ClipExpression::valueAt (curve, time, neutral))));
        if (i == 0) path.startNewSubPath (point); else path.lineTo (point);
    }
    g.setColour (colour);
    g.strokePath (path, juce::PathStrokeType (2.0f));
    g.setColour (ShepherdColours::white);
    for (const auto& point : curve)
        if (point.time >= from - 1.0e-6 && point.time <= to + 1.0e-6)
            g.fillEllipse (juce::Rectangle<float> (7.0f, 7.0f).withCentre ({ x (point.time), juce::jlimit (area.getY(), area.getBottom(), y (point.value)) }));
    PushDrawing::text (g, title + (curve.empty() ? "  (no points: tap a pad)" : juce::String()), area.reduced (4.0f, 2.0f).removeFromTop (14.0f), 11.0f,
                       ShepherdColours::grayLight, juce::Justification::centredLeft);
}

bool ClipEditor::goBack()
{
    if (pushPanel != PushPanel::none)
        pushPanel = pushPanel == PushPanel::spectralStretch ? PushPanel::waveform : PushPanel::none;
    else if (mode == Mode::generator)
        setGeneratorShown (false);
    else if (mode == Mode::note)
        selectNote ({});
    else
        return false;
    return true;
}

void ClipEditor::drawPushDisplay (juce::Graphics& g)
{
   #if SHEPHERD_SPECTRAL_STRETCH
    if (pushPanel == PushPanel::spectralStretch)
    {
        drawSpectralStretch (g);
        return;
    }
   #endif
    if (audioMode())
    {
        drawPushAudio (g);
        return;
    }
    if (pushPanel == PushPanel::none && mode != Mode::generator
        && ((padView == PadView::expression && getNote (selectedNote).has_value()) || (padView == PadView::lane && getShownLane().has_value())))
        drawPushCurve (g);
    else if (pushPanel == PushPanel::playFrom)
        PushDrawing::text (g, "Press a pad to play from its column", { 6.0f, 90.0f, 948.0f, 46.0f }, 15.0f,
                           ShepherdColours::grayLight, juce::Justification::centred);
    else if (clipInfo().isEmpty() && ! clipInfo().recording && mode == Mode::clip && pushPanel == PushPanel::none)
        PushDrawing::text (g, "Empty clip: record, add notes or generate", { 6.0f, 90.0f, 948.0f, 46.0f }, 15.0f,
                           ShepherdColours::grayLight, juce::Justification::centred);
    else
        drawPushNotes (g);
}

bool ClipEditor::isPushDisplayAnimating() const
{
    const auto info = clipInfo();
    return info.playing || info.isRecordingOrCued() || (audioMode() && getDownload && getDownload (track, scene).has_value());
}

#if SHEPHERD_SPECTRAL_STRETCH
void ClipEditor::drawSpectralStretch (juce::Graphics& g)
{
    using PushDrawing::text;
    const juce::Rectangle<float> panel (244.0f, 22.0f, 712.0f, 114.0f);
    g.setColour (ShepherdColours::black.interpolatedWith (spectralBlue, 0.11f));
    g.fillRoundedRectangle (panel, 5.0f);
    g.setColour (spectralBlue.withAlpha (0.36f));
    g.drawRoundedRectangle (panel, 5.0f, 1.0f);
    auto body = panel.reduced (12.0f, 5.0f);
    text (g, "SPECTRAL STRETCH", body.removeFromTop (20.0f), 14.0f, spectralBlue, juce::Justification::centredLeft);
    const auto seconds = length() * 60.0 / juce::jmax (1.0, clipInfo().tempo (clipState()));
    const auto factor = stretchFactors[(size_t) stretchFactorIndex];
    const auto output = seconds * factor;
    const auto audio = getAudioPosition();
    auto row = [&] (const juce::String& name, const juce::String& time, juce::Colour colour)
    {
        auto area = body.removeFromTop (37.0f);
        text (g, name, area.removeFromLeft (122.0f), 12.0f, colour, juce::Justification::centredLeft);
        text (g, time, area.removeFromRight (80.0f), 15.0f, ShepherdColours::white, juce::Justification::centredRight);
        const auto rail = area.reduced (0.0f, 6.0f);
        g.setColour (colour.withAlpha (0.12f));
        g.fillRoundedRectangle (rail, 3.0f);
        return rail;
    };
    auto source = row ("SOURCE CLIP", juce::String (seconds, 1) + " s", spectralBlue);
    source = source.withWidth (source.getWidth() * (0.6f / std::sqrt ((float) factor)));
    if (audio.playback != nullptr)
    {
        g.setColour (spectralBlue);
        const int columns = juce::jmax (1, (int) source.getWidth());
        for (int i = 0; i < columns; ++i)
        {
            const double from = seconds * i / columns, to = seconds * (i + 1) / columns;
            const float peak = juce::jmax (0.045f, audio.playback->peakBetween (from, to));
            const float height = source.getHeight() * peak * 0.46f, x = source.getX() + (float) i;
            g.drawVerticalLine (juce::roundToInt (x), source.getCentreY() - height, source.getCentreY() + height);
        }
    }

    auto copy = row ("OUTPUT ESTIMATE", output > 1800.0 ? juce::String ("> 30 min") : juce::String (output, 1) + " s", spectralGreen);
    copy = copy.withWidth (copy.getWidth() * (0.37f + 0.10f * (float) stretchFactorIndex));
    juce::Path trace;
    const auto cycles = 22.0f - 3.0f * (float) stretchWindowIndex;
    for (int i = 0; i <= 160; ++i)
    {
        const float p = (float) i / 160.0f;
        const auto y = copy.getCentreY() + copy.getHeight() * 0.34f * std::sin (p * cycles)
                         * (0.64f + 0.36f * std::cos (p * 26.0f));
        const float x = copy.getX() + p * copy.getWidth();
        if (i == 0) trace.startNewSubPath (x, y); else trace.lineTo (x, y);
    }
    g.setColour (spectralGreen);
    g.strokePath (trace, juce::PathStrokeType (1.4f));
}
#endif

void ClipEditor::drawPushAudio (juce::Graphics& g)
{
    const auto colour = ShepherdColours::trackColour (track);
    const auto info = clipInfo();
    const auto audio = getAudioPosition();
    const bool waveformPanel = pushPanel == PushPanel::waveform;
    const auto area = juce::Rectangle<float> (6.0f, waveformPanel ? 89.0f : 96.0f, 948.0f, waveformPanel ? 35.0f : 38.0f);
    const auto statusArea = juce::Rectangle<float> (8.0f, waveformPanel ? 125.0f : 83.0f, 944.0f, 13.0f);
    if (getDownload)
        if (const auto download = getDownload (track, scene))
        {
            const auto& [name, progress] = *download;
            const auto bar = area.withSizeKeepingCentre (400.0f, 5.0f).translated (0.0f, 10.0f);
            g.setColour (ShepherdColours::control);
            g.fillRect (bar);
            g.setColour (colour);
            g.fillRect (bar.withWidth (bar.getWidth() * juce::jlimit (0.0f, 1.0f, progress)));
            const auto percent = progress >= 0.0f ? "  " + juce::String (juce::roundToInt (progress * 100.0f)) + "%" : juce::String();
            PushDrawing::text (g, "Downloading " + name + percent, area.withHeight (22.0f), 14.0f, ShepherdColours::white, juce::Justification::centred);
            return;
        }

    juce::Graphics::ScopedSaveState drawingState (g);
    const bool loading = isAudioLoading && isAudioLoading (track, scene);
    const bool hasAudio = audio.playback != nullptr && audio.total > 0.0;
    const double clipEnd = audio.start + info.length * audio.secondsPerBeat;
    const auto range = waveformPanel ? pushWaveformRange (audio) : audioExtent (audio);
    const auto x = [&] (double seconds) { return area.getX() + (float) ((seconds - range.getStart()) / range.getLength()) * area.getWidth(); };
    juce::String status;
    if (waveformPanel && hasAudio)
    {
        const auto clip = clipState();
        const auto filename = clip.getProperty (AudioClipIDs::audioFile).toString();
        const auto attribution = clip.getProperty ("audioAttribution").toString();
        const auto sourceDuration = audio.playback->source->originalSeconds;
        const double clipSeconds = info.length * audio.secondsPerBeat / juce::jmax (0.001, audio.playback->speed);
        status = (attribution.isNotEmpty() ? attribution : filename) + "  |  Source " + juce::String (sourceDuration, 2)
                 + " s  |  Clip " + lengthLabel (info.length, meter()) + " (" + juce::String (clipSeconds, 2) + " s)";
    }
    const auto appendStatus = [&status] (const juce::String& value)
    {
        if (status.isNotEmpty())
            status += "  |  ";
        status += value;
    };
    if (info.recording)
        appendStatus ("Recording");
    else if (info.cuedToRecord)
        appendStatus ("Record armed");
    if (loading)
        appendStatus (hasAudio ? "Stretching audio…" : "Loading audio…");
    if (info.isRecordingOrCued())
    {
        const auto meterArea = statusArea.withTrimmedLeft (824.0f).withSizeKeepingCentre (120.0f, 5.0f);
        const float db = juce::Decibels::gainToDecibels (inputMeter.getLevel(), -60.0f);
        g.setColour (ShepherdColours::control);
        g.fillRect (meterArea);
        g.setColour (db >= -0.1f ? ShepherdColours::red : ShepherdColours::green);
        g.fillRect (meterArea.withWidth (meterArea.getWidth() * juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f)));
    }
    PushDrawing::text (g, status, statusArea.withTrimmedRight (info.isRecordingOrCued() ? 128.0f : 0.0f), 11.0f, ShepherdColours::grayLight,
                       juce::Justification::centredLeft);
    g.reduceClipRegion (area.getSmallestIntegerContainer());

    if (! hasAudio)
    {
        if (! recordedPeaks.empty())
        {
            double end = 0.0;
            for (const auto& [beats, peak] : recordedPeaks)
                end = juce::jmax (end, beats.getEnd());
            const double visible = juce::jmax ((double) meter(), std::ceil (end / meter()) * (double) meter());
            drawRecordedPeaks (g, area, [&] (double beat) { return area.getX() + area.getWidth() * (float) (beat / visible); }, 0.0);
        }
        else
            PushDrawing::text (g, info.recording ? "Recording the audio input…" : loading ? "Loading audio…" : "Empty clip: load or record audio",
                               area, 15.0f, ShepherdColours::grayLight, juce::Justification::centred);
        return;
    }
    constexpr int columns = 316;
    std::vector<float> peaks ((size_t) columns, 0.0f);
    const double width = range.getLength() / columns;
    for (int i = 0; i < columns; ++i)
    {
        const double from = range.getStart() + i * width - audio.start;
        peaks[(size_t) i] = audio.playback->peakBetween (from / audio.playback->speed, (from + width) / audio.playback->speed);
    }
    const auto ratio = [&] (double point) { return (float) ((point - range.getStart()) / range.getLength()); };
    PushDrawing::waveform (g, peaks, area, colour, { ratio (audio.start), ratio (clipEnd) }, ShepherdColours::control);

    if (! recordedPeaks.empty() && info.length > 0.0)
        drawRecordedPeaks (g, area, [&] (double beat) { return x (audio.start + beat * audio.secondsPerBeat); }, info.length);

    const int firstBeat = (int) std::ceil (juce::jmax (0.0, (range.getStart() - audio.start) / audio.secondsPerBeat));
    const int lastBeat = (int) std::floor (juce::jmin (info.length, (range.getEnd() - audio.start) / audio.secondsPerBeat));
    for (int beat = firstBeat; beat <= lastBeat; ++beat)
    {
        const float height = beat % meter() == 0 ? 6.0f : 3.0f;
        g.setColour (ShepherdColours::grayLight);
        g.fillRect (x (audio.start + beat * audio.secondsPerBeat), area.getBottom() - height, 1.0f, height);
    }
    g.setColour (ShepherdColours::white);
    g.fillRect (x (audio.start) - 1.0f, area.getY(), 2.0f, area.getHeight());
    g.setColour (ShepherdColours::grayLight);
    g.fillRect (x (clipEnd) - 1.0f, area.getY(), 2.0f, area.getHeight());
    if (info.playing && info.length > 0.0)
    {
        g.setColour (ShepherdColours::white);
        g.fillRect (x (audio.start + std::fmod (info.playhead, info.length) * audio.secondsPerBeat) - 1.0f, area.getY(), 2.0f, area.getHeight());
    }
}
