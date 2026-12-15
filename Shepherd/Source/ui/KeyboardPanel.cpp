/*
  ==============================================================================

    KeyboardPanel.cpp

  ==============================================================================
*/

#include "KeyboardPanel.h"
#include "PadLayouts.h"
#include "../MpeConverter.h"
#include <bitset>

namespace
{
    const juce::Colour playingColour = ShepherdColours::green;  // As the Push 2 pads (NOTE_ON_COLOR)
}

//==============================================================================
/** The piano keyboard, with the notes being played (by the track) shown. */
class KeyboardPanel::Keyboard : public juce::MidiKeyboardComponent
{
public:
    Keyboard (KeyboardPanel& ownerToUse, juce::MidiKeyboardState& state)
        : juce::MidiKeyboardComponent (state, horizontalKeyboard), owner (ownerToUse), keyboardState (state) {}

    std::bitset<128> playing;

    // Each touch plays the key where it started; dragging it up gives pressure (polyphonic aftertouch). Dragging it
    // left or right plays the keys it slides onto (glissando), or with MPE bends its note
    void mouseDown (const juce::MouseEvent& e) override
    {
        const auto noteAndVelocity = getNoteAndVelocityAtPosition (e.position);
        if (noteAndVelocity.note < 0)
            return;
        touches[e.source.getIndex()] = { noteAndVelocity.note, e.position };
        owner.resetExpression (noteAndVelocity.note);
        keyboardState.noteOn (KeyboardPanel::midiChannel, noteAndVelocity.note, noteAndVelocity.velocity);  // Plays it (handleNoteOn)
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        const auto it = touches.find (e.source.getIndex());
        if (it == touches.end())
            return;
        if (! owner.mpe)
        {
            // Glissando: the key under the finger plays instead
            const auto under = getNoteAndVelocityAtPosition (e.position);
            if (under.note >= 0 && under.note != it->second.note)
            {
                keyboardState.noteOff (KeyboardPanel::midiChannel, it->second.note, 0.0f);
                it->second = { under.note, e.position };
                keyboardState.noteOn (KeyboardPanel::midiChannel, under.note, under.velocity);
                return;
            }
        }
        const auto& touch = it->second;
        // Bend (MPE): to the pitch of the key under the finger (after a few pixels, so that a press doesn't bend)
        const float dx = e.position.x - touch.start.x;
        const float deadZone = 8.0f;
        double semitones = 0.0;
        if (owner.mpe && std::abs (dx) > deadZone)
        {
            const float x = touch.start.x + (dx > 0 ? dx - deadZone : dx + deadZone);
            semitones = continuousNoteAt (x) - continuousNoteAt (touch.start.x);
        }
        // Pressure: dragging up (half the key's length up is full pressure)
        const float up = touch.start.y - e.position.y;
        const int pressure = juce::jlimit (0, 127, juce::roundToInt (up / ((float) getHeight() * 0.5f) * 127.0f));
        owner.sendExpression (touch.note, owner.mpe ? NoteExpression::pitchBendForSemitones (semitones) : -1, pressure, -1);
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        const auto it = touches.find (e.source.getIndex());
        if (it == touches.end())
            return;
        const int note = it->second.note;
        touches.erase (it);
        keyboardState.noteOff (KeyboardPanel::midiChannel, note, 0.0f);
    }

    void releaseTouches()
    {
        for (const auto& touch : touches)
            keyboardState.noteOff (KeyboardPanel::midiChannel, touch.second.note, 0.0f);
        touches.clear();
    }

private:
    /** The note at a horizontal position, with fractions between the centres of the keys of consecutive semitones. */
    double continuousNoteAt (float x) const
    {
        const int low = getRangeStart(), high = getRangeEnd();
        auto centre = [this] (int note) { return getRectangleForKey (note).getCentreX(); };
        if (x <= centre (low))
            return low;
        for (int note = low; note < high; ++note)
        {
            const float a = centre (note), b = centre (note + 1);
            if (x <= b)
                return note + (b > a ? (x - a) / (b - a) : 0.0f);
        }
        return high;
    }

    struct Touch { int note; juce::Point<float> start; };
    KeyboardPanel& owner;
    juce::MidiKeyboardState& keyboardState;
    std::map<int, Touch> touches;  // Mouse source -> its key

    void drawWhiteNote (int note, juce::Graphics& g, juce::Rectangle<float> area, bool isDown, bool isOver, juce::Colour lineColour, juce::Colour textColour) override
    {
        juce::MidiKeyboardComponent::drawWhiteNote (note, g, area, isDown, isOver, lineColour, textColour);
        if (playing[(size_t) note] && ! isDown)
        {
            g.setColour (playingColour.withAlpha (0.7f));
            g.fillRect (area.reduced (1.0f, 0.0f));  // The whole key
        }
    }

    void drawBlackNote (int note, juce::Graphics& g, juce::Rectangle<float> area, bool isDown, bool isOver, juce::Colour fill) override
    {
        juce::MidiKeyboardComponent::drawBlackNote (note, g, area, isDown, isOver, fill);
        if (playing[(size_t) note] && ! isDown)
        {
            g.setColour (playingColour);
            g.fillRect (area);  // The whole key
        }
    }
};

//==============================================================================
/** A grid of pads (4x4, or 8 rows of melodic pads) playing notes: several at once (each touch plays the pad where it started), the velocity
    from where the pad is touched (stronger towards the bottom). */
class KeyboardPanel::Pads : public juce::Component
{
public:
    explicit Pads (KeyboardPanel& ownerToUse) : owner (ownerToUse) {}

    int columns = 16, rows = 8;
    std::bitset<128> playing;
    juce::Colour trackColour = ShepherdColours::orange;

    std::function<void (int note, float velocity)> onNoteOn;
    std::function<void (int note)> onNoteOff;

    /** Releases the pads being pressed. */
    void releaseAll()
    {
        for (const auto& touch : touches)
            if (onNoteOff)
                onNoteOff (touch.second.note);
        touches.clear();
        repaint();
    }

    /** The pads' size: square, as big as they fit. */
    juce::Point<float> padSize() const
    {
        const auto bounds = getLocalBounds().toFloat();
        const float size = juce::jmin (bounds.getHeight() / (float) rows, bounds.getWidth() / (float) columns);
        return { size, size };
    }

    juce::Rectangle<float> gridArea() const
    {
        // Centred
        const auto pad = padSize();
        return juce::Rectangle<float> (pad.x * (float) columns, pad.y * (float) rows).withCentre (getLocalBounds().toFloat().getCentre());
    }

    void paint (juce::Graphics& g) override
    {
        const auto area = gridArea();
        const auto size = padSize();
        const bool drums = columns == 4;
        std::set<int> pressed;
        for (const auto& touch : touches)
            pressed.insert (touch.second.note);
        for (int row = 0; row < rows; ++row)
        {
            for (int column = 0; column < columns; ++column)
            {
                const int rowFromBottom = rows - 1 - row;
                const int note = owner.padNote (column, rowFromBottom);
                const auto pad = juce::Rectangle<float> (area.getX() + size.x * (float) column, area.getY() + size.y * (float) row, size.x, size.y).reduced (3.0f);
                if (! juce::isPositiveAndBelow (note, 128))
                {
                    g.setColour (ShepherdColours::black);
                    g.fillRoundedRectangle (pad, 4.0f);
                    continue;
                }
                juce::Colour colour;
                if (drums)
                {
                    colour = ShepherdColours::darker1 (trackColour);
                }
                else
                {
                    const auto kind = PadLayouts::melodicKind (note, owner.melodicRoot, owner.scaleIndex);
                    colour = kind == PadLayouts::Kind::root ? trackColour : kind == PadLayouts::Kind::inScale ? juce::Colour (0xffd0d0d0) : ShepherdColours::panel;
                }
                if (playing[(size_t) note] || pressed.count (note) > 0)
                    colour = playingColour;
                g.setColour (colour);
                g.fillRoundedRectangle (pad, 4.0f);
                g.setColour (pressed.count (note) > 0 ? ShepherdColours::white : ShepherdColours::control);
                g.drawRoundedRectangle (pad, 4.0f, pressed.count (note) > 0 ? 2.0f : 1.0f);
                // Note names: on all the drum pads, on the root notes of the melodic pads
                const bool showName = drums || PadLayouts::melodicKind (note, owner.melodicRoot, owner.scaleIndex) == PadLayouts::Kind::root;
                if (showName && size.x >= 34.0f)
                {
                    g.setColour (colour.getPerceivedBrightness() > 0.6f ? ShepherdColours::black : ShepherdColours::white);
                    g.setFont (juce::Font (juce::FontOptions (juce::jlimit (9.0f, 15.0f, size.x * 0.2f))));
                    g.drawText (drums ? juce::String (note) + " " + MidiNoteNames::name (note) : MidiNoteNames::name (note),
                                pad.reduced (4.0f, 3.0f), juce::Justification::bottomLeft, false);
                }
            }
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const auto area = gridArea();
        if (! area.contains (e.position))
            return;
        const auto size = padSize();
        const int column = juce::jlimit (0, columns - 1, (int) ((e.position.x - area.getX()) / size.x));
        const int row = juce::jlimit (0, rows - 1, (int) ((e.position.y - area.getY()) / size.y));
        const int note = owner.padNote (column, rows - 1 - row);
        if (! juce::isPositiveAndBelow (note, 128))
            return;
        const auto pad = juce::Rectangle<float> (area.getX() + size.x * (float) column, area.getY() + size.y * (float) row, size.x, size.y);
        touches[e.source.getIndex()] = { note, pad, e.position };
        float velocity = 0.0f;
        if (owner.mpe && columns == 4)
        {
            // MPE 4x4: slide and pressure from where the pad is touched (before the note on: its initial expression)
            owner.resetExpression (note);
            sendPadExpression (touches[e.source.getIndex()], e.position);
            velocity = 0.8f;
        }
        else
        {
            // Velocity from where the pad is touched (0.3 at the top to 1 at the bottom)
            if (owner.mpe)
                owner.resetExpression (note);
            velocity = juce::jlimit (0.3f, 1.0f, 0.3f + 0.7f * (e.position.y - pad.getY()) / size.y);
        }
        if (onNoteOn)
            onNoteOn (note, velocity);
        repaint();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        const auto it = touches.find (e.source.getIndex());
        if (it == touches.end())
            return;
        if (! owner.mpe)
        {
            // Glissando: the pad under the finger plays instead
            const auto area = gridArea();
            if (! area.contains (e.position))
                return;
            const auto size = padSize();
            const int column = juce::jlimit (0, columns - 1, (int) ((e.position.x - area.getX()) / size.x));
            const int row = juce::jlimit (0, rows - 1, (int) ((e.position.y - area.getY()) / size.y));
            const int note = owner.padNote (column, rows - 1 - row);
            if (! juce::isPositiveAndBelow (note, 128) || note == it->second.note)
                return;
            const auto pad = juce::Rectangle<float> (area.getX() + size.x * (float) column, area.getY() + size.y * (float) row, size.x, size.y);
            if (onNoteOff)
                onNoteOff (it->second.note);
            it->second = { note, pad, e.position };
            if (onNoteOn)
                onNoteOn (note, juce::jlimit (0.3f, 1.0f, 0.3f + 0.7f * (e.position.y - pad.getY()) / size.y));
            repaint();
            return;
        }
        if (columns == 4)
        {
            sendPadExpression (it->second, e.position);
        }
        else
        {
            // Grid: bend to the pitch of the pad under the finger (columns are semitones), after a few pixels
            const float dx = e.position.x - it->second.start.x;
            const float deadZone = 8.0f;
            const float moved = std::abs (dx) > deadZone ? (dx > 0 ? dx - deadZone : dx + deadZone) : 0.0f;
            owner.sendExpression (it->second.note, NoteExpression::pitchBendForSemitones (moved / padSize().x), -1, -1);
        }
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        const auto it = touches.find (e.source.getIndex());
        if (it == touches.end())
            return;
        const int note = it->second.note;
        touches.erase (it);
        if (onNoteOff)
            onNoteOff (note);
        repaint();
    }

private:
    struct Touch { int note; juce::Rectangle<float> pad; juce::Point<float> start; };

    void sendPadExpression (const Touch& touch, juce::Point<float> position)
    {
        // Slide (timbre): bottom to top; pressure: left to right (within the pad, also beyond its edges: the ends)
        const float x = juce::jlimit (0.0f, 1.0f, (position.x - touch.pad.getX()) / touch.pad.getWidth());
        const float y = juce::jlimit (0.0f, 1.0f, (touch.pad.getBottom() - position.y) / touch.pad.getHeight());
        owner.sendExpression (touch.note, -1, juce::roundToInt (x * 127.0f), juce::roundToInt (y * 127.0f));
    }

    KeyboardPanel& owner;
    std::map<int, Touch> touches;  // Mouse source -> its pad
};

//==============================================================================

KeyboardPanel::KeyboardPanel (Layout initialLayout, bool initialMpe)
{
    keyboard = std::make_unique<Keyboard> (*this, keyboardState);
    keyboardState.addListener (this);
    keyboard->setMidiChannel (midiChannel);
    keyboard->setVelocity (0.8f, true);  // From where the key is touched
    keyboard->setScrollButtonsVisible (false);
    keyboard->setWantsKeyboardFocus (false);
    keyboard->setColour (juce::MidiKeyboardComponent::whiteNoteColourId, juce::Colour (0xffe8e8e8));
    keyboard->setColour (juce::MidiKeyboardComponent::blackNoteColourId, ShepherdColours::panel);
    keyboard->setColour (juce::MidiKeyboardComponent::keySeparatorLineColourId, ShepherdColours::grayDark);
    keyboard->setColour (juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, juce::Colours::transparentBlack);
    keyboard->setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, ShepherdColours::orange.withAlpha (0.85f));
    keyboard->setColour (juce::MidiKeyboardComponent::shadowColourId, juce::Colours::transparentBlack);
    keyboard->setColour (juce::MidiKeyboardComponent::upDownButtonBackgroundColourId, ShepherdColours::control);
    addChildComponent (*keyboard);

    pads = std::make_unique<Pads> (*this);
    pads->onNoteOn = [this] (int note, float velocity) { noteOn (note, velocity); };
    pads->onNoteOff = [this] (int note) { noteOff (note); };
    addChildComponent (*pads);

    layoutButton.onTap = [this]
    {
        setLayout (layout == Layout::keys ? Layout::pads4x4 : layout == Layout::pads4x4 ? Layout::pads16x8 : Layout::keys);
    };
    octaveDownButton.onTap = [this] { octave (-1); };
    octaveUpButton.onTap = [this] { octave (1); };
    rootButton.onTap = [this] { allNotesOff(); melodicRoot = juce::jlimit (0, 127 - 39, melodicRoot + 1); updateLabels(); };
    rootButton.onLongPress = [this] { allNotesOff(); melodicRoot = juce::jlimit (0, 127 - 39, melodicRoot - 1); updateLabels(); };
    scaleButton.onTap = [this] { scaleIndex = (scaleIndex + 1) % (int) PadScales::all().size(); updateLabels(); };
    mpeButton.onTap = [this]
    {
        setMpe (! mpe);
        if (onMpeChanged)
            onMpeChanged (mpe);
    };
    for (auto* button : { &layoutButton, &octaveDownButton, &octaveUpButton, &rootButton, &scaleButton, &mpeButton })
        addAndMakeVisible (button);
    rangeLabel.setJustificationType (juce::Justification::centred);
    rangeLabel.setColour (juce::Label::textColourId, ShepherdColours::white);
    rangeLabel.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
    rangeLabel.setMinimumHorizontalScale (0.6f);
    rangeLabel.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (rangeLabel);

    layout = initialLayout;
    setLayout (initialLayout);
    setMpe (initialMpe);
    keyboard->setAvailableRange (keysOctave * 12, 127);
    updateLabels();
}

KeyboardPanel::~KeyboardPanel()
{
    allNotesOff();
    keyboardState.removeListener (this);
}

void KeyboardPanel::allNotesOff()
{
    if (keyboard != nullptr)
        keyboard->releaseTouches();
    keyboardState.allNotesOff (midiChannel);
    if (pads != nullptr)
        pads->releaseAll();
}

void KeyboardPanel::setLayout (Layout newLayout)
{
    const bool changed = newLayout != layout;
    allNotesOff();
    layout = newLayout;
    keyboard->setVisible (layout == Layout::keys);
    pads->setVisible (layout != Layout::keys);
    pads->columns = layout == Layout::pads4x4 ? 4 : 16;
    pads->rows = layout == Layout::pads4x4 ? 4 : 8;
    rootButton.setVisible (layout == Layout::pads16x8);
    scaleButton.setVisible (layout == Layout::pads16x8);
    layoutButton.setLabel (layout == Layout::keys ? "Keys" : layout == Layout::pads4x4 ? "4x4" : "Grid");
    layoutButton.setLed (ShepherdColours::grayLight.darker (0.4f));
    updateLabels();
    resized();
    if (changed && onLayoutChanged)
        onLayoutChanged();
}

int KeyboardPanel::getPreferredHeight (int windowHeight, int maximumHeight) const
{
    // Pads big enough for fingers (about 1.5 times the size they had when the panel shared the window with the grid)
    int height = 200;
    switch (layout)
    {
        case Layout::keys:     height = juce::jlimit (140, 220, windowHeight * 22 / 100); break;
        case Layout::pads4x4:  height = 4 * juce::jlimit (80, 110, windowHeight * 115 / 1000) + 16; break;
        case Layout::pads16x8: height = 8 * juce::jlimit (60, 90, windowHeight * 9 / 100) + 16; break;
    }
    return juce::jmin (height, maximumHeight);
}

void KeyboardPanel::setPlayingNotes (juce::Colour trackColour, std::function<bool (int)> isNotePlaying)
{
    std::bitset<128> playing;
    for (int note = 0; note < 128; ++note)
        playing[(size_t) note] = isNotePlaying (note);
    if (playing != keyboard->playing)
    {
        keyboard->playing = playing;
        keyboard->repaint();
    }
    if (playing != pads->playing || trackColour != pads->trackColour)
    {
        pads->playing = playing;
        pads->trackColour = trackColour;
        pads->repaint();
    }
}

void KeyboardPanel::setMpe (bool shouldBeMpe)
{
    allNotesOff();  // The touches being played change how they play
    mpe = shouldBeMpe;
    mpeButton.setLed (mpe ? ShepherdColours::orange : ShepherdColours::control);
    mpeButton.setLabelColour (mpe ? ShepherdColours::black : ShepherdColours::white);
}

void KeyboardPanel::resetExpression (int note)
{
    sentExpression[(size_t) note] = {};
}

void KeyboardPanel::sendExpression (int note, int pitchBend, int pressure, int timbre)
{
    if (! onMidiMessage || ! juce::isPositiveAndBelow (note, 128))
        return;
    auto& sent = sentExpression[(size_t) note];
    if (pitchBend >= 0 && pitchBend != sent.pitchBend)
    {
        sent.pitchBend = pitchBend;
        onMidiMessage (NoteExpression::make (NoteExpression::pitchBend, note, pitchBend));
    }
    if (pressure >= 0 && pressure != sent.pressure)
    {
        sent.pressure = pressure;
        onMidiMessage (juce::MidiMessage::aftertouchChange (midiChannel, note, pressure));
    }
    if (timbre >= 0 && timbre != sent.timbre)
    {
        sent.timbre = timbre;
        onMidiMessage (NoteExpression::make (NoteExpression::timbre, note, timbre << 7));
    }
}

int KeyboardPanel::padNote (int column, int rowFromBottom) const
{
    if (layout == Layout::pads4x4)
        return PadLayouts::drumNote (drumBankStart, column, rowFromBottom);
    return PadLayouts::melodicNote (melodicRoot, column, rowFromBottom);
}

void KeyboardPanel::octave (int direction)
{
    // The notes change: release the ones being played so that no note stays on
    allNotesOff();
    switch (layout)
    {
        case Layout::keys:
            keysOctave = juce::jlimit (0, 9, keysOctave + direction);
            // The keys start at the octave's C (without scroll buttons the keyboard starts at the start of its range)
            keyboard->setAvailableRange (keysOctave * 12, 127);
            break;
        case Layout::pads4x4: drumBankStart = juce::jlimit (0, 112, drumBankStart + 16 * direction); break;
        case Layout::pads16x8: melodicRoot = juce::jlimit (0, 127 - 39, melodicRoot + 12 * direction); break;
    }
    updateLabels();
}

void KeyboardPanel::updateLabels()
{
    juce::String text;
    bool canGoDown = true, canGoUp = true;
    switch (layout)
    {
        case Layout::keys:
            text = MidiNoteNames::name (keysOctave * 12);  // Note 60 is C3, as in the clip editor
            canGoDown = keysOctave > 0;
            canGoUp = keysOctave < 9;
            break;
        case Layout::pads4x4:
            text = juce::String (drumBankStart) + "-" + juce::String (drumBankStart + 15);
            canGoDown = drumBankStart > 0;
            canGoUp = drumBankStart < 112;
            break;
        case Layout::pads16x8:
            text = MidiNoteNames::pitchClass (melodicRoot) + " " + PadScales::all()[(size_t) scaleIndex].name + "\n" + MidiNoteNames::name (melodicRoot);
            canGoDown = melodicRoot >= 12;
            canGoUp = melodicRoot + 12 <= 127 - 39;
            break;
    }
    rangeLabel.setText (text, juce::dontSendNotification);
    octaveDownButton.setEnabledLook (canGoDown);
    octaveUpButton.setEnabledLook (canGoUp);
    scaleButton.setLabel ("Scale");
    if (pads != nullptr)
        pads->repaint();
}

void KeyboardPanel::handleNoteOn (juce::MidiKeyboardState*, int channel, int note, float velocity)
{
    if (onMidiMessage)
        onMidiMessage (juce::MidiMessage::noteOn (channel, note, velocity));
}

void KeyboardPanel::handleNoteOff (juce::MidiKeyboardState*, int channel, int note, float velocity)
{
    if (onMidiMessage)
        onMidiMessage (juce::MidiMessage::noteOff (channel, note, velocity));
}

void KeyboardPanel::paint (juce::Graphics& g)
{
    g.setColour (ShepherdColours::panel.darker (0.3f));
    g.fillRoundedRectangle (getLocalBounds().toFloat().withTrimmedBottom (-8.0f), 10.0f);
    g.setColour (ShepherdColours::control);
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f).withTrimmedBottom (-8.0f), 10.0f, 1.0f);
}

void KeyboardPanel::resized()
{
    auto b = getLocalBounds().reduced (8);
    // Controls on the left: layout, octave up, the range, octave down (and root and scale in the melodic pads)
    auto controls = b.removeFromLeft (juce::jlimit (64, 90, b.getWidth() / 12));
    b.removeFromLeft (8);
    const bool melodic = layout == Layout::pads16x8;
    const int numButtons = melodic ? 6 : 4;
    const int labelHeight = melodic ? 36 : 24;
    const int buttonHeight = juce::jmin (60, (controls.getHeight() - labelHeight - 4 * numButtons) / numButtons);
    layoutButton.setBounds (controls.removeFromTop (buttonHeight));
    controls.removeFromTop (4);
    octaveUpButton.setBounds (controls.removeFromTop (buttonHeight));
    controls.removeFromTop (4);
    rangeLabel.setBounds (controls.removeFromTop (labelHeight));
    controls.removeFromTop (4);
    octaveDownButton.setBounds (controls.removeFromTop (buttonHeight));
    controls.removeFromTop (4);
    if (melodic)
    {
        rootButton.setBounds (controls.removeFromTop (buttonHeight));
        controls.removeFromTop (4);
        scaleButton.setBounds (controls.removeFromTop (buttonHeight));
        controls.removeFromTop (4);
    }
    mpeButton.setBounds (controls.removeFromTop (buttonHeight));

    // About two and a half octaves on a Mac, two on an iPad (wider keys, for fingers), from the lowest C
    keyboard->setBounds (b);
   #if JUCE_IOS
    keyboard->setKeyWidth (juce::jlimit (44.0f, 84.0f, (float) b.getWidth() / 14.0f));
   #else
    keyboard->setKeyWidth (juce::jlimit (30.0f, 64.0f, (float) b.getWidth() / 17.0f));
   #endif
    pads->setBounds (b);
    if (melodic)
    {
        // Square pads as tall as the rows: as many columns as fit (8 to 16)
        pads->columns = juce::jlimit (8, 16, b.getHeight() > 0 ? b.getWidth() * pads->rows / b.getHeight() : 16);
        pads->repaint();
    }
}
