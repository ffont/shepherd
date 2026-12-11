/*
  ==============================================================================

    Push2Device.cpp

  ==============================================================================
*/

#include "Push2Device.h"
#include "ShepherdModel.h"

namespace
{
    const juce::uint8 sysexPreface[] = { 0x00, 0x21, 0x1D, 0x01, 0x01 };  // Ableton, Push 2 (after F0)

    juce::MidiMessage makeSysex (std::initializer_list<int> data)
    {
        std::vector<juce::uint8> bytes (std::begin (sysexPreface), std::end (sysexPreface));
        for (auto b : data)
            bytes.push_back ((juce::uint8) b);
        return juce::MidiMessage::createSysExMessage (bytes.data(), (int) bytes.size());
    }
}

Push2Device::Push2Device()
{
    channelPad.fill (-1);
    printMidi = juce::SystemStats::getEnvironmentVariable ("SHEPHERD_DEBUG_PUSH_MIDI", {}) == "1";
    // The palette: black first (index 0 means "off"), then the colours of the Python controller (definitions.py)
    // with their darker1 and darker2 versions
    const std::vector<juce::Colour> base { ShepherdColours::orange, ShepherdColours::yellow, ShepherdColours::turquoise,
                                           ShepherdColours::lime, ShepherdColours::red, ShepherdColours::pink,
                                           ShepherdColours::purple, ShepherdColours::blue, ShepherdColours::cyan,
                                           ShepherdColours::green, juce::Colour (0xff5a5a5a), ShepherdColours::grayLight,
                                           ShepherdColours::white };
    palette.push_back (ShepherdColours::black);
    for (const auto& colour : base)
        palette.push_back (colour);
    for (const auto& colour : base)
        palette.push_back (ShepherdColours::darker1 (colour));
    for (const auto& colour : base)
        if (colour.getSaturation() > 0.1f)
            palette.push_back (ShepherdColours::darker2 (colour));
}

void Push2Device::addTransport (Push2Transport* transportToAdd)
{
    if (std::find (transports.begin(), transports.end(), transportToAdd) == transports.end())
        transports.push_back (transportToAdd);
    // Everything is sent again (to all the transports: the others get the same messages again)
    sentPads.clear();
    sentButtons.clear();
    sendPalette();
    // The pads: polyphonic aftertouch (each pad its own pressure; "set aftertouch mode", 1: polyphonic)
    sendMidi (makeSysex ({ 0x1E, 0x01 }));
    // Everything again, then what is not set is off
    for (int note = 36; note < 100; ++note)
        sendColour (true, note, wantedPads.count (note) ? wantedPads[note].first : 0, wantedPads.count (note) ? wantedPads[note].second : 0);
    for (int cc = 0; cc < 128; ++cc)
        sendColour (false, cc, wantedButtons.count (cc) ? wantedButtons[cc].first : 0, wantedButtons.count (cc) ? wantedButtons[cc].second : 0);
    flush();
}

void Push2Device::removeTransport (Push2Transport* transportToRemove)
{
    transports.erase (std::remove (transports.begin(), transports.end(), transportToRemove), transports.end());
    if (transports.empty())
    {
        sentPads.clear();
        sentButtons.clear();
        pressedButtons.clear();
    }
}

void Push2Device::sendMidi (const juce::MidiMessage& message)
{
    for (auto* transport : transports)
        transport->sendMidi (message);
}

void Push2Device::sendPalette()
{
    // Palette entry: index, then red, green, blue and white as 2 x 7 bits each; then "reapply the palette"
    for (int i = 0; i < (int) palette.size(); ++i)
    {
        const auto c = palette[(size_t) i];
        const int r = c.getRed(), g = c.getGreen(), b = c.getBlue(), w = (r + g + b) / 3;
        sendMidi (makeSysex ({ 0x03, i, r % 128, r / 128, g % 128, g / 128, b % 128, b / 128, w % 128, w / 128 }));
    }
    sendMidi (makeSysex ({ 0x05 }));
}

int Push2Device::paletteIndexFor (juce::Colour colour) const
{
    const auto argb = colour.getARGB();
    if (const auto it = paletteCache.find (argb); it != paletteCache.end())
        return it->second;
    int best = 0;
    float bestDistance = std::numeric_limits<float>::max();
    for (int i = 0; i < (int) palette.size(); ++i)
    {
        const auto p = palette[(size_t) i];
        // Weighted RGB distance (green counts more, as perceived brightness)
        const float dr = (float) (p.getRed() - colour.getRed()), dg = (float) (p.getGreen() - colour.getGreen()), db = (float) (p.getBlue() - colour.getBlue());
        const float distance = 2.0f * dr * dr + 4.0f * dg * dg + 3.0f * db * db;
        if (distance < bestDistance)
        {
            best = i;
            bestDistance = distance;
        }
    }
    paletteCache[argb] = best;
    return best;
}

void Push2Device::sendColour (bool isPad, int number, int value, int channel)
{
    auto& sent = isPad ? sentPads : sentButtons;
    const auto entry = std::make_pair (value, channel);
    if (const auto it = sent.find (number); it != sent.end() && it->second == entry)
        return;
    sent[number] = entry;
    if (transports.empty())
        return;
    // Animations go from the static colour to the animated one: send the static one first
    if (channel != Push2::animationStatic)
        sendMidi (isPad ? juce::MidiMessage::noteOn (1, number, (juce::uint8) 0)
                                   : juce::MidiMessage::controllerEvent (1, number, 0));
    sendMidi (isPad ? juce::MidiMessage::noteOn (channel + 1, number, (juce::uint8) value)
                               : juce::MidiMessage::controllerEvent (channel + 1, number, value));
}

void Push2Device::setPadColour (int track, int scene, juce::Colour colour, bool pulse)
{
    if (! juce::isPositiveAndBelow (track, 8) || ! juce::isPositiveAndBelow (scene, 8))
        return;
    const int note = padNote (track, scene);
    const int value = colour == ShepherdColours::black ? 0 : paletteIndexFor (colour);
    const int channel = pulse && value != 0 ? Push2::animationPulsingQuarter : Push2::animationStatic;
    wantedPads[note] = { value, channel };
}

void Push2Device::setButtonColour (int cc, juce::Colour colour, bool pulse)
{
    const int value = colour == ShepherdColours::black ? 0 : paletteIndexFor (colour);
    const int channel = pulse && value != 0 ? Push2::animationPulsingQuarter : Push2::animationStatic;
    wantedButtons[toPush3Button (cc)] = { value, channel };
}

int Push2Device::toPush3Button (int cc) const
{
    if (! push3)
        return cc;
    return cc == Push2::addDevice ? 32 : cc == Push2::browse ? 33 : cc == Push2::newButton ? 92 : cc;
}

void Push2Device::sendDisplayFrame (const juce::Image& frame)
{
    for (auto* transport : transports)
        transport->sendDisplayFrame (frame);
}

void Push2Device::flush()
{
    // Only the colours wanted last are sent (a colour set twice in a batch doesn't flicker)
    for (const auto& [note, entry] : wantedPads)
        sendColour (true, note, entry.first, entry.second);
    for (const auto& [cc, entry] : wantedButtons)
        sendColour (false, cc, entry.first, entry.second);
    for (auto* transport : transports)
        transport->flush();
}

void Push2Device::handleIncomingMidi (const juce::MidiMessage& message)
{
    if (printMidi && ! message.isMidiClock() && ! message.isActiveSense())
        std::cerr << "PUSHMIDI " << message.getDescription() << std::endl;
    const int channel = juce::jlimit (1, 16, message.getChannel());
    auto expression = [this] (int note, Expression kind, int value)
    {
        if (note >= 36 && note < 100 && onPadExpression)
            onPadExpression ((note - 36) % 8, 7 - (note - 36) / 8, kind, value);
    };
    if (message.isAftertouch())
    {
        expression (message.getNoteNumber(), Expression::pressure, message.getAfterTouchValue());
        return;
    }
    // MPE: the channel's pad (a Push 3's member channels; on channel 1 the CCs are the encoders and buttons)
    if (message.isChannelPressure())
    {
        expression (channelPad[(size_t) channel], Expression::pressure, message.getChannelPressureValue());
        return;
    }
    if (message.isPitchWheel())
    {
        if (channel > 1)
            expression (channelPad[(size_t) channel], Expression::glide, message.getPitchWheelValue());
        return;
    }
    if (message.isController() && channel > 1)
    {
        if (message.getControllerNumber() == 74)
            expression (channelPad[(size_t) channel], Expression::slide, message.getControllerValue());
        return;
    }
    if (message.isNoteOnOrOff())
    {
        const int note = message.getNoteNumber();
        const bool on = message.isNoteOn();  // Note on with velocity 0 is a note off
        if (note >= 36 && note < 100)
        {
            if (on)
                channelPad[(size_t) channel] = note;
            else if (channelPad[(size_t) channel] == note)
                channelPad[(size_t) channel] = -1;
            const int track = (note - 36) % 8, scene = 7 - (note - 36) / 8;
            if (on && onPadPressed)
                onPadPressed (track, scene, message.getVelocity());
            else if (! on && onPadReleased)
                onPadReleased (track, scene);
        }
        else if (note >= 0 && note < Push2::numEncoders && onEncoderTouched)
        {
            // Touch notes: 0..7 the encoders above the display, 8 master, 9 swing, 10 tempo
            const int encoder = note < 8 ? note : note == 8 ? Push2::masterEncoder : note == 9 ? Push2::swingEncoder : Push2::tempoEncoder;
            onEncoderTouched (encoder, on);
        }
        return;
    }
    if (! message.isController())
        return;
    int cc = message.getControllerNumber();
    const int value = message.getControllerValue();
    if (push3)
    {
        // A Push 3's Add, Browse and New as a Push 2's, its tempo knob's press as Tap tempo; its master knob's press
        // is not used
        if (cc == 111)
            return;
        cc = cc == 32 ? Push2::addDevice : cc == 33 ? Push2::browse : cc == 92 ? Push2::newButton : cc == 15 ? Push2::tapTempo : cc;
    }
    // A Push 3's jog wheel tilted left or right: its Left and Right arrows
    if (cc == 93) cc = Push2::left;
    else if (cc == 95) cc = Push2::right;
    int encoder = -1;
    if (cc >= 71 && cc <= 78) encoder = cc - 71;
    else if (cc == 79) encoder = Push2::masterEncoder;
    else if (cc == 14) encoder = Push2::tempoEncoder;
    else if (cc == 15) encoder = Push2::swingEncoder;
    else if (cc == 70) encoder = Push2::jogEncoder;
    if (encoder >= 0)
    {
        // Relative values: 1..63 clockwise, 127..64 anticlockwise
        const int increment = value < 64 ? value : value - 128;
        if (increment != 0 && onEncoderRotated)
            onEncoderRotated (encoder, increment);
        return;
    }
    if (value > 0)
    {
        if (pressedButtons.insert (cc).second && onButtonPressed)
            onButtonPressed (cc);
    }
    else if (pressedButtons.erase (cc) > 0 && onButtonReleased)
    {
        onButtonReleased (cc);
    }
}
