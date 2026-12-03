/*
  ==============================================================================

    Expression.h

    How clips store expression, independently of MIDI (and of MPE):

    - Per-note expression: each note event can have curves of pressure,
      slide and glide (properties "pressure", "slide" and "glide"). Times are
      in beats from the start of the note; values are pressure 0..1, slide
      0..1 (0.5 is neutral) and glide in semitones (+-48).
    - Automation lanes: events of type "automation" (one per controller and
      clip) with a curve (property "points") of a controller ("controller"):
      "cc<number>" (0..1), "pitchBend" (-1..1) or "channelPressure" (0..1).
      Times are in beats from the start of the clip.

    A curve is a list of points "time:value time:value ...", sorted by time.
    Between points the value is interpolated linearly; before the first and
    after the last it holds.

    When the clip plays, the curves become the track's MIDI (see
    NoteExpression in MpeConverter.h): pressure is polyphonic aftertouch,
    slide and glide are the per-note timbre and pitch bend; the devices and
    plugins set to MPE get them as MPE, the others only get the pressure (as
    polyphonic aftertouch). Lanes become control changes, pitch bend and
    channel pressure.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "MpeConverter.h"


namespace ClipExpression
{
    struct Point
    {
        double time = 0.0;
        float value = 0.0f;
    };
    using Curve = std::vector<Point>;

    //==============================================================================
    // Curves

    inline Curve parse (const juce::String& text)
    {
        Curve curve;
        juce::StringArray tokens;
        tokens.addTokens (text, " ", "");
        for (const auto& token : tokens)
        {
            const int colon = token.indexOfChar (':');
            if (colon > 0)
                curve.push_back ({ token.substring (0, colon).getDoubleValue(), token.substring (colon + 1).getFloatValue() });
        }
        std::stable_sort (curve.begin(), curve.end(), [] (const Point& a, const Point& b) { return a.time < b.time; });
        return curve;
    }

    inline juce::String toString (const Curve& curve)
    {
        juce::String text;
        for (const auto& point : curve)
        {
            if (text.isNotEmpty())
                text << " ";
            text << juce::String (point.time, 4) << ":" << juce::String (point.value, 4);
        }
        return text;
    }

    inline float valueAt (const Curve& curve, double time, float defaultValue)
    {
        if (curve.empty())
            return defaultValue;
        if (time <= curve.front().time)
            return curve.front().value;
        if (time >= curve.back().time)
            return curve.back().value;
        const auto next = std::upper_bound (curve.begin(), curve.end(), time, [] (double t, const Point& p) { return t < p.time; });
        const auto previous = next - 1;
        const double span = next->time - previous->time;
        if (span <= 0.0)
            return next->value;
        return previous->value + (next->value - previous->value) * (float) ((time - previous->time) / span);
    }

    /** Fewer points, the curve staying within tolerance of the original (Ramer-Douglas-Peucker, on the values). */
    inline Curve simplify (const Curve& curve, float tolerance)
    {
        if (curve.size() <= 2)
            return curve;
        std::vector<bool> keep (curve.size(), false);
        keep.front() = keep.back() = true;
        std::vector<std::pair<size_t, size_t>> stack { { 0, curve.size() - 1 } };
        while (! stack.empty())
        {
            const auto [first, last] = stack.back();
            stack.pop_back();
            float maxError = 0.0f;
            size_t worst = first;
            for (size_t i = first + 1; i < last; ++i)
            {
                const double span = curve[last].time - curve[first].time;
                const float interpolated = span > 0.0 ? curve[first].value + (curve[last].value - curve[first].value) * (float) ((curve[i].time - curve[first].time) / span)
                                                      : curve[first].value;
                const float error = std::abs (curve[i].value - interpolated);
                if (error > maxError)
                {
                    maxError = error;
                    worst = i;
                }
            }
            if (maxError > tolerance)
            {
                keep[worst] = true;
                stack.push_back ({ first, worst });
                stack.push_back ({ worst, last });
            }
        }
        Curve simplified;
        for (size_t i = 0; i < curve.size(); ++i)
            if (keep[i])
                simplified.push_back (curve[i]);
        return simplified;
    }

    /** Adds a recorded value: when the previous value was held for a while, a point keeps it until just before the
        change (so that it is not a ramp). Repeated values are skipped. */
    inline void addRecordedValue (Curve& curve, double time, float value)
    {
        if (! curve.empty())
        {
            const auto last = curve.back();
            if (std::abs (last.value - value) < 1.0e-4f)
                return;
            constexpr double holdGap = 1.0 / 12.0;  // Longer than between the messages of a moving controller
            if (time - last.time > holdGap)
                curve.push_back ({ time - holdGap * 0.25, last.value });
        }
        curve.push_back ({ time, value });
    }

    //==============================================================================
    // Per-note expression

    enum Dimension { pressure, slide, glide, numDimensions };

    inline const juce::Identifier& identifier (Dimension dimension)
    {
        static const juce::Identifier ids[] { "pressure", "slide", "glide" };
        return ids[dimension];
    }

    inline juce::String name (Dimension dimension)
    {
        static const char* names[] { "Pressure", "Slide", "Glide" };
        return names[dimension];
    }

    inline float minimum (Dimension dimension) { return dimension == glide ? (float) -NoteExpression::pitchBendRangeSemitones : 0.0f; }
    inline float maximum (Dimension dimension) { return dimension == glide ? (float) NoteExpression::pitchBendRangeSemitones : 1.0f; }
    inline float neutral (Dimension dimension) { return dimension == slide ? 0.5f : 0.0f; }

    /** Differences smaller than this are not worth keeping when recording (glide: 0.04 semitones, the others: 1.5 MIDI steps). */
    inline float tolerance (Dimension dimension) { return dimension == glide ? 0.04f : 0.012f; }

    /** The value of the track's MIDI message (pressure, as polyphonic aftertouch, or a note expression), if it is one. */
    inline bool fromMessage (const juce::MidiMessage& message, Dimension& dimension, int& note, float& value)
    {
        if (message.isAftertouch())
        {
            dimension = pressure;
            note = message.getNoteNumber();
            value = (float) message.getAfterTouchValue() / 127.0f;
            return true;
        }
        NoteExpression::Kind kind;
        int raw;
        if (! NoteExpression::parse (message, kind, note, raw))
            return false;
        if (kind == NoteExpression::pitchBend)
        {
            dimension = glide;
            value = (float) ((raw - 8192) * NoteExpression::pitchBendRangeSemitones) / 8192.0f;
        }
        else
        {
            dimension = slide;
            value = (float) raw / 16383.0f;
        }
        return true;
    }

    /** The MIDI value (what changes the message) and the message for a value of a note. */
    inline int midiValue (Dimension dimension, float value)
    {
        switch (dimension)
        {
            case pressure: return juce::jlimit (0, 127, juce::roundToInt (value * 127.0f));
            case slide: return juce::jlimit (0, 127, juce::roundToInt (value * 127.0f));
            case glide: return NoteExpression::pitchBendForSemitones (value);
            default: return 0;
        }
    }

    inline juce::MidiMessage toMessage (Dimension dimension, int note, int midiValueToSend)
    {
        switch (dimension)
        {
            case pressure: return juce::MidiMessage::aftertouchChange (1, note, midiValueToSend);
            case slide: return NoteExpression::make (NoteExpression::timbre, note, midiValueToSend << 7);
            default: return NoteExpression::make (NoteExpression::pitchBend, note, midiValueToSend);
        }
    }

    /** Whether a curve says anything (some value is not neutral). */
    inline bool isMeaningful (Dimension dimension, const Curve& curve)
    {
        for (const auto& point : curve)
            if (std::abs (point.value - neutral (dimension)) > tolerance (dimension))
                return true;
        return false;
    }

    //==============================================================================
    // Automation lanes

    enum class ControllerKind { none, cc, pitchBend, channelPressure };

    inline ControllerKind controllerKind (const juce::String& controller, int* ccNumber = nullptr)
    {
        if (controller == "pitchBend") return ControllerKind::pitchBend;
        if (controller == "channelPressure") return ControllerKind::channelPressure;
        if (controller.startsWith ("cc"))
        {
            const int number = controller.substring (2).getIntValue();
            if (juce::isPositiveAndBelow (number, 128) && controller.substring (2).containsOnly ("0123456789"))
            {
                if (ccNumber != nullptr)
                    *ccNumber = number;
                return ControllerKind::cc;
            }
        }
        return ControllerKind::none;
    }

    inline juce::String controllerName (const juce::String& controller)
    {
        int number = 0;
        switch (controllerKind (controller, &number))
        {
            case ControllerKind::cc: return "CC " + juce::String (number);
            case ControllerKind::pitchBend: return "Pitch bend";
            case ControllerKind::channelPressure: return "Channel pressure";
            default: break;
        }
        // Lanes of the audio engine (see TrackAudioEngine::parameterChangedByUser)
        if (controller.startsWith ("param:"))
            return "Instrument " + juce::String (controller.substring (6).getIntValue() + 1);
        if (controller.startsWith ("synth:"))
            return "Synth " + controller.substring (6);
        if (controller.startsWith ("fx:"))
        {
            const auto id = controller.fromLastOccurrenceOf (":", false, false);
            return "Effect " + (id.containsOnly ("0123456789") ? juce::String (id.getIntValue() + 1) : id);
        }
        switch (controllerKind (controller))
        {
            default: return controller;
        }
    }

    inline float controllerMinimum (const juce::String& controller) { return controllerKind (controller) == ControllerKind::pitchBend ? -1.0f : 0.0f; }
    inline float controllerTolerance (const juce::String& controller) { return controllerKind (controller) == ControllerKind::pitchBend ? 0.001f : 0.012f; }

    /** The lane of a track's MIDI message (a control change, pitch bend or channel pressure), and its value. */
    inline bool controllerFromMessage (const juce::MidiMessage& message, juce::String& controller, float& value)
    {
        if (message.isController())
        {
            controller = "cc" + juce::String (message.getControllerNumber());
            value = (float) message.getControllerValue() / 127.0f;
            return true;
        }
        if (message.isPitchWheel())
        {
            controller = "pitchBend";
            value = (float) (message.getPitchWheelValue() - 8192) / 8192.0f;
            return true;
        }
        if (message.isChannelPressure())
        {
            controller = "channelPressure";
            value = (float) message.getChannelPressureValue() / 127.0f;
            return true;
        }
        return false;
    }

    inline int controllerMidiValue (ControllerKind kind, float value)
    {
        if (kind == ControllerKind::pitchBend)
            return juce::jlimit (0, 16383, juce::roundToInt (8192.0f + value * 8192.0f));
        return juce::jlimit (0, 127, juce::roundToInt (value * 127.0f));
    }

    inline juce::MidiMessage controllerMessage (ControllerKind kind, int ccNumber, int midiValueToSend)
    {
        switch (kind)
        {
            case ControllerKind::pitchBend: return juce::MidiMessage::pitchWheel (1, midiValueToSend);
            case ControllerKind::channelPressure: return juce::MidiMessage::channelPressureChange (1, midiValueToSend);
            default: return juce::MidiMessage::controllerEvent (1, ccNumber, midiValueToSend);
        }
    }

    //==============================================================================
    // Rendering curves to MIDI

    /** How often the value of a curve is sampled between its points, in beats. */
    static constexpr double renderStep = 1.0 / 64.0;

    /** Calls send (time, midiValue) at the start and whenever the MIDI value changes, in [from, to). */
    template <typename ToMidi, typename Send>
    void render (const Curve& curve, float defaultValue, double from, double to, ToMidi toMidi, Send send)
    {
        if (curve.empty() || to <= from)
            return;
        std::vector<double> times;
        for (double t = from; t < to; t += renderStep)
            times.push_back (t);
        for (const auto& point : curve)
            if (point.time > from && point.time < to)
                times.push_back (point.time);
        std::sort (times.begin(), times.end());
        int lastValue = std::numeric_limits<int>::min();
        for (const double t : times)
        {
            const int value = toMidi (valueAt (curve, t, defaultValue));
            if (value != lastValue)
            {
                send (t, value);
                lastValue = value;
            }
        }
    }
}
