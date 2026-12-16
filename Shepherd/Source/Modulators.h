/*
  ==============================================================================

    Modulators.h

    The modulators of a track: up to 4 (slots 1 to 4), each an LFO, an
    envelope, a step sequence, random values, the notes' values or an audio
    follower, that move parameters of the track (its
    instrument plugin's, its effects' and their on/off, the CCs of its device)
    away from their values while the audio plays. Each has up to maxTargets
    targets (controllers, see TrackControllers), each with a depth: -1..1 of the
    parameter's range, which a bipolar modulator moves both ways and a
    unipolar one (an envelope, or set so) only up (a negative depth: down).
    The parameters keep their own values (what the knobs show and the session
    saves); the modulation is computed on the audio thread (plugins'
    parameters are set from it on the message thread, at 50 Hz).

    - LFO: shape (sine, triangle, saw up and down, square, random), rate in
      beats (Sync: Tempo) or Hz, phase, mode (Free: follows the beat, or the
      time in Hz; Note: restarts at each note; One shot: one cycle from each
      note), fade (in, after a note restarts it) and polarity.
    - Envelope: attack, decay, sustain and release, started by the track's
      notes (Retrigger: each note restarts it; Legato: only the first of
      notes held together).
    - Steps: 1 to 16 values (0..100 %), one per step of the rate (on the
      beat, or from each note), in order (forward, backward, ping-pong or
      random), each with a chance (a step that doesn't play keeps the value
      before it), with glide (from the value before) and polarity.
    - Random: a random value at each step of the rate (tempo or Hz), smoothed
      from one to the next; with Loop (and the tempo), the same values repeat
      every so many bars (Seed: another sequence).
    - Notes: the track's notes as a value: the velocity or the pitch (between
      Low and High) of the last one, or how many are held (8: all); smoothed,
      and kept after the notes end or back to 0.
    - Audio follower: follows the audio of the track (or another), after its
      effects, by an algorithm (Envelope: its level, with attack, release and
      gain; 0 at -48 dB, 1 at 0 dB). It hears the last block (a few ms late).

    Their notes are the track's after its MIDI effects. Their settings are the
    TRACK_AUDIO property "modulators" (JSON, by slot: {"1": {"type": "lfo",
    "rate": 7, "targets": {...}}}; see TrackAudioEngine::setModulatorType).
    Their parameters are also controllers: "mod:<slot>:<parameter id>" (e.g.
    "mod:1:rate"), and a target's depth "mod:<slot>:target:<n>".

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "TrackAudioEngine.h"


namespace Modulators
{
    constexpr int maxTargets = 8, maxSteps = 16;  // (numSlots and maxParameters: TrackAudioEngine.h)
    static_assert (maxParameters >= 8 + 2 * maxSteps, "Room for the steps' values and chances");

    /** The slots' ids ("1" to "4") and the types of modulators. */
    inline juce::String slotId (int slot) { return juce::String (slot + 1); }
    inline int slotIndex (const juce::String& id) { const int n = id.getIntValue(); return id == juce::String (n) && n >= 1 && n <= numSlots ? n - 1 : -1; }
    enum Type { none = -1, lfo = 0, envelope = 1, steps = 2, random = 3, notes = 4, audio = 5 };
    inline const juce::StringArray& types()
    {
        static const juce::StringArray all { "lfo", "envelope", "steps", "random", "notes", "audio" };
        return all;
    }
    inline int typeIndex (const juce::String& type) { return types().indexOf (type); }
    inline juce::String typeName (int type)
    {
        static const juce::StringArray names { "LFO", "Envelope", "Steps", "Random", "Notes", "Audio follower" };
        return juce::isPositiveAndBelow (type, names.size()) ? names[type] : juce::String ("Empty");
    }
    inline juce::String shortTypeName (int type)
    {
        static const juce::StringArray names { "LFO", "Env", "Steps", "Rand", "Notes", "Audio" };
        return juce::isPositiveAndBelow (type, names.size()) ? names[type] : juce::String ("-");
    }
    /** A slot's name: its type and number ("LFO 1"), or "Slot 1" while empty; short: its short type's. */
    inline juce::String getName (int slot, int type, bool shortName = false)
    {
        return (type == none ? juce::String ("Slot") : shortName ? shortTypeName (type) : typeName (type)) + " " + slotId (slot);
    }

    // Parameters (their order is their index)
    enum LfoParameter { lfoShape, lfoSync, lfoRate, lfoHz, lfoPhase, lfoMode, lfoFade, lfoPolarity };
    enum EnvelopeParameter { envAttack, envDecay, envSustain, envRelease, envMode };
    enum StepsParameter { stepsCount, stepsRate, stepsMode, stepsOrder, stepsGlide, stepsPolarity, stepsFirstValue,
                          stepsFirstChance = stepsFirstValue + maxSteps };
    enum StepsOrder { forward, backward, pingPong, randomOrder };
    enum RandomParameter { randomSync, randomRate, randomHz, randomSmooth, randomLoop, randomSeed, randomPolarity };
    enum NotesParameter { notesSource, notesLow, notesHigh, notesSmooth, notesAfter, notesPolarity };
    enum NotesSource { velocity, pitch, count };
    enum AudioParameter { audioAlgorithm, audioTrack, audioAttack, audioRelease, audioGain };
    enum LfoShape { sine, triangle, sawUp, sawDown, square, randomShape };

    /** The tempo rates (their names) and their lengths in beats. */
    inline const juce::StringArray& rateNames()
    {
        static const juce::StringArray names { "8 bars", "4 bars", "2 bars", "1 bar", "1/2", "1/4", "1/4T", "1/8", "1/8T", "1/16", "1/16T", "1/32" };
        return names;
    }
    inline double rateBeats (int index)
    {
        static const double beats[] { 32.0, 16.0, 8.0, 4.0, 2.0, 1.0, 2.0 / 3.0, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125 };
        return beats[juce::jlimit (0, 11, index)];
    }

    /** The tracks an audio follower can follow: this one (0, the default), or track 1 to 16. */
    inline juce::StringArray trackChoices()
    {
        juce::StringArray choices { "This track" };
        for (int i = 1; i <= 16; ++i)
            choices.add ("Track " + juce::String (i));
        return choices;
    }

    inline std::vector<EffectParameterSpec> getParameters (int type)
    {
        if (type == envelope)
            return { { "attack", "Attack", " ms", 0.0f, 5000.0f, 10.0f, 300.0f },
                     { "decay", "Decay", " ms", 1.0f, 5000.0f, 300.0f, 400.0f },
                     { "sustain", "Sustain", " %", 0.0f, 100.0f, 50.0f },
                     { "release", "Release", " ms", 1.0f, 10000.0f, 300.0f, 600.0f },
                     { "mode", "Mode", "", 0.0f, 1.0f, 0.0f, -1.0f, { "Retrigger", "Legato" } } };
        if (type == lfo)
            return { { "shape", "Shape", "", 0.0f, 5.0f, 0.0f, -1.0f, { "Sine", "Triangle", "Saw up", "Saw down", "Square", "Random" } },
                     { "sync", "Sync", "", 0.0f, 1.0f, 1.0f, -1.0f, { "Hz", "Tempo" } },
                     { "rate", "Rate", "", 0.0f, 11.0f, 3.0f, -1.0f, rateNames() },
                     { "hz", "Hz", " Hz", 0.02f, 20.0f, 1.0f, 1.0f },
                     { "phase", "Phase", " deg", 0.0f, 360.0f, 0.0f },
                     { "mode", "Mode", "", 0.0f, 2.0f, 0.0f, -1.0f, { "Free", "Note", "One shot" } },
                     { "fade", "Fade", " ms", 0.0f, 4000.0f, 0.0f, 500.0f },
                     { "polarity", "Polarity", "", 0.0f, 1.0f, 0.0f, -1.0f, { "Bipolar", "Unipolar" } } };
        if (type == steps)
        {
            std::vector<EffectParameterSpec> specs {
                { "steps", "Steps", "", 1.0f, (float) maxSteps, 8.0f },
                { "rate", "Rate", "", 0.0f, 11.0f, 9.0f, -1.0f, rateNames() },
                { "mode", "Mode", "", 0.0f, 1.0f, 0.0f, -1.0f, { "Free", "Note" } },
                { "order", "Order", "", 0.0f, 3.0f, 0.0f, -1.0f, { "Forward", "Backward", "Ping-pong", "Random" } },
                { "glide", "Glide", " %", 0.0f, 100.0f, 0.0f },
                { "polarity", "Polarity", "", 0.0f, 1.0f, 1.0f, -1.0f, { "Bipolar", "Unipolar" } } };
            // The values (a pattern to start from), then the chances
            static const float pattern[] { 100.0f, 25.0f, 75.0f, 0.0f, 100.0f, 50.0f, 75.0f, 25.0f };
            for (int i = 0; i < maxSteps; ++i)
                specs.push_back ({ "step" + juce::String (i + 1), "Step " + juce::String (i + 1), " %", 0.0f, 100.0f, pattern[i % 8] });
            for (int i = 0; i < maxSteps; ++i)
                specs.push_back ({ "chance" + juce::String (i + 1), "Chance " + juce::String (i + 1), " %", 0.0f, 100.0f, 100.0f });
            return specs;
        }
        if (type == random)
            return { { "sync", "Sync", "", 0.0f, 1.0f, 1.0f, -1.0f, { "Hz", "Tempo" } },
                     { "rate", "Rate", "", 0.0f, 11.0f, 7.0f, -1.0f, rateNames() },
                     { "hz", "Hz", " Hz", 0.02f, 20.0f, 2.0f, 1.0f },
                     { "smooth", "Smooth", " %", 0.0f, 100.0f, 0.0f },
                     { "loop", "Loop", "", 0.0f, 4.0f, 0.0f, -1.0f, { "Off", "1 bar", "2 bars", "4 bars", "8 bars" } },
                     { "seed", "Seed", "", 0.0f, 99.0f, 1.0f },
                     { "polarity", "Polarity", "", 0.0f, 1.0f, 0.0f, -1.0f, { "Bipolar", "Unipolar" } } };
        if (type == notes)
            return { { "source", "Source", "", 0.0f, 2.0f, 0.0f, -1.0f, { "Velocity", "Pitch", "Notes held" } },
                     { "low", "Low", "", 0.0f, 127.0f, 36.0f },
                     { "high", "High", "", 0.0f, 127.0f, 96.0f },
                     { "smooth", "Smooth", " ms", 0.0f, 2000.0f, 0.0f, 200.0f },
                     { "after", "After notes", "", 0.0f, 1.0f, 0.0f, -1.0f, { "Hold", "Back to 0" } },
                     { "polarity", "Polarity", "", 0.0f, 1.0f, 1.0f, -1.0f, { "Bipolar", "Unipolar" } } };
        if (type == audio)
            return { { "algorithm", "Follow", "", 0.0f, 0.0f, 0.0f, -1.0f, { "Envelope" } },
                     { "track", "Track", "", 0.0f, 16.0f, 0.0f, -1.0f, trackChoices() },
                     { "attack", "Attack", " ms", 0.1f, 500.0f, 10.0f, 30.0f },
                     { "release", "Release", " ms", 1.0f, 2000.0f, 150.0f, 200.0f },
                     { "gain", "Gain", " dB", -24.0f, 24.0f, 0.0f } };
        return {};
    }
    /** Whether a parameter is integer (steps, seeds, notes, tracks). */
    inline bool isInteger (const EffectParameterSpec& spec)
    {
        return spec.choices.isEmpty() && (spec.id == "steps" || spec.id == "seed" || spec.id == "low" || spec.id == "high" || spec.id == "track");
    }
    /** Whether a parameter is shown as a control: not the rate or the Hz unused (by Sync), nor the steps' values and
        chances (drawn, or on their own pages). */
    inline bool isShownAsControl (int type, const juce::String& id, bool tempo)
    {
        if ((type == lfo || type == random) && ((id == "rate" && ! tempo) || (id == "hz" && tempo)))
            return false;
        return ! (type == steps && ((id.startsWith ("step") && id != "steps") || id.startsWith ("chance")));
    }

    /** A parameter's value as text, for those shown otherwise than as numbers (notes, tracks); empty: as a number. */
    inline juce::String valueText (const EffectParameterSpec& spec, float value)
    {
        if (spec.id == "low" || spec.id == "high")
            return juce::MidiMessage::getMidiNoteName (juce::roundToInt (value), true, true, 3);
        if (spec.id == "track")
            return value < 0.5f ? juce::String ("This track") : "Track " + juce::String (juce::roundToInt (value));
        return isInteger (spec) ? juce::String (juce::roundToInt (value)) : juce::String();
    }

    inline bool isUnipolar (int type, const std::array<float, maxParameters>& p)
    {
        switch (type)
        {
            case lfo:    return p[lfoPolarity] > 0.5f;
            case steps:  return p[stepsPolarity] > 0.5f;
            case random: return p[randomPolarity] > 0.5f;
            case notes:  return p[notesPolarity] > 0.5f;
            default:     return true;  // Envelopes and audio followers
        }
    }
    /** The share of a target's depth the modulator can move it, down and up (for the ranges the knobs show). */
    inline juce::Range<float> outputRange (bool unipolar)
    {
        return unipolar ? juce::Range<float> (0.0f, 1.0f) : juce::Range<float> (-1.0f, 1.0f);
    }

    /** What a modulator plays (audio thread): its state between slices. */
    struct Runtime
    {
        int type = none;          // (it starts again when the type changes)
        double phase = 0.0;       // LFO and random (Hz): cycles
        double cyclesSinceNote = 0.0;  // (Steps: steps)
        double secondsSinceNote = 1.0e6;
        float randomValue = 0.0f, output = 0.0f;
        juce::int64 lastCycle = std::numeric_limits<juce::int64>::min();  // (none yet)
        int step = 0;             // Steps: the current one
        int direction = 1;        // Steps, ping-pong
        float value = 0.0f, previous = 0.0f;  // Steps and random: the value now and the one before (0..1)
        bool noteStarted = false;  // A note restarted it (Note and One shot modes)
        float level = 0.0f;        // Envelope
        enum class Stage { idle, attack, decay, sustain, release } stage = Stage::idle;
        juce::Random random;
    };

    /** What a slice gives the modulators: its notes (whether one started, and whether any is held at its end; the
        last one started, and how many are held), and the audio level the modulator follows. */
    struct Input
    {
        bool noteOn = false, firstNoteOn = false;  // firstNoteOn: when none was held before
        bool held = false;
        int lastNote = -1, numHeld = 0;
        float lastVelocity = 0.0f;  // 0..1
        float audioLevel = 0.0f;    // RMS (linear)
    };

    /** A value from a seed and an index, always the same (0..1). */
    inline float hashValue (int seed, juce::int64 index)
    {
        auto x = (juce::uint64) (index * 2654435761LL) ^ ((juce::uint64) seed * 0x9E3779B97F4A7C15ULL);
        x ^= x >> 33; x *= 0xff51afd7ed558ccdULL; x ^= x >> 33; x *= 0xc4ceb9fe1a85ec53ULL; x ^= x >> 33;
        return (float) (x >> 40) / (float) (1 << 24);
    }
    inline double loopBeats (int loop) { return loop <= 0 ? 0.0 : 4.0 * (double) (1 << (loop - 1)); }

    inline float lfoShapeValue (int shape, double phase, float randomValue)
    {
        const float p = (float) (phase - std::floor (phase));
        switch (shape)
        {
            case sine:     return std::sin (p * juce::MathConstants<float>::twoPi);
            case triangle: return p < 0.25f ? p * 4.0f : p < 0.75f ? 2.0f - p * 4.0f : p * 4.0f - 4.0f;
            case sawUp:    return p * 2.0f - 1.0f;
            case sawDown:  return 1.0f - p * 2.0f;
            case square:   return p < 0.5f ? 1.0f : -1.0f;
            case randomShape: return randomValue;
            default:       return 0.0f;
        }
    }

    /** The value of a step (0..1, or -1..1 bipolar). */
    inline float stepValue (const std::array<float, maxParameters>& p, int step)
    {
        const float value = juce::jlimit (0.0f, 1.0f, p[(size_t) (stepsFirstValue + juce::jlimit (0, maxSteps - 1, step))] * 0.01f);
        return p[stepsPolarity] > 0.5f ? value : value * 2.0f - 1.0f;
    }
    /** The step played at a position of the sequence (in steps), by the order (not random). */
    inline int stepAt (int order, juce::int64 position, int count)
    {
        if (count <= 1)
            return 0;
        if (order == backward)
            return count - 1 - (int) (((position % count) + count) % count);
        if (order == pingPong)
        {
            const juce::int64 period = 2 * (count - 1), at = ((position % period) + period) % period;
            return (int) (at < count ? at : period - at);
        }
        return (int) (((position % count) + count) % count);
    }
    /** From the previous value to the new one over the first part of a step (glide: that part, 0..1). */
    inline float glideValue (float previous, float value, float fraction, float glide)
    {
        if (glide <= 0.0f || fraction >= glide)
            return value;
        return previous + (value - previous) * (fraction / glide);
    }

    /** Advances a modulator by a slice and returns its value at the slice's start (-1..1, or 0..1 when unipolar). */
    inline float advance (int type, Runtime& runtime, const std::array<float, maxParameters>& p, const MidiEffectContext& context,
                          double sampleRate, const Input& input)
    {
        if (runtime.type != type)
        {
            const auto random = runtime.random;
            runtime = Runtime();
            runtime.random = random;
            runtime.type = type;
        }
        const double seconds = sampleRate > 0.0 ? (double) context.numSamples / sampleRate : 0.0;
        if (type == lfo)
        {
            const int mode = juce::roundToInt (p[lfoMode]);
            const bool tempo = p[lfoSync] > 0.5f;
            const double cyclesPerBeat = 1.0 / rateBeats (juce::roundToInt (p[lfoRate]));
            const double step = tempo ? context.sliceBeats * cyclesPerBeat : seconds * (double) juce::jmax (0.001f, p[lfoHz]);
            if (mode != 0 && input.noteOn)
            {
                runtime.cyclesSinceNote = 0.0;
                runtime.secondsSinceNote = 0.0;
                runtime.noteStarted = true;
            }
            double cycles;
            if (mode == 0)
            {
                // Free: with the tempo, on the beat (the same phase each time a clip plays); in Hz, running on
                cycles = tempo ? context.beat * cyclesPerBeat : runtime.phase;
                runtime.phase += step;
            }
            else
            {
                // From the last note (One shot: one cycle, then it stays at its end)
                cycles = runtime.noteStarted ? runtime.cyclesSinceNote : 0.0;
                if (mode == 2)
                    cycles = juce::jmin (cycles, 0.9999);
                runtime.cyclesSinceNote += step;
            }
            cycles += (double) p[lfoPhase] / 360.0;
            const int cycle = (int) std::floor (cycles);
            if (cycle != runtime.lastCycle)
            {
                runtime.lastCycle = cycle;
                runtime.randomValue = runtime.random.nextFloat() * 2.0f - 1.0f;
            }
            float value = lfoShapeValue (juce::roundToInt (p[lfoShape]), cycles, runtime.randomValue);
            if (p[lfoPolarity] > 0.5f)
                value = value * 0.5f + 0.5f;
            // Fade in after a note restarted it
            const double fade = (double) p[lfoFade] * 0.001;
            if (mode != 0 && fade > 0.0)
                value *= (float) juce::jlimit (0.0, 1.0, runtime.secondsSinceNote / fade);
            runtime.secondsSinceNote += seconds;
            runtime.output = value;
            return value;
        }

        if (type == steps)
        {
            // A value per step of the rate: on the beat (Free) or from the last note, in its order; a step that doesn't
            // play (its chance) keeps the value before it; glide: from the value before
            const int count = juce::jlimit (1, maxSteps, juce::roundToInt (p[stepsCount]));
            const double stepsPerBeat = 1.0 / rateBeats (juce::roundToInt (p[stepsRate]));
            double position;
            if (p[stepsMode] < 0.5f)
                position = context.beat * stepsPerBeat;
            else
            {
                if (input.noteOn)
                {
                    runtime.cyclesSinceNote = 0.0;
                    runtime.lastCycle = std::numeric_limits<juce::int64>::min();
                }
                position = runtime.cyclesSinceNote;
                runtime.cyclesSinceNote += context.sliceBeats * stepsPerBeat;
            }
            const auto whole = (juce::int64) std::floor (position);
            if (whole != runtime.lastCycle)
            {
                // The next step
                const int order = juce::roundToInt (p[stepsOrder]);
                const bool first = runtime.lastCycle == std::numeric_limits<juce::int64>::min();
                runtime.lastCycle = whole;
                const int step = order == randomOrder ? runtime.random.nextInt (count) : stepAt (order, whole, count);
                const float chance = juce::jlimit (0.0f, 1.0f, p[(size_t) (stepsFirstChance + step)] * 0.01f);
                runtime.previous = first ? stepValue (p, step) : runtime.value;
                if (first || chance >= 1.0f || runtime.random.nextFloat() < chance)
                {
                    runtime.value = stepValue (p, step);
                    runtime.step = step;
                }
            }
            const float value = glideValue (runtime.previous, runtime.value, (float) (position - (double) whole), p[stepsGlide] * 0.01f);
            runtime.output = value;
            return value;
        }

        if (type == random)
        {
            // A value per step of the rate (on the beat, or in Hz); with Loop (and the tempo) the same ones every so
            // many bars, from the seed; smooth: from the one before
            const bool tempo = p[randomSync] > 0.5f;
            const double stepBeats = rateBeats (juce::roundToInt (p[randomRate]));
            double position;
            if (tempo)
                position = context.beat / stepBeats;
            else
            {
                position = runtime.phase;
                runtime.phase += seconds * (double) juce::jmax (0.001f, p[randomHz]);
            }
            const auto whole = (juce::int64) std::floor (position);
            const double loop = loopBeats (juce::roundToInt (p[randomLoop]));
            const int seed = juce::roundToInt (p[randomSeed]);
            if (whole != runtime.lastCycle)
            {
                const bool first = runtime.lastCycle == std::numeric_limits<juce::int64>::min();
                runtime.lastCycle = whole;
                if (tempo && loop > 0.0)
                {
                    const auto length = (juce::int64) juce::jmax (1.0, std::round (loop / stepBeats));
                    auto at = [length] (juce::int64 i) { return ((i % length) + length) % length; };
                    runtime.value = hashValue (seed, at (whole));
                    runtime.previous = hashValue (seed, at (whole - 1));
                }
                else
                {
                    runtime.previous = runtime.value;
                    runtime.value = runtime.random.nextFloat();
                    if (first)
                        runtime.previous = runtime.value;
                }
            }
            float value = glideValue (runtime.previous, runtime.value, (float) (position - (double) whole), p[randomSmooth] * 0.01f);
            if (p[randomPolarity] < 0.5f)
                value = value * 2.0f - 1.0f;
            runtime.output = value;
            return value;
        }

        if (type == notes || type == audio)
        {
            // Towards a target: the notes' (velocity, pitch, how many are held), or the level of the audio followed
            float target, rising = 0.0f, falling = 0.0f;  // (ms)
            if (type == notes)
            {
                const int source = juce::roundToInt (p[notesSource]);
                if (input.noteOn || source == count)
                {
                    if (source == velocity)
                        runtime.value = input.lastVelocity;
                    else if (source == pitch && input.lastNote >= 0)
                    {
                        const float low = p[notesLow], high = p[notesHigh];
                        runtime.value = std::abs (high - low) < 0.5f ? 0.5f : juce::jlimit (0.0f, 1.0f, ((float) input.lastNote - low) / (high - low));
                    }
                    else if (source == count)
                        runtime.value = juce::jmin (1.0f, (float) input.numHeld / 8.0f);
                }
                target = ! input.held && p[notesAfter] > 0.5f ? 0.0f : runtime.value;
                rising = falling = p[notesSmooth];
            }
            else
            {
                // Envelope: the level in dB, from -48 (0) to 0 (1), with the gain
                const float db = juce::Decibels::gainToDecibels (input.audioLevel, -100.0f) + p[audioGain];
                target = juce::jlimit (0.0f, 1.0f, (db + 48.0f) / 48.0f);
                rising = p[audioAttack];
                falling = p[audioRelease];
            }
            const float milliseconds = target > runtime.level ? rising : falling;
            if (milliseconds <= 0.0f)
                runtime.level = target;
            else
                runtime.level = target + (runtime.level - target) * (float) std::exp (-seconds * 1000.0 / (double) milliseconds);
            float value = runtime.level;
            if (type == notes && p[notesPolarity] < 0.5f)
                value = value * 2.0f - 1.0f;
            runtime.output = value;
            return value;
        }

        if (type != envelope)
        {
            runtime.output = 0.0f;
            return 0.0f;
        }
        // Envelope: attack (linear), then decay and release (exponential, about done at their times)
        using Stage = Runtime::Stage;
        const bool legato = p[envMode] > 0.5f;
        if (input.noteOn && (! legato || input.firstNoteOn || runtime.stage == Stage::idle || runtime.stage == Stage::release))
            runtime.stage = Stage::attack;
        if (! input.held && runtime.stage != Stage::idle && runtime.stage != Stage::release && ! input.noteOn)
            runtime.stage = Stage::release;
        const float value = runtime.level;
        const float sustain = juce::jlimit (0.0f, 1.0f, p[envSustain] * 0.01f);
        auto towards = [seconds] (float from, float to, float milliseconds)
        {
            const double k = std::exp (-seconds * 5.0 / juce::jmax (0.001, (double) milliseconds * 0.001));
            return to + (from - to) * (float) k;
        };
        switch (runtime.stage)
        {
            case Stage::attack:
                runtime.level += (float) (seconds / juce::jmax (0.0005, (double) p[envAttack] * 0.001));
                if (runtime.level >= 1.0f)
                {
                    runtime.level = 1.0f;
                    runtime.stage = Stage::decay;
                }
                break;
            case Stage::decay:
                runtime.level = towards (runtime.level, sustain, p[envDecay]);
                if (std::abs (runtime.level - sustain) < 0.001f)
                    runtime.stage = Stage::sustain;
                break;
            case Stage::sustain:
                runtime.level = sustain;
                break;
            case Stage::release:
                runtime.level = towards (runtime.level, 0.0f, p[envRelease]);
                if (runtime.level < 0.0005f)
                {
                    runtime.level = 0.0f;
                    runtime.stage = Stage::idle;
                }
                break;
            case Stage::idle:
                break;
        }
        runtime.output = value;
        return value;
    }
}
