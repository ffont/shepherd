/*
  ==============================================================================

    ShepherdModel.h

    Colours and read-only views of the sequencer state for the native UI.

    - ShepherdColours: the colours of the Push2 controller (definitions.py), with
      their "darker1" and "darker2" versions, and the colour of each track.
    - ClipInfo / TrackInfo / SessionInfo: what the UI needs from the state
      (read on the message thread, where the state is modified).

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "defines_shepherd.h"
#include "../Polymeter.h"


namespace ShepherdColours
{
    const juce::Colour black      { 0xff000000 };
    const juce::Colour grayDark   { 0xff5a5a5a };
    const juce::Colour grayLight  { 0xffb4b4b4 };
    const juce::Colour white      { 0xffffffff };
    const juce::Colour yellow     { 0xfffff100 };
    const juce::Colour orange     { 0xffff8c00 };
    const juce::Colour red        { 0xffe81123 };
    const juce::Colour pink       { 0xffec008c };
    const juce::Colour purple     { 0xff68217a };
    const juce::Colour blue       { 0xff00188f };
    const juce::Colour cyan       { 0xff00bcf2 };
    const juce::Colour frozen     { 0xff00bcf2 };  // Frozen clips (and freezing)
    const juce::Colour turquoise  { 0xff00b294 };
    const juce::Colour green      { 0xff009e49 };
    const juce::Colour lime       { 0xffbad80a };

    // UI chrome (not Push colours)
    const juce::Colour background { 0xff101010 };
    const juce::Colour panel      { 0xff1c1c1c };
    const juce::Colour control    { 0xff3a3a3a };
    const juce::Colour dimText    { 0xff9a9a9a };

    /** Colour with its lightness (HLS) multiplied, like the "darker1" (0.35) and "darker2" (0.05) colours of Push. */
    inline juce::Colour withLightness (juce::Colour c, float factor)
    {
        return juce::Colour::fromHSL (c.getHue(), c.getSaturationHSL(), juce::jlimit (0.0f, 1.0f, c.getLightness() * factor), c.getFloatAlpha());
    }
    inline juce::Colour darker1 (juce::Colour c) { return withLightness (c, 0.35f); }
    inline juce::Colour darker2 (juce::Colour c) { return withLightness (c, 0.05f); }

    /** The colour of each track (as in the Push2 controller: the first 8 colours, repeated). */
    inline juce::Colour trackColour (int trackIndex)
    {
        static const juce::Colour colours[] = { orange, yellow, turquoise, lime, red, pink, purple, blue };
        return colours[(size_t) (juce::jmax (0, trackIndex) % 8)];
    }
}


/** A note of a clip as it is rendered (after quantization), in beats. */
struct NoteInfo
{
    int midiNote = 0;
    double start = 0.0, end = 0.0;
    float chance = 1.0f;
    double loopLength = 0.0;  // Polymeter: the note repeats every loopLength beats (0: once per loop of the clip)
};

/** A note event of a clip as it is stored (what the clip editor edits), in beats. */
struct NoteEvent
{
    juce::String uuid;
    int midiNote = 0;
    double timestamp = 0.0, duration = 0.0, uTime = 0.0;
    float velocity = 1.0f, chance = 1.0f;
    std::array<juce::String, 3> expression;  // Curves of pressure, slide and glide (see Expression.h)
    double renderedStart = -1.0;  // Where it plays (quantized; -1 if not rendered)
    double end() const { return timestamp + duration; }
};

/** An automation lane of a clip: the curve of a controller (see Expression.h). */
struct AutomationLane
{
    juce::String uuid, controller, points;
};

struct ClipInfo
{
    juce::String uuid, name;
    double bpmMultiplier = 1.0;
    double length = 0.0;            // Beats (0: empty clip). With polymeter: the length of the rows without their own
    bool polymeter = false;         // Each row of the step sequencer loops at its own length (see Polymeter.h)
    double playLength = 0.0;        // What the clip plays and loops at: length, or with polymeter its polymeter length
    double cycleLength = 0.0;       // Polymeter: when all rows line up again
    double maxLength = 0.0;         // Polymeter: the clip's length at most (set with polymeter on)
    double playhead = 0.0;          // Beats
    double quantizationStep = 0.0;
    bool playing = false, cuedToPlay = false, cuedToStop = false;
    bool recording = false, cuedToRecord = false, cuedToStopRecording = false;
    bool frozen = false, freezing = false;  // Plays its frozen audio (see TrackAudioEngine::freezeClip), being frozen
    double frozenBpm = 0.0;                 // The clip's tempo when it was frozen (0: not known)

    bool isEmpty() const { return length <= 0.0; }
    bool isRecordingOrCued() const { return recording || cuedToRecord || cuedToStopRecording; }

    /** The clip's tempo now: the session's, times its BPM multiplier. */
    double tempo (const juce::ValueTree& clip) const
    {
        const auto session = clip.getParent().getParent();
        return (double) session.getProperty (ShepherdIDs::bpm, 120.0) * bpmMultiplier;
    }
    /** A frozen clip: how much faster (> 1) or slower it plays than when it was frozen (its audio is stretched). */
    double frozenTempoRatio (const juce::ValueTree& clip) const { return frozen && frozenBpm > 0.0 ? tempo (clip) / frozenBpm : 1.0; }
    /** "x1.05" for a ratio of tempos (empty if it's about 1). */
    static juce::String ratioLabel (double ratio)
    {
        return std::abs (ratio - 1.0) < 0.005 ? juce::String() : juce::String::fromUTF8 ("\xc3\x97") + juce::String (ratio, 2);
    }

    /** A length in beats as bars and beats: "4 bars", "3 beats", "2 bars 1 beat" (fractions of a beat: "2.5 beats"). */
    static juce::String barsAndBeatsLabel (double beats, int meter)
    {
        meter = juce::jmax (1, meter);
        const int bars = (int) std::floor (beats / meter + 1.0e-9);
        const double rest = beats - bars * meter;
        auto plural = [] (double n, const char* word)
        {
            const bool whole = std::abs (n - std::round (n)) < 1.0e-6;
            return (whole ? juce::String ((int) std::round (n)) : juce::String (n, 2).trimCharactersAtEnd ("0"))
                   + " " + word + (whole && std::round (n) == 1.0 ? "" : "s");
        };
        if (rest < 1.0e-6)
            return plural (bars, "bar");
        return bars == 0 ? plural (rest, "beat") : plural (bars, "bar") + " " + plural (rest, "beat");
    }

    static ClipInfo fromState (const juce::ValueTree& clip)
    {
        ClipInfo info;
        info.uuid = clip.getProperty (ShepherdIDs::uuid).toString();
        info.name = clip.getProperty (ShepherdIDs::name).toString();
        info.bpmMultiplier = clip.getProperty (ShepherdIDs::bpmMultiplier, 1.0);
        info.length = clip.getProperty (ShepherdIDs::clipLengthInBeats, 0.0);
        info.polymeter = Polymeter::isOn (clip);
        info.playLength = info.polymeter ? (double) clip.getProperty (ShepherdIDs::polymeterLengthInBeats, info.length) : info.length;
        info.cycleLength = clip.getProperty (ShepherdIDs::cycleLengthInBeats, info.length);
        info.maxLength = Polymeter::maxLength (clip);
        info.playhead = clip.getProperty (ShepherdIDs::playheadPositionInBeats, 0.0);
        info.quantizationStep = clip.getProperty (ShepherdIDs::currentQuantizationStep, 0.0);
        info.playing = clip.getProperty (ShepherdIDs::playing, false);
        info.cuedToPlay = (double) clip.getProperty (ShepherdIDs::willPlayAt, -1.0) >= 0.0;
        info.cuedToStop = (double) clip.getProperty (ShepherdIDs::willStopAt, -1.0) >= 0.0;
        info.recording = clip.getProperty (ShepherdIDs::recording, false);
        info.cuedToRecord = (double) clip.getProperty (ShepherdIDs::willStartRecordingAt, -1.0) >= 0.0;
        info.cuedToStopRecording = (double) clip.getProperty (ShepherdIDs::willStopRecordingAt, -1.0) >= 0.0;
        info.frozen = clip.getProperty (ShepherdIDs::frozenAudioFile).toString().isNotEmpty();
        info.freezing = clip.getProperty (ShepherdIDs::freezing, false);
        info.frozenBpm = clip.getProperty (ShepherdIDs::frozenBpm, 0.0);
        return info;
    }

    /** The notes that are rendered (their rendered start time is not negative). */
    static std::vector<NoteInfo> getNotes (const juce::ValueTree& clip)
    {
        std::vector<NoteInfo> notes;
        for (const auto& event : clip)
        {
            if (! event.hasType (ShepherdIDs::SEQUENCE_EVENT) || (int) event.getProperty (ShepherdIDs::type, -1) != SequenceEventType::note)
                continue;
            const double start = event.getProperty (ShepherdIDs::renderedStartTimestamp, -1.0);
            if (start < 0.0)
                continue;
            const int midiNote = event.getProperty (ShepherdIDs::midiNote, 0);
            notes.push_back ({ midiNote, start, (double) event.getProperty (ShepherdIDs::renderedEndTimestamp, start),
                               (float) event.getProperty (ShepherdIDs::chance, 1.0f), Polymeter::loopLength (clip, midiNote) });
        }
        return notes;
    }

    /** The note events of a clip (as stored, before quantization). */
    static std::vector<NoteEvent> getNoteEvents (const juce::ValueTree& clip)
    {
        std::vector<NoteEvent> notes;
        for (const auto& event : clip)
        {
            if (! event.hasType (ShepherdIDs::SEQUENCE_EVENT) || (int) event.getProperty (ShepherdIDs::type, -1) != SequenceEventType::note)
                continue;
            NoteEvent note;
            note.uuid = event.getProperty (ShepherdIDs::uuid).toString();
            note.midiNote = event.getProperty (ShepherdIDs::midiNote, 0);
            note.timestamp = event.getProperty (ShepherdIDs::timestamp, 0.0);
            note.duration = event.getProperty (ShepherdIDs::duration, 0.0);
            note.uTime = event.getProperty (ShepherdIDs::uTime, 0.0);
            note.velocity = event.getProperty (ShepherdIDs::midiVelocity, 1.0f);
            note.chance = event.getProperty (ShepherdIDs::chance, 1.0f);
            note.expression = { event.getProperty (ShepherdIDs::pressure).toString(), event.getProperty (ShepherdIDs::slide).toString(),
                                event.getProperty (ShepherdIDs::glide).toString() };
            note.renderedStart = event.getProperty (ShepherdIDs::renderedStartTimestamp, -1.0);
            notes.push_back (note);
        }
        return notes;
    }

    /** The automation lanes of a clip. */
    static std::vector<AutomationLane> getAutomationLanes (const juce::ValueTree& clip)
    {
        std::vector<AutomationLane> lanes;
        for (const auto& event : clip)
            if (event.hasType (ShepherdIDs::SEQUENCE_EVENT) && (int) event.getProperty (ShepherdIDs::type, -1) == SequenceEventType::automation)
                lanes.push_back ({ event.getProperty (ShepherdIDs::uuid).toString(), event.getProperty (ShepherdIDs::controller).toString(),
                                   event.getProperty (ShepherdIDs::points).toString() });
        return lanes;
    }
};


namespace ShepherdModel
{
    inline juce::ValueTree getSession (const juce::ValueTree& state) { return state.getChildWithName (ShepherdIDs::SESSION); }

    inline std::vector<juce::ValueTree> getTracks (const juce::ValueTree& state)
    {
        std::vector<juce::ValueTree> tracks;
        for (const auto& child : getSession (state))
            if (child.hasType (ShepherdIDs::TRACK))
                tracks.push_back (child);
        return tracks;
    }

    inline std::vector<juce::ValueTree> getClips (const juce::ValueTree& track)
    {
        std::vector<juce::ValueTree> clips;
        for (const auto& child : track)
            if (child.hasType (ShepherdIDs::CLIP))
                clips.push_back (child);
        return clips;
    }

    /** The clip of a track in a scene (invalid if there is none). */
    inline juce::ValueTree getClip (const juce::ValueTree& state, int trackIndex, int sceneIndex)
    {
        const auto tracks = getTracks (state);
        if (! juce::isPositiveAndBelow (trackIndex, (int) tracks.size()))
            return {};
        const auto clips = getClips (tracks[(size_t) trackIndex]);
        return juce::isPositiveAndBelow (sceneIndex, (int) clips.size()) ? clips[(size_t) sceneIndex] : juce::ValueTree();
    }

    /** The clip that is playing in a track or, if none, the one cued to play (-1 if none). */
    inline int getPlayingOrCuedClipIndex (const juce::ValueTree& track)
    {
        const auto clips = getClips (track);
        for (int i = 0; i < (int) clips.size(); ++i)
        {
            const auto info = ClipInfo::fromState (clips[(size_t) i]);
            if (info.playing || info.cuedToStop)
                return i;
        }
        for (int i = 0; i < (int) clips.size(); ++i)
            if (ClipInfo::fromState (clips[(size_t) i]).cuedToPlay)
                return i;
        return -1;
    }
}
