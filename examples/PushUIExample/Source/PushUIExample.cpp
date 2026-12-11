/*
  ==============================================================================

    PushUIExample.cpp

    A small synth (one voice: sine, triangle, saw or square, then a filter
    whose cutoff an LFO can move) with a page on the Push for Shepherd, made
    with client/ShepherdPushUI.h. The page draws the whole body of the
    display (regionBody):

    - Knobs 1-8: Gain, Attack, Release, Wave, Cutoff, Resonance, LFO rate,
      LFO depth. All but Wave are the plugin's parameters (Shepherd turns
      them); the cutoff knob shows where the LFO has it (modulation dot).
    - Under knobs 1-4, the waves (the upper row's buttons 2-5 choose them
      too); under knobs 5-8, the filter's curve, moving with the LFO (the
      upper row's buttons 6-8: low pass, band pass, high pass).
    - The lower row's first button asks for a name (text entry).

    Shepherd finds the page through updateTrackProperties (see
    PushUIExtension). MIT, as Shepherd.

  ==============================================================================
*/

#include <juce_audio_utils/juce_audio_utils.h>
#include "client/ShepherdPushUI.h"

namespace pu = shepherd::pushui;

static const juce::StringArray waveNames { "Sine", "Triangle", "Saw", "Square" };
static const juce::StringArray filterNames { "Low pass", "Band pass", "High pass" };

static float waveAt (int wave, double phase)  // phase 0..1
{
    switch (wave)
    {
        case 1:  return (float) (phase < 0.5 ? 4.0 * phase - 1.0 : 3.0 - 4.0 * phase);
        case 2:  return (float) (2.0 * phase - 1.0);
        case 3:  return phase < 0.5 ? 1.0f : -1.0f;
        default: return (float) std::sin (phase * juce::MathConstants<double>::twoPi);
    }
}

static float qOf (float resonance) { return 0.6f + resonance * resonance * 12.0f; }

/** The filter's gain (dB) at a frequency (a 12 dB/octave state variable filter). */
static float filterResponse (int type, float frequency, float cutoff, float resonance)
{
    const double r = frequency / cutoff, q = qOf (resonance);
    const double denominator = std::sqrt ((1.0 - r * r) * (1.0 - r * r) + (r / q) * (r / q));
    const double magnitude = type == 1 ? (r / q) / denominator : type == 2 ? (r * r) / denominator : 1.0 / denominator;
    return (float) juce::Decibels::gainToDecibels (magnitude, -60.0);
}

//==============================================================================
class ExampleProcessor;

class ExamplePage : public pu::PushUIPage, private juce::Timer
{
public:
    explicit ExamplePage (ExampleProcessor& p) : processor (p) {}

    juce::String getName() override { return "Push UI Example"; }
    void getLayout (pu::Layout& layout) override;
    void paint (juce::Graphics& g, pu::PushCanvas& canvas) override;
    void opened() override { startTimerHz (30); }
    void closed() override { stopTimer(); }
    void knobTurned (int knob, int increment, uint32_t modifiers) override;
    void buttonPressed (int row, int index, bool pressed, uint32_t modifiers) override;
    void requestResult (int requestId, bool cancelled, int index, const juce::String& text) override;

private:
    void timerCallback() override;  // The LFO moves the filter's curve: a new frame
    void paintWaves (juce::Graphics& g, pu::PushCanvas& canvas);
    void paintFilter (juce::Graphics& g, pu::PushCanvas& canvas);

    ExampleProcessor& processor;
    int knobTicks = 0;
    float lastCutoff = 0.0f;
};

//==============================================================================
class ExampleProcessor : public juce::AudioProcessor
{
public:
    ExampleProcessor()
        : juce::AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true))
    {
        const auto withText = [] (std::function<juce::String (float)> text)
        {
            return juce::AudioParameterFloatAttributes().withStringFromValueFunction ([text] (float v, int) { return text (v); });
        };
        const auto seconds = [] (float v) { return v < 1.0f ? juce::String (juce::roundToInt (v * 1000.0f)) + " ms" : juce::String (v, 2) + " s"; };
        addParameter (gain = new juce::AudioParameterFloat ({ "gain", 1 }, "Gain", { 0.0f, 1.0f }, 0.5f,
                                                            withText ([] (float v) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; })));
        addParameter (attack = new juce::AudioParameterFloat ({ "attack", 1 }, "Attack", { 0.001f, 2.0f, 0.0f, 0.4f }, 0.01f, withText (seconds)));
        addParameter (release = new juce::AudioParameterFloat ({ "release", 1 }, "Release", { 0.001f, 4.0f, 0.0f, 0.4f }, 0.3f, withText (seconds)));
        addParameter (wave = new juce::AudioParameterChoice ({ "wave", 1 }, "Wave", waveNames, 2));
        addParameter (cutoff = new juce::AudioParameterFloat ({ "cutoff", 1 }, "Cutoff", { 20.0f, 20000.0f, 0.0f, 0.25f }, 2000.0f,
                                                              withText ([] (float v) { return v < 1000.0f ? juce::String (juce::roundToInt (v)) + " Hz" : juce::String (v / 1000.0f, 1) + " kHz"; })));
        addParameter (resonance = new juce::AudioParameterFloat ({ "resonance", 1 }, "Resonance", { 0.0f, 1.0f }, 0.4f,
                                                                 withText ([] (float v) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; })));
        addParameter (filterType = new juce::AudioParameterChoice ({ "filterType", 1 }, "Filter type", filterNames, 0));
        addParameter (lfoRate = new juce::AudioParameterFloat ({ "lfoRate", 1 }, "LFO rate", { 0.05f, 20.0f, 0.0f, 0.4f }, 0.5f,
                                                               withText ([] (float v) { return juce::String (v, 2) + " Hz"; })));
        addParameter (lfoDepth = new juce::AudioParameterFloat ({ "lfoDepth", 1 }, "LFO depth", { 0.0f, 1.0f }, 0.4f,
                                                                withText ([] (float v) { return juce::String (v * 4.0f, 1) + " oct"; })));
    }

    juce::AudioParameterFloat *gain, *attack, *release, *cutoff, *resonance, *lfoRate, *lfoDepth;
    juce::AudioParameterChoice *wave, *filterType;
    juce::String title { "My synth" };

    int getWave() const { return wave->getIndex(); }
    void setWave (int index) { *wave = juce::jlimit (0, waveNames.size() - 1, index); }
    /** The cutoff the LFO gives now (any thread). */
    float getModulatedCutoff() const { return modulatedCutoff.load(); }

    void updateTrackProperties (const TrackProperties& properties) override { pushUI.trackPropertiesChanged (properties); }

    void prepareToPlay (double rate, int) override
    {
        sampleRate = rate;
        level = 0.0f;
        ic1 = ic2 = 0.0f;
    }
    void releaseResources() override {}

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override
    {
        buffer.clear();
        auto next = midi.begin();
        float a1 = 0.0f, a2 = 0.0f, a3 = 0.0f, k = 1.0f;
        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            for (; next != midi.end() && (*next).samplePosition <= i; ++next)
            {
                const auto m = (*next).getMessage();
                if (m.isNoteOn())
                {
                    note = m.getNoteNumber();
                    increment = juce::MidiMessage::getMidiNoteInHertz (note) / sampleRate;
                    target = m.getFloatVelocity();
                }
                else if (m.isNoteOff() && m.getNoteNumber() == note)
                    target = 0.0f;
            }
            if (i % 32 == 0)
            {
                // The filter's coefficients every 32 samples (the LFO moves the cutoff, in octaves)
                const float lfo = (float) std::sin (lfoPhase * juce::MathConstants<double>::twoPi);
                const float fc = juce::jlimit (20.0f, (float) sampleRate * 0.45f, cutoff->get() * std::exp2 (lfo * lfoDepth->get() * 4.0f));
                modulatedCutoff.store (fc);
                const float g = (float) std::tan (juce::MathConstants<double>::pi * fc / sampleRate);
                k = 1.0f / qOf (resonance->get());
                a1 = 1.0f / (1.0f + g * (g + k));
                a2 = g * a1;
                a3 = g * a2;
                lfoPhase = std::fmod (lfoPhase + lfoRate->get() * 32.0 / sampleRate, 1.0);
            }
            const float seconds = target > level ? attack->get() : release->get();
            level += (target - level) * juce::jmin (1.0f, (float) (1.0 / (seconds * sampleRate)) * 5.0f);
            const float input = waveAt (getWave(), phase) * level;
            phase = std::fmod (phase + increment, 1.0);
            // A state variable filter (Andrew Simper's)
            const float v3 = input - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2.0f * v1 - ic1;
            ic2 = 2.0f * v2 - ic2;
            const int type = filterType->getIndex();
            const float filtered = type == 1 ? v1 : type == 2 ? input - k * v1 - v2 : v2;
            const float sample = filtered * gain->get() * 0.3f;
            for (int c = 0; c < buffer.getNumChannels(); ++c)
                buffer.setSample (c, i, sample);
        }
    }

    juce::AudioProcessorEditor* createEditor() override { return new juce::GenericAudioProcessorEditor (*this); }
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Push UI Example"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& data) override
    {
        juce::ValueTree state ("STATE");
        state.setProperty ("title", title, nullptr);
        for (auto* p : getParameters())
            if (auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*> (p))
                state.setProperty (withId->getParameterID(), p->getValue(), nullptr);
        juce::MemoryOutputStream stream (data, false);
        state.writeToStream (stream);
    }

    void setStateInformation (const void* data, int size) override
    {
        const auto state = juce::ValueTree::readFromData (data, (size_t) size);
        title = state.getProperty ("title", title).toString();
        for (auto* p : getParameters())
            if (auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*> (p))
                if (state.hasProperty (withId->getParameterID()))
                    p->setValueNotifyingHost ((float) state.getProperty (withId->getParameterID()));
    }

private:
    double sampleRate = 44100.0, phase = 0.0, increment = 0.0, lfoPhase = 0.0;
    float level = 0.0f, target = 0.0f, ic1 = 0.0f, ic2 = 0.0f;
    int note = -1;
    std::atomic<float> modulatedCutoff { 2000.0f };
    pu::PushUIExtension pushUI { [this] { return std::make_unique<ExamplePage> (*this); }, this };
};

//==============================================================================
namespace
{
    // The plugin's parameters on the knobs (-1: the wave, the page's own knob)
    const int knobParameters[8] = { 0, 1, 2, -1, 4, 5, 7, 8 };
}

void ExamplePage::getLayout (pu::Layout& layout)
{
    for (int k = 0; k < 8; ++k)
        layout.knobs[k].parameter = knobParameters[k];  // Shepherd turns them (the page draws them)
    for (int i = 0; i < waveNames.size(); ++i)
        layout.upperRow[i] = { waveNames[i].toStdString(), i == processor.getWave() ? 0xffffffffu : 0xff5a5a5au, i == processor.getWave(), false };
    const char* filterLabels[] = { "LP", "BP", "HP" };
    for (int i = 0; i < 3; ++i)
        layout.upperRow[4 + i] = { filterLabels[i], i == processor.filterType->getIndex() ? 0xffffffffu : 0xff5a5a5au,
                                   i == processor.filterType->getIndex(), false };
    layout.lowerRow[0] = { "Rename", 0xffffffffu, false, false };
    layout.usesLowerRow = true;
    layout.regions = pu::regionBody;
    layout.frameRate = 30;
}

void ExamplePage::paint (juce::Graphics& g, pu::PushCanvas& canvas)
{
    // The knobs (as bars, to leave room for the pictures), the cutoff's with where the LFO has it
    for (int k = 0; k < 8; ++k)
    {
        pu::Knob knob;
        knob.round = false;
        if (knobParameters[k] < 0)
        {
            knob.title = "WAVE";
            knob.value = (float) processor.getWave() / (float) (waveNames.size() - 1);
            knob.valueText = waveNames[processor.getWave()].toStdString();
        }
        else
        {
            auto* parameter = processor.getParameters()[knobParameters[k]];
            knob.title = parameter->getName (20).toUpperCase().toStdString();
            knob.value = parameter->getValue();
            knob.valueText = parameter->getCurrentValueAsText().toStdString();
            if (parameter == processor.cutoff && processor.lfoDepth->get() > 0.0f)
                knob.modulation = { processor.cutoff->convertTo0to1 (processor.getModulatedCutoff()) };
        }
        canvas.knob (canvas.part (k, 20.0f, 84.0f), knob);
    }
    paintWaves (g, canvas);
    paintFilter (g, canvas);
}

void ExamplePage::paintWaves (juce::Graphics& g, pu::PushCanvas& canvas)
{
    // A tile per wave (the chosen one lit and framed), with one cycle of it
    const auto track = canvas.colourOf (pu::roleTrack);
    for (int i = 0; i < waveNames.size(); ++i)
    {
        const bool chosen = i == processor.getWave();
        auto tile = canvas.part (i, 90.0f, 138.0f).reduced (4.0f, 1.0f);
        g.setColour (chosen ? track.withAlpha (0.25f) : canvas.colourOf (pu::roleControl).withAlpha (0.35f));
        g.fillRoundedRectangle (tile, 4.0f);
        if (chosen)
        {
            g.setColour (juce::Colours::white);
            g.drawRoundedRectangle (tile, 4.0f, 1.5f);
        }
        const auto area = tile.reduced (10.0f, 6.0f).withTrimmedBottom (12.0f);
        juce::Path cycle;
        for (int x = 0; x <= (int) area.getWidth(); ++x)
        {
            const float y = area.getCentreY() - waveAt (i, (double) x / area.getWidth()) * area.getHeight() * 0.45f;
            if (x == 0)
                cycle.startNewSubPath (area.getX(), y);
            else
                cycle.lineTo (area.getX() + (float) x, y);
        }
        g.setColour (chosen ? track : canvas.colourOf (pu::roleDimText));
        g.strokePath (cycle, juce::PathStrokeType (chosen ? 2.0f : 1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        canvas.text (tile.removeFromBottom (14.0f).reduced (6.0f, 0.0f), waveNames[i], 11.0f,
                     chosen ? pu::PushCanvas::role (pu::roleText) : pu::PushCanvas::role (pu::roleDimText));
    }
}

void ExamplePage::paintFilter (juce::Graphics& g, pu::PushCanvas& canvas)
{
    // The filter's curve (gain over 20 Hz..20 kHz), and as the LFO has it now
    const auto track = canvas.colourOf (pu::roleTrack);
    const auto panel = juce::Rectangle<float> (484.0f, 89.0f, 472.0f, 50.0f);
    g.setColour (canvas.colourOf (pu::roleControl).withAlpha (0.35f));
    g.fillRoundedRectangle (panel, 4.0f);
    const auto area = panel.reduced (6.0f, 4.0f);
    const float minDb = -30.0f, maxDb = 18.0f;
    const auto xOf = [&] (float frequency) { return area.getX() + area.getWidth() * std::log (frequency / 20.0f) / std::log (1000.0f); };
    const auto yOf = [&] (float db) { return juce::jmap (juce::jlimit (minDb, maxDb, db), minDb, maxDb, area.getBottom(), area.getY()); };
    // Lines at 100 Hz, 1 kHz, 10 kHz and 0 dB
    g.setColour (canvas.colourOf (pu::roleDimText).withAlpha (0.3f));
    for (float f : { 100.0f, 1000.0f, 10000.0f })
        g.fillRect (xOf (f), area.getY(), 1.0f, area.getHeight());
    g.fillRect (area.getX(), yOf (0.0f), area.getWidth(), 1.0f);

    const int type = processor.filterType->getIndex();
    const float resonance = processor.resonance->get();
    const auto curve = [&] (float cutoff)
    {
        juce::Path path;
        for (int x = 0; x <= (int) area.getWidth(); x += 2)
        {
            const float frequency = 20.0f * std::pow (1000.0f, (float) x / area.getWidth());
            const float y = yOf (filterResponse (type, frequency, cutoff, resonance));
            if (x == 0)
                path.startNewSubPath (area.getX(), y);
            else
                path.lineTo (area.getX() + (float) x, y);
        }
        return path;
    };
    auto set = curve (processor.cutoff->get());
    auto filled = set;
    filled.lineTo (area.getRight(), area.getBottom());
    filled.lineTo (area.getX(), area.getBottom());
    filled.closeSubPath();
    g.setColour (track.withAlpha (0.25f));
    g.fillPath (filled);
    g.setColour (track);
    g.strokePath (set, juce::PathStrokeType (2.0f));
    if (processor.lfoDepth->get() > 0.0f)
    {
        const float modulated = processor.getModulatedCutoff();
        g.setColour (juce::Colours::white.withAlpha (0.7f));
        g.strokePath (curve (modulated), juce::PathStrokeType (1.0f));
        g.fillEllipse (juce::Rectangle<float> (5.0f, 5.0f).withCentre ({ xOf (modulated), yOf (filterResponse (type, modulated, modulated, resonance)) }));
    }
    canvas.text (panel.reduced (8.0f, 3.0f).removeFromTop (12.0f), filterNames[type], 10.0f, pu::PushCanvas::role (pu::roleDimText),
                 juce::Justification::topRight);
}

void ExamplePage::timerCallback()
{
    if (processor.lfoDepth->get() > 0.0f && std::abs (processor.getModulatedCutoff() - lastCutoff) > 0.5f)
    {
        lastCutoff = processor.getModulatedCutoff();
        repaint();
    }
}

void ExamplePage::knobTurned (int knob, int increment, uint32_t)
{
    if (knobParameters[knob] >= 0)
        return;
    knobTicks += increment;
    if (std::abs (knobTicks) >= 6)
    {
        processor.setWave (processor.getWave() + (knobTicks > 0 ? 1 : -1));
        knobTicks = 0;
    }
}

void ExamplePage::buttonPressed (int row, int index, bool pressed, uint32_t)
{
    if (! pressed)
        return;
    if (row == pu::rowUpper && index < waveNames.size())
        processor.setWave (index);
    else if (row == pu::rowUpper && index >= 4)
        *processor.filterType = index - 4;
    else if (row == pu::rowLower && index == 0)
        askText (1, "Name", processor.title);
}

void ExamplePage::requestResult (int requestId, bool cancelled, int, const juce::String& text)
{
    if (requestId == 1 && ! cancelled)
        processor.title = text;
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ExampleProcessor(); }
