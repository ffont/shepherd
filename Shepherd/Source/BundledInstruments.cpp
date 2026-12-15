#include "BundledInstruments.h"
#include "Sequencer.h"

#if SHEPHERD_PLAITS
#include "../3rdParty/plaits/voice.h"
#include "../3rdParty/plaits/plaits/dsp/fm/lfo.h"
#endif
#if SHEPHERD_SOUNDFONT
#define TSF_IMPLEMENTATION
#define TSF_NO_STDIO
#include "../3rdParty/tinysoundfont/tsf.h"
#endif

namespace
{
    struct Identity
    {
        const char* name;
        const char* identifier;
        int uid;
    };

    constexpr Identity fmSix { "FM Six", "shepherd:fm-six", 0x464d5349 };
    constexpr Identity plaitsIdentity { "Macro Oscillator", "shepherd:macro-oscillator", 0x504c5453 };
    constexpr Identity drums { "Macro Drums", "shepherd:macro-drums", 0x4d44524d };
    constexpr Identity sf2 { "SoundFont Player", "shepherd:soundfont", 0x53464e54 };

    juce::PluginDescription describe (const Identity& identity)
    {
        juce::PluginDescription result;
        result.name = result.descriptiveName = identity.name;
        result.pluginFormatName = result.manufacturerName = "Shepherd";
        result.fileOrIdentifier = identity.identifier;
        result.uniqueId = identity.uid;
        result.version = "1";
        result.isInstrument = true;
        result.numOutputChannels = 2;
        return result;
    }

    class Instrument : public juce::AudioPluginInstance
    {
    public:
        explicit Instrument (const Identity& id)
            : AudioPluginInstance (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)), identity (id) {}

        const juce::String getName() const override { return identity.name; }
        void fillInPluginDescription (juce::PluginDescription& d) const override { d = describe (identity); }
        bool acceptsMidi() const override { return true; }
        bool producesMidi() const override { return false; }
        double getTailLengthSeconds() const override { return 5.0; }
        bool hasEditor() const override { return false; }
        juce::AudioProcessorEditor* createEditor() override { return nullptr; }
        // The presets: values of the parameters (normalised, in their order), from the first
        int getNumPrograms() override { return (int) presets.size(); }
        int getCurrentProgram() override { return presets.empty() ? -1 : program; }
        const juce::String getProgramName (int index) override
        {
            return juce::isPositiveAndBelow (index, getNumPrograms()) ? presets[(size_t) index].name : juce::String();
        }
        void setCurrentProgram (int index) override
        {
            if (! juce::isPositiveAndBelow (index, getNumPrograms()))
                return;
            program = index;
            const auto& values = presets[(size_t) index].values;
            for (int i = 0; i < juce::jmin ((int) values.size(), getParameters().size()); ++i)
                getParameters()[i]->setValueNotifyingHost (values[(size_t) i]);
        }
        void changeProgramName (int, const juce::String&) override {}
        void releaseResources() override {}

        void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override
        {
            buffer.clear();
            const auto samples = buffer.getNumSamples();
            if (buffer.getNumChannels() < 2 || samples == 0)
                return;
            updateControls();
            auto* left = buffer.getWritePointer (0);
            auto* right = buffer.getWritePointer (1);
            int start = 0;
            for (const auto event : midi)
            {
                if (event.numBytes != 3 || event.samplePosition >= samples)
                    continue;
                const int end = juce::jmax (start, event.samplePosition);
                if (end > start)
                    render (left + start, right + start, end - start);
                start = end;
                const int status = event.data[0] & 0xf0;
                const int first = event.data[1] & 0x7f, second = event.data[2] & 0x7f;
                if (status == 0x90 && second > 0)
                    noteOn (first, (float) second / 127.0f);
                else if (status == 0x80 || status == 0x90)
                    noteOff (first);
                else if (status == 0xb0 && (first == 120 || first == 123))
                    allNotesOff();
                else if (status == 0xe0)
                    pitchWheel (first + second * 128);
            }
            render (left + start, right + start, samples - start);
        }

        void getStateInformation (juce::MemoryBlock& data) override
        {
            juce::XmlElement state ("SHEPHERD_INSTRUMENT");
            for (auto* p : getParameters())
            {
                auto* param = static_cast<juce::RangedAudioParameter*> (p);
                state.setAttribute (param->getParameterID(), param->getValue());
            }
            state.setAttribute ("program", program);
            saveExtra (state);
            copyXmlToBinary (state, data);
        }

        void setStateInformation (const void* data, int size) override
        {
            const auto state = getXmlFromBinary (data, size);
            if (state == nullptr || ! state->hasTagName ("SHEPHERD_INSTRUMENT"))
                return;
            for (auto* p : getParameters())
            {
                auto* param = static_cast<juce::RangedAudioParameter*> (p);
                const auto value = state->getDoubleAttribute (param->getParameterID(), param->getDefaultValue());
                if (std::isfinite (value))
                    param->setValueNotifyingHost ((float) juce::jlimit (0.0, 1.0, value));
            }
            program = juce::jlimit (0, juce::jmax (0, getNumPrograms() - 1), state->getIntAttribute ("program"));
            restoreExtra (*state);
        }

    protected:
        struct Preset { juce::String name; std::vector<float> values; };
        std::vector<Preset> presets;
        int program = 0;

        void knob (const char* id, const char* label, float value, std::function<juce::String (float, int)> text = nullptr)
        {
            if (text == nullptr)  // A percentage (rather than the raw 0..1 value)
                text = [] (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; };
            addHostedParameter (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, label, juce::NormalisableRange<float> (0.0f, 1.0f),
                                                                             value, juce::AudioParameterFloatAttributes().withStringFromValueFunction (std::move (text))));
        }
        void choice (const juce::String& id, const juce::String& label, const juce::StringArray& choices, int value)
        {
            addHostedParameter (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, label, choices, value));
        }
        float control (int index) const { return getParameters()[index]->getValue(); }
        virtual void updateControls() {}
        virtual void render (float*, float*, int) = 0;
        virtual void noteOn (int, float) = 0;
        virtual void noteOff (int) {}
        virtual void allNotesOff() { reset(); }
        virtual void pitchWheel (int) {}
        virtual void saveExtra (juce::XmlElement&) {}
        virtual void restoreExtra (const juce::XmlElement&) {}

    private:
        const Identity& identity;
    };

   #if SHEPHERD_PLAITS
    class FmSix final : public Instrument
    {
    public:
        FmSix() : Instrument (fmSix)
        {
            juce::StringArray labels;
            for (int i = 1; i <= 32; ++i)
                labels.add (juce::String (i));
            addHostedParameter (std::make_unique<juce::AudioParameterChoice> (
                juce::ParameterID { "algorithm", 1 }, "Algorithm", labels, 4));
            knob ("brightness", "Brightness", 0.53f);
            knob ("envelope", "Contour", 0.46f);
            knob ("feedback", "Feedback", 0.23f);
            knob ("level", "Level", 0.62f);
            // The operators' depth and envelope (DX7 rates and levels, 0..99, as times and a level)
            knob ("modDepth", "Mod Depth", 77.0f / 99.0f);
            knob ("attack", "Attack", timeForRate (95));
            knob ("decay", "Decay", timeForRate (55));
            knob ("sustain", "Sustain", 52.0f / 99.0f);
            knob ("release", "Release", timeForRate (59));
            // The operators (1 to 6, as DX7s number them: op[6 - n] of the patch): frequency ratio, fine, detune, level
            juce::StringArray ratios { "0.5" };
            for (int i = 1; i < 32; ++i)
                ratios.add (juce::String (i));
            for (int n = 1; n <= 6; ++n)
            {
                const auto op = juce::String (n);
                choice ("ratio" + op, "Op " + op + " Ratio", ratios, 1);
                addHostedParameter (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "fine" + op, 1 }, "Op " + op + " Fine",
                    juce::NormalisableRange<float> (0.0f, 1.0f), 0.0f, juce::AudioParameterFloatAttributes().withStringFromValueFunction (
                        [] (float v, int) { return "+" + juce::String (juce::roundToInt (v * 99.0f)) + "%"; })));
                addHostedParameter (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "detune" + op, 1 }, "Op " + op + " Detune",
                    juce::NormalisableRange<float> (0.0f, 1.0f), 0.5f, juce::AudioParameterFloatAttributes().withStringFromValueFunction (
                        [] (float v, int) { const auto d = juce::roundToInt (v * 14.0f) - 7; return (d > 0 ? "+" : "") + juce::String (d); })));
                addHostedParameter (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "opLevel" + op, 1 }, "Op " + op + " Level",
                    juce::NormalisableRange<float> (0.0f, 1.0f), 1.0f, juce::AudioParameterFloatAttributes().withStringFromValueFunction (
                        [] (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; })));
            }
            // The LFO (the patch's modulations) and the carriers' velocity sensitivity
            knob ("lfoRate", "LFO Rate", 0.35f);
            knob ("lfoDelay", "LFO Delay", 0.0f);
            knob ("lfoPitch", "Vibrato", 0.0f);
            knob ("lfoAmp", "Tremolo", 0.0f);
            choice ("lfoWave", "LFO Wave", { "Triangle", "Saw down", "Saw up", "Square", "Sine", "S&H" }, 4);
            knob ("velocity", "Velocity", 1.0f / 7.0f);
            for (const auto& patchPreset : patches)
                presets.push_back ({ patchPreset.name, valuesOf (patchPreset, 0.62f) });
            setCurrentProgram (0);  // (Its operators' ratios)
        }

        void setCurrentProgram (int index) override
        {
            if (! juce::isPositiveAndBelow (index, getNumPrograms()))
                return;
            // A preset keeps the level
            presets[(size_t) index].values[4] = getParameters()[4]->getValue();
            Instrument::setCurrentProgram (index);
        }

        void prepareToPlay (double rate, int) override
        {
            sampleRate = (float) rate;
            algorithms.Init();
            for (auto& voice : voices)
                voice.lfo.Init (sampleRate);
            configured.fill (-1.0f);
            reset();
        }

        void reset() override
        {
            for (auto& voice : voices)
            {
                voice.age = 0;
                voice.gate = false;
            }
            pitch = 0.0f;
        }

    protected:
        void updateControls() override
        {
            const int algorithm = juce::roundToInt (31.0f * control (0));
            const int feedback = juce::roundToInt (7.0f * control (3));
            std::array<float, numParameters> configuration {};
            for (int i = 0; i < numParameters; ++i)
                configuration[(size_t) i] = control (i);
            if (configuration == configured)
                return;
            configured = configuration;
            const auto modLevel = juce::roundToInt (99.0f * control (5));
            const auto attack = (uint8_t) rateForTime (control (6)), decay = (uint8_t) rateForTime (control (7));
            const auto sustain = (uint8_t) juce::roundToInt (99.0f * control (8)), release = (uint8_t) rateForTime (control (9));
            const auto velocity = (uint8_t) juce::roundToInt (7.0f * control (lfoParameter + 5));
            patch = {};
            patch.algorithm = (uint8_t) algorithm;
            patch.feedback = (uint8_t) feedback;
            patch.active_operators = 0x3f;
            patch.reset_phase = 1;
            for (size_t i = 0; i < 6; ++i)
            {
                auto& op = patch.op[i];
                const bool modulator = algorithms.is_modulator (algorithm, (int) i);
                const int first = operatorParameter (6 - (int) i);
                op.coarse = (uint8_t) juce::roundToInt (31.0f * control (first));
                op.fine = (uint8_t) juce::roundToInt (99.0f * control (first + 1));
                op.detune = (uint8_t) juce::roundToInt (14.0f * control (first + 2));
                op.level = (uint8_t) juce::roundToInt ((float) (modulator ? modLevel : (i == 5 ? 92 : 75)) * control (first + 3));
                op.velocity_sensitivity = modulator ? 3 : velocity;
                op.amp_mod_sensitivity = modulator ? 0 : 3;
                op.envelope = { { attack, decay, 55, release },
                                { 99, (uint8_t) (modulator ? 62 : 83), sustain, 0 } };
            }
            patch.pitch_envelope = { { 99, 99, 99, 99 }, { 50, 50, 50, 50 } };
            patch.modulations = { (uint8_t) juce::roundToInt (99.0f * control (lfoParameter)), (uint8_t) juce::roundToInt (99.0f * control (lfoParameter + 1)),
                                   (uint8_t) juce::roundToInt (99.0f * control (lfoParameter + 2)), (uint8_t) juce::roundToInt (99.0f * control (lfoParameter + 3)),
                                   1, (uint8_t) juce::roundToInt (5.0f * control (lfoParameter + 4)), 3 };
            for (auto& voice : voices)
                voice.lfo.Set (patch.modulations);
            for (auto& voice : voices)
                if (voice.age != 0)
                    setPatch (voice);
        }

        void restoreExtra (const juce::XmlElement& state) override
        {
            // Saved before the envelope (and then the operators) had knobs: the preset's
            const auto values = valuesOf (patches[(size_t) juce::jlimit (0, (int) patches.size() - 1, program)], 0.0f);
            const int from = ! state.hasAttribute ("modDepth") ? 5 : ! state.hasAttribute ("ratio1") ? operatorParameter (1) : numParameters;
            for (int i = from; i < (int) values.size(); ++i)
                getParameters()[i]->setValueNotifyingHost (values[(size_t) i]);
        }

        void noteOn (int note, float velocity) override
        {
            auto* voice = &*std::min_element (voices.begin(), voices.end(), [] (const VoiceState& a, const VoiceState& b)
            {
                return std::pair (a.gate, a.age) < std::pair (b.gate, b.age);
            });
            voice->dsp.Init (&algorithms, sampleRate);
            setPatch (*voice);
            voice->lfo.Init (sampleRate);
            voice->lfo.Set (patch.modulations);
            voice->lfo.Reset();
            voice->age = ++clock;
            voice->releaseSamples = 0;
            voice->gate = true;
            voice->note = note;
            voice->velocity = velocity;
        }

        void noteOff (int note) override
        {
            for (auto& voice : voices)
                if (voice.note == note)
                    voice.gate = false;
        }

        void allNotesOff() override { reset(); }
        void pitchWheel (int bend) override { pitch = (float) (bend - 8192) / 49152.0f; }

        void render (float* left, float* right, int samples) override
        {
            const auto brightness = control (1), contour = control (2), gain = control (4) * 0.34f;
            constexpr int block = 24;
            std::array<std::array<float, block>, 4> audio {};
            float* buffers[] { audio[0].data(), audio[1].data(), audio[2].data(), audio[3].data() };
            for (int start = 0; start < samples; start += block)
            {
                const int size = juce::jmin (block, samples - start);
                for (auto& voice : voices)
                {
                    if (voice.age == 0)
                        continue;
                    for (auto& channel : audio)
                        channel.fill (0.0f);
                    voice.lfo.Step ((float) size);
                    voice.dsp.Render ({ false, voice.gate, (float) voice.note, voice.velocity, brightness,
                                        contour, pitch + voice.lfo.pitch_mod(), voice.lfo.amp_mod() }, buffers, (size_t) size);
                    for (int i = 0; i < size; ++i)
                        left[start + i] += audio[0][(size_t) i] * gain;
                    if (! voice.gate && (voice.releaseSamples += size) > 5.0f * sampleRate)
                        voice.age = 0;
                }
            }
            juce::FloatVectorOperations::copy (right, left, samples);
        }

    private:
        struct Patch
        {
            const char* name;
            int algorithm;
            float brightness, contour, feedback;
            std::array<uint8_t, 6> ratios;
            uint8_t modLevel, attack, decay, release, sustain;
        };
        // An envelope rate (99: fastest) as a time knob (0: fastest), and back
        static float timeForRate (int rate) { return juce::jlimit (0.0f, 1.0f, (99.0f - (float) rate) / 69.0f); }
        static int rateForTime (float time) { return juce::roundToInt (99.0f - 69.0f * time); }
        static constexpr int numParameters = 40, lfoParameter = 34;
        static constexpr int operatorParameter (int n) { return 10 + 4 * (n - 1); }  // Operator n's ratio, then fine, detune, level
        static std::vector<float> valuesOf (const Patch& p, float level)
        {
            std::vector<float> values { (float) p.algorithm / 31.0f, p.brightness, p.contour, p.feedback, level, (float) p.modLevel / 99.0f,
                                        timeForRate (p.attack), timeForRate (p.decay), (float) p.sustain / 99.0f, timeForRate (p.release) };
            for (int n = 1; n <= 6; ++n)
                values.insert (values.end(), { (float) p.ratios[(size_t) (6 - n)] / 31.0f, 0.0f, 0.5f, 1.0f });
            values.insert (values.end(), { 0.35f, 0.0f, 0.0f, 0.0f, 0.8f, 1.0f / 7.0f });  // No LFO, sine
            return values;
        }
        // Original Shepherd patches. Ratios are listed in operator processing order, from 6 to 1.
        static constexpr std::array<Patch, 10> patches {{
            { "Tine Keys",   4, .53f, .46f, .23f, { 7, 1, 3, 1, 1, 1 }, 77, 95, 55, 59, 52 },
            { "Glass Bells", 2, .70f, .41f, .12f, { 9, 5, 1, 7, 3, 1 }, 83, 99, 51, 46, 22 },
            { "Wire Bass",   0, .51f, .39f, .60f, { 2, 1, 1, 1, 2, 1 }, 84, 99, 66, 68, 58 },
            { "Soft Brass",  4, .46f, .53f, .32f, { 2, 1, 3, 1, 1, 1 }, 69, 64, 59, 61, 77 },
            { "Drawbar",    31, .48f, .45f, .00f, { 8, 6, 4, 3, 2, 1 }, 77, 96, 93, 79, 94 },
            { "Night Pad",   2, .36f, .57f, .16f, { 5, 2, 1, 4, 3, 1 }, 73, 49, 56, 38, 72 },
            { "Marimba",    15, .58f, .35f, .05f, { 4, 1, 1, 1, 1, 1 }, 80, 99, 62, 62, 0 },
            { "Clav",        4, .64f, .38f, .45f, { 3, 1, 1, 1, 1, 1 }, 86, 99, 72, 80, 30 },
            { "Sync Lead",   6, .60f, .50f, .70f, { 1, 2, 3, 1, 1, 1 }, 82, 92, 50, 64, 88 },
            { "Ice Pad",    21, .55f, .62f, .10f, { 14, 3, 2, 1, 1, 1 }, 70, 45, 50, 35, 80 },
        }};

        struct VoiceState
        {
            plaits::fm::Voice<6> dsp;
            plaits::fm::Lfo lfo;
            uint64_t age = 0;
            int note = -1, releaseSamples = 0;
            float velocity = 0.0f;
            bool gate = false;
        };
        void setPatch (VoiceState& voice)
        {
            voice.dsp.SetPatch (&patch);
            voice.dsp.Setup();
        }

        plaits::fm::Algorithms<6> algorithms;
        plaits::fm::Patch patch {};
        std::array<VoiceState, 12> voices;
        uint64_t clock = 0;
        float sampleRate = 44100.0f, pitch = 0.0f;
        std::array<float, numParameters> configured {};
    };

    class MacroOscillator final : public Instrument
    {
    public:
        MacroOscillator() : Instrument (plaitsIdentity)
        {
            addHostedParameter (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "model", 1 }, "Model",
                juce::StringArray { "Virtual Analog", "Waveshaping", "FM", "Grain", "Additive", "Wavetable", "Chords", "Speech",
                                   "Swarm", "Noise", "Particle", "String", "Modal", "Kick", "Snare", "Hi-hat",
                                   // Plaits 1.2's
                                   "Filtered VA", "Phase Distortion", "6-Op FM 1", "6-Op FM 2", "6-Op FM 3", "Wave Terrain",
                                   "String Machine", "Chiptune" }, 0));
            knob ("harmonics", "Harmonics", 0.5f);
            knob ("timbre", "Timbre", 0.5f);
            knob ("morph", "Morph", 0.5f);
            knob ("attack", "Attack", 0.01f);
            knob ("decay", "Decay", 0.4f);
            knob ("colour", "LPG Colour", 0.5f);
            knob ("level", "Level", 0.65f);
            // The module's attenuverters (the envelope's amount on frequency, timbre and morph), the pitch, OUT / AUX
            auto amount = [] (float v, int) { const auto x = juce::roundToInt ((2.0f * v - 1.0f) * 100.0f); return (x > 0 ? "+" : "") + juce::String (x) + "%"; };
            knob ("fmAmount", "FM Amount", 0.5f, amount);
            knob ("timbreAmount", "Timbre Amount", 0.5f, amount);
            knob ("morphAmount", "Morph Amount", 0.5f, amount);
            choice ("octave", "Octave", { "-2", "-1", "0", "+1", "+2" }, 2);
            knob ("fine", "Fine", 0.5f, [] (float v, int) { const auto x = juce::roundToInt ((2.0f * v - 1.0f) * 100.0f); return (x > 0 ? "+" : "") + juce::String (x) + " ct"; });
            knob ("aux", "Out / Aux", 0.5f, [] (float v, int) { return juce::String (juce::roundToInt ((1.0f - v) * 100.0f)) + "/" + juce::String (juce::roundToInt (v * 100.0f)); });
            // Model (of 24), harmonics, timbre, morph, attack, decay, LPG colour, level (and, if given, the amounts of
            // FM, timbre and morph; the others at their defaults)
            auto add = [this] (const char* name, int model, std::vector<float> values)
            {
                values.insert (values.begin(), (float) model / 23.0f);
                for (const auto value : { .5f, .5f, .5f, .5f, .5f, .5f })
                    if (values.size() < 14)
                        values.push_back (value);
                presets.push_back ({ name, values });
            };
            add ("Init",           0, { .5f, .5f, .5f, .01f, .4f, .5f, .65f });
            add ("Analog Pluck",   0, { .3f, .6f, .4f, .0f, .35f, .3f, .65f });
            add ("Wavefold Lead",  1, { .6f, .7f, .3f, .02f, .7f, .7f, .6f });
            add ("FM Bell",        2, { .7f, .5f, .2f, .0f, .75f, .8f, .6f });
            add ("Grain Cloud",    3, { .4f, .6f, .6f, .3f, .8f, .5f, .6f });
            add ("Organ",          4, { .3f, .5f, .5f, .05f, .6f, .9f, .6f });
            add ("Wavetable Keys", 5, { .5f, .4f, .6f, .02f, .6f, .6f, .6f });
            add ("Chord Stabs",    6, { .45f, .5f, .5f, .03f, .45f, .6f, .55f });
            add ("Talking Synth",  7, { .5f, .5f, .5f, .01f, .5f, .5f, .65f });
            add ("Plucked String", 11, { .5f, .5f, .5f, .0f, .6f, .5f, .65f });
            add ("Modal Bell",     12, { .6f, .6f, .6f, .0f, .7f, .5f, .65f });
            add ("Analog Kick",    13, { .5f, .5f, .5f, .0f, .5f, .5f, .7f });
            add ("Swept Pluck",    0, { .4f, .3f, .5f, .0f, .4f, .4f, .65f, .5f, .85f, .5f });
            add ("Filtered Bass",  16, { .3f, .4f, .6f, .0f, .45f, .4f, .65f, .5f, .5f, .75f, .25f });
            add ("PD Lead",        17, { .5f, .6f, .4f, .02f, .6f, .6f, .6f });
            add ("DX Piano",       18, { .3f, .5f, .5f, .0f, .7f, .7f, .6f });
            add ("DX Brass",       19, { .5f, .5f, .5f, .05f, .6f, .6f, .6f });
            add ("Terrain Pad",    21, { .5f, .5f, .5f, .4f, .85f, .7f, .6f, .5f, .5f, .7f });
            add ("String Machine", 22, { .4f, .5f, .5f, .3f, .8f, .8f, .6f });
            add ("Chip Arp",       23, { .6f, .4f, .5f, .0f, .4f, .5f, .55f });
            add ("Zap Drum",       2, { .4f, .5f, .3f, .0f, .3f, .3f, .7f, .1f, .5f, .5f });
        }

        void prepareToPlay (double rate, int) override
        {
            for (auto& voice : voices)
                voice.Init (rate);
            reset();
        }

        void reset() override { ages.fill (0); }

        void restoreExtra (const juce::XmlElement& state) override
        {
            // Saved when it had 16 models (and no modulation knobs): the same model of the 24
            if (! state.hasAttribute ("aux"))
                getParameters()[0]->setValueNotifyingHost ((float) juce::roundToInt (state.getDoubleAttribute ("model") * 15.0) / 23.0f);
        }

    protected:
        void updateControls() override
        {
            for (auto& voice : voices)
            {
                voice.set_engine (juce::roundToInt (control (0) * 23.0f));
                voice.set_modulation_amounts (2.0f * control (8) - 1.0f, 2.0f * control (9) - 1.0f, 2.0f * control (10) - 1.0f);
                voice.set_note_offset (12.0f * (float) (juce::roundToInt (control (11) * 4.0f) - 2) + 2.0f * control (12) - 1.0f);
                voice.set_aux_mix (control (13));
                voice.set_harmonics (control (1));
                voice.set_timbre (control (2));
                voice.set_morph (control (3));
                voice.set_decay (control (5));
                voice.set_lpg_colour (control (6));
            }
        }

        void noteOn (int note, float velocity) override
        {
            size_t index = 0;
            for (; index < voices.size(); ++index)
                if (ages[index] == 0 || ! voices[index].active())
                    break;
            if (index == voices.size())
                index = (size_t) std::distance (ages.begin(), std::min_element (ages.begin(), ages.end()));
            ages[index] = ++age;
            // The upstream wrapper subtracts 12 from its MIDI input.
            voices[index].NoteOn (note + 12, velocity, 2.0f + 1500.0f * std::pow (control (4), 2.0f),
                                  70.0f + 4000.0f * std::pow (control (5), 2.0f));
        }

        void render (float* left, float* right, int samples) override
        {
            for (size_t i = 0; i < voices.size(); ++i)
                if (ages[i] != 0)
                    voices[i].Process (left, right, (size_t) samples);
            const float level = control (7) * 0.4f;
            juce::FloatVectorOperations::multiply (left, level, samples);
            juce::FloatVectorOperations::multiply (right, level, samples);
        }

    private:
        std::array<Voice, 8> voices;
        std::array<uint64_t, 8> ages {};
        uint64_t age = 0;
    };
   #endif

   #if SHEPHERD_PLAITS
    /** Macro Drums: 16 pads (MIDI notes 36 to 51), each a voice of Plaits with its own model and controls. */
    class MacroDrums final : public Instrument
    {
    public:
        static constexpr int numPads = 16, firstNote = 36, controlsPerPad = 8;
        static juce::StringArray modelNames()
        {
            return { "Virtual Analog", "Waveshaping", "FM", "Grain", "Additive", "Wavetable", "Chords", "Speech",
                     "Swarm", "Noise", "Particle", "String", "Modal", "Kick", "Snare", "Hi-hat",
                     "Filtered VA", "Phase Distortion", "6-Op FM 1", "6-Op FM 2", "6-Op FM 3", "Wave Terrain",
                     "String Machine", "Chiptune" };
        }

        MacroDrums() : Instrument (drums)
        {
            // Each pad: model, harmonics, timbre, morph, decay, colour, tune (-24..+24 semitones from C3), level
            for (int pad = 1; pad <= numPads; ++pad)
            {
                const auto n = juce::String (pad), name = "Pad " + n + " ";
                choice ("model" + n, name + "Model", modelNames(), 13);
                const auto percent = juce::AudioParameterFloatAttributes().withStringFromValueFunction (
                    [] (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; });
                for (const auto& [id, label] : { std::pair { "harmonics", "Harmonics" }, { "timbre", "Timbre" }, { "morph", "Morph" },
                                                 { "decay", "Decay" }, { "colour", "Colour" } })
                    addHostedParameter (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id + n, 1 }, name + label,
                                                                                     juce::NormalisableRange<float> (0.0f, 1.0f), 0.5f, percent));
                addHostedParameter (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "tune" + n, 1 }, name + "Tune",
                    juce::NormalisableRange<float> (0.0f, 1.0f), 0.5f, juce::AudioParameterFloatAttributes().withStringFromValueFunction (
                        [] (float v, int) { const auto x = (2.0f * v - 1.0f) * 24.0f; return (x > 0.05f ? "+" : "") + juce::String (x, 1) + " st"; })));
                addHostedParameter (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "level" + n, 1 }, name + "Level",
                                                                                 juce::NormalisableRange<float> (0.0f, 1.0f), 0.7f, percent));
            }
            // Kits: a pad's model, harmonics, timbre, morph, decay, colour, tune (semitones) and level
            struct Pad { int model; float harmonics, timbre, morph, decay, colour, tune, level; };
            auto kit = [this] (const char* name, std::array<Pad, numPads> pads)
            {
                std::vector<float> values;
                for (const auto& p : pads)
                    values.insert (values.end(), { (float) p.model / 23.0f, p.harmonics, p.timbre, p.morph, p.decay, p.colour,
                                                   0.5f + p.tune / 48.0f, p.level });
                presets.push_back ({ name, values });
            };
            // (Models: 2 FM, 3 grain, 7 speech, 9 noise, 10 particle, 11 string, 12 modal, 13 kick, 14 snare, 15 hi-hat,
            // 17 phase distortion, 18 6-op FM, 21 wave terrain, 23 chiptune)
            kit ("Standard", {{ { 13, .5f, .4f, .5f, .5f, .5f, -12, .8f }, { 12, .8f, .8f, .2f, .15f, .7f, 12, .6f },
                                { 14, .5f, .5f, .5f, .45f, .5f, 0, .75f }, { 9, .6f, .7f, .3f, .25f, .6f, 0, .6f },
                                { 14, .3f, .7f, .4f, .35f, .6f, 3, .7f }, { 12, .3f, .4f, .4f, .5f, .4f, -10, .75f },
                                { 15, .5f, .6f, .2f, .1f, .5f, 0, .55f }, { 12, .3f, .4f, .4f, .45f, .4f, -5, .75f },
                                { 15, .5f, .5f, .15f, .08f, .5f, -2, .5f }, { 12, .3f, .4f, .4f, .4f, .4f, 0, .75f },
                                { 15, .5f, .6f, .7f, .55f, .5f, 0, .55f }, { 12, .3f, .4f, .4f, .35f, .4f, 5, .7f },
                                { 2, .7f, .6f, .3f, .25f, .5f, 12, .6f }, { 15, .8f, .8f, .9f, .85f, .6f, 5, .5f },
                                { 11, .5f, .5f, .5f, .4f, .5f, 0, .65f }, { 12, .9f, .7f, .6f, .7f, .6f, 17, .5f } }});
            kit ("Electro", {{ { 13, .8f, .2f, .7f, .7f, .4f, -14, .85f }, { 23, .5f, .3f, .5f, .1f, .5f, 24, .45f },
                               { 14, .8f, .3f, .4f, .4f, .4f, 2, .75f }, { 9, .3f, .8f, .2f, .2f, .7f, 5, .6f },
                               { 2, .3f, .8f, .2f, .2f, .5f, 0, .6f }, { 0, .2f, .3f, .5f, .4f, .3f, -12, .7f },
                               { 15, .2f, .8f, .1f, .08f, .5f, 4, .5f }, { 0, .2f, .3f, .5f, .35f, .3f, -7, .7f },
                               { 9, .7f, .9f, .1f, .06f, .7f, 12, .45f }, { 0, .2f, .3f, .5f, .3f, .3f, -2, .7f },
                               { 15, .2f, .8f, .6f, .45f, .5f, 4, .5f }, { 18, .5f, .6f, .3f, .3f, .6f, 0, .55f },
                               { 17, .7f, .7f, .2f, .2f, .6f, 12, .55f }, { 21, .6f, .5f, .5f, .6f, .6f, 7, .5f },
                               { 23, .2f, .6f, .8f, .15f, .5f, 12, .45f }, { 2, .9f, .4f, .6f, .4f, .7f, 19, .5f } }});
            kit ("Metal & Wood", {{ { 12, .2f, .2f, .3f, .4f, .3f, -24, .85f }, { 12, .6f, .9f, .1f, .1f, .8f, 19, .6f },
                                    { 11, .3f, .8f, .2f, .3f, .7f, 7, .7f }, { 12, .7f, .5f, .3f, .2f, .6f, 14, .6f },
                                    { 11, .6f, .6f, .3f, .35f, .6f, 2, .65f }, { 12, .4f, .3f, .5f, .5f, .4f, -12, .75f },
                                    { 12, .95f, .9f, .1f, .1f, .8f, 31, .45f }, { 12, .45f, .35f, .5f, .45f, .4f, -7, .75f },
                                    { 12, .85f, .8f, .2f, .15f, .7f, 26, .45f }, { 12, .5f, .4f, .5f, .4f, .4f, -2, .7f },
                                    { 12, .95f, .9f, .6f, .6f, .8f, 31, .45f }, { 11, .4f, .4f, .4f, .45f, .5f, 5, .7f },
                                    { 18, .4f, .6f, .5f, .5f, .6f, 12, .55f }, { 12, .9f, .95f, .9f, .9f, .9f, 24, .45f },
                                    { 11, .8f, .3f, .7f, .7f, .4f, -5, .6f }, { 12, .7f, .6f, .8f, .8f, .7f, 12, .5f } }});
            kit ("Found Sounds", {{ { 10, .3f, .2f, .5f, .4f, .3f, -12, .8f }, { 7, .5f, .3f, .2f, .15f, .6f, 0, .55f },
                                    { 9, .4f, .5f, .5f, .3f, .5f, 0, .7f }, { 10, .8f, .8f, .2f, .3f, .7f, 5, .6f },
                                    { 3, .5f, .6f, .3f, .25f, .6f, 0, .6f }, { 7, .2f, .5f, .7f, .4f, .4f, -12, .6f },
                                    { 10, .9f, .9f, .1f, .08f, .8f, 12, .5f }, { 21, .3f, .3f, .3f, .35f, .4f, -5, .6f },
                                    { 9, .9f, .9f, .1f, .05f, .8f, 12, .45f }, { 3, .3f, .4f, .6f, .4f, .5f, -3, .6f },
                                    { 10, .7f, .9f, .7f, .6f, .7f, 12, .45f }, { 7, .7f, .7f, .4f, .3f, .5f, 7, .55f },
                                    { 21, .7f, .7f, .7f, .5f, .6f, 12, .5f }, { 9, .5f, .6f, .9f, .8f, .6f, 0, .45f },
                                    { 8, .5f, .5f, .5f, .5f, .5f, 0, .45f }, { 6, .5f, .5f, .5f, .6f, .6f, 12, .45f } }});
            setCurrentProgram (0);
        }

        void prepareToPlay (double rate, int) override
        {
            for (auto& voice : voices)
                voice.Init (rate);
            reset();
        }

        void reset() override { playing.fill (false); }

    protected:
        float padControl (int pad, int control) const { return this->control (pad * controlsPerPad + control); }

        void updateControls() override
        {
            for (int pad = 0; pad < numPads; ++pad)
            {
                auto& voice = voices[(size_t) pad];
                voice.set_engine (juce::roundToInt (padControl (pad, 0) * 23.0f));
                voice.set_harmonics (padControl (pad, 1));
                voice.set_timbre (padControl (pad, 2));
                voice.set_morph (padControl (pad, 3));
                voice.set_decay (padControl (pad, 4));
                voice.set_lpg_colour (padControl (pad, 5));
                voice.set_aux_mix (0.0f);
            }
        }

        void noteOn (int note, float velocity) override
        {
            const int pad = note - firstNote;
            if (! juce::isPositiveAndBelow (pad, numPads))
                return;
            // The pad's pitch: C3 and its tune (the wrapper takes the MIDI note plus 12); its envelope: as long as its decay
            const auto pitch = 48.0f + (2.0f * padControl (pad, 6) - 1.0f) * 24.0f;
            auto& voice = voices[(size_t) pad];
            voice.set_note_offset (pitch - std::floor (pitch));
            voice.NoteOn ((int) std::floor (pitch) + 12, velocity, 0.5f, 40.0f + 4000.0f * juce::square (padControl (pad, 4)));
            playing[(size_t) pad] = true;
        }

        void render (float* left, float* right, int samples) override
        {
            for (int pad = 0; pad < numPads; ++pad)
            {
                auto& voice = voices[(size_t) pad];
                if (! playing[(size_t) pad] || ! voice.active())
                {
                    playing[(size_t) pad] = false;
                    continue;
                }
                // Each pad at its level (rendered alone, then added)
                const auto level = 0.5f * padControl (pad, 7);
                for (int start = 0; start < samples; start += (int) padLeft.size())
                {
                    const int count = juce::jmin ((int) padLeft.size(), samples - start);
                    std::fill (padLeft.begin(), padLeft.begin() + count, 0.0f);
                    std::fill (padRight.begin(), padRight.begin() + count, 0.0f);
                    voice.Process (padLeft.data(), padRight.data(), (size_t) count);
                    juce::FloatVectorOperations::addWithMultiply (left + start, padLeft.data(), level, count);
                    juce::FloatVectorOperations::addWithMultiply (right + start, padRight.data(), level, count);
                }
            }
        }

    private:
        std::array<Voice, numPads> voices;
        std::array<bool, numPads> playing {};
        std::array<float, 4096> padLeft {}, padRight {};
    };
   #endif

   #if SHEPHERD_SOUNDFONT
    class SoundFontPlayer final : public Instrument
    {
    public:
        SoundFontPlayer() : Instrument (sf2) { knob ("level", "Level", 0.65f); }
        void prepareToPlay (double rate, int) override
        {
            sampleRate = (int) rate;
            if (bank != nullptr)
                tsf_set_output (bank.get(), TSF_STEREO_UNWEAVED, sampleRate, -6.0f);
        }
        void reset() override { if (bank != nullptr) tsf_note_off_all (bank.get()); }
        int getNumPrograms() override { return bank != nullptr ? tsf_get_presetcount (bank.get()) : 0; }
        int getCurrentProgram() override { return program; }
        void setCurrentProgram (int index) override
        {
            if (juce::isPositiveAndBelow (index, getNumPrograms()))
            {
                reset();
                program = index;
                tsf_channel_set_presetindex (bank.get(), 0, index);
            }
        }
        const juce::String getProgramName (int index) override
        {
            return juce::isPositiveAndBelow (index, getNumPrograms()) ? juce::String::fromUTF8 (tsf_get_presetname (bank.get(), index)) : juce::String();
        }

        bool hasEditor() const override { return true; }
        juce::AudioProcessorEditor* createEditor() override { return new Editor (*this); }

    protected:
        void noteOn (int note, float velocity) override { if (bank != nullptr) tsf_channel_note_on (bank.get(), 0, note, velocity); }
        void noteOff (int note) override { if (bank != nullptr) tsf_channel_note_off (bank.get(), 0, note); }
        void pitchWheel (int pitch) override { if (bank != nullptr) tsf_channel_set_pitchwheel (bank.get(), 0, pitch); }
        void render (float* left, float* right, int count) override
        {
            if (bank == nullptr)
                return;
            const auto gain = control (0);
            while (count > 0)
            {
                const int n = juce::jmin (count, (int) audio.size() / 2);
                tsf_render_float (bank.get(), audio.data(), n, 0);
                juce::FloatVectorOperations::copyWithMultiply (left, audio.data(), gain, n);
                juce::FloatVectorOperations::copyWithMultiply (right, audio.data() + n, gain, n);
                left += n;
                right += n;
                count -= n;
            }
        }

        void saveExtra (juce::XmlElement& state) override
        {
            state.setAttribute ("bank", path);
            state.setAttribute ("program", program);
        }
        void restoreExtra (const juce::XmlElement& state) override
        {
            const auto savedPath = state.getStringAttribute ("bank");
            if (juce::File::isAbsolutePath (savedPath))
            {
                loadBank (juce::File (savedPath));
                setCurrentProgram (state.getIntAttribute ("program"));
                if (bank == nullptr)
                    path = savedPath;
            }
        }

    private:
        class Editor final : public juce::AudioProcessorEditor
        {
        public:
            explicit Editor (SoundFontPlayer& player) : juce::AudioProcessorEditor (player), owner (player)
            {
                addAndMakeVisible (open);
                addAndMakeVisible (status);
                status.setText (owner.path.isEmpty() ? "Choose an SF2 bank" : juce::File (owner.path).getFileName(), juce::dontSendNotification);
                open.onClick = [this]
                {
                    if (chooser != nullptr)
                        return;
                    chooser = std::make_unique<juce::FileChooser> ("Open a SoundFont bank", juce::File(), "*.sf2");
                    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                        [safe = juce::Component::SafePointer<Editor> (this)] (const juce::FileChooser& result)
                        {
                            if (safe == nullptr)
                                return;
                            const auto url = result.getURLResult();
                            if (! url.isEmpty())
                            {
                                const auto file = safe->owner.importBank (url);
                                const bool ok = file != juce::File() && safe->owner.loadBank (file);
                                safe->status.setText (ok ? file.getFileName() : "Could not load this SoundFont", juce::dontSendNotification);
                                if (ok)
                                    safe->owner.updateHostDisplay();
                                else if (file != juce::File())
                                    file.deleteFile();
                            }
                            safe->chooser.reset();
                        });
                };
                setSize (400, 100);
            }
            void resized() override
            {
                auto area = getLocalBounds().reduced (12);
                open.setBounds (area.removeFromTop (34));
                status.setBounds (area);
            }
        private:
            SoundFontPlayer& owner;
            juce::TextButton open { "Open SoundFont…" };
            juce::Label status;
            std::unique_ptr<juce::FileChooser> chooser;
        };

        juce::File importBank (const juce::URL& url)
        {
            auto input = url.createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress));
            constexpr auto limit = 128 * 1024 * 1024;
            if (input == nullptr || input->getTotalLength() > limit)
                return {};
            auto directory = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                                 .getChildFile ("Shepherd").getChildFile ("SoundFonts");
            if (directory.createDirectory().failed())
                return {};
            auto file = directory.getNonexistentChildFile (url.getFileName().upToLastOccurrenceOf (".", false, false), ".sf2");
            auto output = file.createOutputStream();
            if (output == nullptr)
                return {};
            const auto bytes = output->writeFromInputStream (*input, limit + 1);
            output.reset();
            if (bytes > 0 && bytes <= limit)
                return file;
            file.deleteFile();
            return {};
        }

        bool loadBank (const juce::File& file)
        {
            using Bank = std::unique_ptr<tsf, decltype (&tsf_close)>;
            juce::MemoryBlock bytes;
            if (file.getSize() > 128 * 1024 * 1024 || ! file.loadFileAsData (bytes) || bytes.getSize() == 0)
                return false;
            Bank loaded (tsf_load_memory (bytes.getData(), (int) bytes.getSize()), tsf_close);
            if (loaded == nullptr || tsf_get_presetcount (loaded.get()) == 0 || ! tsf_set_max_voices (loaded.get(), 64)
                || ! tsf_channel_set_presetindex (loaded.get(), 0, 0))
                return false;
            tsf_set_output (loaded.get(), TSF_STEREO_UNWEAVED, sampleRate, -6.0f);
            {
                const juce::ScopedLock lock (ShepherdHelpers::getEngineLock());
                bank.swap (loaded);
                path = file.getFullPathName();
                program = 0;
            }
            return true;
        }

        std::unique_ptr<tsf, decltype (&tsf_close)> bank { nullptr, tsf_close };
        std::array<float, 1024> audio {};
        juce::String path;
        int sampleRate = 44100, program = 0;
    };
   #endif
}

std::vector<juce::PluginDescription> BundledInstruments::descriptions()
{
    std::vector<juce::PluginDescription> result;
   #if SHEPHERD_PLAITS
    result.push_back (describe (plaitsIdentity));
    result.push_back (describe (fmSix));
    result.push_back (describe (drums));
   #endif
   #if SHEPHERD_SOUNDFONT
    result.push_back (describe (sf2));
   #endif
    return result;
}

BundledInstruments::Kind BundledInstruments::kindOf (const juce::PluginDescription& description)
{
    if (description.pluginFormatName != "Shepherd") return Kind::none;
    const auto& id = description.fileOrIdentifier;
    if (id == fmSix.identifier) return Kind::fmSix;
    if (id == plaitsIdentity.identifier) return Kind::macroOscillator;
    if (id == drums.identifier) return Kind::macroDrums;
    if (id == sf2.identifier) return Kind::soundFont;
    return Kind::none;
}

bool BundledInstruments::recognises (const juce::PluginDescription& description)
{
    return kindOf (description) != Kind::none;
}

std::unique_ptr<juce::AudioPluginInstance> BundledInstruments::create (const juce::PluginDescription& description)
{
    juce::ignoreUnused (description);
   #if SHEPHERD_PLAITS
    if (description.fileOrIdentifier == fmSix.identifier) return std::make_unique<FmSix>();
    if (description.fileOrIdentifier == plaitsIdentity.identifier) return std::make_unique<MacroOscillator>();
    if (description.fileOrIdentifier == drums.identifier) return std::make_unique<MacroDrums>();
   #endif
   #if SHEPHERD_SOUNDFONT
    if (description.fileOrIdentifier == sf2.identifier) return std::make_unique<SoundFontPlayer>();
   #endif
    return {};
}

std::array<BundledInstruments::FmRoute, 6> BundledInstruments::getFmRouting (int algorithm)
{
    std::array<FmRoute, 6> result {};
   #if SHEPHERD_PLAITS
    using Dsp = plaits::fm::Algorithms<6>;
    std::array<unsigned, 4> writes {};
    for (size_t i = 0; i < result.size(); ++i)
    {
        const auto opcode = Dsp::opcode (juce::jlimit (0, 31, algorithm), (int) i);
        const auto source = (opcode & Dsp::SOURCE_MASK) >> 4;
        const auto destination = opcode & Dsp::DESTINATION_MASK;
        auto& route = result[i];
        route.inputs = source == 0 || source == 3 ? 0u : writes[(size_t) source];
        route.output = destination == 0;
        route.feedback = source == 3 || (opcode & Dsp::FEEDBACK_SOURCE_FLAG) != 0;
        auto& write = writes[(size_t) destination];
        write = ((opcode & Dsp::ADDITIVE_FLAG) != 0 ? write : 0u) | (1u << i);
    }
   #else
    juce::ignoreUnused (algorithm);
   #endif
    return result;
}

bool BundledInstruments::isLadderSynth (const juce::PluginDescription& description)
{
    return description.pluginFormatName == "Shepherd" && description.fileOrIdentifier == "shepherd:circuit-mono";
}

std::vector<int> BundledInstruments::ControlPage::parameters() const
{
    std::vector<int> result;
    for (const auto& group : groups)
        result.insert (result.end(), group.parameters.begin(), group.parameters.end());
    return result;
}

std::vector<BundledInstruments::ControlPage> BundledInstruments::getControlPages (const juce::PluginDescription& description)
{
    using Graph = ControlGroup::Graph;
    auto group = [] (const char* name, std::vector<int> parameters, uint32_t colour, Graph graph = Graph::none,
                     std::array<int, 4> graphParameters = { -1, -1, -1, -1 })
    {
        return ControlGroup { name, std::move (parameters), colour, graph, graphParameters };
    };
    if (isLadderSynth (description))
    {
        // Ladder Synth: the circuit's front panel and the voices (see LadderSynth.h for the parameter order)
        constexpr uint32_t osc = 0xfff0b37b, mixer = 0xff9fd4f0, filter = 0xff75d7c8, loudness = 0xffb7b0ef, control = 0xffa7d588;
        return { { "Oscillators", { group ("OSC 1", { 6, 7 }, osc, Graph::panelWave, { 7, -1, -1, -1 }),
                                    group ("OSC 2", { 8, 9, 10 }, osc, Graph::panelWave, { 10, -1, -1, -1 }),
                                    group ("OSC 3", { 11, 12, 13 }, osc, Graph::panelWave, { 13, -1, -1, -1 }) } },
                 { "Mixer", { group ("OSC 1", { 14, 15 }, mixer), group ("OSC 2", { 16, 17 }, mixer),
                              group ("OSC 3", { 18, 19 }, mixer), group ("NOISE", { 20, 21 }, mixer) } },
                 { "Filter", { group ("FILTER", { 23, 24, 25, 26, 27 }, filter, Graph::filter, { 23, 24, -1, -1 }),
                               group ("FILTER CONTOUR", { 28, 29, 30 }, filter, Graph::envelope, { 28, 29, 30, -1 }) } },
                 { "Loudness", { group ("LOUDNESS CONTOUR", { 34, 35, 36 }, loudness, Graph::envelope, { 34, 35, 36, -1 }),
                                 group ("FILTER MOD / KBD", { 31, 32, 33 }, filter),
                                 group ("NOISE", { 22 }, mixer) } },
                 { "Controllers", { group ("CONTROLLERS", { 0, 1, 2, 3, 4, 5 }, control),
                                    group ("KEYBOARD", { 38, 39 }, control) } },
                 { "Voices", { group ("VOICES", { 40, 41, 42, 43, 44 }, osc),
                               group ("OUTPUT", { 37, 45, 46 }, loudness) } } };
    }
    switch (kindOf (description))
    {
        case Kind::fmSix:
            return { { "Voice", { group ("ALGORITHM", { 0, 3 }, 0xff90d1e8, Graph::fmRouting, { 0, 3, -1, -1 }),
                                  group ("TIMBRE", { 5, 1, 2 }, 0xff92dbc2),
                                  group ("OUTPUT", { 4 }, 0xffb7b0ef) } },
                     { "Envelope", { group ("OPERATOR ENVELOPE", { 6, 7, 8, 9 }, 0xff92dbc2, Graph::envelope, { 6, 7, 8, 9 }) } },
                     { "Ops 1-2", { group ("OPERATOR 1", { 10, 11, 12, 13 }, 0xfff0b37b), group ("OPERATOR 2", { 14, 15, 16, 17 }, 0xff9fd4f0) } },
                     { "Ops 3-4", { group ("OPERATOR 3", { 18, 19, 20, 21 }, 0xfff0b37b), group ("OPERATOR 4", { 22, 23, 24, 25 }, 0xff9fd4f0) } },
                     { "Ops 5-6", { group ("OPERATOR 5", { 26, 27, 28, 29 }, 0xfff0b37b), group ("OPERATOR 6", { 30, 31, 32, 33 }, 0xff9fd4f0) } },
                     { "LFO", { group ("LFO", { 34, 35, 36, 37, 38 }, 0xffb7b0ef), group ("VELOCITY", { 39 }, 0xff92dbc2) } } };
        case Kind::macroOscillator:
            return { { "Oscillator", { group ("OSCILLATOR MODEL", { 0, 1, 2, 3 }, 0xffb29cf2, Graph::macroWave, { 0, 1, 2, 3 }),
                                       group ("AMP CONTOUR", { 4, 5, 6, 7 }, 0xff80d8bc, Graph::envelope, { 4, 5, -1, -1 }) } },
                     { "Modulation", { group ("ENVELOPE TO", { 8, 9, 10 }, 0xffb29cf2),
                                       group ("PITCH", { 11, 12 }, 0xff9fd4f0),
                                       group ("OUTPUT", { 13 }, 0xff80d8bc) } } };
        case Kind::macroDrums:
        {
            // A page a pad: its model, harmonics, timbre, morph, decay, colour, tune and level
            std::vector<ControlPage> pages;
            for (int pad = 0; pad < 16; ++pad)
            {
                const int first = pad * 8;
                const uint32_t colour = std::array<uint32_t, 4> { 0xffeda577, 0xfff0a3b8, 0xff8ad5dd, 0xffb29cf2 } [(size_t) pad / 4];
                pages.push_back ({ "Pad " + juce::String (pad + 1),
                                   { group ("SOUND", { first, first + 1, first + 2, first + 3 }, colour, Graph::macroWave,
                                            { first, first + 1, first + 2, first + 3 }),
                                     group ("NOTE", { first + 4, first + 5, first + 6, first + 7 }, colour, Graph::envelope,
                                            { -1, first + 4, -1, -1 }) } });
                pages.back().groups[1].name = "NOTE " + juce::String (36 + pad);
            }
            return pages;
        }
        case Kind::soundFont:
            return { { "Main", { group ("SOUNDFONT", { 0 }, 0xffa7d588) } } };
        case Kind::none:
            break;
    }
    return {};
}
