/*
  ==============================================================================

    FxVisualizations.h

    The visualizations of the built-in effects in the track panel (one per
    effect card, drawn in the track colour; dimmed when the effect is off):

    - Filter: the frequency response of the filter (low-pass, high-pass or
      band-pass, with the resonance peak).
    - EQ: the frequency response of the 4 bands, with a handle per band: drag
      it to set the band's frequency and gain, use the mouse wheel (or pinch)
      to set its Q, double-click to reset its gain.
    - Delay: the echoes (bars at multiples of the delay time, decaying with the
      feedback).
    - Reverb: the decay of the reverb (its length estimated from the size)
      with the dry level at the start; damping darkens the tail.
    - Drive: transfer curve (input -> output, with the mix) and a dot at the
      current input level.
    - Compressor: transfer curve (input level -> output level, with the
      threshold, ratio and makeup gain) and a dot at the current input level.
    - Limiter (the master bus's): the threshold on a level scale, and the gain
      reduction as a bar from the right (not when compact).

    Compact (setCompact): smaller, without labels or handles, as in the
    mixer's master strip.

    They only draw: the track panel sets their values from the effect's state
    and the input levels measured by the audio engine. Adapted from the FX
    visualizations of Source (SourceSampler).

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "ShepherdModel.h"
#include "TrackAudioEngine.h"
#include "Modulators.h"


/** Base of the visualizations: background, grid and the "effect on" look. */
class FxVisualization : public juce::Component
{
public:
    explicit FxVisualization (juce::Colour accentColour) : accent (accentColour) { setInterceptsMouseClicks (false, false); }

    void setEffectOn (bool on) { if (on != effectOn) { effectOn = on; repaint(); } }
    void setCompact (bool shouldBeCompact) { compact = shouldBeCompact; repaint(); }

protected:
    juce::Colour curveColour() const { return effectOn ? accent : ShepherdColours::dimText; }
    juce::Colour gridColour() const { return ShepherdColours::control.withAlpha (0.7f); }
    juce::Rectangle<float> plotArea() const { return getLocalBounds().toFloat().reduced (compact ? 3.0f : 6.0f); }

    void drawBackground (juce::Graphics& g) const
    {
        g.setColour (ShepherdColours::black.withAlpha (0.6f));
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 4.0f);
    }

    void drawLabel (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> area, juce::Justification justification) const
    {
        if (compact)
            return;
        g.setColour (ShepherdColours::dimText.withAlpha (0.85f));
        g.setFont (juce::Font (juce::FontOptions (10.0f)));
        g.drawText (text, area, justification, false);
    }

    /** Sets a value, returning true (and repainting) if it changed. */
    template <typename Type>
    bool setValue (Type& member, Type value)
    {
        if (member == value)
            return false;
        member = value;
        repaint();
        return true;
    }

    // Logarithmic frequency axis (20 Hz to 20 kHz)
    static constexpr float minFrequency = 20.0f, maxFrequency = 20000.0f;
    float xForFrequency (float frequency) const
    {
        const auto plot = plotArea();
        return plot.getX() + plot.getWidth() * std::log (frequency / minFrequency) / std::log (maxFrequency / minFrequency);
    }
    float frequencyForX (float x) const
    {
        const auto plot = plotArea();
        return minFrequency * std::pow (maxFrequency / minFrequency, juce::jlimit (0.0f, 1.0f, (x - plot.getX()) / juce::jmax (1.0f, plot.getWidth())));
    }
    void drawFrequencyGrid (juce::Graphics& g) const
    {
        const auto plot = plotArea();
        for (float f : { 100.0f, 1000.0f, 10000.0f })
        {
            g.setColour (gridColour());
            g.drawVerticalLine ((int) xForFrequency (f), plot.getY(), plot.getBottom());
            drawLabel (g, f >= 1000.0f ? juce::String ((int) (f / 1000.0f)) + "k" : juce::String ((int) f),
                       { xForFrequency (f) + 2.0f, plot.getBottom() - 12.0f, 30.0f, 12.0f }, juce::Justification::centredLeft);
        }
    }

    juce::Colour accent;
    bool effectOn = true, compact = false;
};


//==============================================================================
class FilterVisualization : public FxVisualization
{
public:
    using FxVisualization::FxVisualization;

    void setValues (int newMode, float cutoffHz, float resonanceValue)
    {
        setValue (mode, newMode);
        setValue (cutoff, cutoffHz);
        setValue (resonance, resonanceValue);
    }

    /** Magnitude (linear) of juce::dsp::StateVariableTPTFilter (its analog prototype): low-pass, high-pass or
        band-pass (whose peak gain is the resonance). */
    static float magnitude (int filterMode, float frequency, float cutoffHz, float q)
    {
        const float w = frequency / juce::jmax (1.0f, cutoffHz);
        const float denominator = std::sqrt (juce::square (1.0f - w * w) + juce::square (w / juce::jmax (0.1f, q)));
        const float numerator = filterMode == 1 ? w * w : filterMode == 2 ? w : 1.0f;
        return numerator / juce::jmax (1.0e-6f, denominator);
    }

    void paint (juce::Graphics& g) override
    {
        drawBackground (g);
        const auto plot = plotArea();
        constexpr float maxDb = 24.0f, minDb = -36.0f;
        auto yFor = [plot] (float db) { return juce::jmap (juce::jlimit (minDb, maxDb, db), minDb, maxDb, plot.getBottom(), plot.getY()); };
        drawFrequencyGrid (g);
        g.setColour (gridColour());
        g.drawHorizontalLine ((int) yFor (0.0f), plot.getX(), plot.getRight());

        juce::Path curve;
        const int numPoints = juce::jmax (2, (int) plot.getWidth());
        for (int i = 0; i < numPoints; ++i)
        {
            const float x = plot.getX() + plot.getWidth() * (float) i / (float) (numPoints - 1);
            const float db = juce::Decibels::gainToDecibels (magnitude (mode, frequencyForX (x), cutoff, resonance), -100.0f);
            const juce::Point<float> p (x, yFor (db));
            i == 0 ? curve.startNewSubPath (p) : curve.lineTo (p);
        }
        auto fill = curve;
        fill.lineTo (plot.getRight(), plot.getBottom());
        fill.lineTo (plot.getX(), plot.getBottom());
        fill.closeSubPath();
        g.setColour (curveColour().withAlpha (0.15f));
        g.fillPath (fill);
        g.setColour (curveColour());
        g.strokePath (curve, juce::PathStrokeType (2.0f));
        const float cutoffX = xForFrequency (juce::jlimit (minFrequency, maxFrequency, cutoff));
        g.fillEllipse (juce::Rectangle<float> (7.0f, 7.0f).withCentre ({ cutoffX, yFor (juce::Decibels::gainToDecibels (magnitude (mode, cutoff, cutoff, resonance), -100.0f)) }));
        drawLabel (g, (cutoff >= 1000.0f ? juce::String (cutoff / 1000.0f, 1) + " kHz" : juce::String (juce::roundToInt (cutoff)) + " Hz"), plot, juce::Justification::topRight);
    }

private:
    int mode = 0;
    float cutoff = 2000.0f, resonance = 0.707f;
};


//==============================================================================
class EqVisualization : public FxVisualization
{
public:
    struct Band
    {
        float frequency = 1000.0f, gain = 0.0f, q = 1.0f;
        bool operator== (const Band& other) const { return frequency == other.frequency && gain == other.gain && q == other.q; }
    };
    using Bands = std::array<Band, BuiltInEffects::numEqBands>;

    explicit EqVisualization (juce::Colour accentColour) : FxVisualization (accentColour)
    {
        setInterceptsMouseClicks (true, false);
        setRepaintsOnMouseActivity (false);
    }

    /** Called when the user drags a handle (or changes its Q): band index and its values. */
    std::function<void (int, Band)> onBandChanged;
    /** Called when a band's handle is touched. */
    std::function<void (int)> onBandSelected;

    void setBands (const Bands& newBands)
    {
        if (draggedBand >= 0)
            return;  // While dragging the local values are newer
        setValue (bands, newBands);
    }
    void setSelectedBand (int band) { setValue (selectedBand, band); }

    static constexpr float maxGainDb = 18.0f;

    /** Response (dB) of all the bands at a frequency (the same filters as the effect). */
    static float responseDb (const Bands& bandValues, float frequency)
    {
        constexpr double sampleRate = 48000.0;
        double magnitude = 1.0;
        for (int b = 0; b < (int) bandValues.size(); ++b)
        {
            const auto& band = bandValues[(size_t) b];
            magnitude *= BuiltInEffects::getBiquadMagnitude (BuiltInEffects::getEqBandCoefficients (b, sampleRate, band.frequency, band.q, band.gain),
                                                             frequency, sampleRate);
        }
        return (float) juce::Decibels::gainToDecibels (magnitude, -100.0);
    }

    void paint (juce::Graphics& g) override
    {
        drawBackground (g);
        const auto plot = plotArea();
        drawFrequencyGrid (g);
        g.setColour (gridColour());
        g.drawHorizontalLine ((int) yFor (0.0f), plot.getX(), plot.getRight());

        juce::Path curve;
        const int numPoints = juce::jmax (2, (int) plot.getWidth());
        for (int i = 0; i < numPoints; ++i)
        {
            const float x = plot.getX() + plot.getWidth() * (float) i / (float) (numPoints - 1);
            const juce::Point<float> p (x, yFor (responseDb (bands, frequencyForX (x))));
            i == 0 ? curve.startNewSubPath (p) : curve.lineTo (p);
        }
        auto fill = curve;
        fill.lineTo (plot.getRight(), yFor (0.0f));
        fill.lineTo (plot.getX(), yFor (0.0f));
        fill.closeSubPath();
        g.setColour (curveColour().withAlpha (0.15f));
        g.fillPath (fill);
        g.setColour (curveColour());
        g.strokePath (curve, juce::PathStrokeType (2.0f));

        // Handles (numbered)
        for (int b = 0; b < (int) bands.size() && ! compact; ++b)
        {
            const auto area = juce::Rectangle<float> (handleSize, handleSize).withCentre (handlePosition (b));
            g.setColour (b == selectedBand ? ShepherdColours::white : curveColour());
            g.fillEllipse (area);
            g.setColour (ShepherdColours::black);
            g.setFont (juce::Font (juce::FontOptions (11.0f, juce::Font::bold)));
            g.drawText (juce::String (b + 1), area, juce::Justification::centred);
        }
        drawLabel (g, "+" + juce::String ((int) maxGainDb) + " dB", plot, juce::Justification::topLeft);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        draggedBand = bandAt (e.position);
        if (draggedBand >= 0)
        {
            selectedBand = draggedBand;
            if (onBandSelected)
                onBandSelected (draggedBand);
        }
        dragOffset = draggedBand >= 0 ? handlePosition (draggedBand) - e.position : juce::Point<float>();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (draggedBand < 0)
            return;
        const auto p = e.position + dragOffset;
        auto& band = bands[(size_t) draggedBand];
        band.frequency = (float) juce::roundToInt (juce::jlimit (minFrequency, maxFrequency, frequencyForX (p.x)));
        band.gain = juce::jlimit (-maxGainDb, maxGainDb, std::round (gainFor (p.y) * 10.0f) / 10.0f);
        repaint();
        if (onBandChanged)
            onBandChanged (draggedBand, band);
    }

    void mouseUp (const juce::MouseEvent&) override { draggedBand = -1; }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        const int b = bandAt (e.position);
        if (b < 0)
            return;
        bands[(size_t) b].gain = 0.0f;
        repaint();
        if (onBandChanged)
            onBandChanged (b, bands[(size_t) b]);
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override
    {
        // The wheel over a handle (or anywhere, for the selected band) changes the Q
        const int b = bandAt (e.position) >= 0 ? bandAt (e.position) : selectedBand;
        if (b >= 0)
            changeQ (b, std::exp ((wheel.deltaY != 0.0f ? wheel.deltaY : wheel.deltaX) * (wheel.isReversed ? -1.0f : 1.0f) * 1.5f));
    }

    void mouseMagnify (const juce::MouseEvent& e, float scaleFactor) override
    {
        const int b = bandAt (e.position) >= 0 ? bandAt (e.position) : selectedBand;
        if (b >= 0)
            changeQ (b, scaleFactor);
    }

private:
    void changeQ (int b, float factor)
    {
        auto& band = bands[(size_t) b];
        band.q = juce::jlimit (0.1f, 10.0f, std::round (band.q * factor * 100.0f) / 100.0f);
        repaint();
        if (onBandChanged)
            onBandChanged (b, band);
    }

    float yFor (float db) const
    {
        const auto plot = plotArea();
        const float margin = compact ? 1.0f : 8.0f;
        return juce::jmap (juce::jlimit (-maxGainDb - 2.0f, maxGainDb + 2.0f, db), -maxGainDb, maxGainDb, plot.getBottom() - margin, plot.getY() + margin);
    }
    float gainFor (float y) const
    {
        const auto plot = plotArea();
        const float margin = compact ? 1.0f : 8.0f;
        return juce::jmap (y, plot.getBottom() - margin, plot.getY() + margin, -maxGainDb, maxGainDb);
    }
    juce::Point<float> handlePosition (int b) const
    {
        const auto& band = bands[(size_t) b];
        return { xForFrequency (band.frequency), yFor (band.gain) };
    }
    int bandAt (juce::Point<float> position) const
    {
        int best = -1;
        float bestDistance = handleSize * 1.2f;  // Generous for touch
        for (int b = 0; b < (int) bands.size(); ++b)
        {
            const float distance = handlePosition (b).getDistanceFrom (position);
            if (distance < bestDistance)
            {
                best = b;
                bestDistance = distance;
            }
        }
        return best;
    }

    static constexpr float handleSize = 18.0f;
    Bands bands {};
    int selectedBand = 0, draggedBand = -1;
    juce::Point<float> dragOffset;
};


//==============================================================================
class DelayVisualization : public FxVisualization
{
public:
    using FxVisualization::FxVisualization;

    void setValues (float timeMs, float feedback, float mix)
    {
        setValue (delayTime, juce::jmax (1.0f, timeMs));
        setValue (feedbackAmount, feedback);
        setValue (mixAmount, mix);
    }

    void paint (juce::Graphics& g) override
    {
        drawBackground (g);
        const auto plot = plotArea();
        // Echoes until they are 60 dB down (at most 16), on a time axis that fits them
        int numEchoes = 1;
        while (numEchoes < 16 && std::pow (feedbackAmount, (float) numEchoes) > 0.001f)
            ++numEchoes;
        const float totalMs = delayTime * (float) (numEchoes + 1);
        const float axisY = plot.getBottom();
        const float maxHeight = plot.getHeight() - 12.0f;
        auto heightFor = [maxHeight] (float gain) { return maxHeight * juce::jlimit (0.0f, 1.0f, 1.0f + juce::Decibels::gainToDecibels (gain, -60.0f) / 60.0f); };
        auto xFor = [plot, totalMs] (float ms) { return plot.getX() + plot.getWidth() * ms / totalMs; };
        const float barWidth = juce::jlimit (2.0f, 8.0f, plot.getWidth() / (float) (numEchoes + 2) * 0.4f);

        g.setColour (gridColour());
        g.drawHorizontalLine ((int) axisY, plot.getX(), plot.getRight());
        // The dry signal, then the echoes (fainter)
        g.setColour (ShepherdColours::dimText.withAlpha (0.7f));
        g.fillRect (juce::Rectangle<float> (xFor (0.0f), axisY - heightFor (1.0f - mixAmount), barWidth, heightFor (1.0f - mixAmount)));
        for (int k = 1; k <= numEchoes; ++k)
        {
            const float h = heightFor (mixAmount * std::pow (feedbackAmount, (float) (k - 1)));
            g.setColour (curveColour().withMultipliedBrightness (juce::jmax (0.4f, 1.0f - 0.05f * (float) (k - 1))));
            g.fillRect (juce::Rectangle<float> (xFor (delayTime * (float) k), axisY - h, barWidth, h));
        }
        drawLabel (g, juce::String (juce::roundToInt (delayTime)) + " ms", plot, juce::Justification::topRight);
    }

private:
    float delayTime = 375.0f, feedbackAmount = 0.35f, mixAmount = 0.3f;
};


//==============================================================================
class ReverbVisualization : public FxVisualization
{
public:
    explicit ReverbVisualization (juce::Colour accentColour) : FxVisualization (accentColour)
    {
        juce::Random random (1234);
        for (auto& v : noise)
            v = 0.55f + 0.45f * random.nextFloat();
    }

    void setValues (float roomSize, float damping, float width, float wet)
    {
        setValue (room, roomSize);
        setValue (dampingAmount, damping);
        setValue (widthAmount, width);
        setValue (wetLevel, wet);
    }

    /** Estimated decay time (seconds to fall 60 dB) of juce::Reverb for a room size: its comb filters (about 31 ms long)
        feed back 0.7 + 0.28 * room size of their output. */
    static float decaySeconds (float roomSize)
    {
        const float feedback = 0.7f + 0.28f * juce::jlimit (0.0f, 1.0f, roomSize);
        return 0.031f * 60.0f / (-20.0f * std::log10 (feedback));
    }

    void paint (juce::Graphics& g) override
    {
        drawBackground (g);
        const auto plot = plotArea();
        const float decay = decaySeconds (room);
        const float axisSeconds = juce::jlimit (0.5f, 12.0f, decay * 1.2f);
        const float axisY = plot.getCentreY();
        const float maxHeight = plot.getHeight() * 0.5f;
        auto envelopeAt = [] (float seconds, float decayTime) { return juce::jlimit (0.0f, 1.0f, 1.0f - seconds / decayTime); };
        // The tail: the full band, and the high frequencies (which decay faster with damping) brighter on top
        const int numBars = (int) noise.size();
        const float barWidth = plot.getWidth() / (float) numBars;
        for (int i = 0; i < numBars; ++i)
        {
            const float t = axisSeconds * ((float) i + 0.5f) / (float) numBars;
            const float x = plot.getX() + barWidth * (float) i;
            const float level = wetLevel * envelopeAt (t, decay) * noise[(size_t) i];
            const float bright = wetLevel * envelopeAt (t, decay * (1.0f - 0.8f * dampingAmount)) * noise[(size_t) i];
            // Width: the two channels differ more (drawn up and down from the axis)
            const float up = level * maxHeight;
            const float down = level * maxHeight * (1.0f - 0.5f * widthAmount * (noise[(size_t) (numBars - 1 - i)] - 0.55f) / 0.45f);
            g.setColour (curveColour().withAlpha (0.45f));
            g.fillRect (juce::Rectangle<float> (x, axisY - up, juce::jmax (1.0f, barWidth - 1.0f), up + down));
            g.setColour (curveColour());
            g.fillRect (juce::Rectangle<float> (x, axisY - bright * maxHeight, juce::jmax (1.0f, barWidth - 1.0f), bright * maxHeight * 2.0f));
        }
        // The dry signal at the start (the reverb's dry level is 1 - mix / 2)
        const float dry = 1.0f - wetLevel * 0.5f;
        g.setColour (ShepherdColours::dimText.withAlpha (0.7f));
        g.fillRect (juce::Rectangle<float> (plot.getX(), axisY - dry * maxHeight, 3.0f, dry * maxHeight * 2.0f));
        drawLabel (g, juce::String (decay, 1) + " s", plot, juce::Justification::topRight);
    }

private:
    std::array<float, 64> noise {};
    float room = 0.5f, dampingAmount = 0.5f, widthAmount = 1.0f, wetLevel = 0.25f;
};


//==============================================================================
class DriveVisualization : public FxVisualization
{
public:
    using FxVisualization::FxVisualization;

    void setValues (float driveDb, float toneHz, float mix)
    {
        setValue (drive, driveDb);
        setValue (tone, toneHz);
        setValue (mixAmount, mix);
    }
    /** RMS level (dBFS) at the input of the effect. */
    void setInputLevel (float db)
    {
        const float newLevel = db < -60.0f ? 0.0f : juce::Decibels::decibelsToGain (db) * juce::MathConstants<float>::sqrt2;  // ~peak of a sine
        if (std::abs (newLevel - inputLevel) > 0.002f)
            setValue (inputLevel, newLevel);
    }

    /** The drive effect without its tone filter: tanh (x * drive) / sqrt (drive), mixed with the dry signal. */
    static float transfer (float x, float driveDb, float mix)
    {
        const float driveGain = juce::Decibels::decibelsToGain (driveDb);
        const float wet = std::tanh (x * driveGain) / std::sqrt (driveGain);
        return x + mix * (wet - x);
    }

    void paint (juce::Graphics& g) override
    {
        drawBackground (g);
        const auto plot = plotArea();
        // Square plot (centred) so that the unchanged signal is the diagonal
        const auto square = plot.withSizeKeepingCentre (juce::jmin (plot.getWidth(), plot.getHeight() * 1.6f), plot.getHeight());
        auto toPoint = [square] (float x, float y)
        {
            return juce::Point<float> (juce::jmap (x, -1.0f, 1.0f, square.getX(), square.getRight()),
                                       juce::jmap (juce::jlimit (-1.1f, 1.1f, y), -1.0f, 1.0f, square.getBottom(), square.getY()));
        };
        g.setColour (gridColour());
        g.drawLine ({ toPoint (-1.0f, 0.0f), toPoint (1.0f, 0.0f) });
        g.drawLine ({ toPoint (0.0f, -1.0f), toPoint (0.0f, 1.0f) });
        const float dashes[] = { 3.0f, 3.0f };
        g.drawDashedLine ({ toPoint (-1.0f, -1.0f), toPoint (1.0f, 1.0f) }, dashes, 2);  // Unchanged signal

        juce::Path curve;
        for (int i = 0; i <= 100; ++i)
        {
            const float x = -1.0f + 2.0f * (float) i / 100.0f;
            const auto p = toPoint (x, transfer (x, drive, mixAmount));
            i == 0 ? curve.startNewSubPath (p) : curve.lineTo (p);
        }
        g.setColour (curveColour());
        g.strokePath (curve, juce::PathStrokeType (2.0f));
        if (effectOn && inputLevel > 0.0f)
        {
            const float x = juce::jmin (1.0f, inputLevel);
            g.setColour (ShepherdColours::white);
            g.fillEllipse (juce::Rectangle<float> (7.0f, 7.0f).withCentre (toPoint (x, transfer (x, drive, mixAmount))));
        }
        drawLabel (g, "in", plot, juce::Justification::bottomRight);
        drawLabel (g, "out", plot, juce::Justification::topLeft);
        drawLabel (g, "tone " + (tone >= 1000.0f ? juce::String (tone / 1000.0f, 1) + "k" : juce::String (juce::roundToInt (tone))), plot, juce::Justification::topRight);
    }

private:
    float drive = 12.0f, tone = 8000.0f, mixAmount = 1.0f, inputLevel = 0.0f;
};


//==============================================================================
class CompressorVisualization : public FxVisualization
{
public:
    using FxVisualization::FxVisualization;

    void setValues (float thresholdDb, float ratioValue, float makeupDb)
    {
        setValue (threshold, thresholdDb);
        setValue (ratio, juce::jmax (1.0f, ratioValue));
        setValue (makeup, makeupDb);
    }
    /** RMS level (dBFS) at the input of the compressor (below -60: none). */
    void setInputLevel (float db)
    {
        if (std::abs (db - inputLevel) > 0.2f)
            setValue (inputLevel, db);
    }

    static float outputDb (float inputDb, float thresholdDb, float ratioValue, float makeupDb)
    {
        const float compressed = inputDb > thresholdDb ? thresholdDb + (inputDb - thresholdDb) / ratioValue : inputDb;
        return compressed + makeupDb;
    }

    void paint (juce::Graphics& g) override
    {
        drawBackground (g);
        const auto plot = plotArea();
        const auto square = plot.withSizeKeepingCentre (juce::jmin (plot.getWidth(), plot.getHeight() * 1.6f), plot.getHeight());
        constexpr float minDb = -60.0f;
        auto toPoint = [square] (float in, float out)
        {
            return juce::Point<float> (juce::jmap (in, minDb, 0.0f, square.getX(), square.getRight()),
                                       juce::jmap (juce::jlimit (minDb, 6.0f, out), minDb, 0.0f, square.getBottom(), square.getY()));
        };
        g.setColour (gridColour());
        const float dashes[] = { 3.0f, 3.0f };
        g.drawDashedLine ({ toPoint (minDb, minDb), toPoint (0.0f, 0.0f) }, dashes, 2);  // Unchanged level
        g.drawVerticalLine ((int) toPoint (threshold, 0.0f).x, square.getY(), square.getBottom());
        juce::Path curve;
        for (int i = 0; i <= 60; ++i)
        {
            const float in = minDb + (float) i;
            const auto p = toPoint (in, outputDb (in, threshold, ratio, makeup));
            i == 0 ? curve.startNewSubPath (p) : curve.lineTo (p);
        }
        g.setColour (curveColour());
        g.strokePath (curve, juce::PathStrokeType (2.0f));
        if (effectOn && inputLevel > minDb)
        {
            const float in = juce::jmin (0.0f, inputLevel);
            g.setColour (ShepherdColours::white);
            g.fillEllipse (juce::Rectangle<float> (7.0f, 7.0f).withCentre (toPoint (in, outputDb (in, threshold, ratio, makeup))));
        }
        drawLabel (g, juce::String (threshold, 1) + " dB, " + juce::String (ratio, 1) + ":1", plot, juce::Justification::topLeft);
        drawLabel (g, "in", plot, juce::Justification::bottomRight);
    }

private:
    float threshold = -18.0f, ratio = 4.0f, makeup = 0.0f, inputLevel = -100.0f;
};


//==============================================================================
class LimiterVisualization : public FxVisualization
{
public:
    using FxVisualization::FxVisualization;

    static constexpr float minDb = -24.0f, maxReductionDb = 12.0f;

    void setThreshold (float db) { setValue (threshold, db); }
    /** The gain reduction (dB, 0 or more). */
    void setReduction (float db)
    {
        if (std::abs (db - reduction) > 0.05f)
            setValue (reduction, db);
    }

    void paint (juce::Graphics& g) override
    {
        drawBackground (g);
        const auto plot = plotArea();
        // The level scale (minDb to 0 dB) with the threshold, and the part over it
        const float x = juce::jmap (threshold, minDb, 0.0f, plot.getX(), plot.getRight());
        auto bar = compact ? plot.withTrimmedTop (plot.getHeight() * 0.5f) : plot.withTrimmedTop (plot.getHeight() - 16.0f);
        g.setColour (gridColour());
        g.fillRoundedRectangle (bar, 2.0f);
        g.setColour (curveColour().withAlpha (0.5f));
        g.fillRoundedRectangle (bar.withLeft (x), 2.0f);
        g.setColour (curveColour());
        g.fillRect (juce::Rectangle<float> (x - 1.0f, bar.getY() - 2.0f, 2.0f, bar.getHeight() + 2.0f));
        // The gain reduction, from the right of the area above the scale
        auto above = plot.withBottom (bar.getY() - 2.0f);
        if (effectOn && reduction > 0.05f && ! compact)  // (compact: the mixer shows it next to the meter)
        {
            g.setColour (ShepherdColours::orange);
            const float width = above.getWidth() * juce::jmin (1.0f, reduction / maxReductionDb);
            g.fillRect (above.withLeft (above.getRight() - width).reduced (0.0f, above.getHeight() * 0.3f));
        }
        g.setColour (effectOn ? ShepherdColours::white : ShepherdColours::dimText);
        g.setFont (juce::Font (juce::FontOptions (compact ? 10.0f : 12.0f)));
        const auto text = (compact ? "Lim " : "Threshold ") + juce::String (threshold, 1) + " dB";
        g.drawText (text, above.reduced (2.0f, 0.0f), juce::Justification::centredLeft, false);
        if (! compact)
        {
            drawLabel (g, "Reduction " + juce::String (effectOn ? reduction : 0.0f, 1) + " dB", above.reduced (2.0f, 0.0f), juce::Justification::centredRight);
            drawLabel (g, juce::String ((int) minDb) + " dB", bar.translated (2.0f, -14.0f), juce::Justification::topLeft);
        }
    }

private:
    float threshold = -1.0f, reduction = 0.0f;
};


//==============================================================================
/** The Airwindows effects: a curve that shows what their controls do (an EQ shape, a saturation or compression
    curve, a decay, the stereo field...), as their pages on the Push, and the level at the effect's input. */
class AirwindowsVisualization : public FxVisualization
{
public:
    AirwindowsVisualization (juce::Colour accentColour, const juce::String& effectType)
        : FxVisualization (accentColour), type (effectType) {}

    /** The effects that have this visualization. */
    static bool handles (const juce::String& effectType)
    {
        return juce::StringArray { "tape", "stonefirecomp", "baxandall", "capacitor2", "channel9", "debess",
                                   "galactic", "pressure5", "srsly2", "verbity" }.contains (effectType);
    }

    /** A parameter's value (as in the effect's state). */
    void setParameter (const juce::Identifier& id, float value)
    {
        if (! values.contains (id) || std::abs ((float) values[id] - value) > 1.0e-5f)
        {
            values.set (id, value);
            repaint();
        }
    }
    /** RMS level (dBFS) at the input of the effect. */
    void setInputLevel (float db)
    {
        if (std::abs (db - inputLevel) > 0.3f)
            setValue (inputLevel, db);
    }

    void paint (juce::Graphics& g) override
    {
        drawBackground (g);
        auto plot = plotArea();
        auto meter = plot.removeFromBottom (6.0f);
        plot.removeFromBottom (4.0f);
        const auto colour = curveColour();

        juce::Path response;
        auto curve = [&] (auto shape)
        {
            for (int i = 0; i <= 96; ++i)
            {
                const float x = (float) i / 96.0f;
                const juce::Point<float> p (plot.getX() + x * plot.getWidth(), plot.getBottom() - juce::jlimit (0.0f, 1.0f, shape (x)) * plot.getHeight());
                i == 0 ? response.startNewSubPath (p) : response.lineTo (p);
            }
        };
        juce::String caption;
        if (type == "tape")
        {
            // Saturation (slam) with the head bump: a low boost
            const float slam = percent ("slam", 50.0f), bump = percent ("bump", 50.0f);
            curve ([&] (float x) { return 0.5f + 0.46f * std::tanh ((x * 2.0f - 1.0f) * (0.75f + slam * 2.9f)); });
            drawAxes (g, plot);
            caption = "slam " + juce::String (juce::roundToInt (slam * 100.0f)) + "%, bump " + juce::String (juce::roundToInt (bump * 100.0f)) + "%";
        }
        else if (type == "stonefirecomp")
        {
            // The two bands (stone: lows, fire: highs) split at the range, with their thresholds
            const float crossover = 0.12f + 0.76f * percent ("range", 50.0f);
            const float stone = percent ("stoneThreshold", 100.0f), fire = percent ("fireThreshold", 100.0f);
            const float ratio = percent ("ratio", 100.0f);
            auto band = [&] (float level, bool low, juce::Colour c)
            {
                juce::Path p;
                const float top = plot.getBottom() - (0.25f + 0.65f * level) * plot.getHeight();
                const float xSplit = plot.getX() + crossover * plot.getWidth(), blend = plot.getWidth() * 0.06f;
                if (low)
                {
                    p.startNewSubPath (plot.getX(), top);
                    p.lineTo (xSplit - blend, top);
                    p.quadraticTo (xSplit + blend, top, xSplit + blend, plot.getBottom());
                }
                else
                {
                    p.startNewSubPath (xSplit - blend, plot.getBottom());
                    p.quadraticTo (xSplit - blend, top, xSplit + blend, top);
                    p.lineTo (plot.getRight(), top);
                }
                auto fill = p;
                fill.lineTo (low ? plot.getX() : plot.getRight(), plot.getBottom());
                fill.closeSubPath();
                g.setColour (c.withAlpha (0.12f + 0.3f * ratio));
                g.fillPath (fill);
                g.setColour (c);
                g.strokePath (p, juce::PathStrokeType (1.6f));
            };
            const auto stoneColour = effectOn ? juce::Colour (0xff8acbd7) : ShepherdColours::dimText;
            const auto fireColour = effectOn ? juce::Colour (0xfff49276) : ShepherdColours::dimText;
            band (stone, true, stoneColour);
            band (fire, false, fireColour);
            drawLabel (g, "stone", plot, juce::Justification::topLeft);
            drawLabel (g, "fire", plot, juce::Justification::topRight);
        }
        else if (type == "baxandall")
        {
            // Bass and treble shelves (+-15 dB), the output level as a line
            const float bass = get ("bass", 0.0f) / 30.0f, treble = get ("treble", 0.0f) / 30.0f;
            drawFrequencyGrid (g);
            curve ([&] (float x) { return 0.5f + bass / (1.0f + std::exp ((x - 0.25f) * 17.0f)) + treble / (1.0f + std::exp ((0.75f - x) * 17.0f)); });
            caption = "out " + juce::String (get ("output", 0.0f), 1) + " dB";
        }
        else if (type == "capacitor2")
        {
            const float low = percent ("highpass", 0.0f), high = percent ("lowpass", 100.0f);
            drawFrequencyGrid (g);
            curve ([&] (float x) { return 0.12f + 0.76f / ((1.0f + std::exp ((low - x) * 18.0f)) * (1.0f + std::exp ((x - high) * 18.0f))); });
        }
        else if (type == "channel9")
        {
            const float drive = percent ("drive", 0.0f);
            drawAxes (g, plot);
            curve ([&] (float x) { return 0.5f + 0.46f * std::tanh ((x * 2.0f - 1.0f) * (1.0f + 3.2f * drive)); });
            static const juce::StringArray consoles { "Neve", "API", "SSL", "Teac", "Mackie" };
            caption = consoles[juce::jlimit (0, 4, juce::roundToInt (get ("console", 0.0f)))];
        }
        else if (type == "debess")
        {
            // The notch where the sibilance is reduced
            const float centre = 0.55f + percent ("sharpness", 50.0f) * 0.28f;
            const float depth = 0.75f * percent ("depth", 50.0f) * percent ("intensity", 0.0f);
            drawFrequencyGrid (g);
            curve ([&] (float x) { const float d = (x - centre) * 9.0f; return 0.76f - depth * std::exp (-d * d); });
        }
        else if (type == "pressure5")
        {
            // Input level -> output level, flatter above the knee as the pressure grows
            const float pressure = percent ("pressure", 0.0f);
            drawAxes (g, plot);
            curve ([&] (float x) { const float knee = 0.78f - 0.62f * pressure; return 0.06f + 0.88f * (x - pressure * juce::jmax (0.0f, x - knee) * 0.8f); });
        }
        else if (type == "srsly2")
        {
            // The stereo field: its width (space) and the centre's level
            const float space = percent ("space", 50.0f), centre = percent ("center", 50.0f);
            const auto field = plot.withSizeKeepingCentre (plot.getWidth() * (0.14f + space * 0.8f), plot.getHeight() * 0.85f);
            g.setColour (colour.withAlpha (0.13f));
            g.fillEllipse (field);
            g.setColour (colour);
            g.drawEllipse (field, 1.4f);
            g.fillRect (juce::Rectangle<float> (2.0f, plot.getHeight() * 0.9f * centre).withCentre (plot.getCentre()));
            drawLabel (g, "L", plot, juce::Justification::centredLeft);
            drawLabel (g, "R", plot, juce::Justification::centredRight);
        }
        else
        {
            // Reverbs (galactic, verbity): the decay of the tail
            const bool galactic = type == "galactic";
            const float size = percent ("bigness", galactic ? 100.0f : 25.0f);
            const float decay = galactic ? percent ("replace", 50.0f) : percent ("longness", 0.0f);
            const float cycles = galactic ? 9.0f + percent ("detune", 50.0f) * 7.0f : 5.0f;
            const float wet = galactic ? percent ("mix", 100.0f) : percent ("wetness", 25.0f);
            curve ([&] (float x) { return 0.11f + (0.3f + 0.6f * wet) * std::exp (-x * (7.2f - 2.8f * size - 2.5f * decay))
                                              * (0.72f + 0.28f * std::cos (x * cycles * juce::MathConstants<float>::twoPi)); });
        }
        if (! response.isEmpty())
        {
            auto fill = response;
            fill.lineTo (plot.getBottomRight());
            fill.lineTo (plot.getBottomLeft());
            fill.closeSubPath();
            g.setGradientFill (juce::ColourGradient (colour.withAlpha (0.35f), 0.0f, plot.getY(), colour.withAlpha (0.03f), 0.0f, plot.getBottom(), false));
            g.fillPath (fill);
            g.setColour (colour);
            g.strokePath (response, juce::PathStrokeType (1.8f));
        }
        if (caption.isNotEmpty())
            drawLabel (g, caption, plot, juce::Justification::topRight);

        // The input level
        g.setColour (colour.withAlpha (0.2f));
        g.fillRoundedRectangle (meter, 2.0f);
        if (effectOn)
        {
            g.setColour (colour);
            g.fillRoundedRectangle (meter.withWidth (meter.getWidth() * juce::jlimit (0.0f, 1.0f, (inputLevel + 60.0f) / 60.0f)), 2.0f);
        }
    }

private:
    float get (const char* id, float defaultValue) const { return values.contains (id) ? (float) values[id] : defaultValue; }
    float percent (const char* id, float defaultValue) const { return juce::jlimit (0.0f, 1.0f, get (id, defaultValue) * 0.01f); }
    void drawAxes (juce::Graphics& g, juce::Rectangle<float> plot) const
    {
        g.setColour (gridColour());
        g.drawHorizontalLine ((int) plot.getCentreY(), plot.getX(), plot.getRight());
        g.drawVerticalLine ((int) plot.getCentreX(), plot.getY(), plot.getBottom());
    }

    juce::String type;
    juce::NamedValueSet values;
    float inputLevel = -100.0f;
};


/** A modulator (Modulators.h): on the left its shape (an LFO's cycle, or the envelope), on the right its value over
    the last seconds (pushed by the panel at 30 Hz). */
namespace ModulatorDrawing
{
    /** The shape of a modulator (its type and parameters, Modulators::getParameters order) in an area: two cycles
        of an LFO, an envelope's stages, the steps (as bars, dimmer by their chance, the one playing brighter:
        step >= 0; chances: their chances as bars), random values, notes (stems as of velocities), or an audio
        follower (a sound and its envelope). */
    inline void drawShape (juce::Graphics& g, juce::Rectangle<float> area, int type, const std::array<float, Modulators::maxParameters>& values,
                           juce::Colour colour, float thickness = 1.8f, int step = -1, bool chances = false)
    {
        const bool bipolar = ! Modulators::isUnipolar (type, values);
        auto yOf = [bipolar] (juce::Rectangle<float> r, float v)
        {
            const float normalised = bipolar ? (v + 1.0f) * 0.5f : v;
            return r.getBottom() - juce::jlimit (0.0f, 1.0f, normalised) * r.getHeight();
        };
        if (type == Modulators::steps)
        {
            const int count = juce::jlimit (1, Modulators::maxSteps, juce::roundToInt (values[(size_t) Modulators::stepsCount]));
            const float width = area.getWidth() / (float) count, zero = yOf (area, 0.0f);
            for (int i = 0; i < count; ++i)
            {
                const float chance = juce::jlimit (0.0f, 1.0f, values[(size_t) (Modulators::stepsFirstChance + i)] * 0.01f);
                if (chances)
                {
                    // Its chance, from the bottom
                    const float top = area.getBottom() - chance * area.getHeight();
                    g.setColour (i == step ? juce::Colours::white : juce::Colours::white.withAlpha (0.7f));
                    g.fillRect (juce::Rectangle<float> (area.getX() + width * (float) i, top, width, juce::jmax (1.5f, area.getBottom() - top))
                                    .reduced (width > 6.0f ? 1.0f : 0.5f, 0.0f));
                    continue;
                }
                const float y = yOf (area, Modulators::stepValue (values, i));
                auto bar = juce::Rectangle<float> (area.getX() + width * (float) i, juce::jmin (y, zero), width, juce::jmax (1.5f, std::abs (zero - y)));
                g.setColour (i == step ? colour.brighter (0.6f) : colour.withAlpha ((step >= 0 ? 0.6f : 0.85f) * (0.35f + 0.65f * chance)));
                g.fillRect (bar.reduced (width > 6.0f ? 1.0f : 0.5f, 0.0f));
            }
            return;
        }
        if (type == Modulators::notes)
        {
            // Note stems, of several heights (as velocities)
            static const float heights[] { 0.9f, 0.5f, 0.7f, 0.35f, 1.0f, 0.6f };
            const float width = area.getWidth() / 6.0f;
            for (int i = 0; i < 6; ++i)
            {
                const float x = area.getX() + width * ((float) i + 0.5f), top = area.getBottom() - heights[i] * area.getHeight();
                g.setColour (colour);
                g.fillRect (x - thickness * 0.5f, top, thickness, area.getBottom() - top);
                const float head = juce::jmin (width * 0.7f, 7.0f);
                g.fillEllipse (juce::Rectangle<float> (head, head).withCentre ({ x, top }));
            }
            return;
        }
        juce::Path shape;
        if (type == Modulators::lfo)
        {
            const int shapeType = juce::roundToInt (values[(size_t) Modulators::lfoShape]);
            const double phaseOffset = values[(size_t) Modulators::lfoPhase] / 360.0;
            juce::Random random (7);
            float held = 0.0f;
            for (int i = 0; i <= 64; ++i)
            {
                const double phase = std::fmod (i / 64.0 * 2.0 + phaseOffset, 1.0);  // Two cycles
                if (i % 8 == 0)
                    held = random.nextFloat() * 2.0f - 1.0f;
                float v = Modulators::lfoShapeValue (shapeType, phase, held);
                if (! bipolar)
                    v = (v + 1.0f) * 0.5f;
                const juce::Point<float> point (area.getX() + area.getWidth() * (float) i / 64.0f, yOf (area, v));
                i == 0 ? shape.startNewSubPath (point) : shape.lineTo (point);
            }
        }
        else if (type == Modulators::random)
        {
            // Random values (from the seed), smoothed into each other
            const int seed = juce::roundToInt (values[(size_t) Modulators::randomSeed]);
            const float smooth = juce::jlimit (0.0f, 1.0f, values[(size_t) Modulators::randomSmooth] * 0.01f);
            const int count = 8;
            const float width = area.getWidth() / (float) count;
            auto valueAt = [&] (int i)
            {
                const float v = Modulators::hashValue (seed, i);
                return bipolar ? v * 2.0f - 1.0f : v;
            };
            shape.startNewSubPath (area.getX(), yOf (area, valueAt (-1)));
            for (int i = 0; i < count; ++i)
            {
                const float x = area.getX() + width * (float) i;
                shape.lineTo (x + width * smooth, yOf (area, valueAt (i)));
                shape.lineTo (x + width, yOf (area, valueAt (i)));
            }
        }
        else if (type == Modulators::audio)
        {
            // A sound (two hits, fading) and its envelope
            juce::Path sound;
            const int points = 96;
            auto amplitude = [&] (float t)
            {
                const float local = t < 0.5f ? t * 2.0f : (t - 0.5f) * 2.0f;
                return (local < 0.05f ? local / 0.05f : std::exp (-(local - 0.05f) * 4.0f)) * (t < 0.5f ? 1.0f : 0.7f);
            };
            for (int i = 0; i <= points; ++i)
            {
                const float t = (float) i / (float) points;
                const float v = std::sin ((float) i * 2.1f) * amplitude (t);
                const juce::Point<float> point (area.getX() + area.getWidth() * t, area.getCentreY() - v * area.getHeight() * 0.45f);
                i == 0 ? sound.startNewSubPath (point) : sound.lineTo (point);
                const juce::Point<float> top (point.x, area.getBottom() - amplitude (t) * area.getHeight());
                i == 0 ? shape.startNewSubPath (top) : shape.lineTo (top);
            }
            g.setColour (colour.withAlpha (0.35f));
            g.strokePath (sound, juce::PathStrokeType (juce::jmax (1.0f, thickness * 0.6f)));
        }
        else if (type == Modulators::envelope)
        {
            // Attack, decay, sustain (a fixed part) and release, their widths by their times
            const float a = values[(size_t) Modulators::envAttack], d = values[(size_t) Modulators::envDecay];
            const float s = values[(size_t) Modulators::envSustain] * 0.01f, r = values[(size_t) Modulators::envRelease];
            const float total = a + d + r, hold = total * 0.25f + 1.0f;
            auto x = [&] (float t) { return area.getX() + area.getWidth() * t / (total + hold); };
            shape.startNewSubPath (x (0.0f), yOf (area, 0.0f));
            shape.lineTo (x (a), yOf (area, 1.0f));
            for (int i = 1; i <= 16; ++i)
                shape.lineTo (x (a + d * (float) i / 16.0f), yOf (area, s + (1.0f - s) * std::exp (-5.0f * (float) i / 16.0f)));
            shape.lineTo (x (a + d + hold), yOf (area, s));
            for (int i = 1; i <= 16; ++i)
                shape.lineTo (x (a + d + hold + r * (float) i / 16.0f), yOf (area, s * std::exp (-5.0f * (float) i / 16.0f)));
        }
        g.setColour (colour);
        g.strokePath (shape, juce::PathStrokeType (thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
}

class ModulatorVisualization : public FxVisualization
{
public:
    explicit ModulatorVisualization (juce::Colour accentColour) : FxVisualization (accentColour) {}
    void setAccent (juce::Colour colour) { if (colour != accent) { accent = colour; repaint(); } }

    /** The modulator's type and parameters (Modulators::getParameters order), and the step playing (steps). */
    void setModulator (int typeToUse, const std::array<float, Modulators::maxParameters>& parameters, int stepToUse = -1)
    {
        if (typeToUse == type && parameters == values && stepToUse == step)
            return;
        type = typeToUse;
        values = parameters;
        step = stepToUse;
        repaint();
    }

    void pushValue (float value)
    {
        history[(size_t) position] = value;
        position = (position + 1) % (int) history.size();
        filled = juce::jmin (filled + 1, (int) history.size());
        repaint();
    }

    /** Steps: where the shape is drawn (to edit the steps there, see StepsEditor). */
    juce::Rectangle<float> getShapeArea() const
    {
        auto area = plotArea();
        return area.removeFromLeft (juce::jmin (area.getHeight() * (type == Modulators::steps ? 3.0f : 1.6f), area.getWidth() * (type == Modulators::steps ? 0.6f : 0.35f)));
    }

    void paint (juce::Graphics& g) override
    {
        drawBackground (g);
        auto area = plotArea();
        const auto shapeArea = getShapeArea();
        area.removeFromLeft (shapeArea.getWidth() + 8.0f);
        const bool bipolar = ! Modulators::isUnipolar (type, values);
        // y of a value (bipolar: -1..1, otherwise 0..1)
        auto yOf = [bipolar] (juce::Rectangle<float> r, float v)
        {
            const float normalised = bipolar ? (v + 1.0f) * 0.5f : v;
            return r.getBottom() - juce::jlimit (0.0f, 1.0f, normalised) * r.getHeight();
        };
        for (auto r : { shapeArea, area })
        {
            g.setColour (gridColour());
            g.drawHorizontalLine (juce::roundToInt (yOf (r, 0.0f)), r.getX(), r.getRight());
        }
        ModulatorDrawing::drawShape (g, shapeArea, type, values, curveColour(), 1.8f, step, editingChances);

        // The value over the last seconds, the newest on the right
        if (filled > 1)
        {
            juce::Path trace;
            const int size = (int) history.size();
            for (int i = 0; i < filled; ++i)
            {
                const float v = history[(size_t) ((position - filled + i + size) % size)];
                const juce::Point<float> point (area.getRight() - area.getWidth() * (float) (filled - 1 - i) / (float) (size - 1), yOf (area, v));
                i == 0 ? trace.startNewSubPath (point) : trace.lineTo (point);
            }
            g.setColour (curveColour().withAlpha (0.9f));
            g.strokePath (trace, juce::PathStrokeType (1.5f));
            const float last = history[(size_t) ((position - 1 + size) % size)];
            g.setColour (juce::Colours::white);
            g.fillEllipse (juce::Rectangle<float> (6.0f, 6.0f).withCentre ({ area.getRight() - 1.0f, yOf (area, last) }));
        }
    }

    // Steps: a drag on them sets their values or, editing chances, their chances (onStep: the step and its value or
    // chance, 0..100)
    std::function<void (int, float)> onStep;
    void setEditingChances (bool shouldEdit) { if (shouldEdit != editingChances) { editingChances = shouldEdit; repaint(); } }
    void mouseDown (const juce::MouseEvent& e) override { editStep (e); }
    void mouseDrag (const juce::MouseEvent& e) override { editStep (e); }

private:
    void editStep (const juce::MouseEvent& e)
    {
        const auto area = getShapeArea();
        if (type != Modulators::steps || onStep == nullptr || area.getWidth() <= 0.0f)
            return;
        const int count = juce::jlimit (1, Modulators::maxSteps, juce::roundToInt (values[(size_t) Modulators::stepsCount]));
        const int index = (int) ((e.position.x - area.getX()) / area.getWidth() * (float) count);
        if (! juce::isPositiveAndBelow (index, count))
            return;
        const float value = juce::jlimit (0.0f, 100.0f, std::round ((area.getBottom() - e.position.y) / area.getHeight() * 100.0f));
        const auto first = editingChances ? Modulators::stepsFirstChance : Modulators::stepsFirstValue;
        if (std::abs (values[(size_t) (first + index)] - value) < 0.5f)
            return;
        values[(size_t) (first + index)] = value;
        repaint();
        onStep (index, value);
    }

    int type = Modulators::lfo, step = -1;
    bool editingChances = false;
    std::array<float, Modulators::maxParameters> values {};
    std::array<float, 90> history {};  // 3 seconds at 30 Hz
    int position = 0, filled = 0;
};
