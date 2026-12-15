/*
  ==============================================================================

    Polymeter.h

    Polymetric step sequencer clips: each row (a MIDI note of the step sequencer) loops at its own length.
    These read a clip's state (CLIP), on the message thread: the clip (Clip::updatePolymeterLengths), the clip
    editor and the clip grid use them.

    - polymeter: on or off (off: the clip plays as any other clip, its row lengths are kept but not used).
    - A row's length: a STEP_ROW_LENGTH child (note, steps). A row without one, and notes outside the rows, use the
      clip's length (clipLengthInBeats, the "default length").
    - The cycle: the least common multiple of the row lengths, when all rows line up again.
    - The clip's length (what it plays and loops at): the cycle, cropped to maxClipLengthInBeats (always set with
      polymeter on: Clip::updatePolymeterLengths gives the clips that have none 64 bars).

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include <numeric>
#include "defines_shepherd.h"

namespace Polymeter
{
    inline bool isOn (const juce::ValueTree& clip) { return clip.getProperty (ShepherdIDs::polymeter, false); }
    inline double stepSize (const juce::ValueTree& clip) { return juce::jlimit (0.0625, 4.0, (double) clip.getProperty (ShepherdIDs::stepSize, 0.25)); }
    inline int baseNote (const juce::ValueTree& clip) { return juce::jlimit (0, 127, (int) clip.getProperty (ShepherdIDs::stepBaseNote, 36)); }
    inline int numRows (const juce::ValueTree& clip) { return juce::jlimit (1, 64, (int) clip.getProperty (ShepherdIDs::stepRows, 16)); }
    inline double defaultLength (const juce::ValueTree& clip) { return clip.getProperty (ShepherdIDs::clipLengthInBeats, 0.0); }
    inline double maxLength (const juce::ValueTree& clip) { return juce::jmax (0.0, (double) clip.getProperty (ShepherdIDs::maxClipLengthInBeats, 0.0)); }
    inline bool isRow (const juce::ValueTree& clip, int note) { return note >= baseNote (clip) && note < baseNote (clip) + numRows (clip); }

    /** The STEP_ROW_LENGTH child of a note (invalid if it has none). */
    inline juce::ValueTree rowLengthNode (const juce::ValueTree& clip, int note)
    {
        for (const auto& child : clip)
            if (child.hasType (ShepherdIDs::STEP_ROW_LENGTH) && (int) child.getProperty (ShepherdIDs::note, -1) == note)
                return child;
        return {};
    }

    /** The steps of a row's own length (0: it has none, and uses the default length). Kept with polymeter off. */
    inline int rowSteps (const juce::ValueTree& clip, int note)
    {
        const auto node = rowLengthNode (clip, note);
        return node.isValid() ? juce::jmax (0, (int) node.getProperty (ShepherdIDs::steps, 0)) : 0;
    }

    /** How long a note's row loops, in beats: its own length (rows of the step sequencer that have one), else the
        default length. */
    inline double rowLength (const juce::ValueTree& clip, int note)
    {
        const int steps = isRow (clip, note) ? rowSteps (clip, note) : 0;
        return steps > 0 ? steps * stepSize (clip) : defaultLength (clip);
    }

    /** The cycle (beats): the least common multiple of the row lengths, the default one included if a row uses it. */
    inline double cycleLength (const juce::ValueTree& clip)
    {
        constexpr double ticksPerBeat = 960.0;  // The lengths in ticks (a step is at least 1/16 of a beat: 60 ticks)
        constexpr juce::int64 maxTicks = (juce::int64) 1.0e12;
        juce::int64 cycle = 0;
        auto add = [&cycle] (double beats)
        {
            const auto ticks = (juce::int64) std::llround (beats * ticksPerBeat);
            if (ticks <= 0)
                return;
            if (cycle == 0)
                cycle = ticks;
            else if (cycle < maxTicks)
                cycle = juce::jmin (maxTicks, cycle / std::gcd (cycle, ticks) * ticks);
        };
        bool usesDefault = false;
        for (int note = baseNote (clip); note < baseNote (clip) + numRows (clip) && note < 128; ++note)
        {
            const int steps = rowSteps (clip, note);
            if (steps > 0)
                add (steps * stepSize (clip));
            else
                usesDefault = true;
        }
        if (usesDefault)
            add (defaultLength (clip));
        return (double) cycle / ticksPerBeat;
    }

    /** The length the clip plays and loops at: the cycle, cropped to the maximum (0: none). */
    inline double playLength (const juce::ValueTree& clip)
    {
        if (! isOn (clip))
            return defaultLength (clip);
        const double cycle = cycleLength (clip);
        const double maximum = maxLength (clip);
        return maximum > 0.0 && maximum < cycle ? maximum : cycle;
    }

    /** The length of the longest row (beats): the first cycle of every row, what the clip editor shows (the default
        length without polymeter). */
    inline double longestRowLength (const juce::ValueTree& clip)
    {
        if (! isOn (clip))
            return defaultLength (clip);
        double longest = 0.0;
        for (int note = baseNote (clip); note < baseNote (clip) + numRows (clip) && note < 128; ++note)
            longest = juce::jmax (longest, rowLength (clip, note));
        return longest > 0.0 ? longest : defaultLength (clip);
    }

    /** The loop length of a note's events in a polymeter clip (0: they play over the whole clip, as in other clips). */
    inline double loopLength (const juce::ValueTree& clip, int note)
    {
        return isOn (clip) ? rowLength (clip, note) : 0.0;
    }
}
