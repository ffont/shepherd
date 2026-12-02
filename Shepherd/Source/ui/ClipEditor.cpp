/*
  ==============================================================================

    ClipEditor.cpp

  ==============================================================================
*/

#include "ClipEditor.h"

namespace
{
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
        if (step == 0.125) return "1/32";
        if (step == 0.25) return "1/16";
        if (step == 0.5) return "1/8";
        if (step == 1.0) return "1/4";
        return "Off";
    }

    juce::String noteName (int note) { return juce::MidiMessage::getMidiNoteName (note, true, true, 3); }

    bool isBlackKey (int note) { const int n = note % 12; return n == 1 || n == 3 || n == 6 || n == 8 || n == 10; }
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
    clearButton.onTap = [this] { clipAction (ACTION_ADDRESS_CLIP_CLEAR); selectNote ({}); if (notify) notify ("Cleared clip"); };
    undoButton.onTap = [this] { clipAction (ACTION_ADDRESS_CLIP_UNDO); if (notify) notify ("Undo"); };
    deleteNoteButton.onTap = [this]
    {
        if (selectedNote.isNotEmpty())
            removeNote (selectedNote);
    };
    generateButton.onTap = [this]
    {
        mode = mode == Mode::generator ? (selectedNote.isNotEmpty() ? Mode::note : Mode::clip) : Mode::generator;
        if (mode == Mode::generator && notify)
            notify ("Generator: tap the first knob to generate");
    };
    gridButton.onTap = [this] { snapIndex = (snapIndex + 1) % (int) snaps.size(); };
    closeButton.onTap = [this] { if (onClose) onClose(); };
    for (auto* button : { &playButton, &recordButton, &quantizeButton, &doubleButton, &clearButton, &undoButton,
                          &deleteNoteButton, &generateButton, &gridButton, &closeButton })
        addAndMakeVisible (button);
    addAndMakeVisible (roll);
}

void ClipEditor::setClip (int trackIndex, int sceneIndex)
{
    const bool changed = trackIndex != track || sceneIndex != scene;
    track = trackIndex;
    scene = sceneIndex;
    if (changed || ! lastState.isValid())
    {
        selectedNote.clear();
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

void ClipEditor::fitPadsToNotes()
{
    // The lowest note of the clip at the bottom, from its start
    const auto notes = ClipInfo::getNoteEvents (clipState());
    padsLowestNote = 64;
    if (! notes.empty())
    {
        padsLowestNote = 127;
        for (const auto& note : notes)
            padsLowestNote = juce::jmin (padsLowestNote, note.midiNote);
    }
    padsLowestNote = juce::jlimit (0, 120, padsLowestNote);
    padsBeatOffset = 0.0;
}

std::vector<NoteEvent> ClipEditor::notesInPad (int column, int row) const
{
    const int midiNote = padsLowestNote + (7 - row);
    const double start = padsBeatOffset + column * padStep(), end = start + padStep();
    std::vector<NoteEvent> found;
    for (const auto& note : ClipInfo::getNoteEvents (clipState()))
        if (note.midiNote == midiNote && note.timestamp >= start - 1.0e-6 && note.timestamp < end - 1.0e-6)
            found.push_back (note);
    return found;
}

std::array<std::array<BottomSheet::PadLed, 8>, 8> ClipEditor::getPads()
{
    std::array<std::array<PadLed, 8>, 8> pads {};
    const auto info = clipInfo();
    const auto trackColour = ShepherdColours::trackColour (track);
    const double step = padStep();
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
                           juce::jmax (1, (int) std::ceil (duration / step - 1.0e-6)), note.uuid == selectedNote });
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
        addNote (midiNote, padsBeatOffset + column * padStep(), padStep(), (float) juce::jlimit (1, 127, velocity) / 127.0f);
    }
    update();
}

bool ClipEditor::arrowPressed (int dx, int dy, bool shift)
{
    if (dy != 0)
    {
        padsLowestNote = juce::jlimit (0, 120, padsLowestNote + dy * (shift ? 1 : 7));
        if (notify)
            notify ("Pads: notes " + noteName (padsLowestNote) + " to " + noteName (padsLowestNote + 7));
    }
    if (dx != 0)
    {
        const double maximum = juce::jmax (0.0, length() - padStep());
        padsBeatOffset = juce::jlimit (0.0, maximum, padsBeatOffset + dx * padStep());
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
    if (name == "delete") return &clearButton;
    if (name == "record") return &recordButton;
    if (name == "clip") return &generateButton;
    return nullptr;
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
    sequencer.performAction (action, parameters);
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
    if (uuid == selectedNote)
        selectNote ({});
}

juce::String ClipEditor::addNote (int midiNote, double timestamp, double duration, float velocity)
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
    if (timestamp + duration > length())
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
    selectedNote = uuid;
    if (mode != Mode::generator)
        mode = uuid.isNotEmpty() ? Mode::note : Mode::clip;
    roll.repaint();
}

void ClipEditor::setLength (double newLength)
{
    clipAction (ACTION_ADDRESS_CLIP_SET_LENGTH, { juce::String (juce::jmax (1.0, newLength)) });
}

double ClipEditor::viewLength() const
{
    if (viewScale > 0.0)
        return viewScale;
    // Fit the clip (at least 2 bars)
    const double bars = juce::jmax (2.0, std::ceil (length() / meter()));
    return bars * meter();
}

void ClipEditor::centreViewOnNotes()
{
    if (roll.getHeight() <= 0)
        return;
    needsCentring = false;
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

void ClipEditor::generateSequence()
{
    // Random notes (Push2Controller's RandomGeneratorAlgorithm and RandomGeneratorAlgorithmPlus)
    juce::Random random;
    juce::Array<juce::var> events;
    const int numNotes = juce::jmax (1, generatorDensity + random.nextInt (5) - 2);
    for (int i = 0; i < numNotes; ++i)
    {
        auto* event = new juce::DynamicObject();
        event->setProperty ("type", (int) SequenceEventType::note);
        event->setProperty ("midiNote", 64 + random.nextInt (22));
        event->setProperty ("midiVelocity", 1.0);
        event->setProperty ("timestamp", (generatorLength - 0.5) * random.nextDouble());
        event->setProperty ("duration", algorithm == 0 ? random.nextDouble() * 1.5 + 0.01 : juce::jmax (0.1, random.nextDouble() * generatorMaxDuration));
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

void ClipEditor::update()
{
    const auto clip = clipState();
    if (! clip.isValid())
        return;
    lastState = clip;
    const auto info = ClipInfo::fromState (clip);
    if (selectedNote.isNotEmpty() && ! getNote (selectedNote).has_value())
        selectNote ({});

    const auto colour = ShepherdColours::trackColour (track);
    playButton.setLabel (info.playing || info.cuedToStop ? "Stop" : "Play");
    playButton.setLed (info.playing ? ShepherdColours::green : ShepherdColours::control, info.cuedToPlay || info.cuedToStop);
    recordButton.setLed (info.recording ? ShepherdColours::red : ShepherdColours::control, info.cuedToRecord || info.cuedToStopRecording);
    quantizeButton.setLabel ("Quantize\n" + quantizationLabel (info.quantizationStep));
    gridButton.setLabel ("Grid\n" + snapLabel (snapStep()));
    deleteNoteButton.setEnabledLook (selectedNote.isNotEmpty());
    generateButton.setLed (mode == Mode::generator ? colour.darker (0.3f) : ShepherdColours::control);
    roll.repaint();
    repaint (getLocalBounds().removeFromTop (44));
}

std::array<PushDisplay::KnobInfo, 8> ClipEditor::getKnobs()
{
    const auto info = clipInfo();
    const auto colour = ShepherdColours::trackColour (track);
    if (mode == Mode::generator)
    {
        std::array<PushDisplay::KnobInfo, 8> knobs {{
            { "ALGORITHM", algorithm == 0 ? "Rnd" : "Rnd+", colour },
            { "LENGTH", juce::String (generatorLength, 1) },
            { "DENSITY", juce::String (generatorDensity) },
        }};
        if (algorithm == 1)
            knobs[3] = { "MAX DUR", juce::String (generatorMaxDuration, 3) };
        knobs[7] = { "GENERATE", "Tap knob 1", ShepherdColours::orange };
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
                {},
                { "VIEW", noteName (lowestNote) + "+" },
            }};
        }
    }
    return {{
        { "CLIP", juce::String (track + 1) + "-" + juce::String (scene + 1), colour },
        { "LENGTH", juce::String (info.length, 1), colour, (float) juce::jmin (1.0, info.length / 64.0) },
        { "QUANTIZATION", quantizationLabel (info.quantizationStep) },
        { "BPM MULTIPLIER", juce::String (info.bpmMultiplier, 3) },
        { "VIEW SCALE", juce::String (viewLength(), 1) + (viewScale > 0.0 ? "" : " (fit)") },
        { "GRID", snapLabel (snapStep()), colour, (float) snapIndex / (float) (snaps.size() - 1) },
        {},
        { "VIEW", noteName (lowestNote) + "+", colour, (float) lowestNote / 127.0f },
    }};
}

void ClipEditor::knobIncrement (int knob, int increment)
{
    if (knob == 7 && mode != Mode::generator)
    {
        lowestNote = juce::jlimit (0, juce::jmax (0, 128 - roll.numVisibleRows()), lowestNote + increment);
        roll.repaint();
        return;
    }
    if (mode == Mode::generator)
    {
        switch (knob)
        {
            case 0: algorithm = (algorithm + 1) % 2; break;
            case 1: generatorLength = juce::jlimit (1.0, 32.0, generatorLength + increment); break;
            case 2: generatorDensity = juce::jlimit (1, 15, generatorDensity + increment); break;
            case 3: if (algorithm == 1) generatorMaxDuration = juce::jlimit (0.1, 10.0, generatorMaxDuration + 0.125 * increment); break;
            default: break;
        }
        return;
    }
    if (mode == Mode::note)
    {
        const auto note = getNote (selectedNote);
        if (! note.has_value())
            return;
        juce::DynamicObject::Ptr properties = new juce::DynamicObject();
        const double step = snapStep() > 0.0 ? snapStep() : 0.25;
        switch (knob)
        {
            case 0: properties->setProperty ("midiNote", juce::jlimit (0, 127, note->midiNote + increment)); break;
            case 1:
            {
                double start = std::round ((note->timestamp + increment * step) * 1000.0) / 1000.0;
                start = juce::jlimit (0.0, length(), start);
                if (start >= length())
                    start = 0.0;
                properties->setProperty ("timestamp", start);
                break;
            }
            case 2: properties->setProperty ("duration", juce::jmax (0.05, std::round ((note->duration + increment * step * 0.5) * 1000.0) / 1000.0)); break;
            case 3: properties->setProperty ("utime", note->uTime + increment * 0.005); break;
            case 4: properties->setProperty ("chance", juce::jlimit (0.0f, 1.0f, note->chance + 0.05f * (float) increment)); break;
            case 5: properties->setProperty ("midiVelocity", juce::jlimit (1.0f / 127.0f, 1.0f, note->velocity + 2.0f * (float) increment / 127.0f)); break;
            default: return;
        }
        editNote (selectedNote, properties);
        return;
    }
    const auto info = clipInfo();
    switch (knob)
    {
        case 0:
        {
            // Another clip of the track
            const auto clips = ShepherdModel::getClips (ShepherdModel::getTracks (sequencer.getState())[(size_t) track]);
            setClip (track, juce::jlimit (0, juce::jmax (0, (int) clips.size() - 1), scene + increment));
            break;
        }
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
        case 4: viewScale = juce::jlimit (1.0, 128.0, viewLength() + increment); break;
        case 5: snapIndex = juce::jlimit (0, (int) snaps.size() - 1, snapIndex + increment); break;
        default: break;
    }
    roll.repaint();
}

void ClipEditor::knobTapped (int knob)
{
    if (mode == Mode::generator && (knob == 0 || knob == 7))
        generateSequence();
    else if (mode == Mode::clip && knob == 0)
        clipAction (ACTION_ADDRESS_CLIP_PLAY_STOP);
    else if (mode == Mode::clip && knob == 4)
        viewScale = 0.0;  // Fit the clip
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
    header.removeFromRight (10);
    const std::array<LedButton*, 9> buttons { &playButton, &recordButton, &quantizeButton, &doubleButton, &clearButton,
                                              &undoButton, &deleteNoteButton, &generateButton, &gridButton };
    const int width = juce::jmin (100, header.getWidth() / (int) buttons.size());
    for (auto* button : buttons)
        button->setBounds (header.removeFromLeft (width).reduced (2, 0));
    roll.setBounds (b);
    if (needsCentring)
        centreViewOnNotes();
}

//==============================================================================
// PianoRoll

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
    return (float) getHeight() - (float) (note - owner.lowestNote + 1) * rowHeight;
}

int ClipEditor::PianoRoll::noteForY (float y) const
{
    return owner.lowestNote + (int) std::floor (((float) getHeight() - y) / rowHeight);
}

juce::Rectangle<float> ClipEditor::PianoRoll::noteBounds (const NoteEvent& note) const
{
    const float x1 = xForBeat (note.timestamp), x2 = juce::jmax (x1 + 4.0f, xForBeat (note.end()));
    return { x1, yForNote (note.midiNote) + 1.0f, x2 - x1, rowHeight - 2.0f };
}

const NoteEvent* ClipEditor::PianoRoll::noteAt (juce::Point<float> position) const
{
    static thread_local std::vector<NoteEvent> notes;
    notes = ClipInfo::getNoteEvents (owner.clipState());
    // The selected note first, then the others (the last drawn is on top)
    for (const auto& note : notes)
        if (note.uuid == owner.selectedNote && noteBounds (note).expanded (2.0f, 0.0f).contains (position))
            return &note;
    for (auto it = notes.rbegin(); it != notes.rend(); ++it)
        if (noteBounds (*it).expanded (2.0f, 0.0f).contains (position))
            return &(*it);
    return nullptr;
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

    // Rows (black keys darker) and the keyboard
    for (int note = owner.lowestNote; note < owner.lowestNote + numVisibleRows() && note < 128; ++note)
    {
        const float y = yForNote (note);
        g.setColour (isBlackKey (note) ? juce::Colour (0xff141414) : juce::Colour (0xff1e1e1e));
        g.fillRect (area.getX(), y, area.getWidth(), rowHeight);
        g.setColour (isBlackKey (note) ? juce::Colour (0xff202020) : juce::Colour (0xffd8d8d8));
        g.fillRect (0.0f, y, keyboardWidth - 2.0f, rowHeight - 1.0f);
        if (note % 12 == 0)
        {
            g.setColour (ShepherdColours::black);
            g.setFont (juce::Font (juce::FontOptions (11.0f)));
            g.drawText (noteName (note), juce::Rectangle<float> (2.0f, y, keyboardWidth - 6.0f, rowHeight), juce::Justification::centredRight);
            g.setColour (juce::Colour (0xff2c2c2c));
            g.drawHorizontalLine ((int) (y + rowHeight) - 1, area.getX(), area.getRight());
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
        if (bar)
        {
            g.setColour (ShepherdColours::dimText);
            g.setFont (juce::Font (juce::FontOptions (11.0f)));
            g.drawText (juce::String ((int) beat / meter + 1), juce::Rectangle<float> (xForBeat (beat) + 3.0f, 2.0f, 30.0f, 12.0f), juce::Justification::centredLeft);
        }
    }

    // After the end of the clip: shaded
    if (info.length < viewEnd)
    {
        const float x = juce::jmax (area.getX(), xForBeat (info.length));
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (x, area.getY(), area.getRight(), area.getBottom()));
        g.setColour (colour);
        g.drawVerticalLine ((int) x, area.getY(), area.getBottom());
    }

    // Notes (velocity: opacity; chance below 100%: outlined)
    {
        juce::Graphics::ScopedSaveState saved (g);
        g.reduceClipRegion (area.toNearestInt());
        for (const auto& note : ClipInfo::getNoteEvents (clip))
        {
            const auto bounds = noteBounds (note);
            const bool selected = note.uuid == owner.selectedNote;
            const bool outside = note.timestamp >= info.length;
            auto noteColour = outside ? ShepherdColours::grayDark : colour;
            noteColour = noteColour.withAlpha (0.45f + 0.55f * note.velocity);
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
                // Handles to change the start and the end
                g.fillRect (bounds.withWidth (3.0f).reduced (0.0f, 3.0f));
                g.fillRect (bounds.withLeft (bounds.getRight() - 3.0f).reduced (0.0f, 3.0f));
            }
        }
    }

    // Playhead
    if (info.playing && info.length > 0.0)
    {
        const float x = xForBeat (info.playhead);
        if (x >= area.getX() && x <= area.getRight())
        {
            g.setColour (ShepherdColours::white);
            g.fillRect (x - 1.0f, area.getY(), 2.0f, area.getHeight());
        }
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
    if (e.position.x < keyboardWidth)
        return;
    if (const auto* note = noteAt (e.position))
    {
        dragNote = *note;
        tappedSelectedNote = note->uuid == owner.selectedNote ? note->uuid : juce::String();
        const auto bounds = noteBounds (*note);
        const float edge = juce::jmin (edgeWidth, bounds.getWidth() / 3.0f);
        drag = e.position.x >= bounds.getRight() - edge ? Drag::resizeEnd
             : e.position.x <= bounds.getX() + edge ? Drag::resizeStart : Drag::move;
        owner.selectNote (note->uuid);
    }
}

void ClipEditor::PianoRoll::mouseDrag (const juce::MouseEvent& e)
{
    if (e.getDistanceFromDragStart() > 3)
        dragged = true;
    if (! dragged)
        return;
    const double beatsPerPixel = owner.viewLength() / (double) rollArea().getWidth();
    const double deltaBeats = (double) e.getOffsetFromDragStart().x * beatsPerPixel;
    const int deltaRows = (int) std::round ((float) -e.getOffsetFromDragStart().y / rowHeight);
    const double minDuration = owner.snapStep() > 0.0 ? owner.snapStep() : 0.05;
    juce::DynamicObject::Ptr properties = new juce::DynamicObject();
    const auto current = owner.getNote (dragNote.uuid);
    switch (drag)
    {
        case Drag::scroll:
            owner.viewStart = juce::jmax (0.0, dragViewStart - deltaBeats);
            owner.lowestNote = juce::jlimit (0, juce::jmax (0, 128 - numVisibleRows()), dragLowestNote + deltaRows);
            repaint();
            return;
        case Drag::move:
        {
            const double start = juce::jmax (0.0, owner.snap (dragNote.timestamp + deltaBeats));
            const int note = juce::jlimit (0, 127, dragNote.midiNote + deltaRows);
            if (current.has_value() && (current->timestamp != start || current->midiNote != note))
            {
                properties->setProperty ("timestamp", start);
                properties->setProperty ("midiNote", note);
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
    const auto finishedDrag = drag;
    drag = Drag::none;
    if (dragged)
    {
        // Moving a note beyond the end of the clip makes the clip longer
        if (finishedDrag != Drag::scroll)
            if (const auto note = owner.getNote (dragNote.uuid))
                if (note->end() > owner.length() && note->timestamp < owner.viewStart + owner.viewLength())
                    owner.setLength (std::ceil (note->end() / owner.meter()) * owner.meter());
        return;
    }
    if (finishedDrag != Drag::scroll && finishedDrag != Drag::none && e.getNumberOfClicks() == 1 && dragNote.uuid == tappedSelectedNote)
    {
        // Tap on the selected note: unselect it
        owner.selectNote ({});
        return;
    }
    if (finishedDrag == Drag::scroll && e.position.x >= keyboardWidth)
    {
        // Tap on an empty cell: a new note of the grid's length
        const double step = owner.snapStep() > 0.0 ? owner.snapStep() : 0.25;
        const double start = juce::jmax (0.0, owner.snapStep() > 0.0 ? std::floor (beatForX (e.position.x) / step) * step : beatForX (e.position.x));
        const int note = juce::jlimit (0, 127, noteForY (e.position.y));
        lastAddedNote = owner.addNote (note, start, step, owner.lastVelocity);
        owner.selectNote (lastAddedNote);
    }
}

void ClipEditor::PianoRoll::mouseDoubleClick (const juce::MouseEvent& e)
{
    // Double tap on a note: delete it
    if (const auto* note = noteAt (e.position))
        if (note->uuid != lastAddedNote)
            owner.removeNote (note->uuid);
}

void ClipEditor::PianoRoll::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    const float sign = wheel.isReversed ? -1.0f : 1.0f;
    owner.viewStart = juce::jmax (0.0, owner.viewStart - (double) (wheel.deltaX * sign) * owner.viewLength() * 0.5);
    owner.lowestNote = juce::jlimit (0, juce::jmax (0, 128 - numVisibleRows()), owner.lowestNote + juce::roundToInt (wheel.deltaY * sign * 20.0f));
    repaint();
}

void ClipEditor::PianoRoll::mouseMagnify (const juce::MouseEvent& e, float scaleFactor)
{
    // Zoom in time around the pinch position
    const double anchor = beatForX (e.position.x);
    const double newLength = juce::jlimit (1.0, 128.0, owner.viewLength() / (double) scaleFactor);
    const double fraction = (anchor - owner.viewStart) / owner.viewLength();
    owner.viewScale = newLength;
    owner.viewStart = juce::jmax (0.0, anchor - fraction * newLength);
    repaint();
}
