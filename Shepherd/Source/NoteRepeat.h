/*
  ==============================================================================

    NoteRepeat.h

    Note repeat (the Push's scene buttons while the pads play notes): while a
    rate is set, the notes held on an input are played again at every step of
    that rate (in beats), each for half a step. The steps follow the playhead
    when it plays, otherwise they start when the repeat starts.

    Used on the audio thread only (Sequencer::getNextMIDISlice): it rewrites a
    slice's MIDI buffer of the input, passing its messages through. The rate
    comes from the message thread through an atomic in the Sequencer.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>


class NoteRepeat
{
public:
    /** Rewrites buffer (a slice of numSamples samples, sliceStartBeat to sliceStartBeat + sliceLengthBeats on the
        playhead, if playing) into scratch and swaps them. rate: the step in beats (0: off). */
    void process (juce::MidiBuffer& buffer, juce::MidiBuffer& scratch, int numSamples, double sliceLengthBeats,
                  bool playing, double playheadBeat, double rate)
    {
        if (rate != lastRate)
        {
            freeBeat = 0.0;  // Stopped: the steps start now
            lastRate = rate;
        }
        const double startBeat = playing ? playheadBeat : freeBeat;
        freeBeat += sliceLengthBeats;
        if (rate <= 0.0 && numHeld == 0 && buffer.isEmpty())
            return;

        scratch.clear();
        // The half steps in the slice (even: note ons, odd: note offs)
        const double half = rate * 0.5;
        juce::int64 step = rate > 0.0 ? (juce::int64) std::ceil (startBeat / half - 1.0e-9) : 0;
        auto nextStepSample = [&]() -> int
        {
            if (rate <= 0.0 || sliceLengthBeats <= 0.0)
                return numSamples;
            const double beat = (double) step * half;
            if (beat >= startBeat + sliceLengthBeats)
                return numSamples;
            return juce::jlimit (0, numSamples - 1, (int) ((beat - startBeat) / sliceLengthBeats * numSamples));
        };
        auto playSteps = [&] (int untilSample)
        {
            for (int sample = nextStepSample(); sample < untilSample && sample < numSamples; sample = nextStepSample())
            {
                const bool on = step % 2 == 0;
                for (int i = 0; i < numHeld; ++i)
                {
                    auto& note = held[(size_t) i];
                    if (note.sounding)
                        scratch.addEvent (juce::MidiMessage::noteOff (note.channel, note.note), sample);
                    note.sounding = on;
                    if (on)
                        scratch.addEvent (juce::MidiMessage::noteOn (note.channel, note.note, note.velocity), sample);
                }
                ++step;
            }
        };

        for (const auto metadata : buffer)
        {
            playSteps (metadata.samplePosition + 1);
            const auto message = metadata.getMessage();
            if (message.isNoteOn())
                press (message.getChannel(), message.getNoteNumber(), message.getVelocity());
            else if (message.isNoteOff())
                release (message.getChannel(), message.getNoteNumber());
            scratch.addEvent (message, metadata.samplePosition);
        }
        playSteps (numSamples);
        buffer.swapWith (scratch);
    }

private:
    struct Note { int channel = 1, note = 0; juce::uint8 velocity = 0; bool sounding = false; };
    std::array<Note, 32> held;
    int numHeld = 0;
    double lastRate = 0.0, freeBeat = 0.0;

    void press (int channel, int note, juce::uint8 velocity)
    {
        release (channel, note);
        if (numHeld < (int) held.size())
            held[(size_t) numHeld++] = { channel, note, velocity, true };
    }

    void release (int channel, int note)
    {
        for (int i = 0; i < numHeld; ++i)
            if (held[(size_t) i].channel == channel && held[(size_t) i].note == note)
            {
                held[(size_t) i] = held[(size_t) --numHeld];
                return;
            }
    }
};
