#pragma once

#include <JuceHeader.h>
#include <array>

extern "C"
{
    struct ShepherdCa72Voice;
    ShepherdCa72Voice* shepherd_ca72_create (double rate, uint64_t seed);
    void shepherd_ca72_destroy (ShepherdCa72Voice*);
    void shepherd_ca72_configure (ShepherdCa72Voice*, const float*);
    void shepherd_ca72_note (ShepherdCa72Voice*, int note, bool on);
    void shepherd_ca72_bend (ShepherdCa72Voice*, double bend);
    void shepherd_ca72_mod_wheel (ShepherdCa72Voice*, double value);
    void shepherd_ca72_render (ShepherdCa72Voice*, float* output, size_t count);
    void shepherd_ca72_offsets (ShepherdCa72Voice*, double cents, double cutoffOctaves);
    void shepherd_ca72_engine (ShepherdCa72Voice*, double drive, int quality);
    bool shepherd_ca72_idle (const ShepherdCa72Voice*);
}

/** Ladder Synth: Shepherd's instrument based on Idle Foundry's CA-72 circuit model (Apache-2.0; CA-72 is Idle Foundry's
    trademark, so the instrument has its own name). The controls of the circuit's front panel (the first 40 parameters,
    passed to each voice), then Shepherd's voice controls: mono, poly or unison, the number of voices, entropy (each
    voice off its tuning a little), the unison's detune, the stereo width, the drive and the circuit's quality mode. */
class LadderSynth final : public juce::AudioPluginInstance
{
public:
    LadderSynth() : AudioPluginInstance (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true))
    {
        // The controls of CA-72's front panel, in the order the voice takes them (see bridge.rs)
        const juce::StringArray ranges { "Lo", "32'", "16'", "8'", "4'", "2'" };
        const juce::StringArray waves { "Triangle", "Shark", "Saw", "Square", "Wide", "Narrow" };
        const juce::StringArray waves3 { "Triangle", "Rev saw", "Saw", "Square", "Wide", "Narrow" };
        auto tenths = [] (float v, int) { return juce::String (v * 10.0f, 1); };
        auto centred = [] (float v, int) { const auto x = (2.0f * v - 1.0f) * 5.0f; return (x > 0.05f ? "+" : "") + juce::String (x, 1); };
        auto semitones = [] (float v, int) { const auto x = (2.0f * v - 1.0f) * 7.5f; return (x > 0.05f ? "+" : "") + juce::String (x, 1) + " st"; };
        // Controllers
        addKnob ("tune", "Tune", 0.5f, centred);
        addKnob ("glide", "Glide", 0.0f, tenths);
        addSwitch ("decaySwitch", "Decay", true);
        addKnob ("modMix", "Mod Mix", 0.0f, [] (float v, int) { return juce::String (juce::roundToInt ((1.0f - v) * 100.0f)) + "/" + juce::String (juce::roundToInt (v * 100.0f)); });
        addSwitch ("oscMod", "Osc Mod", false);
        addSwitch ("osc3Control", "Osc 3 Ctrl", true);
        // Oscillator bank
        addChoice ("osc1Range", "Osc 1 Range", ranges, 3);
        addChoice ("osc1Wave", "Osc 1 Wave", waves, 2);
        addChoice ("osc2Range", "Osc 2 Range", ranges, 3);
        addKnob ("osc2Detune", "Osc 2 Freq", 0.5f, semitones);
        addChoice ("osc2Wave", "Osc 2 Wave", waves, 2);
        addChoice ("osc3Range", "Osc 3 Range", ranges, 3);
        addKnob ("osc3Detune", "Osc 3 Freq", 0.5f, semitones);
        addChoice ("osc3Wave", "Osc 3 Wave", waves3, 0);
        // Mixer
        addKnob ("osc1Volume", "Osc 1 Vol", 0.8f, tenths);
        addSwitch ("osc1On", "Osc 1 On", true);
        addKnob ("osc2", "Osc 2 Vol", 0.6f, tenths);
        addSwitch ("osc2On", "Osc 2 On", true);
        addKnob ("osc3Volume", "Osc 3 Vol", 0.6f, tenths);
        addSwitch ("osc3On", "Osc 3 On", false);
        addKnob ("noise", "Noise Vol", 0.5f, tenths);
        addSwitch ("noiseOn", "Noise On", false);
        addChoice ("noisePink", "Noise", { "White", "Pink" }, 0);
        // Modifiers
        addKnob ("cutoff", "Cutoff", 0.5f, centred);
        addKnob ("resonance", "Emphasis", 0.0f, tenths);
        addKnob ("contour", "Contour Amt", 0.5f, tenths);
        addChoice ("poles", "Poles", { "1", "2", "3", "4" }, 3);
        addChoice ("filterMode", "Filter Mode", { "Low", "Band", "High" }, 0);
        addKnob ("filterAttack", "F Attack", 0.0f, tenths);
        addKnob ("filterDecay", "F Decay", 0.4f, tenths);
        addKnob ("filterSustain", "F Sustain", 0.5f, tenths);
        addSwitch ("filterMod", "Filter Mod", false);
        addSwitch ("keyboard1", "Kbd Ctrl 1", true);
        addSwitch ("keyboard2", "Kbd Ctrl 2", false);
        addKnob ("attack", "Attack", 0.0f, tenths);
        addKnob ("decay", "Decay", 0.4f, tenths);
        addKnob ("sustain", "Sustain", 0.8f, tenths);
        // Output and keyboard
        addKnob ("volume", "Volume", 0.8f, tenths);
        addChoice ("priority", "Priority", { "Low", "Last", "High" }, 0);
        addSwitch ("retrigger", "Retrigger", false);
        // Voices (Shepherd's, around the circuit's voices)
        addChoice ("mode", "Mode", { "Mono", "Poly", "Unison" }, 0);
        addChoice ("voices", "Voices", { "1", "2", "3", "4", "5", "6", "7", "8" }, 3);
        addKnob ("entropy", "Entropy", 0.2f, tenths);
        addKnob ("unisonDetune", "Detune", 0.3f, [] (float v, int) { return juce::String (juce::roundToInt (v * maxUnisonCents)) + " ct"; });
        addKnob ("width", "Width", 0.5f, tenths);
        addKnob ("drive", "Drive", 0.0f, [] (float v, int) { return "+" + juce::String (juce::roundToInt (v * 24.0f)) + " dB"; });
        addChoice ("quality", "Quality", { "Lo", "Hi", "Ultra" }, 0);
        jassert (getParameters().size() == numControls + 7);

        presets = {
            { "Init", {} },
            { "Fat Bass", { { "osc1Range", r16 }, { "osc2Range", r16 }, { "osc2Detune", .52f }, { "osc2", .8f },
                            { "osc3On", 1 }, { "osc3Range", r32 }, { "osc3Wave", 0 }, { "cutoff", .32f }, { "resonance", .25f },
                            { "contour", .55f }, { "filterDecay", .3f }, { "filterSustain", .2f }, { "decay", .35f }, { "sustain", .7f } } },
            { "Squelch Lead", { { "osc1Wave", sq }, { "osc2Range", r4 }, { "osc2Detune", .505f }, { "osc2", .5f }, { "cutoff", .45f },
                                { "resonance", .7f }, { "contour", .75f }, { "filterDecay", .25f }, { "filterSustain", .15f },
                                { "decay", .5f }, { "sustain", .9f }, { "glide", .2f }, { "priority", 1 } } },
            { "Soft Pluck", { { "osc1Wave", 0 }, { "osc2Wave", 0 }, { "osc2", .3f }, { "cutoff", .38f }, { "resonance", .2f },
                              { "contour", .6f }, { "filterDecay", .28f }, { "filterSustain", 0 }, { "decay", .3f }, { "sustain", 0 } } },
            { "Brass", { { "osc2Detune", .51f }, { "osc3On", 1 }, { "osc3Detune", .49f }, { "cutoff", .4f }, { "resonance", .15f },
                         { "contour", .6f }, { "filterAttack", .2f }, { "filterDecay", .5f }, { "filterSustain", .55f },
                         { "attack", .15f }, { "decay", .5f }, { "sustain", .75f }, { "glide", .05f } } },
            { "Sub Pulse", { { "osc1Wave", narrow }, { "osc2Range", r32 }, { "osc2Wave", sq }, { "osc2", .7f }, { "cutoff", .28f },
                             { "resonance", .1f }, { "contour", .35f }, { "decay", .45f }, { "sustain", .85f } } },
            { "Gliding Saws", { { "osc2Range", r4 }, { "osc2Detune", .53f }, { "osc2", .65f }, { "osc3On", 1 }, { "osc3Detune", .47f },
                                { "cutoff", .55f }, { "resonance", .35f }, { "contour", .45f }, { "filterAttack", .05f },
                                { "filterDecay", .45f }, { "filterSustain", .6f }, { "attack", .05f }, { "glide", .45f }, { "priority", 1 } } },
            { "Breath", { { "osc1Wave", 0 }, { "osc2On", 0 }, { "noiseOn", 1 }, { "noise", .7f }, { "noisePink", 1 }, { "cutoff", .55f },
                          { "resonance", .5f }, { "contour", .3f }, { "filterAttack", .4f }, { "filterDecay", .6f }, { "filterSustain", .6f },
                          { "attack", .4f }, { "decay", .6f } } },
            { "Vibrato Lead", { { "osc1Range", r4 }, { "osc2Range", r4 }, { "osc2Detune", .51f }, { "osc3Range", lo }, { "osc3Wave", 0 },
                                { "osc3Control", 0 }, { "oscMod", 1 }, { "cutoff", .52f }, { "resonance", .3f }, { "glide", .15f },
                                { "priority", 1 } } },
            { "Wah Bass", { { "osc1Range", r16 }, { "osc2Range", r16 }, { "osc2Wave", sq }, { "osc3Range", lo }, { "osc3Control", 0 },
                            { "osc3Detune", .6f }, { "filterMod", 1 }, { "cutoff", .3f }, { "resonance", .6f }, { "contour", .3f } } },
            { "Band Pass Keys", { { "osc1Wave", sq }, { "osc2Wave", 0 }, { "osc2Range", r4 }, { "filterMode", .5f }, { "poles", 1.0f / 3.0f },
                                  { "cutoff", .6f }, { "resonance", .4f }, { "contour", .4f }, { "filterDecay", .35f },
                                  { "filterSustain", .1f }, { "decay", .4f }, { "sustain", .3f }, { "keyboard2", 1 } } },
            { "Noise Snare", { { "osc1On", 0 }, { "osc2On", 0 }, { "noiseOn", 1 }, { "noise", .9f }, { "filterMode", 1 },
                               { "poles", 1.0f / 3.0f }, { "cutoff", .55f }, { "contour", .3f }, { "filterDecay", .2f },
                               { "filterSustain", 0 }, { "decay", .2f }, { "sustain", 0 }, { "retrigger", 1 } } },
            { "Poly Brass", { { "mode", .5f }, { "voices", 5.0f / 7.0f }, { "osc2Detune", .51f }, { "cutoff", .42f }, { "resonance", .1f },
                              { "contour", .55f }, { "filterAttack", .25f }, { "filterDecay", .5f }, { "filterSustain", .5f },
                              { "attack", .2f }, { "decay", .5f }, { "sustain", .8f }, { "width", .7f } } },
            { "Poly Strings", { { "mode", .5f }, { "voices", 1.0f }, { "osc1Wave", 2.0f / 5.0f }, { "osc2Detune", .515f }, { "osc3On", 1 },
                                { "osc3Detune", .485f }, { "osc3Wave", .4f }, { "cutoff", .5f }, { "contour", .2f }, { "attack", .45f },
                                { "decay", .6f }, { "sustain", .9f }, { "entropy", .5f }, { "width", .9f } } },
            { "Unison Lead", { { "mode", 1.0f }, { "voices", 3.0f / 7.0f }, { "unisonDetune", .4f }, { "width", .8f }, { "osc2Range", r4 },
                               { "cutoff", .55f }, { "resonance", .3f }, { "contour", .5f }, { "glide", .1f }, { "priority", 1 } } },
            { "Hi-Fi Bass", { { "quality", .5f }, { "osc1Range", r16 }, { "osc2Range", r32 }, { "osc2Wave", sq }, { "osc2", .7f },
                              { "cutoff", .3f }, { "resonance", .35f }, { "contour", .6f }, { "filterDecay", .3f }, { "filterSustain", .1f },
                              { "drive", .25f } } },
        };
    }

    static constexpr auto identifier = "shepherd:circuit-mono";
    static constexpr int numControls = 40;
    static constexpr int volumeParameter = 37;
    static constexpr int modeParameter = 40, voicesParameter = 41, entropyParameter = 42, detuneParameter = 43,
                         widthParameter = 44, driveParameter = 45, qualityParameter = 46;
    static constexpr int maxVoices = 8;
    static constexpr float maxUnisonCents = 50.0f;
    // The track's macro knobs: cutoff, emphasis, contour amount, filter decay, loudness attack, decay and sustain, osc 2 freq
    static constexpr std::array<int, 8> macroParameters { 23, 24, 25, 29, 34, 35, 36, 9 };  // The parameters, in the order the voice takes them

    static juce::PluginDescription description()
    {
        juce::PluginDescription desc;
        desc.name = desc.descriptiveName = "Ladder Synth";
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
    const juce::String getName() const override { return "Ladder Synth"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 10.0; }
    bool hasEditor() const override { return false; }
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    int getNumPrograms() override { return (int) presets.size(); }
    int getCurrentProgram() override { return program; }
    void setCurrentProgram (int index) override
    {
        if (! juce::isPositiveAndBelow (index, getNumPrograms()))
            return;
        program = index;
        for (auto* p : getParameters())
        {
            auto* parameter = static_cast<juce::RangedAudioParameter*> (p);
            auto value = parameter->getDefaultValue();
            for (const auto& [id, presetValue] : presets[(size_t) index].values)
                if (parameter->getParameterID() == id)
                    value = presetValue;
            parameter->setValueNotifyingHost (value);
        }
    }
    const juce::String getProgramName (int index) override
    {
        return juce::isPositiveAndBelow (index, getNumPrograms()) ? presets[(size_t) index].name : juce::String();
    }
    void changeProgramName (int, const juce::String&) override {}

    void prepareToPlay (double rate, int blockSize) override
    {
        if (voices[0] == nullptr || rate != preparedRate)
        {
            for (size_t v = 0; v < voices.size(); ++v)
                voices[v].reset (shepherd_ca72_create (rate, 0x5eed + 7919 * v));
            preparedRate = rate;
        }
        scratch.setSize (1, juce::jmax (blockSize, 64), false, false, true);
        reset();
    }

    void releaseResources() override
    {
        for (auto& voice : voices)
            voice.reset();
    }

    void reset() override
    {
        if (voices[0] == nullptr)
            return;
        releaseNotes (0xffffu);
        for (auto& voice : voices)
        {
            shepherd_ca72_bend (voice.get(), 0.0);
            shepherd_ca72_mod_wheel (voice.get(), 0.0);
        }
    }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override
    {
        buffer.clear();
        if (voices[0] == nullptr || buffer.getNumSamples() == 0 || buffer.getNumChannels() == 0)
            return;

        // A mode or a number of voices changed: the notes start again
        const auto parameter = [this] (int index) { return getParameters()[index]->getValue(); };
        const auto newMode = (Mode) juce::roundToInt (parameter (modeParameter) * 2.0f);
        const auto newCount = newMode == Mode::mono ? 1 : 1 + juce::roundToInt (parameter (voicesParameter) * (maxVoices - 1));
        if (newMode != mode || newCount != count)
        {
            releaseNotes (0xffffu);
            mode = newMode;
            count = newCount;
        }

        std::array<float, numControls> controls {};
        for (size_t i = 0; i < controls.size(); ++i)
            controls[i] = parameter ((int) i);
        const auto entropy = parameter (entropyParameter), detune = parameter (detuneParameter) * maxUnisonCents;
        const auto drive = juce::Decibels::decibelsToGain (parameter (driveParameter) * 24.0f);
        const auto quality = juce::roundToInt (parameter (qualityParameter) * 2.0f);
        for (int v = 0; v < count; ++v)
        {
            auto* voice = voices[(size_t) v].get();
            shepherd_ca72_configure (voice, controls.data());
            shepherd_ca72_engine (voice, drive, quality);
            // Entropy: a fixed offset of each voice (up to 6 cents and a fifth of an octave of cutoff); unison: the
            // voices spread evenly over the detune
            const auto spread = count > 1 ? 2.0f * (float) v / (float) (count - 1) - 1.0f : 0.0f;
            shepherd_ca72_offsets (voice, entropy * 6.0f * voiceRandom[(size_t) v][0] + (mode == Mode::unison ? spread * detune * 0.5f : 0.0f),
                                   entropy * 0.2f * voiceRandom[(size_t) v][1]);
        }

        int start = 0;
        for (const auto event : midi)
        {
            if (event.numBytes != 3 || event.samplePosition >= buffer.getNumSamples())
                continue;
            const int position = juce::jmax (start, event.samplePosition);
            render (buffer, start, position - start);
            start = position;
            handleMidi (event.data);
        }
        render (buffer, start, buffer.getNumSamples() - start);
        // VOLUME (Shepherd's): 0.8 is the circuit's level; unison: the voices summed at about one voice's level
        const auto level = juce::square (parameter (volumeParameter) / 0.8f) / (mode == Mode::unison ? std::sqrt ((float) count) : 1.0f);
        buffer.applyGain (level);
    }

    void getStateInformation (juce::MemoryBlock& data) override
    {
        juce::XmlElement state ("CIRCUIT_MONO");
        for (auto* p : getParameters())
        {
            auto* parameter = static_cast<juce::RangedAudioParameter*> (p);
            state.setAttribute (parameter->getParameterID(), parameter->getValue());
        }
        state.setAttribute ("program", program);
        copyXmlToBinary (state, data);
    }

    void setStateInformation (const void* data, int size) override
    {
        if (const auto state = getXmlFromBinary (data, size); state != nullptr && state->hasTagName ("CIRCUIT_MONO"))
        {
            // Sessions from before the full panel: their waveforms (triangle, saw, square, pulse), oscillator 2's
            // range (32' to 4') and the switches the volumes stood for
            if (! state->hasAttribute ("osc1Wave"))
            {
                auto convertWave = [&state] (const char* from, const char* to)
                {
                    if (state->hasAttribute (from))
                        state->setAttribute (to, std::array<double, 4> { 0.0, 0.4, 0.6, 1.0 } [(size_t) juce::jlimit (0, 3, juce::roundToInt (state->getDoubleAttribute (from) * 3.0))]);
                };
                convertWave ("waveform", "osc1Wave");
                convertWave ("osc2Waveform", "osc2Wave");
                if (state->hasAttribute ("osc2Range"))
                    state->setAttribute ("osc2Range", (1.0 + juce::roundToInt (state->getDoubleAttribute ("osc2Range") * 3.0)) / 5.0);
                state->setAttribute ("osc2On", state->getDoubleAttribute ("osc2") > 0.0 ? 1.0 : 0.0);
                state->setAttribute ("noiseOn", state->getDoubleAttribute ("noise") > 0.0 ? 1.0 : 0.0);
                state->setAttribute ("osc1Range", 0.4);  // 16', where the old instrument played
            }
            for (auto* p : getParameters())
            {
                auto* parameter = static_cast<juce::RangedAudioParameter*> (p);
                const auto value = state->getDoubleAttribute (parameter->getParameterID(), parameter->getDefaultValue());
                if (std::isfinite (value))
                    parameter->setValueNotifyingHost ((float) juce::jlimit (0.0, 1.0, value));
            }
        }
        if (const auto state = getXmlFromBinary (data, size); state != nullptr)
            program = juce::jlimit (0, getNumPrograms() - 1, state->getIntAttribute ("program"));
    }

private:
    using Text = std::function<juce::String (float, int)>;
    void addKnob (const char* id, const char* name, float initial, Text text)
    {
        addHostedParameter (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float> (0.0f, 1.0f),
                                                                         initial, juce::AudioParameterFloatAttributes().withStringFromValueFunction (std::move (text))));
    }
    void addSwitch (const char* id, const char* name, bool initial)
    {
        addHostedParameter (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, initial));
    }
    void addChoice (const char* id, const char* name, const juce::StringArray& choices, int initial)
    {
        addHostedParameter (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, choices, initial));
    }
    // Preset values of the choices: ranges and waveforms (6 positions)
    static constexpr float lo = 0.0f, r32 = 0.2f, r16 = 0.4f, r8 = 0.6f, r4 = 0.8f, sq = 0.6f, narrow = 1.0f;

    enum class Mode { mono, poly, unison };

    /** Renders the voices playing (each panned across the width) into the buffer, from start. */
    void render (juce::AudioBuffer<float>& buffer, int start, int length)
    {
        const auto width = getParameters()[widthParameter]->getValue();
        while (length > 0)
        {
            const auto chunk = juce::jmin (length, scratch.getNumSamples());
            for (int v = 0; v < count; ++v)
            {
                auto* voice = voices[(size_t) v].get();
                if (keyOf[(size_t) v] < 0 && shepherd_ca72_idle (voice))
                    continue;  // Asleep: quiet, and nothing in it moves
                shepherd_ca72_render (voice, scratch.getWritePointer (0), (size_t) chunk);
                const auto pan = count > 1 ? width * (2.0f * (float) v / (float) (count - 1) - 1.0f) : 0.0f;
                const auto angle = (pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
                if (buffer.getNumChannels() > 1)
                {
                    buffer.addFrom (0, start, scratch, 0, 0, chunk, std::cos (angle) * juce::MathConstants<float>::sqrt2);
                    buffer.addFrom (1, start, scratch, 0, 0, chunk, std::sin (angle) * juce::MathConstants<float>::sqrt2);
                }
                else
                    buffer.addFrom (0, start, scratch, 0, 0, chunk);
            }
            start += chunk;
            length -= chunk;
        }
    }

    /** A key down or up: mono and unison send it to every voice (each its own keyboard), poly to one voice. */
    void key (int note, bool on)
    {
        if (mode != Mode::poly)
        {
            for (int v = 0; v < count; ++v)
                shepherd_ca72_note (voices[(size_t) v].get(), note, on);
            for (int v = 0; v < count; ++v)
                keyOf[(size_t) v] = anyHeld() ? note : -1;  // Any key down keeps the voices awake
            return;
        }
        if (! on)
        {
            for (int v = 0; v < count; ++v)
                if (keyOf[(size_t) v] == note)
                {
                    shepherd_ca72_note (voices[(size_t) v].get(), note, false);
                    keyOf[(size_t) v] = -1;
                    releasedAt[(size_t) v] = ++clock;
                }
            return;
        }
        // A free voice (the one released longest ago), or else the one that started first
        int chosen = -1;
        for (int v = 0; v < count; ++v)
            if (keyOf[(size_t) v] < 0 && (chosen < 0 || releasedAt[(size_t) v] < releasedAt[(size_t) chosen]))
                chosen = v;
        if (chosen < 0)
        {
            chosen = 0;
            for (int v = 1; v < count; ++v)
                if (startedAt[(size_t) v] < startedAt[(size_t) chosen])
                    chosen = v;
            shepherd_ca72_note (voices[(size_t) chosen].get(), keyOf[(size_t) chosen], false);
        }
        shepherd_ca72_note (voices[(size_t) chosen].get(), note, true);
        keyOf[(size_t) chosen] = note;
        startedAt[(size_t) chosen] = ++clock;
    }

    bool anyHeld() const
    {
        return std::any_of (held.begin(), held.end(), [] (unsigned channels) { return channels != 0; });
    }

    void releaseNotes (unsigned channels)
    {
        for (size_t note = 0; note < held.size(); ++note)
        {
            const auto previous = held[note];
            held[note] &= ~channels;
            if (previous != 0 && held[note] == 0)
                key ((int) note, false);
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
                    {
                        held[note] |= channel;
                        key ((int) note, true);
                    }
                    held[note] |= channel;
                    break;
                }
                [[fallthrough]];
            case 0x80:
                if ((held[note] & channel) != 0)
                {
                    held[note] &= ~channel;
                    if (held[note] == 0)
                        key ((int) note, false);
                }
                break;
            case 0xb0:
                if (note == 120 || note == 123)
                    releaseNotes (channel);
                else if (note == 1)
                    for (auto& voice : voices)
                        shepherd_ca72_mod_wheel (voice.get(), value / 127.0);
                break;
            case 0xe0:
                for (auto& voice : voices)
                    shepherd_ca72_bend (voice.get(), (double) ((value << 7) + (int) note - 8192) / 8192.0);
                break;
            default:
                break;
        }
    }

    using VoicePointer = std::unique_ptr<ShepherdCa72Voice, decltype (&shepherd_ca72_destroy)>;
    std::array<VoicePointer, maxVoices> voices { VoicePointer { nullptr, shepherd_ca72_destroy }, VoicePointer { nullptr, shepherd_ca72_destroy },
                                                 VoicePointer { nullptr, shepherd_ca72_destroy }, VoicePointer { nullptr, shepherd_ca72_destroy },
                                                 VoicePointer { nullptr, shepherd_ca72_destroy }, VoicePointer { nullptr, shepherd_ca72_destroy },
                                                 VoicePointer { nullptr, shepherd_ca72_destroy }, VoicePointer { nullptr, shepherd_ca72_destroy } };
    std::array<int, maxVoices> keyOf { -1, -1, -1, -1, -1, -1, -1, -1 };  // The key each voice plays (-1: none)
    std::array<uint64_t, maxVoices> startedAt {}, releasedAt {};
    uint64_t clock = 0;
    // Each voice's entropy: its share of the offsets, -1..1 (fixed, so that a voice keeps its character)
    const std::array<std::array<float, 2>, maxVoices> voiceRandom { { { 0.3f, -0.6f }, { -0.8f, 0.2f }, { 0.9f, 0.7f }, { -0.2f, -0.9f },
                                                                      { 0.6f, 0.4f }, { -0.5f, -0.1f }, { 0.1f, 0.95f }, { -0.95f, -0.4f } } };
    Mode mode = Mode::mono;
    int count = 1;
    juce::AudioBuffer<float> scratch;
    std::array<unsigned, 128> held {};
    struct Preset { juce::String name; std::vector<std::pair<juce::String, float>> values; };  // Over the defaults
    std::vector<Preset> presets;
    int program = 0;
    double preparedRate = 0.0;
};
