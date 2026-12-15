/*
  ==============================================================================

    ClipGenerators.h

    The clip editor's generators that follow a key, and Euclidean rhythms:

    - Melody: a phrase in the scale that moves mostly by steps, on the chords of
      the progression on the strong beats, ending on the root.
    - Arpeggio: the chords of the progression (one per bar) arpeggiated over two
      octaves (up, down, up and down, random or broken).
    - Chords: the progression as chords (triads or sevenths) of the scale, held,
      in halves or as offbeat stabs.
    - Bassline: the roots of the progression, with fifths, octaves and notes that
      lead to the next chord.
    - Euclidean (step sequencer): each row hits evenly spread over its steps,
      rotated; the lower rows hit less.

    Chords are built from the scale (thirds of the scale from the degree), so
    they work with every scale. Density goes from 1 to 15.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "PadLayouts.h"

namespace ClipGenerators
{
    struct Note
    {
        int midiNote = 60;
        double timestamp = 0.0, duration = 0.25;
        float velocity = 0.8f;
    };

    /** Chords on the degrees of the scale (named from 1; the data from 0), one per bar. */
    struct Progression { const char* name; std::vector<int> degrees; };

    inline const std::vector<Progression>& progressions()
    {
        static const std::vector<Progression> list {
            { "1 5 6 4", { 0, 4, 5, 3 } }, { "6 4 1 5", { 5, 3, 0, 4 } }, { "1 6 4 5", { 0, 5, 3, 4 } },
            { "2 5 1 1", { 1, 4, 0, 0 } }, { "1 4 5 4", { 0, 3, 4, 3 } }, { "1 6 3 7", { 0, 5, 2, 6 } },
            { "1 4 5 1", { 0, 3, 4, 0 } }, { "1 7 6 7", { 0, 6, 5, 6 } }, { "1 4 1 5", { 0, 3, 0, 4 } },
            { "1 2", { 0, 1 } }, { "1", { 0 } },
        };
        return list;
    }

    inline const juce::StringArray& styleNames (int algorithm)
    {
        static const juce::StringArray arpeggio { "Up", "Down", "Up and down", "Random", "Broken" },
                                       chords { "Held", "Halves", "Stabs" }, other { "Default" };
        return algorithm == 4 ? arpeggio : algorithm == 5 ? chords : other;
    }

    struct Settings
    {
        double length = 8.0;          // Beats
        int beatsPerBar = 4;
        int density = 5;              // 1..15
        int key = 0;                  // Pitch class of the root (0: C)
        int scale = 1;                // PadScales::all()
        int octave = 3;               // Of the root (C3 is 60)
        int progression = 0;
        int style = 0;
        bool sevenths = false;
    };

    /** The note of a scale degree (any integer: other octaves), from the root note. */
    inline int degreeNote (const Settings& s, int degree)
    {
        const auto& intervals = PadScales::all()[(size_t) juce::jlimit (0, (int) PadScales::all().size() - 1, s.scale)].intervals;
        const int size = (int) intervals.size();
        const int octaves = degree >= 0 ? degree / size : -((-degree + size - 1) / size);
        const int index = degree - octaves * size;
        return 12 * (s.octave + 2) + s.key + 12 * octaves + intervals[(size_t) index];
    }

    /** The degrees of the chord on a degree (thirds of the scale). */
    inline std::vector<int> chordDegrees (const Settings& s, int degree)
    {
        std::vector<int> degrees { degree, degree + 2, degree + 4 };
        if (s.sevenths)
            degrees.push_back (degree + 6);
        return degrees;
    }

    /** The chord degree of the progression at a time. */
    inline int chordAt (const Settings& s, double time)
    {
        const auto& degrees = progressions()[(size_t) juce::jlimit (0, (int) progressions().size() - 1, s.progression)].degrees;
        const int bar = (int) std::floor (time / juce::jmax (1, s.beatsPerBar));
        return degrees[(size_t) (bar % (int) degrees.size())];
    }

    inline float humanise (juce::Random& random, float velocity) { return juce::jlimit (0.05f, 1.0f, velocity + (random.nextFloat() - 0.5f) * 0.1f); }

    inline std::vector<Note> melody (const Settings& s, juce::Random& random)
    {
        // Eighths, sixteenths at high densities; a note on most strong beats
        const double step = s.density > 10 ? 0.25 : 0.5;
        const int steps = (int) std::floor (s.length / step);
        const double probability = 0.25 + 0.05 * s.density;
        std::vector<Note> notes;
        int degree = random.nextInt (3) * 2;  // Root, third or fifth
        for (int i = 0; i < steps; ++i)
        {
            const double time = i * step;
            const bool strong = std::fmod (time, 1.0) == 0.0;
            if (random.nextDouble() > (strong ? probability + 0.3 : probability))
                continue;
            if (i == 0 || (strong && random.nextDouble() < 0.6))
            {
                // A chord note near the last one
                const auto chord = chordDegrees (s, chordAt (s, time));
                int best = degree, distance = 1000;
                for (int octave = -2; octave <= 2; ++octave)
                    for (int d : chord)
                    {
                        const int candidate = d + 7 * octave;
                        const int dist = std::abs (candidate - degree) + random.nextInt (2);
                        if (dist < distance)
                        {
                            best = candidate;
                            distance = dist;
                        }
                    }
                degree = best;
            }
            else
            {
                // Mostly steps, some leaps
                const int moves[] = { -1, 1, -1, 1, -2, 2, 0, -3, 3, 4 };
                degree += moves[random.nextInt (10)];
            }
            degree = juce::jlimit (-3, 10, degree);
            notes.push_back ({ degreeNote (s, degree), time, step, humanise (random, strong ? 0.9f : 0.75f) });
        }
        // The last note on the root
        if (! notes.empty())
        {
            auto& last = notes.back();
            last.midiNote = degreeNote (s, degree > 3 ? 7 : 0);
        }
        // Held until the next note (at most two beats), sometimes shorter
        for (size_t i = 0; i < notes.size(); ++i)
        {
            const double next = i + 1 < notes.size() ? notes[i + 1].timestamp : s.length;
            const double gap = juce::jmin (2.0, next - notes[i].timestamp);
            notes[i].duration = random.nextDouble() < 0.25 ? juce::jmax (step * 0.5, gap * 0.5) : gap * 0.95;
        }
        return notes;
    }

    inline std::vector<Note> arpeggio (const Settings& s, juce::Random& random)
    {
        const double step = s.density > 10 ? 0.125 : s.density > 4 ? 0.25 : 0.5;
        const int steps = (int) std::floor (s.length / step);
        std::vector<Note> notes;
        for (int i = 0; i < steps; ++i)
        {
            const double time = i * step;
            // The chord over two octaves
            std::vector<int> tones;
            for (int octave = 0; octave < 2; ++octave)
                for (int d : chordDegrees (s, chordAt (s, time)))
                    tones.push_back (degreeNote (s, d + 7 * octave));
            const int count = (int) tones.size();
            int index = i;
            switch (s.style)
            {
                case 1: index = count - 1 - i % count; break;
                case 2: { const int cycle = 2 * count - 2; const int p = i % cycle; index = p < count ? p : cycle - p; break; }
                case 3: index = random.nextInt (count); break;
                case 4: { const int broken[] = { 0, 2, 1, 3, 2, 4, 3, 5 }; index = broken[i % 8] % count; break; }
                default: index = i % count; break;
            }
            const bool beat = std::fmod (time, 1.0) == 0.0;
            notes.push_back ({ tones[(size_t) juce::jlimit (0, count - 1, index)], time, step * 0.9, humanise (random, beat ? 0.9f : 0.7f) });
        }
        return notes;
    }

    inline std::vector<Note> chords (const Settings& s, juce::Random& random)
    {
        const double bar = juce::jmax (1, s.beatsPerBar);
        std::vector<Note> notes;
        auto addChord = [&] (double time, double duration, float velocity)
        {
            const auto degrees = chordDegrees (s, chordAt (s, time));
            // Close to the root: the upper notes an octave down if too high
            for (int d : degrees)
            {
                int note = degreeNote (s, d);
                if (note - degreeNote (s, 0) > 9)
                    note -= 12;
                notes.push_back ({ note, time, duration, humanise (random, velocity) });
            }
            notes.push_back ({ degreeNote (s, degrees.front()) - 12, time, duration, humanise (random, velocity * 0.9f) });  // The root below
        };
        for (double time = 0.0; time < s.length - 0.001; time += bar)
        {
            const double length = juce::jmin (bar, s.length - time);
            switch (s.style)
            {
                case 1:
                    for (double t = 0.0; t < length - 0.001; t += bar / 2.0)
                        addChord (time + t, juce::jmin (bar / 2.0, length - t) * 0.95, t == 0.0 ? 0.85f : 0.7f);
                    break;
                case 2:
                    // Offbeat stabs (more with the density)
                    for (double t = 0.5; t < length; t += 1.0)
                        if (random.nextInt (15) < s.density + 4)
                            addChord (time + t, 0.2, 0.8f);
                    break;
                default: addChord (time, length * 0.98, 0.8f); break;
            }
        }
        return notes;
    }

    inline std::vector<Note> bassline (const Settings& s, juce::Random& random)
    {
        Settings low = s;
        low.octave = s.octave - 1;
        const double step = 0.5;
        const int steps = (int) std::floor (s.length / step);
        const double bar = juce::jmax (1, s.beatsPerBar);
        std::vector<Note> notes;
        for (int i = 0; i < steps; ++i)
        {
            const double time = i * step;
            const double inBar = std::fmod (time, bar);
            const int chord = chordAt (s, time);
            const bool first = inBar == 0.0, beat = std::fmod (time, 1.0) == 0.0;
            if (! first && random.nextInt (16) >= (beat ? s.density + 4 : s.density))
                continue;
            int degree = chord;
            if (inBar >= bar - step && time + step < s.length)
            {
                // A step to the next chord's root
                const int next = chordAt (s, time + step);
                degree = next + (random.nextBool() ? 1 : -1);
            }
            else if (! first)
            {
                const int choices[] = { 0, 0, 0, 4, 4, 7, 2 };
                degree = chord + choices[random.nextInt (7)];
            }
            notes.push_back ({ degreeNote (low, degree), time, step * (beat ? 0.9 : 0.6), humanise (random, first ? 1.0f : beat ? 0.85f : 0.7f) });
        }
        return notes;
    }

    /** k hits spread over n steps (Bjorklund's pattern, as Bresenham). */
    inline std::vector<bool> euclidean (int hits, int steps, int rotation)
    {
        std::vector<bool> pattern ((size_t) juce::jmax (1, steps), false);
        if (hits <= 0)
            return pattern;
        for (int i = 0; i < steps; ++i)
            pattern[(size_t) ((i + rotation) % steps)] = ((i * hits) % steps) < hits;
        return pattern;
    }
}
