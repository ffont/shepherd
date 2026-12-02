/*
  ==============================================================================

    MpeConverter.h

    Turns the MIDI of a track (standard MIDI, all on one channel, as clips
    store notes) into MPE for the devices and plugins set to receive MPE:

    - The zone: lower (master channel 1, member channels 2, 3...) or upper
      (master channel 16, member channels 15, 14...), with up to 15 member
      channels.
    - Each note gets a member channel of its own: a free one (the one that
      has been free the longest), or, when all are busy, the one with the
      fewest notes (the oldest). Before the note on, a free channel's
      expression is set: the note's expression that came before its note
      on, or neutral (pitch bend centred, timbre CC74 64, pressure 0).
      Its note off goes to the same channel.
    - Polyphonic aftertouch becomes the channel pressure of the note's
      channel. The other channel messages (CCs, pitch bend, channel
      pressure, program changes) go to the master channel (the whole zone).
    - When MPE is switched on, the receiver gets the MPE Configuration
      Message (RPN 6 on the master channel, with the number of member
      channels); when switched off, an MCM with 0 member channels (and its
      notes are released).

    The tracks' MIDI can also carry per-note expression (see NoteExpression):
    from MPE controllers (MpeInputDecoder) and the on-screen keyboard and
    pads. For MPE receivers it becomes the expression of each note's
    channel; for the others, only what can be adapted stays (pressure, as
    polyphonic aftertouch), the per-note pitch bend and timbre are dropped.

    Not thread safe: used by one thread (the sequencer's or the audio thread).

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>


/** Per-note expression in a track's MIDI (channel independent, as clips store notes): pressure is polyphonic
    aftertouch, pitch bend and timbre (MPE's CC74) are private system exclusive messages (F0 7D 53 <kind> <note>
    <value LSB> <value MSB> F7, 7D being the ID for non-commercial use), which never leave the app: MpeConverter turns
    them into MPE or drops them. Pitch bend: 14 bits, centre 8192, +-48 semitones (MPE's default per-note range).
    Timbre: 14 bits (the 7-bit CC74 value << 7). */
namespace NoteExpression
{
    enum Kind { pitchBend = 1, timbre = 2 };
    static constexpr int pitchBendRangeSemitones = 48;

    inline void add (juce::MidiBuffer& buffer, Kind kind, int note, int value, int samplePosition)
    {
        value = juce::jlimit (0, 16383, value);
        const juce::uint8 data[] { 0xF0, 0x7D, 0x53, (juce::uint8) kind, (juce::uint8) (note & 0x7F),
                                   (juce::uint8) (value & 0x7F), (juce::uint8) ((value >> 7) & 0x7F), 0xF7 };
        buffer.addEvent (data, (int) sizeof (data), samplePosition);
    }

    inline juce::MidiMessage make (Kind kind, int note, int value)
    {
        juce::MidiBuffer buffer;
        add (buffer, kind, note, value, 0);
        return (*buffer.begin()).getMessage();
    }

    /** Whether the message is a note expression (and which). */
    inline bool parse (const juce::uint8* data, int size, Kind& kind, int& note, int& value)
    {
        if (size != 8 || data[0] != 0xF0 || data[1] != 0x7D || data[2] != 0x53 || data[7] != 0xF7 || (data[3] != pitchBend && data[3] != timbre))
            return false;
        kind = (Kind) data[3];
        note = data[4];
        value = data[5] | (data[6] << 7);
        return true;
    }

    inline bool parse (const juce::MidiMessage& message, Kind& kind, int& note, int& value)
    {
        return parse (message.getRawData(), message.getRawDataSize(), kind, note, value);
    }

    inline bool isNoteExpression (const juce::MidiMessage& message)
    {
        Kind kind; int note, value;
        return parse (message, kind, note, value);
    }

    /** The pitch bend value that bends by that many semitones. */
    inline int pitchBendForSemitones (double semitones)
    {
        return juce::jlimit (0, 16383, juce::roundToInt (8192.0 + semitones * 8192.0 / pitchBendRangeSemitones));
    }
}


class MpeConverter
{
public:
    static constexpr int maxMemberChannels = 15;

    /** The zone of a device on that MIDI channel: upper if it is channel 16, lower otherwise. */
    static bool isUpperZoneForChannel (int channel) { return channel == 16; }

    /** Sets whether to convert, and the zone. When it changes, the configuration (or its end) goes to out (at
        sample 0), before anything converted. Call before convert() in each block. */
    void update (bool shouldBeEnabled, bool upperZone, int numMemberChannels, juce::MidiBuffer& out)
    {
        numMemberChannels = juce::jlimit (1, maxMemberChannels, numMemberChannels);
        if (shouldBeEnabled == enabled && upperZone == upper && numMemberChannels == numMembers && configured)
            return;
        if (enabled && configured)
        {
            releaseAll (out, 0);
            if (! shouldBeEnabled || upperZone != upper)
                addConfiguration (out, 0);  // End the current zone
        }
        enabled = shouldBeEnabled;
        upper = upperZone;
        numMembers = numMemberChannels;
        configured = true;
        reset();
        if (enabled)
            addConfiguration (out, numMembers);
    }

    /** The configuration is sent again with the next update (e.g. a new plugin, or a device that reconnected). */
    void forceReconfiguration() { configured = false; enabled = false; reset(); }

    bool isEnabled() const { return enabled; }
    int getMasterChannel() const { return upper ? 16 : 1; }

    /** Adds the messages of in to out: as they are, or converted to MPE. */
    void convert (const juce::MidiBuffer& in, juce::MidiBuffer& out)
    {
        if (! enabled)
        {
            // As it is, but the note expression that standard MIDI can't take
            NoteExpression::Kind kind; int note, value;
            for (const auto metadata : in)
                if (! NoteExpression::parse (metadata.data, metadata.numBytes, kind, note, value))
                    out.addEvent (metadata.data, metadata.numBytes, metadata.samplePosition);
            return;
        }
        for (const auto metadata : in)
            convertMessage (metadata.getMessage(), metadata.samplePosition, out);
        clearPending();  // Expression before a note on comes in the same block (not for a note on much later)
    }

    void clearPending()
    {
        if (! anyPending)
            return;
        pendingPitchBend.fill (-1);
        pendingTimbre.fill (-1);
        pendingPressure.fill (-1);
        anyPending = false;
    }

    /** Converts one message (when enabled; otherwise it is added as it is). */
    void convertMessage (const juce::MidiMessage& message, int samplePosition, juce::MidiBuffer& out)
    {
        NoteExpression::Kind kind; int expressionNote, value;
        if (NoteExpression::parse (message, kind, expressionNote, value))
        {
            // The expression of the note's channel (none in standard MIDI)
            const int channel = enabled ? noteChannels[(size_t) expressionNote] : 0;
            if (enabled && channel == 0)
            {
                // Before its note on: its initial expression
                (kind == NoteExpression::pitchBend ? pendingPitchBend : pendingTimbre)[(size_t) expressionNote] = value;
                anyPending = true;
                return;
            }
            if (channel != 0 && kind == NoteExpression::pitchBend)
                out.addEvent (juce::MidiMessage::pitchWheel (channel, value), samplePosition);
            else if (channel != 0 && kind == NoteExpression::timbre)
                out.addEvent (juce::MidiMessage::controllerEvent (channel, 74, value >> 7), samplePosition);
            return;
        }
        if (! enabled || message.getChannel() == 0)  // Not a channel message (clock, sysex...)
        {
            out.addEvent (message, samplePosition);
            return;
        }
        const int master = getMasterChannel();
        if (message.isNoteOn())
        {
            const int note = message.getNoteNumber();
            int channel = noteChannels[(size_t) note];
            if (channel == 0)
            {
                channel = allocateChannel();
                // The note's expression starts from neutral (not if the channel is shared, all of them being busy:
                // that would change the note already playing in it)
                // (or from the expression that came before the note on)
                if (channelNotes[(size_t) channel] == 0)
                {
                    const auto n = (size_t) note;
                    out.addEvent (juce::MidiMessage::pitchWheel (channel, pendingPitchBend[n] >= 0 ? pendingPitchBend[n] : 8192), samplePosition);
                    out.addEvent (juce::MidiMessage::controllerEvent (channel, 74, pendingTimbre[n] >= 0 ? pendingTimbre[n] >> 7 : 64), samplePosition);
                    out.addEvent (juce::MidiMessage::channelPressureChange (channel, juce::jmax (0, pendingPressure[n])), samplePosition);
                }
                pendingPitchBend[(size_t) note] = pendingTimbre[(size_t) note] = pendingPressure[(size_t) note] = -1;
                noteChannels[(size_t) note] = channel;
                channelNotes[(size_t) channel]++;
            }
            noteCounts[(size_t) note]++;
            channelNoteOnTime[(size_t) channel] = ++clock;
            out.addEvent (juce::MidiMessage::noteOn (channel, note, message.getVelocity()), samplePosition);
        }
        else if (message.isNoteOff())
        {
            const int note = message.getNoteNumber();
            const int channel = noteChannels[(size_t) note];
            if (channel == 0)
                return;  // Not playing (e.g. the note offs of "all notes off")
            out.addEvent (juce::MidiMessage::noteOff (channel, note, message.getVelocity()), samplePosition);
            if (--noteCounts[(size_t) note] <= 0)
                freeNote (note);
        }
        else if (message.isAftertouch())
        {
            // Polyphonic aftertouch: the pressure of the note's channel
            const int channel = noteChannels[(size_t) message.getNoteNumber()];
            if (channel != 0)
                out.addEvent (juce::MidiMessage::channelPressureChange (channel, message.getAfterTouchValue()), samplePosition);
            else
            {
                pendingPressure[(size_t) message.getNoteNumber()] = message.getAfterTouchValue();  // Before its note on
                anyPending = true;
            }
        }
        else
        {
            if (message.isAllNotesOff() || message.isAllSoundOff())
                releaseAll (out, samplePosition);
            auto toMaster = message;
            toMaster.setChannel (master);
            out.addEvent (toMaster, samplePosition);
        }
    }

    /** Note offs for the notes playing (in their channels). */
    void releaseAll (juce::MidiBuffer& out, int samplePosition)
    {
        for (int note = 0; note < 128; ++note)
            if (noteChannels[(size_t) note] != 0)
                out.addEvent (juce::MidiMessage::noteOff (noteChannels[(size_t) note], note, (juce::uint8) 0), samplePosition);
        reset();
    }

private:
    static std::array<int, 128> filled (int value) { std::array<int, 128> a; a.fill (value); return a; }
    int memberChannel (int index) const { return upper ? 15 - index : 2 + index; }

    int allocateChannel()
    {
        // The free channel that has been free the longest; otherwise, the one with the fewest (oldest) notes
        int best = memberChannel (0);
        for (int i = 0; i < numMembers; ++i)
        {
            const int c = memberChannel (i);
            const auto notes = channelNotes[(size_t) c], bestNotes = channelNotes[(size_t) best];
            if (notes < bestNotes || (notes == bestNotes && (notes == 0 ? channelFreedTime[(size_t) c] < channelFreedTime[(size_t) best]
                                                                         : channelNoteOnTime[(size_t) c] < channelNoteOnTime[(size_t) best])))
                best = c;
        }
        return best;
    }

    void freeNote (int note)
    {
        const int channel = noteChannels[(size_t) note];
        noteChannels[(size_t) note] = 0;
        noteCounts[(size_t) note] = 0;
        if (channel != 0 && --channelNotes[(size_t) channel] <= 0)
        {
            channelNotes[(size_t) channel] = 0;
            channelFreedTime[(size_t) channel] = ++clock;
        }
    }

    void reset()
    {
        anyPending = true;
        clearPending();
        noteChannels.fill (0);
        noteCounts.fill (0);
        channelNotes.fill (0);
    }

    void addConfiguration (juce::MidiBuffer& out, int members) const
    {
        // MPE Configuration Message: RPN 6 (MSB 0, LSB 6) with the number of member channels, then RPN null
        const int master = getMasterChannel();
        for (const auto& [cc, value] : { std::pair<int, int> { 101, 0 }, { 100, 6 }, { 6, members }, { 101, 127 }, { 100, 127 } })
            out.addEvent (juce::MidiMessage::controllerEvent (master, cc, value), 0);
    }

    bool enabled = false, upper = false, configured = false, anyPending = false;
    int numMembers = maxMemberChannels;
    std::array<int, 128> noteChannels {}, noteCounts {};
    std::array<int, 128> pendingPitchBend = filled (-1), pendingTimbre = filled (-1), pendingPressure = filled (-1);  // Expression before the note on   // The channel of each note playing (0: none), and how many times it is on
    std::array<int, 17> channelNotes {};                    // Notes playing in each channel
    std::array<juce::uint64, 17> channelFreedTime {}, channelNoteOnTime {};
    juce::uint64 clock = 0;
};


/** Turns the MPE of a controller (each note in a member channel of its own, with its pitch bend, pressure and CC74)
    into a track's MIDI: the notes (all on channel 1, the input devices set the channel of the track's device), their
    expression (NoteExpression and polyphonic aftertouch), and the messages of the master channel (zone wide: CCs, pitch
    bend, pressure) as they are. The zone: lower (master channel 1) unless the controller configures an upper zone
    (MPE Configuration Message on channel 16). The per-note pitch bend range of the controller (48 semitones unless it
    sets another one with RPN 0 in a member channel) is scaled to NoteExpression's. Expression that arrives before a
    note on (as MPE controllers do) is sent right before it (MpeConverter starts the note with it). */
class MpeInputDecoder
{
public:
    /** Whether the messages had an MPE Configuration Message (with member channels). */
    static bool containsMpeConfiguration (const juce::MidiBuffer& buffer)
    {
        std::array<int, 17> rpnMsb {}, rpnLsb {};
        rpnMsb.fill (127); rpnLsb.fill (127);
        for (const auto metadata : buffer)
        {
            const auto m = metadata.getMessage();
            if (! m.isController())
                continue;
            const int c = m.getChannel();
            if (m.getControllerNumber() == 101) rpnMsb[(size_t) c] = m.getControllerValue();
            else if (m.getControllerNumber() == 100) rpnLsb[(size_t) c] = m.getControllerValue();
            else if (m.getControllerNumber() == 6 && rpnMsb[(size_t) c] == 0 && rpnLsb[(size_t) c] == 6 && m.getControllerValue() > 0)
                return true;
        }
        return false;
    }

    MpeInputDecoder()
    {
        for (auto& c : channels)
            c.notes.ensureStorageAllocated (16);
    }

    void reset()
    {
        for (auto& c : channels)
        {
            c.notes.clearQuick();
            c.pitchBend = 8192; c.pressure = 0; c.timbre = -1;
            c.pitchBendRange = NoteExpression::pitchBendRangeSemitones;
            c.rpnMsb = c.rpnLsb = 127;
        }
        upper = false;
    }

    /** Adds the decoded messages of in to out. */
    void decode (const juce::MidiBuffer& in, juce::MidiBuffer& out)
    {
        for (const auto metadata : in)
            decodeMessage (metadata.getMessage(), metadata.samplePosition, out);
    }

    void decodeMessage (const juce::MidiMessage& m, int pos, juce::MidiBuffer& out)
    {
        const int c = m.getChannel();
        if (c == 0)
        {
            out.addEvent (m, pos);  // Not a channel message
            return;
        }
        auto& channel = channels[(size_t) c];
        if (m.isController())
        {
            // RPNs: the zone (MCM, RPN 6 in a master channel) and the per-note pitch bend range (RPN 0 in a member channel)
            const int cc = m.getControllerNumber(), value = m.getControllerValue();
            if (cc == 101) { channel.rpnMsb = value; }
            else if (cc == 100) { channel.rpnLsb = value; }
            else if (cc == 6 && channel.rpnMsb == 0 && channel.rpnLsb == 6)
            {
                if (c == 16 && value > 0) upper = true;
                else if (c == 1 && value > 0) upper = false;
                return;
            }
            else if (cc == 6 && channel.rpnMsb == 0 && channel.rpnLsb == 0 && ! isMaster (c))
            {
                for (auto& member : channels)
                    member.pitchBendRange = juce::jmax (1, value);  // Usually set the same in all of them
                return;
            }
            if (cc == 101 || cc == 100 || cc == 6 || cc == 38)
                return;  // RPNs are about the controller's MPE, not for the instruments
        }
        if (isMaster (c))
        {
            // Zone-wide: as it is (on channel 1)
            auto copy = m;
            copy.setChannel (1);
            out.addEvent (copy, pos);
            return;
        }
        if (m.isNoteOn())
        {
            const int note = m.getNoteNumber();
            channel.notes.addIfNotAlreadyThere (note);
            // The expression the controller sent before the note (MPE outputs start the note with it)
            if (channel.pitchBend != 8192)
                NoteExpression::add (out, NoteExpression::pitchBend, note, scaledPitchBend (channel), pos);
            if (channel.timbre >= 0)
                NoteExpression::add (out, NoteExpression::timbre, note, channel.timbre << 7, pos);
            if (channel.pressure > 0)
                out.addEvent (juce::MidiMessage::aftertouchChange (1, note, channel.pressure), pos);
            out.addEvent (juce::MidiMessage::noteOn (1, note, m.getVelocity()), pos);
        }
        else if (m.isNoteOff())
        {
            channel.notes.removeFirstMatchingValue (m.getNoteNumber());
            out.addEvent (juce::MidiMessage::noteOff (1, m.getNoteNumber(), m.getVelocity()), pos);
            if (channel.notes.isEmpty())
            {
                channel.pitchBend = 8192;  // The next note in the channel starts from neutral (unless the controller says)
                channel.pressure = 0;
                channel.timbre = -1;
            }
        }
        else if (m.isPitchWheel())
        {
            channel.pitchBend = m.getPitchWheelValue();
            for (const int note : channel.notes)
                NoteExpression::add (out, NoteExpression::pitchBend, note, scaledPitchBend (channel), pos);
        }
        else if (m.isChannelPressure())
        {
            channel.pressure = m.getChannelPressureValue();
            for (const int note : channel.notes)
                out.addEvent (juce::MidiMessage::aftertouchChange (1, note, channel.pressure), pos);
        }
        else if (m.isAftertouch())
        {
            out.addEvent (juce::MidiMessage::aftertouchChange (1, m.getNoteNumber(), m.getAfterTouchValue()), pos);
        }
        else if (m.isController() && m.getControllerNumber() == 74)
        {
            channel.timbre = m.getControllerValue();
            for (const int note : channel.notes)
                NoteExpression::add (out, NoteExpression::timbre, note, channel.timbre << 7, pos);
        }
        // Other messages of member channels (other CCs, program changes) don't apply to a note: ignored
    }

private:
    struct Channel
    {
        juce::Array<int> notes;  // Usually one (preallocated, see constructor)
        int pitchBend = 8192, pressure = 0, timbre = -1;
        int pitchBendRange = NoteExpression::pitchBendRangeSemitones;
        int rpnMsb = 127, rpnLsb = 127;
    };

    bool isMaster (int c) const { return upper ? c == 16 : c == 1; }

    static int scaledPitchBend (const Channel& channel)
    {
        // From the controller's range to NoteExpression's
        const double semitones = (channel.pitchBend - 8192) / 8192.0 * channel.pitchBendRange;
        return NoteExpression::pitchBendForSemitones (semitones);
    }

    std::array<Channel, 17> channels;
    bool upper = false;
};
