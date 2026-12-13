#pragma once

#include <JuceHeader.h>
#include <array>

extern "C"
{
    struct ShepherdCa72Voice;
    ShepherdCa72Voice* shepherd_ca72_create (double rate);
    void shepherd_ca72_destroy (ShepherdCa72Voice*);
    void shepherd_ca72_configure (ShepherdCa72Voice*, const float*);
    void shepherd_ca72_note (ShepherdCa72Voice*, int note, bool on);
    void shepherd_ca72_bend (ShepherdCa72Voice*, double bend);
    void shepherd_ca72_render (ShepherdCa72Voice*, float* output, size_t count);
}

/** Shepherd's monophonic instrument using the CA-72 circuit voice. */
class CircuitMono final : public juce::AudioPluginInstance
{
public:
    CircuitMono() : AudioPluginInstance (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true))
    {
        addKnob ("cutoff", "Cutoff", 0.5f);
        addKnob ("resonance", "Resonance", 0.0f);
        addKnob ("contour", "Contour", 0.5f);
        addKnob ("attack", "Attack", 0.0f);
        addKnob ("decay", "Decay", 0.4f);
        addKnob ("sustain", "Sustain", 0.8f);
        addKnob ("osc2", "Osc 2 Mix", 0.35f);
        addHostedParameter (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "waveform", 1 }, "Waveform",
            juce::StringArray { "Triangle", "Saw", "Square", "Pulse" }, 1));
    }

    static constexpr auto identifier = "shepherd:circuit-mono";
    static constexpr int waveformParameter = 7;

    static juce::PluginDescription description()
    {
        juce::PluginDescription desc;
        desc.name = desc.descriptiveName = "Circuit Mono";
        desc.pluginFormatName = "Shepherd";
        desc.manufacturerName = "Shepherd";
        desc.fileOrIdentifier = identifier;
        desc.version = "1";
        desc.uniqueId = 0x434d4f4e;
        desc.isInstrument = true;
        desc.numOutputChannels = 2;
        return desc;
    }

    void fillInPluginDescription (juce::PluginDescription& desc) const override { desc = description(); }
    const juce::String getName() const override { return "Circuit Mono"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 10.0; }
    bool hasEditor() const override { return false; }
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void prepareToPlay (double rate, int) override
    {
        if (voice == nullptr || rate != preparedRate)
        {
            voice.reset (shepherd_ca72_create (rate));
            preparedRate = rate;
        }
        reset();
    }

    void releaseResources() override { voice.reset(); }

    void reset() override
    {
        if (voice == nullptr)
            return;
        releaseNotes (0xffffu);
        shepherd_ca72_bend (voice.get(), 0.0);
    }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override
    {
        buffer.clear();
        if (voice == nullptr || buffer.getNumSamples() == 0 || buffer.getNumChannels() == 0)
            return;

        std::array<float, 8> controls {};
        for (size_t i = 0; i < controls.size(); ++i)
            controls[i] = getParameters()[(int) i]->getValue();
        shepherd_ca72_configure (voice.get(), controls.data());

        auto* output = buffer.getWritePointer (0);
        int start = 0;
        for (const auto event : midi)
        {
            if (event.numBytes != 3 || event.samplePosition >= buffer.getNumSamples())
                continue;
            const int position = juce::jmax (start, event.samplePosition);
            shepherd_ca72_render (voice.get(), output + start, (size_t) (position - start));
            start = position;
            handleMidi (event.data);
        }
        shepherd_ca72_render (voice.get(), output + start, (size_t) (buffer.getNumSamples() - start));
        if (buffer.getNumChannels() > 1)
            buffer.copyFrom (1, 0, buffer, 0, 0, buffer.getNumSamples());
    }

    void getStateInformation (juce::MemoryBlock& data) override
    {
        juce::XmlElement state ("CIRCUIT_MONO");
        for (auto* p : getParameters())
        {
            auto* parameter = static_cast<juce::RangedAudioParameter*> (p);
            state.setAttribute (parameter->getParameterID(), parameter->getValue());
        }
        copyXmlToBinary (state, data);
    }

    void setStateInformation (const void* data, int size) override
    {
        if (const auto state = getXmlFromBinary (data, size); state != nullptr && state->hasTagName ("CIRCUIT_MONO"))
            for (auto* p : getParameters())
            {
                auto* parameter = static_cast<juce::RangedAudioParameter*> (p);
                const auto value = state->getDoubleAttribute (parameter->getParameterID(), parameter->getDefaultValue());
                if (std::isfinite (value))
                    parameter->setValueNotifyingHost ((float) juce::jlimit (0.0, 1.0, value));
            }
    }

private:
    void addKnob (const char* id, const char* name, float initial)
    {
        addHostedParameter (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name, 0.0f, 1.0f, initial));
    }

    void releaseNotes (unsigned channels)
    {
        for (size_t note = 0; note < held.size(); ++note)
        {
            const auto previous = held[note];
            held[note] &= ~channels;
            if (previous != 0 && held[note] == 0)
                shepherd_ca72_note (voice.get(), (int) note, false);
        }
    }

    void handleMidi (const juce::uint8* bytes)
    {
        const auto channel = 1u << (bytes[0] & 15);
        const auto note = (size_t) (bytes[1] & 127);
        const auto value = bytes[2] & 127;
        switch (bytes[0] & 0xf0)
        {
            case 0x90:
                if (value != 0)
                {
                    if (held[note] == 0)
                        shepherd_ca72_note (voice.get(), (int) note, true);
                    held[note] |= channel;
                    break;
                }
                [[fallthrough]];
            case 0x80:
                if ((held[note] & channel) != 0)
                {
                    held[note] &= ~channel;
                    if (held[note] == 0)
                        shepherd_ca72_note (voice.get(), (int) note, false);
                }
                break;
            case 0xb0:
                if (note == 120 || note == 123)
                    releaseNotes (channel);
                break;
            case 0xe0:
                shepherd_ca72_bend (voice.get(), (double) ((value << 7) + (int) note - 8192) / 8192.0);
                break;
            default:
                break;
        }
    }

    std::unique_ptr<ShepherdCa72Voice, decltype (&shepherd_ca72_destroy)> voice { nullptr, shepherd_ca72_destroy };
    std::array<unsigned, 128> held {};
    double preparedRate = 0.0;
};
