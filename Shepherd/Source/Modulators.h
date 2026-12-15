/*
  ==============================================================================

    Modulators.h

    The modulators of a track: up to 4 (slots 1 to 4), each an LFO, an
    envelope or a step sequence, that move parameters of the track (its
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
    - Steps: 1 to 16 values (0..100 %), one per step of the rate (on the beat,
      or from each note), with glide (to the next value) and polarity.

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
    constexpr int numSlots = 4, maxTargets = 8, maxSteps = 16, maxParameters = 8 + maxSteps;

    /** The slots' ids ("1" to "4") and the types of modulators. */
    inline juce::String slotId (int slot) { return juce::String (slot + 1); }
    inline int slotIndex (const juce::String& id) { const int n = id.getIntValue(); return id == juce::String (n) && n >= 1 && n <= numSlots ? n - 1 : -1; }
    enum Type { none = -1, lfo = 0, envelope = 1, steps = 2 };
    inline const juce::StringArray& types()
    {
        static const juce::StringArray all { "lfo", "envelope", "steps" };
        return all;
    }
    inline int typeIndex (const juce::String& type) { return types().indexOf (type); }
    inline juce::String typeName (int type)
    {
        static const juce::StringArray names { "LFO", "Envelope", "Steps" };
        return juce::isPositiveAndBelow (type, names.size()) ? names[type] : juce::String ("Empty");
    }
    inline juce::String shortTypeName (int type)
    {
        static const juce::StringArray names { "LFO", "Env", "Steps" };
        return juce::isPositiveAndBelow (type, names.size()) ? names[type] : juce::String ("-");
    }
    /** A slot's name: its type and number ("LFO 1"), or "Slot 1" while empty. */
    inline juce::String getName (int slot, int type)
    {
        return (type == none ? juce::String ("Slot") : typeName (type)) + " " + slotId (slot);
    }

    // Parameters (their order is their index)
    enum LfoParameter { lfoShape, lfoSync, lfoRate, lfoHz, lfoPhase, lfoMode, lfoFade, lfoPolarity };
    enum EnvelopeParameter { envAttack, envDecay, envSustain, envRelease, envMode };
    enum StepsParameter { stepsCount, stepsRate, stepsMode, stepsGlide, stepsPolarity, stepsFirstValue };
    enum LfoShape { sine, triangle, sawUp, sawDown, square, random };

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
                { "glide", "Glide", " %", 0.0f, 100.0f, 0.0f },
                { "polarity", "Polarity", "", 0.0f, 1.0f, 1.0f, -1.0f, { "Bipolar", "Unipolar" } } };
            // The values (a pattern to start from)
            static const float pattern[] { 100.0f, 25.0f, 75.0f, 0.0f, 100.0f, 50.0f, 75.0f, 25.0f };
            for (int i = 0; i < maxSteps; ++i)
                specs.push_back ({ "step" + juce::String (i + 1), "Step " + juce::String (i + 1), " %", 0.0f, 100.0f, pattern[i % 8] });
            return specs;
        }
        return {};
    }
    /** Whether a parameter is integer (the number of steps). */
    inline bool isInteger (const EffectParameterSpec& spec) { return spec.id == "steps"; }

    inline bool isUnipolar (int type, const std::array<float, maxParameters>& p)
    {
        return type == envelope || (type == lfo && p[lfoPolarity] > 0.5f) || (type == steps && p[stepsPolarity] > 0.5f);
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
        double phase = 0.0;       // LFO: cycles (fraction)
        double cyclesSinceNote = 0.0;  // (Steps: steps)
        double secondsSinceNote = 1.0e6;
        float randomValue = 0.0f, output = 0.0f;
        int lastCycle = 0;
        int step = 0;             // Steps: the current one
        bool noteStarted = false;  // A note restarted it (Note and One shot modes)
        float level = 0.0f;        // Envelope
        enum class Stage { idle, attack, decay, sustain, release } stage = Stage::idle;
        juce::Random random;
    };

    /** Notes of a slice, for the modulators: whether one started, and whether any is held at its end. */
    struct NoteInput
    {
        bool noteOn = false, firstNoteOn = false;  // firstNoteOn: when none was held before
        bool held = false;
    };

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
            case random:   return randomValue;
            default:       return 0.0f;
        }
    }

    /** The value of a step (0..1, or -1..1 bipolar). */
    inline float stepValue (const std::array<float, maxParameters>& p, int step)
    {
        const float value = juce::jlimit (0.0f, 1.0f, p[(size_t) (stepsFirstValue + juce::jlimit (0, maxSteps - 1, step))] * 0.01f);
        return p[stepsPolarity] > 0.5f ? value : value * 2.0f - 1.0f;
    }

    /** Advances a modulator by a slice and returns its value at the slice's start (-1..1, or 0..1 when unipolar). */
    inline float advance (int type, Runtime& runtime, const std::array<float, maxParameters>& p, const MidiEffectContext& context,
                          double sampleRate, const NoteInput& notes)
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
            if (mode != 0 && notes.noteOn)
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
            // A value per step of the rate: on the beat (Free) or from the last note; glide: towards the next one
            const int count = juce::jlimit (1, maxSteps, juce::roundToInt (p[stepsCount]));
            const double stepsPerBeat = 1.0 / rateBeats (juce::roundToInt (p[stepsRate]));
            double position;
            if (p[stepsMode] < 0.5f)
                position = context.beat * stepsPerBeat;
            else
            {
                if (notes.noteOn)
                    runtime.cyclesSinceNote = 0.0;
                position = runtime.cyclesSinceNote;
                runtime.cyclesSinceNote += context.sliceBeats * stepsPerBeat;
            }
            const double whole = std::floor (position);
            const int step = (int) (((juce::int64) whole % count + count) % count);
            const float fraction = (float) (position - whole), glide = p[stepsGlide] * 0.01f;
            float value = stepValue (p, step);
            if (glide > 0.0f && fraction > 1.0f - glide)
                value += (stepValue (p, (step + 1) % count) - value) * (fraction - (1.0f - glide)) / glide;
            runtime.step = step;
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
        if (notes.noteOn && (! legato || notes.firstNoteOn || runtime.stage == Stage::idle || runtime.stage == Stage::release))
            runtime.stage = Stage::attack;
        if (! notes.held && runtime.stage != Stage::idle && runtime.stage != Stage::release && ! notes.noteOn)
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
