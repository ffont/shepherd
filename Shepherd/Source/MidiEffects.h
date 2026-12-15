/*
  ==============================================================================

    MidiEffects.h

    The built-in MIDI effects: they change a track's notes (its clips' and its
    input's) before they reach its instrument or its output device. They are
    effects of the track's chain (AUDIO_EFFECT nodes with an effectType of
    getTypes()), so they are added, moved, bypassed and changed as the audio
    effects, but they process the track's MIDI on the audio thread (from
    Sequencer::getNextMIDISlice, see Sequencer::processMidiEffects) and leave
    its audio as it is.

    - Arpeggiator: plays the notes held one after another at a rate locked to
      the tempo (up, down, up and down, as played, random, or all at once), over
      octaves, with a gate, swing and latch.
    - Harmonizer: adds notes at fixed intervals, or in a key and scale (thirds,
      fifths... of the scale).
    - Scale: moves the notes to the nearest note of a key and scale.
    - Chord: plays a chord on each note.
    - Note Echo: repeats each note, locked to the tempo, softer each time and
      transposed if wanted.
    - Velocity: a curve, a range and randomness for the velocities.
    - Randomizer: plays the notes with a chance, some of them transposed.

    The effects that map each note to others remember what they played for
    each note, so the note offs match the notes on even if the settings change.
    Their parameters are atomics (in their units), set on the message thread.

    renderOffline runs a chain over a clip's notes (for the clip editor, which
    shows what the effects play).

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "TrackAudioEngine.h"
#include "ui/PadLayouts.h"

namespace MidiEffects
{
    inline juce::StringArray getTypes() { return { "arpeggiator", "harmonizer", "chord", "scale", "echo", "velocity", "randomizer" }; }
    inline bool isMidiType (const juce::String& type) { return getTypes().contains (type); }

    inline juce::String getName (const juce::String& type)
    {
        if (type == "arpeggiator") return "Arpeggiator";
        if (type == "harmonizer") return "Harmonizer";
        if (type == "chord") return "Chord";
        if (type == "scale") return "Scale";
        if (type == "echo") return "Note Echo";
        if (type == "velocity") return "Velocity";
        if (type == "randomizer") return "Randomizer";
        return type;
    }

    inline juce::StringArray numbers (int from, int to, bool signedValues = false)
    {
        juce::StringArray list;
        for (int i = from; i <= to; ++i)
            list.add (signedValues && i > 0 ? "+" + juce::String (i) : juce::String (i));
        return list;
    }
    inline juce::StringArray keyNames() { return { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }; }
    inline juce::StringArray scaleNames()
    {
        juce::StringArray names;
        for (const auto& scale : PadScales::all())
            names.add (scale.name);
        return names;
    }
    inline const juce::StringArray& rateNames() { static const juce::StringArray names { "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32", "1/8." }; return names; }
    inline double rateBeats (int index)
    {
        const double beats[] = { 1.0, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125, 0.75 };
        return beats[juce::jlimit (0, 6, index)];
    }
    inline const juce::StringArray& chordNames()
    {
        static const juce::StringArray names { "Major", "Minor", "Sus2", "Sus4", "Dim", "Aug", "7", "Maj7", "Min7", "Power", "Octaves" };
        return names;
    }
    inline const juce::StringArray& harmonyNames()
    {
        static const juce::StringArray names { "3rd", "3rd + 5th", "3rd + 5th + 7th", "5th", "6th", "Octave", "3rd below" };
        return names;
    }

    inline std::vector<EffectParameterSpec> getParameters (const juce::String& type)
    {
        const juce::StringArray onOff { "Off", "On" };
        if (type == "arpeggiator")
            return { { "rate", "Rate", "", 0.0f, 6.0f, 3.0f, -1.0f, rateNames() },
                     { "mode", "Mode", "", 0.0f, 5.0f, 0.0f, -1.0f, { "Up", "Down", "Up & down", "Played", "Random", "Chord" } },
                     { "octaves", "Octaves", "", 0.0f, 3.0f, 0.0f, -1.0f, numbers (1, 4) },
                     { "gate", "Gate", " %", 5.0f, 100.0f, 60.0f },
                     { "swing", "Swing", " %", 0.0f, 75.0f, 0.0f },
                     { "latch", "Latch", "", 0.0f, 1.0f, 0.0f, -1.0f, onOff } };
        if (type == "harmonizer")
            return { { "mode", "Mode", "", 0.0f, 1.0f, 1.0f, -1.0f, { "Intervals", "Scale" } },
                     { "harmony", "Harmony", "", 0.0f, 6.0f, 0.0f, -1.0f, harmonyNames() },
                     { "key", "Key", "", 0.0f, 11.0f, 0.0f, -1.0f, keyNames() },
                     { "scale", "Scale", "", 0.0f, (float) PadScales::all().size() - 1.0f, 0.0f, -1.0f, scaleNames() },
                     { "interval1", "Interval 1", "", 0.0f, 48.0f, 31.0f, -1.0f, numbers (-24, 24, true) },
                     { "interval2", "Interval 2", "", 0.0f, 48.0f, 24.0f, -1.0f, numbers (-24, 24, true) },
                     { "interval3", "Interval 3", "", 0.0f, 48.0f, 24.0f, -1.0f, numbers (-24, 24, true) } };
        if (type == "chord")
            return { { "chord", "Chord", "", 0.0f, (float) chordNames().size() - 1.0f, 0.0f, -1.0f, chordNames() },
                     { "inversion", "Inversion", "", 0.0f, 3.0f, 0.0f, -1.0f, { "Root", "1st", "2nd", "3rd" } },
                     { "spread", "Voicing", "", 0.0f, 1.0f, 0.0f, -1.0f, { "Close", "Open" } },
                     { "velocity", "Velocity", " %", 10.0f, 100.0f, 100.0f } };
        if (type == "scale")
            return { { "key", "Key", "", 0.0f, 11.0f, 0.0f, -1.0f, keyNames() },
                     { "scale", "Scale", "", 0.0f, (float) PadScales::all().size() - 1.0f, 0.0f, -1.0f, scaleNames() },
                     { "direction", "Direction", "", 0.0f, 2.0f, 0.0f, -1.0f, { "Nearest", "Up", "Down" } } };
        if (type == "echo")
            return { { "time", "Time", "", 0.0f, 6.0f, 1.0f, -1.0f, rateNames() },
                     { "repeats", "Repeats", "", 0.0f, 7.0f, 2.0f, -1.0f, numbers (1, 8) },
                     { "feedback", "Feedback", " %", 10.0f, 100.0f, 60.0f },
                     { "pitch", "Pitch", "", 0.0f, 24.0f, 12.0f, -1.0f, numbers (-12, 12, true) },
                     { "length", "Length", " %", 10.0f, 100.0f, 50.0f } };
        if (type == "velocity")
            return { { "curve", "Curve", " %", -100.0f, 100.0f, 0.0f },
                     { "minimum", "Minimum", "", 1.0f, 127.0f, 1.0f },
                     { "maximum", "Maximum", "", 1.0f, 127.0f, 127.0f },
                     { "random", "Random", " %", 0.0f, 100.0f, 0.0f } };
        if (type == "randomizer")
            return { { "chance", "Chance", " %", 0.0f, 100.0f, 100.0f },
                     { "pitchChance", "Pitch chance", " %", 0.0f, 100.0f, 50.0f },
                     { "range", "Pitch range", "", 0.0f, 12.0f, 0.0f, -1.0f, numbers (0, 12) },
                     { "velocity", "Velocity random", " %", 0.0f, 100.0f, 0.0f } };
        return {};
    }

    inline std::vector<BuiltInEffects::Preset> getPresets (const juce::String& type)
    {
        std::vector<BuiltInEffects::Preset> presets { { "Default", {} } };
        if (type == "arpeggiator")
        {
            presets.push_back ({ "Up 1/16, 2 octaves", { { "rate", 3.0f }, { "mode", 0.0f }, { "octaves", 1.0f }, { "gate", 50.0f } } });
            presets.push_back ({ "Up & down 1/8", { { "rate", 1.0f }, { "mode", 2.0f }, { "octaves", 1.0f }, { "gate", 80.0f } } });
            presets.push_back ({ "Random 1/16", { { "rate", 3.0f }, { "mode", 4.0f }, { "octaves", 2.0f }, { "gate", 40.0f } } });
            presets.push_back ({ "Swung 1/16", { { "rate", 3.0f }, { "mode", 0.0f }, { "swing", 50.0f }, { "gate", 50.0f } } });
            presets.push_back ({ "Chord stabs 1/8", { { "rate", 1.0f }, { "mode", 5.0f }, { "gate", 30.0f } } });
            presets.push_back ({ "Latched triplets", { { "rate", 4.0f }, { "mode", 3.0f }, { "octaves", 1.0f }, { "latch", 1.0f } } });
        }
        if (type == "harmonizer")
        {
            presets.push_back ({ "Thirds in the scale", { { "mode", 1.0f }, { "harmony", 0.0f } } });
            presets.push_back ({ "Triads in the scale", { { "mode", 1.0f }, { "harmony", 1.0f } } });
            presets.push_back ({ "Octave up", { { "mode", 0.0f }, { "interval1", 36.0f }, { "interval2", 24.0f }, { "interval3", 24.0f } } });
            presets.push_back ({ "Fifth and octave", { { "mode", 0.0f }, { "interval1", 31.0f }, { "interval2", 36.0f }, { "interval3", 24.0f } } });
        }
        if (type == "echo")
        {
            presets.push_back ({ "Dotted eighths", { { "time", 6.0f }, { "repeats", 3.0f } } });
            presets.push_back ({ "Rising octaves", { { "time", 1.0f }, { "repeats", 2.0f }, { "pitch", 24.0f }, { "feedback", 80.0f } } });
            presets.push_back ({ "Falling fifths", { { "time", 3.0f }, { "repeats", 4.0f }, { "pitch", 5.0f } } });
        }
        return presets;
    }

    //==============================================================================

    /** A note of a key and scale moved to it (direction: 0 nearest, 1 up, 2 down). */
    inline int quantise (int note, int key, int scaleIndex, int direction = 0)
    {
        const auto& scale = PadScales::all()[(size_t) juce::jlimit (0, (int) PadScales::all().size() - 1, scaleIndex)];
        for (int distance = 0; distance < 12; ++distance)
        {
            const int up = note + distance, down = note - distance;
            if (direction != 2 && scale.contains (((up - key) % 12 + 12) % 12))
                return up;
            if (direction != 1 && scale.contains (((down - key) % 12 + 12) % 12))
                return down;
        }
        return note;
    }

    /** The note a number of degrees of the scale away from a note of the scale. */
    inline int moveInScale (int note, int degrees, int key, int scaleIndex)
    {
        const auto& intervals = PadScales::all()[(size_t) juce::jlimit (0, (int) PadScales::all().size() - 1, scaleIndex)].intervals;
        const int size = (int) intervals.size();
        const int relative = note - key;
        const int octave = relative >= 0 ? relative / 12 : -((-relative + 11) / 12);
        const int pitchClass = relative - octave * 12;
        int degree = 0;
        for (int i = 0; i < size; ++i)
            if (intervals[(size_t) i] <= pitchClass)
                degree = i;
        int target = degree + degrees;
        const int octaves = target >= 0 ? target / size : -((-target + size - 1) / size);
        target -= octaves * size;
        return key + 12 * (octave + octaves) + intervals[(size_t) target];
    }

    /** A MIDI effect of the chain (an AudioEffectModule that leaves the audio as it is). */
    class Module : public AudioEffectModule
    {
    public:
        bool isMidi() const override { return true; }
        void prepare (double, int) override {}
        void process (juce::AudioBuffer<float>&, int) override {}
        int parameterInt (int index) const { return juce::roundToInt (getParameter (index)); }

    protected:
        static int samplePosition (double beat, const MidiEffectContext& context)
        {
            if (context.sliceBeats <= 0.0)
                return 0;
            return juce::jlimit (0, juce::jmax (0, context.numSamples - 1), (int) ((beat - context.beat) / context.sliceBeats * context.numSamples));
        }
        juce::MidiBuffer scratch;
        juce::Random random;
    };

    /** The effects that map each note on to notes (none or several), and its note off to their note offs. */
    class NoteMapModule : public Module
    {
    public:
        NoteMapModule() { scratch.ensureSize (8192); }

        void processMidi (juce::MidiBuffer& buffer, const MidiEffectContext&) override
        {
            scratch.clear();
            for (const auto metadata : buffer)
            {
                const auto message = metadata.getMessage();
                const int channel = message.getChannel() - 1;
                if (! message.isNoteOnOrOff() || ! juce::isPositiveAndBelow (channel, 16))
                {
                    scratch.addEvent (message, metadata.samplePosition);
                    continue;
                }
                const int input = message.getNoteNumber();
                auto& played = notesPlayed[(size_t) channel][(size_t) input];
                // Its notes off (also before a note on again)
                for (auto& note : played)
                {
                    if (note < 0)
                        continue;
                    auto& count = counts[(size_t) channel][(size_t) note];
                    if (count > 0 && --count == 0)
                        scratch.addEvent (juce::MidiMessage::noteOff (channel + 1, note), metadata.samplePosition);
                    note = -1;
                }
                if (! message.isNoteOn())
                    continue;
                std::array<std::pair<int, float>, 8> outputs;
                const int numOutputs = map (input, message.getFloatVelocity(), outputs);
                for (int i = 0, slot = 0; i < numOutputs && slot < (int) played.size(); ++i)
                {
                    const int note = outputs[(size_t) i].first;
                    if (! juce::isPositiveAndBelow (note, 128) || std::find (played.begin(), played.end(), note) != played.end())
                        continue;
                    played[(size_t) slot++] = (juce::int8) note;
                    if (counts[(size_t) channel][(size_t) note]++ > 0)
                        continue;  // Already playing (for another note): it goes on until both end
                    scratch.addEvent (juce::MidiMessage::noteOn (channel + 1, note, juce::jlimit (1.0f / 127.0f, 1.0f, outputs[(size_t) i].second)),
                                      metadata.samplePosition);
                }
            }
            buffer.swapWith (scratch);
        }

        void reset() override
        {
            for (auto& channel : notesPlayed)
                for (auto& notes : channel)
                    notes.fill (-1);
            for (auto& channel : counts)
                channel.fill (0);
        }

    protected:
        /** The notes (and velocities) to play for a note on; returns how many. */
        virtual int map (int note, float velocity, std::array<std::pair<int, float>, 8>& outputs) = 0;

    private:
        std::array<std::array<std::array<juce::int8, 8>, 128>, 16> notesPlayed = makeEmpty();
        std::array<std::array<juce::uint8, 128>, 16> counts {};
        static std::array<std::array<std::array<juce::int8, 8>, 128>, 16> makeEmpty()
        {
            std::array<std::array<std::array<juce::int8, 8>, 128>, 16> empty;
            for (auto& channel : empty)
                for (auto& notes : channel)
                    notes.fill (-1);
            return empty;
        }
    };

    class Harmonizer : public NoteMapModule
    {
        int map (int note, float velocity, std::array<std::pair<int, float>, 8>& outputs) override
        {
            int count = 0;
            outputs[(size_t) count++] = { note, velocity };
            if (parameterInt (0) == 0)
            {
                for (int i = 4; i <= 6; ++i)
                    if (const int interval = parameterInt (i) - 24; interval != 0)
                        outputs[(size_t) count++] = { note + interval, velocity * 0.9f };
                return count;
            }
            const int key = parameterInt (2), scale = parameterInt (3);
            const int inScale = quantise (note, key, scale);
            static const std::vector<std::vector<int>> harmonies { { 2 }, { 2, 4 }, { 2, 4, 6 }, { 4 }, { 5 }, { 7 }, { -2 } };
            const int scaleSize = (int) PadScales::all()[(size_t) juce::jlimit (0, (int) PadScales::all().size() - 1, scale)].intervals.size();
            for (int degrees : harmonies[(size_t) juce::jlimit (0, (int) harmonies.size() - 1, parameterInt (1))])
            {
                const int harmony = degrees == 7 ? note + 12 : moveInScale (inScale, degrees * scaleSize / 7, key, scale);
                outputs[(size_t) count++] = { harmony + (note - inScale), velocity * 0.9f };
            }
            return count;
        }
    };

    class Chord : public NoteMapModule
    {
        int map (int note, float velocity, std::array<std::pair<int, float>, 8>& outputs) override
        {
            static const std::vector<std::vector<int>> chords { { 0, 4, 7 }, { 0, 3, 7 }, { 0, 2, 7 }, { 0, 5, 7 }, { 0, 3, 6 }, { 0, 4, 8 },
                                                                { 0, 4, 7, 10 }, { 0, 4, 7, 11 }, { 0, 3, 7, 10 }, { 0, 7 }, { 0, 12 } };
            auto intervals = chords[(size_t) juce::jlimit (0, (int) chords.size() - 1, parameterInt (0))];
            // Inversions: the lowest notes an octave up; open: the second note an octave up
            for (int i = 0; i < juce::jmin (parameterInt (1), (int) intervals.size() - 1); ++i)
            {
                intervals.push_back (intervals.front() + 12);
                intervals.erase (intervals.begin());
            }
            if (parameterInt (2) == 1 && intervals.size() > 2)
                intervals[1] += 12;
            // The note played is the root (at full velocity; the others at the velocity set)
            const float others = velocity * getParameter (3) / 100.0f;
            int count = 0;
            for (int interval : intervals)
                outputs[(size_t) count++] = { note + interval, interval % 12 == 0 ? velocity : others };
            return count;
        }
    };

    class Scale : public NoteMapModule
    {
        int map (int note, float velocity, std::array<std::pair<int, float>, 8>& outputs) override
        {
            outputs[0] = { quantise (note, parameterInt (0), parameterInt (1), parameterInt (2)), velocity };
            return 1;
        }
    };

    class Velocity : public NoteMapModule
    {
        int map (int note, float velocity, std::array<std::pair<int, float>, 8>& outputs) override
        {
            const float curve = getParameter (0) / 100.0f;
            float value = std::pow (velocity, curve >= 0.0f ? 1.0f / (1.0f + 2.0f * curve) : 1.0f - 2.0f * curve);
            const float minimum = getParameter (1) / 127.0f, maximum = juce::jmax (minimum, getParameter (2) / 127.0f);
            value = minimum + value * (maximum - minimum);
            value += (random.nextFloat() * 2.0f - 1.0f) * getParameter (3) / 100.0f * 0.5f;
            outputs[0] = { note, juce::jlimit (minimum, maximum, value) };
            return 1;
        }
    };

    class Randomizer : public NoteMapModule
    {
        int map (int note, float velocity, std::array<std::pair<int, float>, 8>& outputs) override
        {
            if (random.nextFloat() * 100.0f >= getParameter (0))
                return 0;
            const int range = parameterInt (2);
            if (range > 0 && random.nextFloat() * 100.0f < getParameter (1))
                note += random.nextInt (2 * range + 1) - range;
            velocity *= 1.0f - random.nextFloat() * getParameter (3) / 100.0f;
            outputs[0] = { note, velocity };
            return 1;
        }
    };

    /** Effects that play notes at times of their own: a queue of note ons and offs (in beats). */
    class TimedModule : public Module
    {
    protected:
        TimedModule() { scratch.ensureSize (8192); }
        struct Event { double beat = 0.0; int channel = 1, note = 0; float velocity = 0.0f; };  // Velocity 0: a note off
        std::array<Event, 512> queue;
        int queued = 0;
        double lastEnd = -1.0;

        void schedule (double beat, int channel, int note, float velocity)
        {
            if (queued < (int) queue.size() && juce::isPositiveAndBelow (note, 128))
                queue[(size_t) queued++] = { beat, channel, note, velocity };
        }

        /** Before processing a slice: if the time jumped back (the transport started again), the notes playing stop. */
        void checkJump (const MidiEffectContext& context)
        {
            if (lastEnd >= 0.0 && context.beat < lastEnd - 1.0e-6)
                for (int i = 0; i < queued; ++i)
                    queue[(size_t) i].beat = queue[(size_t) i].velocity > 0.0f ? -1.0e9 : context.beat;  // Ons dropped, offs now
            lastEnd = context.beat + context.sliceBeats;
        }

        /** The events of the queue in the slice (offs first), into scratch. */
        void emitDue (const MidiEffectContext& context)
        {
            const double end = context.beat + context.sliceBeats;
            for (int pass = 0; pass < 2; ++pass)
                for (int i = 0; i < queued;)
                {
                    const auto& event = queue[(size_t) i];
                    if (event.beat < -1.0e8)
                    {
                        queue[(size_t) i] = queue[(size_t) --queued];
                        continue;
                    }
                    if (event.beat < end && (pass == 0) == (event.velocity <= 0.0f))
                    {
                        const int position = samplePosition (event.beat, context);
                        scratch.addEvent (event.velocity > 0.0f ? juce::MidiMessage::noteOn (event.channel, event.note, event.velocity)
                                                                : juce::MidiMessage::noteOff (event.channel, event.note), position);
                        queue[(size_t) i] = queue[(size_t) --queued];
                        continue;
                    }
                    ++i;
                }
        }

        void resetQueue() { queued = 0; lastEnd = -1.0; }
    };

    class Echo : public TimedModule
    {
    public:
        void processMidi (juce::MidiBuffer& buffer, const MidiEffectContext& context) override
        {
            checkJump (context);
            scratch.clear();
            const double time = rateBeats (parameterInt (0));
            const int repeats = parameterInt (1) + 1;
            const float feedback = getParameter (2) / 100.0f;
            const int pitch = parameterInt (3) - 12;
            const double length = time * getParameter (4) / 100.0;
            for (const auto metadata : buffer)
            {
                const auto message = metadata.getMessage();
                scratch.addEvent (message, metadata.samplePosition);
                if (! message.isNoteOn() || context.sliceBeats <= 0.0)
                    continue;
                const double beat = context.beat + (double) metadata.samplePosition / juce::jmax (1, context.numSamples) * context.sliceBeats;
                float velocity = message.getFloatVelocity();
                for (int r = 1; r <= repeats; ++r)
                {
                    velocity *= feedback;
                    const int note = message.getNoteNumber() + pitch * r;
                    schedule (beat + r * time, message.getChannel(), note, juce::jmax (1.0f / 127.0f, velocity));
                    schedule (beat + r * time + length, message.getChannel(), note, 0.0f);
                }
            }
            emitDue (context);
            buffer.swapWith (scratch);
        }
        void reset() override { resetQueue(); }
    };

    class Arpeggiator : public TimedModule
    {
    public:
        void processMidi (juce::MidiBuffer& buffer, const MidiEffectContext& context) override
        {
            if (lastEnd >= 0.0 && context.beat < lastEnd - 1.0e-6)
                lastGridStep = std::numeric_limits<juce::int64>::min();  // The time jumped back
            checkJump (context);
            scratch.clear();
            const bool latch = parameterInt (5) == 1;
            // The notes held: note ons and offs are taken, the rest goes on
            for (const auto metadata : buffer)
            {
                const auto message = metadata.getMessage();
                if (! message.isNoteOnOrOff())
                {
                    scratch.addEvent (message, metadata.samplePosition);
                    continue;
                }
                const int note = message.getNoteNumber();
                if (message.isNoteOn())
                {
                    if (latch && pressed == 0)
                        numHeld = 0;  // A new chord
                    if (numHeld == 0)
                        step = 0;
                    removeHeld (note);
                    if (numHeld < (int) held.size())
                        held[(size_t) numHeld++] = { note, message.getChannel(), message.getFloatVelocity() };
                    ++pressed;
                }
                else
                {
                    pressed = juce::jmax (0, pressed - 1);
                    if (! latch)
                        removeHeld (note);
                }
            }
            if (! latch && wasLatched)
                numHeld = pressed == 0 ? 0 : numHeld;  // Latch off: the notes not held stop
            wasLatched = latch;

            // The steps in the slice
            if (context.sliceBeats > 0.0 && numHeld > 0)
            {
                const double rate = rateBeats (parameterInt (0));
                const double swing = getParameter (4) / 100.0 * rate * 0.5;
                const double gate = getParameter (3) / 100.0 * rate;
                const double start = context.beat, end = context.beat + context.sliceBeats;
                for (auto k = (juce::int64) std::ceil ((start - swing) / rate - 1.0e-9); ; ++k)
                {
                    const double beat = k * rate + ((k & 1) != 0 ? swing : 0.0);
                    if (beat >= end)
                        break;
                    if (beat < start - 1.0e-9 || k <= lastGridStep)
                        continue;  // (A step at the end of a slice may come again at the start of the next, by rounding)
                    lastGridStep = k;
                    playStep (beat, gate);
                }
            }
            emitDue (context);
            buffer.swapWith (scratch);
        }

        void reset() override { resetQueue(); numHeld = pressed = 0; step = 0; lastGridStep = std::numeric_limits<juce::int64>::min(); }

    private:
        struct Held { int note = 0, channel = 1; float velocity = 0.8f; };
        std::array<Held, 32> held;
        int numHeld = 0, pressed = 0;
        juce::int64 step = 0, lastGridStep = std::numeric_limits<juce::int64>::min();
        bool wasLatched = false;

        void removeHeld (int note)
        {
            for (int i = 0; i < numHeld; ++i)
                if (held[(size_t) i].note == note)
                {
                    std::copy (held.begin() + i + 1, held.begin() + numHeld, held.begin() + i);
                    --numHeld;
                    return;
                }
        }

        void playStep (double beat, double gate)
        {
            // The notes in order (as played, or by pitch), over the octaves
            std::array<Held, 32> sorted;
            std::copy (held.begin(), held.begin() + numHeld, sorted.begin());
            const int mode = parameterInt (1);
            if (mode != 3)
                std::sort (sorted.begin(), sorted.begin() + numHeld, [] (const Held& a, const Held& b) { return a.note < b.note; });
            const int octaves = parameterInt (2) + 1;
            const int count = numHeld * octaves;
            auto noteAt = [&] (int i) { auto h = sorted[(size_t) (i % numHeld)]; h.note += 12 * (i / numHeld); return h; };
            if (mode == 5)
            {
                for (int i = 0; i < count; ++i)
                    playNote (noteAt (i), beat, gate);
                ++step;
                return;
            }
            int index = (int) (step % count);
            if (mode == 1)
                index = count - 1 - index;
            else if (mode == 2 && count > 1)
            {
                const int cycle = 2 * count - 2;
                const int p = (int) (step % cycle);
                index = p < count ? p : cycle - p;
            }
            else if (mode == 4)
                index = random.nextInt (count);
            playNote (noteAt (index), beat, gate);
            ++step;
        }

        void playNote (const Held& note, double beat, double gate)
        {
            schedule (beat, note.channel, note.note, note.velocity);
            schedule (beat + gate, note.channel, note.note, 0.0f);
        }
    };

    inline std::unique_ptr<AudioEffectModule> create (const juce::String& type)
    {
        if (type == "arpeggiator") return std::make_unique<Arpeggiator>();
        if (type == "harmonizer") return std::make_unique<Harmonizer>();
        if (type == "chord") return std::make_unique<Chord>();
        if (type == "scale") return std::make_unique<Scale>();
        if (type == "echo") return std::make_unique<Echo>();
        if (type == "velocity") return std::make_unique<Velocity>();
        if (type == "randomizer") return std::make_unique<Randomizer>();
        return {};
    }

    /** A note of renderOffline's result. */
    struct RenderedNote { int note = 0; double start = 0.0, length = 0.0; float velocity = 0.0f; };

    /** The notes a chain of MIDI effects (effectType and parameter values, in order) plays from notes (note, start,
        length and velocity, in beats) over a length of beats (a cycle of the clip, the notes that go past it cut).
        The random effects give one of their results. */
    inline std::vector<RenderedNote> renderOffline (const std::vector<std::pair<juce::String, std::vector<float>>>& chain,
                                                    const std::vector<RenderedNote>& notes, double length, double bpm = 120.0)
    {
        std::vector<std::unique_ptr<AudioEffectModule>> modules;
        for (const auto& [type, values] : chain)
            if (auto module = create (type))
            {
                for (int i = 0; i < (int) values.size(); ++i)
                    module->setParameter (i, values[(size_t) i]);
                modules.push_back (std::move (module));
            }
        std::vector<RenderedNote> result;
        std::array<std::pair<double, float>, 128> playing;  // Start (-1: not playing) and velocity
        playing.fill ({ -1.0, 0.0f });
        const double sliceBeats = 1.0 / 64.0;
        const int samplesPerSlice = juce::jmax (1, (int) (sliceBeats * 60.0 / bpm * 48000.0));
        juce::MidiBuffer buffer;
        buffer.ensureSize (8192);
        for (double beat = 0.0; beat < length - 1.0e-9; beat += sliceBeats)
        {
            buffer.clear();
            const double end = beat + sliceBeats;
            auto position = [&] (double t) { return juce::jlimit (0, samplesPerSlice - 1, (int) ((t - beat) / sliceBeats * samplesPerSlice)); };
            for (const auto& n : notes)
            {
                const double off = juce::jmin (n.start + n.length, length - 1.0e-6);
                if (off >= beat && off < end)
                    buffer.addEvent (juce::MidiMessage::noteOff (1, n.note), position (off));
            }
            for (const auto& n : notes)
                if (n.start >= beat && n.start < end)
                    buffer.addEvent (juce::MidiMessage::noteOn (1, n.note, n.velocity), position (n.start));
            const MidiEffectContext context { beat, sliceBeats, samplesPerSlice, true };
            for (auto& module : modules)
                module->processMidi (buffer, context);
            for (const auto metadata : buffer)
            {
                const auto message = metadata.getMessage();
                if (! message.isNoteOnOrOff())
                    continue;
                const double t = beat + (double) metadata.samplePosition / samplesPerSlice * sliceBeats;
                auto& [start, velocity] = playing[(size_t) message.getNoteNumber()];
                if (start >= 0.0)
                    result.push_back ({ message.getNoteNumber(), start, juce::jmax (sliceBeats, t - start), velocity });
                start = message.isNoteOn() ? t : -1.0;
                velocity = message.getFloatVelocity();
            }
        }
        for (int n = 0; n < 128; ++n)
            if (playing[(size_t) n].first >= 0.0)
                result.push_back ({ n, playing[(size_t) n].first, length - playing[(size_t) n].first, playing[(size_t) n].second });
        return result;
    }
}
