#include "BundledInstruments.h"
#include "Sequencer.h"

#if SHEPHERD_PLAITS
#include "../3rdParty/plaits/voice.h"
#endif
#if SHEPHERD_DAISY_DRUMS
#include "../3rdParty/daisysp/Drums/synthbassdrum.h"
#include "../3rdParty/daisysp/Drums/synthsnaredrum.h"
#include "../3rdParty/daisysp/Drums/hihat.h"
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
    constexpr Identity drums { "Daisy Drums", "shepherd:daisy-drums", 0x44535944 };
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
        int getNumPrograms() override { return 0; }
        int getCurrentProgram() override { return -1; }
        void setCurrentProgram (int) override {}
        const juce::String getProgramName (int) override { return {}; }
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
            restoreExtra (*state);
        }

    protected:
        void knob (const char* id, const char* label, float value)
        {
            addHostedParameter (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, label, 0.0f, 1.0f, value));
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
        }

        int getNumPrograms() override { return (int) presets.size(); }
        int getCurrentProgram() override { return program; }
        const juce::String getProgramName (int index) override
        {
            return juce::isPositiveAndBelow (index, getNumPrograms()) ? presets[(size_t) index].name : "";
        }

        void setCurrentProgram (int index) override
        {
            if (! juce::isPositiveAndBelow (index, getNumPrograms()))
                return;
            program = index;
            const auto& preset = presets[(size_t) program];
            const std::array values { (float) preset.algorithm / 31.0f, preset.brightness, preset.contour, preset.feedback, 0.62f };
            for (size_t i = 0; i < values.size(); ++i)
                getParameters()[(int) i]->setValueNotifyingHost (values[i]);
        }

        void prepareToPlay (double rate, int) override
        {
            sampleRate = (float) rate;
            algorithms.Init();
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
            if (algorithm == patch.algorithm && feedback == patch.feedback && configuredProgram == program)
                return;
            const auto& preset = presets[(size_t) program];
            patch = {};
            patch.algorithm = (uint8_t) algorithm;
            patch.feedback = (uint8_t) feedback;
            patch.active_operators = 0x3f;
            patch.reset_phase = 1;
            for (size_t i = 0; i < 6; ++i)
            {
                auto& op = patch.op[i];
                const bool modulator = algorithms.is_modulator (algorithm, (int) i);
                op.coarse = preset.ratios[i];
                op.detune = 7;
                op.level = modulator ? preset.modLevel : (uint8_t) (i == 5 ? 92 : 75);
                op.velocity_sensitivity = modulator ? 3 : 1;
                op.envelope = { { preset.attack, preset.decay, 55, preset.release },
                                { 99, (uint8_t) (modulator ? 62 : 83), preset.sustain, 0 } };
            }
            patch.pitch_envelope = { { 99, 99, 99, 99 }, { 50, 50, 50, 50 } };
            configuredProgram = program;
            for (auto& voice : voices)
                if (voice.age != 0)
                    setPatch (voice);
        }

        void saveExtra (juce::XmlElement& state) override { state.setAttribute ("program", program); }
        void restoreExtra (const juce::XmlElement& state) override
        {
            program = juce::jlimit (0, getNumPrograms() - 1, state.getIntAttribute ("program"));
        }

        void noteOn (int note, float velocity) override
        {
            auto* voice = &*std::min_element (voices.begin(), voices.end(), [] (const VoiceState& a, const VoiceState& b)
            {
                return std::pair (a.gate, a.age) < std::pair (b.gate, b.age);
            });
            voice->dsp.Init (&algorithms, sampleRate);
            setPatch (*voice);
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
                    voice.dsp.Render ({ false, voice.gate, (float) voice.note, voice.velocity, brightness,
                                        contour, pitch, 0.0f }, buffers, (size_t) size);
                    for (int i = 0; i < size; ++i)
                        left[start + i] += audio[0][(size_t) i] * gain;
                    if (! voice.gate && (voice.releaseSamples += size) > 5.0f * sampleRate)
                        voice.age = 0;
                }
            }
            juce::FloatVectorOperations::copy (right, left, samples);
        }

    private:
        struct Preset
        {
            const char* name;
            int algorithm;
            float brightness, contour, feedback;
            std::array<uint8_t, 6> ratios;
            uint8_t modLevel, attack, decay, release, sustain;
        };
        // Original Shepherd patches. Ratios are listed in operator processing order, from 6 to 1.
        static constexpr std::array<Preset, 6> presets {{
            { "Tine Keys",   4, .53f, .46f, .23f, { 7, 1, 3, 1, 1, 1 }, 77, 95, 55, 59, 52 },
            { "Glass Bells", 2, .70f, .41f, .12f, { 9, 5, 1, 7, 3, 1 }, 83, 99, 51, 46, 22 },
            { "Wire Bass",   0, .51f, .39f, .60f, { 2, 1, 1, 1, 2, 1 }, 84, 99, 66, 68, 58 },
            { "Soft Brass",  4, .46f, .53f, .32f, { 2, 1, 3, 1, 1, 1 }, 69, 64, 59, 61, 77 },
            { "Drawbar",    31, .48f, .45f, .00f, { 8, 6, 4, 3, 2, 1 }, 77, 96, 93, 79, 94 },
            { "Night Pad",   2, .36f, .57f, .16f, { 5, 2, 1, 4, 3, 1 }, 73, 49, 56, 38, 72 },
        }};

        struct VoiceState
        {
            plaits::fm::Voice<6> dsp;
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
        int program = 0, configuredProgram = -1;
    };

    class MacroOscillator final : public Instrument
    {
    public:
        MacroOscillator() : Instrument (plaitsIdentity)
        {
            addHostedParameter (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "model", 1 }, "Model",
                juce::StringArray { "Virtual Analog", "Waveshaping", "FM", "Grain", "Additive", "Wavetable", "Chords", "Speech",
                                   "Swarm", "Noise", "Particle", "String", "Modal", "Kick", "Snare", "Hi-hat" }, 0));
            knob ("harmonics", "Harmonics", 0.5f);
            knob ("timbre", "Timbre", 0.5f);
            knob ("morph", "Morph", 0.5f);
            knob ("attack", "Attack", 0.01f);
            knob ("decay", "Decay", 0.4f);
            knob ("colour", "LPG Colour", 0.5f);
            knob ("level", "Level", 0.65f);
        }

        void prepareToPlay (double rate, int) override
        {
            for (auto& voice : voices)
                voice.Init (rate);
            reset();
        }

        void reset() override { ages.fill (0); }

    protected:
        void updateControls() override
        {
            for (auto& voice : voices)
            {
                voice.set_engine (juce::roundToInt (control (0) * 15.0f));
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

   #if SHEPHERD_DAISY_DRUMS
    class DaisyDrums final : public Instrument
    {
    public:
        DaisyDrums() : Instrument (drums)
        {
            knob ("kickTune", "Kick Tune", 0.35f);
            knob ("kickDecay", "Kick Decay", 0.45f);
            knob ("kickTone", "Kick Tone", 0.45f);
            knob ("snareTune", "Snare Tune", 0.4f);
            knob ("snareDecay", "Snare Decay", 0.3f);
            knob ("snappy", "Snappy", 0.65f);
            knob ("hatTone", "Hat Tone", 0.5f);
            knob ("hatDecay", "Hat Decay", 0.35f);
        }

        void prepareToPlay (double rate, int) override { sampleRate = (float) rate; reset(); }
        void reset() override { kick.Init (sampleRate); snare.Init (sampleRate); hat.Init (sampleRate); }

    protected:
        void updateControls() override
        {
            kick.SetFreq (35.0f + 95.0f * control (0));
            kick.SetDecay (control (1));
            kick.SetTone (control (2));
            snare.SetFreq (110.0f + 240.0f * control (3));
            snare.SetDecay (control (4));
            snare.SetSnappy (control (5));
            hat.SetTone (control (6));
        }

        void noteOn (int note, float velocity) override
        {
            if (note == 35 || note == 36)
            {
                kick.SetAccent (velocity);
                kick.Trig();
            }
            else if (note == 38 || note == 40)
            {
                snare.SetAccent (velocity);
                snare.Trig();
            }
            else if (note == 42 || note == 44 || note == 46)
            {
                hat.SetDecay (note == 46 ? 0.5f + 0.5f * control (7) : 0.5f * control (7));
                hat.SetAccent (velocity);
                hat.Trig();
            }
        }

        void render (float* left, float* right, int samples) override
        {
            for (int i = 0; i < samples; ++i)
            {
                const auto centre = 0.43f * kick.Process() + 0.3f * snare.Process();
                const auto cymbal = 0.19f * hat.Process();
                left[i] = centre + 0.8f * cymbal;
                right[i] = centre + cymbal;
            }
        }

    private:
        float sampleRate = 44100.0f;
        daisysp::SyntheticBassDrum kick;
        daisysp::SyntheticSnareDrum snare;
        daisysp::HiHat<> hat;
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
   #endif
   #if SHEPHERD_DAISY_DRUMS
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
    if (id == drums.identifier) return Kind::daisyDrums;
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
   #endif
   #if SHEPHERD_DAISY_DRUMS
    if (description.fileOrIdentifier == drums.identifier) return std::make_unique<DaisyDrums>();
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
