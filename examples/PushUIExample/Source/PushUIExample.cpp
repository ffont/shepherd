/*
  ==============================================================================

    PushUIExample.cpp

    A small synth (one sine, triangle, saw or square voice) with a page on the
    Push for Shepherd, made with client/ShepherdPushUI.h:

    - Knobs 1-3 are the plugin's Gain, Attack and Release (Shepherd shows and
      turns them); knob 4 is the wave, turned by the page.
    - The upper row chooses the wave; the page draws one cycle of it, and the
      lower row's first button asks for the plugin's name for it (text entry).
    - A list of the waves on knob 8, kept by Shepherd.

    Shepherd finds the page through updateTrackProperties (see
    PushUIExtension). MIT, as Shepherd.

  ==============================================================================
*/

#include <juce_audio_utils/juce_audio_utils.h>
#include "client/ShepherdPushUI.h"

namespace pu = shepherd::pushui;

static const juce::StringArray waveNames { "Sine", "Triangle", "Saw", "Square" };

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

//==============================================================================
class ExampleProcessor;

class ExamplePage : public pu::PushUIPage
{
public:
    explicit ExamplePage (ExampleProcessor& p) : processor (p) {}

    juce::String getName() override { return "Push UI Example"; }
    void getLayout (pu::Layout& layout) override;
    void paint (juce::Graphics& g, pu::PushCanvas& canvas) override;
    void knobTurned (int knob, int increment, uint32_t modifiers) override;
    void buttonPressed (int row, int index, bool pressed, uint32_t modifiers) override;
    void listEvent (int listId, int index, bool pressed) override;
    void requestResult (int requestId, bool cancelled, int index, const juce::String& text) override;

private:
    ExampleProcessor& processor;
    int knobTicks = 0;
};

//==============================================================================
class ExampleProcessor : public juce::AudioProcessor
{
public:
    ExampleProcessor()
        : juce::AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true))
    {
        addParameter (gain = new juce::AudioParameterFloat ({ "gain", 1 }, "Gain", 0.0f, 1.0f, 0.5f));
        addParameter (attack = new juce::AudioParameterFloat ({ "attack", 1 }, "Attack", 0.001f, 2.0f, 0.01f));
        addParameter (release = new juce::AudioParameterFloat ({ "release", 1 }, "Release", 0.001f, 4.0f, 0.3f));
        addParameter (wave = new juce::AudioParameterChoice ({ "wave", 1 }, "Wave", waveNames, 0));
    }

    int getWave() const { return wave->getIndex(); }
    void setWave (int index) { *wave = juce::jlimit (0, waveNames.size() - 1, index); }
    juce::String waveTitle { "My synth" };

    void updateTrackProperties (const TrackProperties& properties) override { pushUI.trackPropertiesChanged (properties); }

    void prepareToPlay (double rate, int) override { sampleRate = rate; level = 0.0f; }
    void releaseResources() override {}

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override
    {
        buffer.clear();
        auto next = midi.begin();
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
            const float seconds = target > level ? attack->get() : release->get();
            level += (target - level) * juce::jmin (1.0f, (float) (1.0 / (seconds * sampleRate)) * 5.0f);
            const float sample = waveAt (getWave(), phase) * level * gain->get() * 0.3f;
            phase = std::fmod (phase + increment, 1.0);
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
        state.setProperty ("waveTitle", waveTitle, nullptr);
        for (auto* p : getParameters())
            if (auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*> (p))
                state.setProperty (withId->getParameterID(), p->getValue(), nullptr);
        juce::MemoryOutputStream stream (data, false);
        state.writeToStream (stream);
    }

    void setStateInformation (const void* data, int size) override
    {
        const auto state = juce::ValueTree::readFromData (data, (size_t) size);
        waveTitle = state.getProperty ("waveTitle", waveTitle).toString();
        for (auto* p : getParameters())
            if (auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*> (p))
                if (state.hasProperty (withId->getParameterID()))
                    p->setValueNotifyingHost ((float) state.getProperty (withId->getParameterID()));
    }

private:
    juce::AudioParameterFloat* gain;
    juce::AudioParameterFloat* attack;
    juce::AudioParameterFloat* release;
    juce::AudioParameterChoice* wave;
    double sampleRate = 44100.0, phase = 0.0, increment = 0.0;
    float level = 0.0f, target = 0.0f;
    int note = -1;
    pu::PushUIExtension pushUI { [this] { return std::make_unique<ExamplePage> (*this); }, this };
};

//==============================================================================
void ExamplePage::getLayout (pu::Layout& layout)
{
    for (int k = 0; k < 3; ++k)
        layout.knobs[k].parameter = k;  // Gain, Attack, Release: shown and turned by Shepherd
    auto& waveKnob = layout.knobs[3];
    waveKnob.title = "WAVE";
    waveKnob.value = (float) processor.getWave() / (float) (waveNames.size() - 1);
    waveKnob.valueText = waveNames[processor.getWave()].toStdString();
    for (int i = 0; i < waveNames.size(); ++i)
        layout.upperRow[i] = { waveNames[i].toStdString(), i == processor.getWave() ? 0xff00b294u : 0xff5a5a5au, i == processor.getWave(), false };
    layout.lowerRow[0] = { "Rename", 0xffffffffu, false, false };
    layout.usesLowerRow = true;
    layout.regions = 0;  // Shepherd draws the labels and knobs, the page's drawing goes over them

    pu::ListDeclaration waves;
    waves.id = 1;
    waves.x = 740.0f; waves.y = 22.0f; waves.width = 216.0f; waves.height = 90.0f;
    waves.encoder = 7;
    for (int i = 0; i < waveNames.size(); ++i)
        waves.items.push_back ({ waveNames[i].toStdString(), 0, i == processor.getWave() });
    waves.selected = processor.getWave();
    layout.lists.push_back (waves);
}

void ExamplePage::paint (juce::Graphics& g, pu::PushCanvas& canvas)
{
    // A cycle of the wave, where knobs 5-7 would be
    const juce::Rectangle<float> area (490.0f, 30.0f, 230.0f, 80.0f);
    g.setColour (pu::PushCanvas::role (pu::roleDimText));
    g.drawRect (area, 1.0f);
    juce::Path cycle;
    for (int x = 0; x <= (int) area.getWidth(); ++x)
    {
        const float y = area.getCentreY() - waveAt (processor.getWave(), (float) x / area.getWidth()) * area.getHeight() * 0.4f;
        if (x == 0)
            cycle.startNewSubPath (area.getX(), y);
        else
            cycle.lineTo (area.getX() + (float) x, y);
    }
    g.setColour (pu::PushCanvas::role (pu::roleTrack));
    g.strokePath (cycle, juce::PathStrokeType (2.0f));
    canvas.text ({ 490.0f, 112.0f, 230.0f, 14.0f }, processor.waveTitle, 12.0f);
    canvas.list (1);
}

void ExamplePage::knobTurned (int knob, int increment, uint32_t)
{
    if (knob != 3)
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
    else if (row == pu::rowLower && index == 0)
        askText (1, "Name", processor.waveTitle);
}

void ExamplePage::listEvent (int listId, int index, bool)
{
    if (listId == 1)
        processor.setWave (index);
}

void ExamplePage::requestResult (int requestId, bool cancelled, int, const juce::String& text)
{
    if (requestId == 1 && ! cancelled)
        processor.waveTitle = text;
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ExampleProcessor(); }
