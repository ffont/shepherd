/*
  ==============================================================================

    PadLayouts.h

    Note layouts of pads (shared by the Push 2 note modes and the on-screen
    keyboard's pads), as the Python controller's melodic and rhythmic modes:

    - Melodic (8 columns): rows a fourth (5 semitones) apart from the root note
      at the bottom left. The root notes are shown in the track colour, the
      other notes of the scale bright and the ones out of it dark.
    - Drums (4x4): 16 notes from the bottom left, 4 per row (36..51 as drum
      racks, the Push 2 rhythmic mode's main grid), in banks of 16.

    And the scales of the melodic layout, and note names (60 is C3).

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>

namespace MidiNoteNames
{
    /** Note 60 is C3 (as the Python controller and the clip editor). */
    inline juce::String name (int note) { return juce::MidiMessage::getMidiNoteName (note, true, true, 3); }
    inline juce::String pitchClass (int note) { return juce::MidiMessage::getMidiNoteName (note, true, false, 3); }
}

/** The scales of the melodic layout. The Python controller had the major scale only. */
struct PadScales
{
    juce::String name;
    std::vector<int> intervals;
    bool contains (int relativeNote) const { return std::find (intervals.begin(), intervals.end(), relativeNote) != intervals.end(); }

    static const std::vector<PadScales>& all()
    {
        static const std::vector<PadScales> scales {
            { "Major", { 0, 2, 4, 5, 7, 9, 11 } }, { "Minor", { 0, 2, 3, 5, 7, 8, 10 } },
            { "Dorian", { 0, 2, 3, 5, 7, 9, 10 } }, { "Mixolydian", { 0, 2, 4, 5, 7, 9, 10 } },
            { "Harmonic minor", { 0, 2, 3, 5, 7, 8, 11 } }, { "Major pentatonic", { 0, 2, 4, 7, 9 } },
            { "Minor pentatonic", { 0, 3, 5, 7, 10 } }, { "Blues", { 0, 3, 5, 6, 7, 10 } },
            { "Chromatic", { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 } } };
        return scales;
    }
};

namespace PadLayouts
{
    /** Melodic: the note of a pad (row 0 is the bottom one). */
    inline int melodicNote (int root, int column, int rowFromBottom) { return root + rowFromBottom * 5 + column; }
    /** Drums 4x4: the note of a pad (row 0 is the bottom one) of the bank starting at bankStart. */
    inline int drumNote (int bankStart, int column, int rowFromBottom) { return bankStart + rowFromBottom * 4 + column; }

    enum class Kind { root, inScale, outOfScale };
    inline Kind melodicKind (int note, int root, int scaleIndex)
    {
        const int relative = ((note - root) % 12 + 12) % 12;
        if (relative == 0)
            return Kind::root;
        return PadScales::all()[(size_t) juce::jlimit (0, (int) PadScales::all().size() - 1, scaleIndex)].contains (relative) ? Kind::inScale : Kind::outOfScale;
    }
}
