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

    They only draw: the track panel sets their values from the effect's state
    and the input levels measured by the audio engine. Adapted from the FX
    visualizations of Source (SourceSampler).

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "ShepherdModel.h"
#include "TrackAudioEngine.h"


/** Base of the visualizations: background, grid and the "effect on" look. */
class FxVisualization : public juce::Component
{
public:
    explicit FxVisualization (juce::Colour accentColour) : accent (accentColour) { setInterceptsMouseClicks (false, false); }

    void setEffectOn (bool on) { if (on != effectOn) { effectOn = on; repaint(); } }

protected:
    juce::Colour curveColour() const { return effectOn ? accent : ShepherdColours::dimText; }
    juce::Colour gridColour() const { return ShepherdColours::control.withAlpha (0.7f); }
    juce::Rectangle<float> plotArea() const { return getLocalBounds().toFloat().reduced (6.0f, 6.0f); }

    void drawBackground (juce::Graphics& g) const
    {
        g.setColour (ShepherdColours::black.withAlpha (0.6f));
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 4.0f);
    }

    void drawLabel (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> area, juce::Justification justification) const
    {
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
    bool effectOn = true;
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
        for (int b = 0; b < (int) bands.size(); ++b)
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
        return juce::jmap (juce::jlimit (-maxGainDb - 2.0f, maxGainDb + 2.0f, db), -maxGainDb, maxGainDb, plot.getBottom() - 8.0f, plot.getY() + 8.0f);
    }
    float gainFor (float y) const
    {
        const auto plot = plotArea();
        return juce::jmap (y, plot.getBottom() - 8.0f, plot.getY() + 8.0f, -maxGainDb, maxGainDb);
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
