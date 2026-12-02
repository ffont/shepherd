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
      expression is reset (pitch bend centred, timbre CC74 64, pressure 0).
      Its note off goes to the same channel.
    - Polyphonic aftertouch becomes the channel pressure of the note's
      channel. The other channel messages (CCs, pitch bend, channel
      pressure, program changes) go to the master channel (the whole zone).
    - When MPE is switched on, the receiver gets the MPE Configuration
      Message (RPN 6 on the master channel, with the number of member
      channels); when switched off, an MCM with 0 member channels (and its
      notes are released).

    Not thread safe: used by one thread (the sequencer's or the audio thread).

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>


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
            for (const auto metadata : in)
                out.addEvent (metadata.data, metadata.numBytes, metadata.samplePosition);
            return;
        }
        for (const auto metadata : in)
            convertMessage (metadata.getMessage(), metadata.samplePosition, out);
    }

    /** Converts one message (when enabled; otherwise it is added as it is). */
    void convertMessage (const juce::MidiMessage& message, int samplePosition, juce::MidiBuffer& out)
    {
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
                if (channelNotes[(size_t) channel] == 0)
                {
                    out.addEvent (juce::MidiMessage::pitchWheel (channel, 8192), samplePosition);
                    out.addEvent (juce::MidiMessage::controllerEvent (channel, 74, 64), samplePosition);
                    out.addEvent (juce::MidiMessage::channelPressureChange (channel, 0), samplePosition);
                }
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

    bool enabled = false, upper = false, configured = false;
    int numMembers = maxMemberChannels;
    std::array<int, 128> noteChannels {}, noteCounts {};   // The channel of each note playing (0: none), and how many times it is on
    std::array<int, 17> channelNotes {};                    // Notes playing in each channel
    std::array<juce::uint64, 17> channelFreedTime {}, channelNoteOnTime {};
    juce::uint64 clock = 0;
};
