/*
  ==============================================================================

    TrackAudioEngine.cpp

  ==============================================================================
*/

#include "TrackAudioEngine.h"
#include "MidiEffects.h"
#include "Modulators.h"
#include "BundledInstruments.h"
#include <new>
#include <bitset>
#if SHEPHERD_AIRWINDOWS
#include "../3rdParty/airwindows/Baxandall.h"
#include "../3rdParty/airwindows/Capacitor2.h"
#include "../3rdParty/airwindows/Channel9.h"
#include "../3rdParty/airwindows/DeBess.h"
#include "../3rdParty/airwindows/Galactic.h"
#include "../3rdParty/airwindows/Pressure5.h"
#include "../3rdParty/airwindows/Srsly2.h"
#include "../3rdParty/airwindows/Verbity.h"
#include "../3rdParty/airwindows/StoneFireComp.h"
#include "../3rdParty/airwindows/Tape.h"
#endif

#if SHEPHERD_CA72
#include "LadderSynth.h"
#endif

//==============================================================================
// Built-in effects

juce::StringArray BuiltInEffects::getTypes()
{
    juce::StringArray types { "filter", "eq", "delay", "reverb", "drive", "compressor" };
   #if SHEPHERD_AIRWINDOWS
    types.add ("tape");
    types.add ("stonefirecomp");
    types.add ("baxandall");
    types.add ("capacitor2");
    types.add ("channel9");
    types.add ("debess");
    types.add ("galactic");
    types.add ("pressure5");
    types.add ("srsly2");
    types.add ("verbity");
   #endif
    return types;
}

juce::String BuiltInEffects::getName (const juce::String& type)
{
    if (MidiEffects::isMidiType (type)) return MidiEffects::getName (type);
    if (type == "filter") return "Filter";
    if (type == "eq") return "EQ";
    if (type == "delay") return "Delay";
    if (type == "reverb") return "Reverb";
    if (type == "drive") return "Drive";
    if (type == "compressor") return "Compressor";
    if (type == "limiter") return "Limiter";
    if (type == "tape") return "Tape";
    if (type == "stonefirecomp") return "StoneFire Comp";
    if (type == "baxandall") return "Baxandall";
    if (type == "capacitor2") return "Capacitor2";
    if (type == "channel9") return "Channel9";
    if (type == "debess") return "DeBess";
    if (type == "galactic") return "Galactic";
    if (type == "pressure5") return "Pressure5";
    if (type == "srsly2") return "Srsly2";
    if (type == "verbity") return "Verbity";
    return type;
}

namespace
{
    // The delay's tempo rates (its Rate, with Sync) and their lengths in beats
    const juce::StringArray& delayRateNames()
    {
        static const juce::StringArray names { "1/32", "1/16T", "1/16", "1/16.", "1/8T", "1/8", "1/8.", "1/4T", "1/4", "1/4.", "1/2", "1 bar" };
        return names;
    }
    double delayRateBeats (int index)
    {
        static const double beats[] { 0.125, 1.0 / 6.0, 0.25, 0.375, 1.0 / 3.0, 0.5, 0.75, 2.0 / 3.0, 1.0, 1.5, 2.0, 4.0 };
        return beats[juce::jlimit (0, 11, index)];
    }
}

float BuiltInEffects::getDelayMilliseconds (float time, float sync, float rate)
{
    if (sync < 0.5f)
        return time;
    return (float) (delayRateBeats (juce::roundToInt (rate)) * 60000.0 / juce::jmax (1.0, AudioEffectModule::tempoBpm.load()));
}

std::vector<EffectParameterSpec> BuiltInEffects::getParameters (const juce::String& type)
{
    if (MidiEffects::isMidiType (type))
        return MidiEffects::getParameters (type);
    if (type == "limiter")  // The master bus's (not one of the effects a track can add)
        return { { "threshold", "Threshold", " dB", -24.0f, 0.0f, -1.0f },
                 { "release", "Release", " ms", 10.0f, 1000.0f, 100.0f, 150.0f } };
    if (type == "filter")
        return { { "mode", "Mode", "", 0.0f, 2.0f, 0.0f, -1.0f, { "LP", "HP", "BP" } },
                 { "cutoff", "Cutoff", " Hz", 20.0f, 20000.0f, 2000.0f, 1000.0f },
                 { "resonance", "Reso", "", 0.3f, 10.0f, 0.707f, 1.5f } };
    if (type == "eq")
    {
        // Per band: frequency, gain and Q (see getEqBandCoefficients)
        std::vector<EffectParameterSpec> specs;
        const std::array<std::pair<const char*, float>, numEqBands> bands {{ { "low", 100.0f }, { "mid1", 500.0f }, { "mid2", 2500.0f }, { "high", 8000.0f } }};
        for (int b = 0; b < numEqBands; ++b)
        {
            const juce::String id (bands[(size_t) b].first), name = getEqBandName (b);
            const bool shelf = b == 0 || b == numEqBands - 1;
            specs.push_back ({ id + "Freq", name + " Freq", " Hz", 20.0f, 20000.0f, bands[(size_t) b].second, 1000.0f });
            specs.push_back ({ id + "Gain", name + " Gain", " dB", -18.0f, 18.0f, 0.0f });
            specs.push_back ({ id + "Q", name + " Q", "", 0.1f, 10.0f, shelf ? 0.71f : 1.0f, 1.0f });
        }
        return specs;
    }
    if (type == "delay")
        return { { "time", "Time", " ms", 10.0f, 2000.0f, 375.0f, 400.0f },
                 { "feedback", "Feedback", " %", 0.0f, 95.0f, 35.0f },
                 { "mix", "Mix", " %", 0.0f, 100.0f, 30.0f },
                 { "sync", "Sync", "", 0.0f, 1.0f, 0.0f, -1.0f, { "Off", "Tempo" } },  // Tempo: Rate instead of Time
                 { "rate", "Rate", "", 0.0f, 11.0f, 5.0f, -1.0f, delayRateNames() } };
    if (type == "reverb")
        return { { "size", "Size", " %", 0.0f, 100.0f, 50.0f },
                 { "damping", "Damping", " %", 0.0f, 100.0f, 50.0f },
                 { "width", "Width", " %", 0.0f, 100.0f, 100.0f },
                 { "mix", "Mix", " %", 0.0f, 100.0f, 25.0f } };
    if (type == "drive")
        return { { "drive", "Drive", " dB", 0.0f, 36.0f, 12.0f },
                 { "tone", "Tone", " Hz", 500.0f, 20000.0f, 8000.0f, 4000.0f },
                 { "mix", "Mix", " %", 0.0f, 100.0f, 100.0f } };
    if (type == "compressor")
        return { { "threshold", "Threshold", " dB", -60.0f, 0.0f, -18.0f },
                 { "ratio", "Ratio", ":1", 1.0f, 20.0f, 4.0f, 4.0f },
                 { "attack", "Attack", " ms", 0.1f, 100.0f, 10.0f, 10.0f },
                 { "release", "Release", " ms", 10.0f, 1000.0f, 150.0f, 150.0f },
                 { "makeup", "Makeup", " dB", 0.0f, 24.0f, 0.0f } };
    if (type == "tape")
        return { { "slam", "Slam", " %", 0.0f, 100.0f, 50.0f },
                 { "bump", "Bump", " %", 0.0f, 100.0f, 50.0f } };
    if (type == "stonefirecomp")
        return { { "fireThreshold", "Fire Thresh", " %", 0.0f, 100.0f, 100.0f },
                 { "fireAttack", "Fire Attack", " %", 0.0f, 100.0f, 50.0f },
                 { "fireRelease", "Fire Release", " %", 0.0f, 100.0f, 50.0f },
                 { "fireGain", "Fire Gain", " %", 0.0f, 100.0f, 50.0f },
                 { "stoneThreshold", "Stone Thresh", " %", 0.0f, 100.0f, 100.0f },
                 { "stoneAttack", "Stone Attack", " %", 0.0f, 100.0f, 50.0f },
                 { "stoneRelease", "Stone Release", " %", 0.0f, 100.0f, 50.0f },
                 { "stoneGain", "Stone Gain", " %", 0.0f, 100.0f, 50.0f },
                 { "range", "Range", " %", 0.0f, 100.0f, 50.0f },
                 { "ratio", "Ratio", " %", 0.0f, 100.0f, 100.0f } };
    if (type == "baxandall")
        return { { "treble", "Treble", " dB", -15.0f, 15.0f, 0.0f },
                 { "bass", "Bass", " dB", -15.0f, 15.0f, 0.0f },
                 { "output", "Output", " dB", -15.0f, 15.0f, 0.0f } };
    if (type == "capacitor2")
        return { { "lowpass", "Lowpass", " %", 0.0f, 100.0f, 100.0f },
                 { "highpass", "Highpass", " %", 0.0f, 100.0f, 0.0f },
                 { "nonlinear", "Nonlinear", " %", 0.0f, 100.0f, 0.0f },
                 { "mix", "Mix", " %", 0.0f, 100.0f, 100.0f } };
    if (type == "channel9")
        return { { "console", "Console", "", 0.0f, 4.0f, 0.0f, -1.0f, { "Neve", "API", "SSL", "Teac", "Mackie" } },
                 { "drive", "Drive", " %", 0.0f, 100.0f, 0.0f },
                 { "output", "Output", " %", 0.0f, 100.0f, 100.0f } };
    if (type == "debess")
        return { { "intensity", "Intensity", " %", 0.0f, 100.0f, 0.0f },
                 { "sharpness", "Sharpness", " %", 0.0f, 100.0f, 50.0f },
                 { "depth", "Depth", " %", 0.0f, 100.0f, 50.0f },
                 { "filter", "Filter", " %", 0.0f, 100.0f, 50.0f },
                 { "sense", "Monitor", "", 0.0f, 1.0f, 0.0f, -1.0f, { "Output", "Ess" } } };
    if (type == "galactic")
        return { { "replace", "Replace", " %", 0.0f, 100.0f, 50.0f },
                 { "brightness", "Brightness", " %", 0.0f, 100.0f, 50.0f },
                 { "detune", "Detune", " %", 0.0f, 100.0f, 50.0f },
                 { "bigness", "Bigness", " %", 0.0f, 100.0f, 100.0f },
                 { "mix", "Mix", " %", 0.0f, 100.0f, 100.0f } };
    if (type == "pressure5")
        return { { "pressure", "Pressure", " %", 0.0f, 100.0f, 0.0f },
                 { "speed", "Speed", " %", 0.0f, 100.0f, 25.0f },
                 { "mewiness", "Mewiness", " %", 0.0f, 100.0f, 100.0f },
                 { "pawClaw", "Paw / Claw", " %", 0.0f, 100.0f, 50.0f },
                 { "output", "Output", " %", 0.0f, 100.0f, 50.0f },
                 { "mix", "Mix", " %", 0.0f, 100.0f, 100.0f } };
    if (type == "srsly2")
        return { { "center", "Center", " %", 0.0f, 100.0f, 50.0f },
                 { "space", "Space", " %", 0.0f, 100.0f, 50.0f },
                 { "level", "Level", " %", 0.0f, 100.0f, 100.0f },
                 { "q", "Q", " %", 0.0f, 100.0f, 50.0f },
                 { "mix", "Mix", " %", 0.0f, 100.0f, 100.0f } };
    if (type == "verbity")
        return { { "bigness", "Bigness", " %", 0.0f, 100.0f, 25.0f },
                 { "longness", "Longness", " %", 0.0f, 100.0f, 0.0f },
                 { "darkness", "Darkness", " %", 0.0f, 100.0f, 25.0f },
                 { "wetness", "Wetness", " %", 0.0f, 100.0f, 25.0f } };
    return {};
}

std::vector<BuiltInEffects::Preset> BuiltInEffects::getPresets (const juce::String& type)
{
    if (MidiEffects::isMidiType (type))
        return MidiEffects::getPresets (type);
    std::vector<Preset> presets { { "Default", {} } };
    auto add = [&presets] (const char* name, std::vector<std::pair<juce::String, float>> values) { presets.push_back ({ name, std::move (values) }); };
    if (type == "filter")
    {
        add ("Warm Lowpass", { { "mode", 0.0f }, { "cutoff", 1200.0f }, { "resonance", 0.9f } });
        add ("Dark Lowpass", { { "mode", 0.0f }, { "cutoff", 400.0f }, { "resonance", 1.2f } });
        add ("Resonant Sweep", { { "mode", 0.0f }, { "cutoff", 800.0f }, { "resonance", 6.0f } });
        add ("Thin Highpass", { { "mode", 1.0f }, { "cutoff", 500.0f }, { "resonance", 0.707f } });
        add ("Rumble Cut", { { "mode", 1.0f }, { "cutoff", 80.0f }, { "resonance", 0.707f } });
        add ("Telephone", { { "mode", 2.0f }, { "cutoff", 1500.0f }, { "resonance", 2.0f } });
    }
    else if (type == "eq")
    {
        add ("Low Boost", { { "lowGain", 6.0f } });
        add ("Bright", { { "highGain", 5.0f }, { "mid2Gain", 2.0f } });
        add ("Scoop", { { "lowGain", 3.0f }, { "mid1Gain", -5.0f }, { "mid1Q", 0.8f }, { "highGain", 3.0f } });
        add ("Presence", { { "mid2Freq", 3000.0f }, { "mid2Gain", 4.0f }, { "mid2Q", 1.2f } });
        add ("Mud Cut", { { "mid1Freq", 300.0f }, { "mid1Gain", -6.0f }, { "mid1Q", 1.5f } });
        add ("Lo-Fi Radio", { { "lowGain", -15.0f }, { "lowFreq", 300.0f }, { "highGain", -15.0f }, { "highFreq", 3500.0f }, { "mid2Gain", 6.0f }, { "mid2Freq", 1500.0f } });
    }
    else if (type == "delay")
    {
        add ("Slapback", { { "time", 110.0f }, { "feedback", 5.0f }, { "mix", 30.0f } });
        add ("Eighth Echo", { { "time", 250.0f }, { "feedback", 40.0f }, { "mix", 30.0f } });
        add ("Dotted Eighth", { { "time", 375.0f }, { "feedback", 45.0f }, { "mix", 30.0f } });
        add ("Long Wash", { { "time", 900.0f }, { "feedback", 70.0f }, { "mix", 40.0f } });
        add ("Doubler", { { "time", 30.0f }, { "feedback", 0.0f }, { "mix", 45.0f } });
    }
    else if (type == "reverb")
    {
        add ("Small Room", { { "size", 20.0f }, { "damping", 60.0f }, { "width", 80.0f }, { "mix", 18.0f } });
        add ("Plate", { { "size", 55.0f }, { "damping", 25.0f }, { "width", 100.0f }, { "mix", 25.0f } });
        add ("Hall", { { "size", 80.0f }, { "damping", 45.0f }, { "width", 100.0f }, { "mix", 30.0f } });
        add ("Dark Cave", { { "size", 90.0f }, { "damping", 90.0f }, { "width", 100.0f }, { "mix", 35.0f } });
        add ("Ambient Wash", { { "size", 100.0f }, { "damping", 30.0f }, { "width", 100.0f }, { "mix", 55.0f } });
    }
    else if (type == "drive")
    {
        add ("Warmth", { { "drive", 6.0f }, { "tone", 9000.0f }, { "mix", 60.0f } });
        add ("Crunch", { { "drive", 18.0f }, { "tone", 6000.0f }, { "mix", 100.0f } });
        add ("Fuzz", { { "drive", 32.0f }, { "tone", 4000.0f }, { "mix", 100.0f } });
        add ("Parallel Grit", { { "drive", 24.0f }, { "tone", 7000.0f }, { "mix", 35.0f } });
    }
    else if (type == "compressor")
    {
        add ("Gentle Glue", { { "threshold", -12.0f }, { "ratio", 2.0f }, { "attack", 30.0f }, { "release", 200.0f }, { "makeup", 2.0f } });
        add ("Vocal", { { "threshold", -20.0f }, { "ratio", 4.0f }, { "attack", 5.0f }, { "release", 120.0f }, { "makeup", 5.0f } });
        add ("Drum Punch", { { "threshold", -18.0f }, { "ratio", 6.0f }, { "attack", 25.0f }, { "release", 80.0f }, { "makeup", 4.0f } });
        add ("Squash", { { "threshold", -35.0f }, { "ratio", 12.0f }, { "attack", 1.0f }, { "release", 60.0f }, { "makeup", 12.0f } });
        add ("Limiter", { { "threshold", -6.0f }, { "ratio", 20.0f }, { "attack", 0.5f }, { "release", 50.0f }, { "makeup", 3.0f } });
    }
    else if (type == "tape")
    {
        add ("Subtle", { { "slam", 25.0f }, { "bump", 30.0f } });
        add ("Warm Tape", { { "slam", 60.0f }, { "bump", 60.0f } });
        add ("Saturated", { { "slam", 90.0f }, { "bump", 50.0f } });
        add ("Bass Bump", { { "slam", 40.0f }, { "bump", 95.0f } });
    }
    else if (type == "stonefirecomp")
    {
        add ("Gentle", { { "fireThreshold", 80.0f }, { "stoneThreshold", 80.0f }, { "ratio", 60.0f } });
        add ("Drum Bus", { { "fireThreshold", 60.0f }, { "fireAttack", 30.0f }, { "stoneThreshold", 65.0f }, { "stoneRelease", 40.0f }, { "ratio", 90.0f } });
        add ("Tame Highs", { { "fireThreshold", 45.0f }, { "fireAttack", 20.0f }, { "range", 65.0f } });
        add ("Heavy Lows", { { "stoneThreshold", 40.0f }, { "stoneGain", 65.0f }, { "range", 35.0f } });
    }
    else if (type == "baxandall")
    {
        add ("Smile", { { "treble", 4.0f }, { "bass", 5.0f } });
        add ("Bright", { { "treble", 6.0f } });
        add ("Warm", { { "treble", -4.0f }, { "bass", 3.0f } });
        add ("Thin", { { "bass", -8.0f }, { "treble", 2.0f } });
    }
    else if (type == "capacitor2")
    {
        add ("Soft Top", { { "lowpass", 70.0f } });
        add ("Band", { { "lowpass", 60.0f }, { "highpass", 30.0f } });
        add ("Telephone", { { "lowpass", 45.0f }, { "highpass", 50.0f }, { "nonlinear", 40.0f } });
        add ("Grit", { { "lowpass", 85.0f }, { "highpass", 10.0f }, { "nonlinear", 80.0f } });
    }
    else if (type == "channel9")
    {
        add ("Neve Warmth", { { "console", 0.0f }, { "drive", 40.0f } });
        add ("API Punch", { { "console", 1.0f }, { "drive", 50.0f } });
        add ("SSL Clean", { { "console", 2.0f }, { "drive", 25.0f } });
        add ("Teac Grit", { { "console", 3.0f }, { "drive", 70.0f }, { "output", 85.0f } });
        add ("Mackie Hot", { { "console", 4.0f }, { "drive", 80.0f }, { "output", 80.0f } });
    }
    else if (type == "debess")
    {
        add ("Light", { { "intensity", 30.0f }, { "depth", 40.0f } });
        add ("Vocal", { { "intensity", 55.0f }, { "sharpness", 55.0f }, { "depth", 60.0f } });
        add ("Heavy", { { "intensity", 85.0f }, { "sharpness", 65.0f }, { "depth", 80.0f } });
        add ("Listen", { { "intensity", 55.0f }, { "depth", 60.0f }, { "sense", 1.0f } });
    }
    else if (type == "galactic")
    {
        add ("Nebula", { { "replace", 30.0f }, { "brightness", 60.0f }, { "detune", 50.0f }, { "bigness", 100.0f }, { "mix", 50.0f } });
        add ("Dark Space", { { "replace", 20.0f }, { "brightness", 20.0f }, { "detune", 30.0f }, { "bigness", 100.0f }, { "mix", 45.0f } });
        add ("Shimmer", { { "replace", 60.0f }, { "brightness", 90.0f }, { "detune", 80.0f }, { "bigness", 70.0f }, { "mix", 40.0f } });
        add ("Small Cloud", { { "replace", 70.0f }, { "brightness", 50.0f }, { "detune", 40.0f }, { "bigness", 35.0f }, { "mix", 30.0f } });
    }
    else if (type == "pressure5")
    {
        add ("Glue", { { "pressure", 30.0f }, { "speed", 25.0f } });
        add ("Leveler", { { "pressure", 55.0f }, { "speed", 10.0f }, { "output", 60.0f } });
        add ("Pump", { { "pressure", 80.0f }, { "speed", 70.0f }, { "output", 65.0f } });
        add ("Parallel", { { "pressure", 90.0f }, { "speed", 40.0f }, { "output", 70.0f }, { "mix", 40.0f } });
    }
    else if (type == "srsly2")
    {
        add ("Wide", { { "space", 75.0f } });
        add ("Very Wide", { { "space", 95.0f }, { "center", 40.0f } });
        add ("Focus Center", { { "center", 75.0f }, { "space", 35.0f } });
        add ("Subtle", { { "space", 60.0f }, { "mix", 50.0f } });
    }
    else if (type == "verbity")
    {
        add ("Room", { { "bigness", 15.0f }, { "longness", 0.0f }, { "darkness", 30.0f }, { "wetness", 20.0f } });
        add ("Hall", { { "bigness", 60.0f }, { "longness", 40.0f }, { "darkness", 30.0f }, { "wetness", 30.0f } });
        add ("Dark Chamber", { { "bigness", 40.0f }, { "longness", 30.0f }, { "darkness", 80.0f }, { "wetness", 30.0f } });
        add ("Endless", { { "bigness", 100.0f }, { "longness", 90.0f }, { "darkness", 40.0f }, { "wetness", 45.0f } });
    }
    return presets;
}

float BuiltInEffects::getPresetValue (const Preset& preset, const EffectParameterSpec& spec)
{
    for (const auto& [id, value] : preset.values)
        if (id == spec.id)
            return value;
    return spec.defaultValue;
}

int BuiltInEffects::findPreset (const juce::ValueTree& effect)
{
    if (effect.hasProperty (TrackAudioIDs::preset))
        return effect.getProperty (TrackAudioIDs::preset);
    const auto type = effect.getProperty (TrackAudioIDs::effectType).toString();
    const auto specs = getParameters (type);
    const auto presets = getPresets (type);
    for (int p = 0; p < (int) presets.size(); ++p)
    {
        bool matches = true;
        for (const auto& spec : specs)
        {
            const float value = effect.getProperty (spec.id, spec.defaultValue);
            matches &= std::abs (value - getPresetValue (presets[(size_t) p], spec)) <= 1.0e-3f * juce::jmax (1.0f, spec.maximum - spec.minimum);
        }
        if (matches)
            return p;
    }
    return -1;
}

juce::String BuiltInEffects::getEqBandName (int band)
{
    static const juce::StringArray names { "Low", "Mid 1", "Mid 2", "High" };
    return names[band];
}

std::array<float, 6> BuiltInEffects::getEqBandCoefficients (int band, double sampleRate, float frequency, float q, float gainDb)
{
    using Coefficients = juce::dsp::IIR::ArrayCoefficients<float>;
    const float f = juce::jlimit (10.0f, (float) sampleRate * 0.49f, frequency);
    const float gain = juce::Decibels::decibelsToGain (gainDb);
    const float safeQ = juce::jmax (0.05f, q);
    if (band == 0)
        return Coefficients::makeLowShelf (sampleRate, f, safeQ, gain);
    if (band == numEqBands - 1)
        return Coefficients::makeHighShelf (sampleRate, f, safeQ, gain);
    return Coefficients::makePeakFilter (sampleRate, f, safeQ, gain);
}

double BuiltInEffects::getBiquadMagnitude (const std::array<float, 6>& c, double frequency, double sampleRate)
{
    const std::complex<double> z = std::polar (1.0, -juce::MathConstants<double>::twoPi * frequency / sampleRate);
    const auto numerator = (double) c[0] + (double) c[1] * z + (double) c[2] * z * z;
    const auto denominator = (double) c[3] + (double) c[4] * z + (double) c[5] * z * z;
    return std::abs (numerator / denominator);
}

namespace
{
    /** A view of the first numSamples of the first two channels of a buffer (no allocation). */
    juce::dsp::AudioBlock<float> stereoBlock (juce::AudioBuffer<float>& buffer, int numSamples)
    {
        return juce::dsp::AudioBlock<float> (buffer).getSubsetChannelBlock (0, (size_t) juce::jmin (2, buffer.getNumChannels()))
                                                    .getSubBlock (0, (size_t) numSamples);
    }

    class FilterEffect : public AudioEffectModule
    {
    public:
        void prepare (double sampleRate, int maximumBlockSize) override
        {
            filter.prepare ({ sampleRate, (juce::uint32) maximumBlockSize, 2 });
            filter.reset();
        }
        void process (juce::AudioBuffer<float>& buffer, int numSamples) override
        {
            const int mode = juce::roundToInt (getParameter (0));
            filter.setType (mode == 1 ? juce::dsp::StateVariableTPTFilterType::highpass
                          : mode == 2 ? juce::dsp::StateVariableTPTFilterType::bandpass : juce::dsp::StateVariableTPTFilterType::lowpass);
            filter.setCutoffFrequency (juce::jlimit (20.0f, 20000.0f, getParameter (1)));
            filter.setResonance (juce::jmax (0.1f, getParameter (2)));
            auto block = stereoBlock (buffer, numSamples);
            filter.process (juce::dsp::ProcessContextReplacing<float> (block));
        }
        void reset() override { filter.reset(); }
    private:
        juce::dsp::StateVariableTPTFilter<float> filter;
    };

    /** 4-band parametric EQ (BuiltInEffects::getEqBandCoefficients). The coefficients are recomputed when the
        parameters change (no allocation: the coefficient objects keep their size). */
    class EqEffect : public AudioEffectModule
    {
    public:
        EqEffect()
        {
            for (auto& filter : filters)
                filter.state = new juce::dsp::IIR::Coefficients<float> (1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f);
        }
        void prepare (double newSampleRate, int maximumBlockSize) override
        {
            sampleRate = newSampleRate;
            for (auto& filter : filters)
                filter.prepare ({ sampleRate, (juce::uint32) maximumBlockSize, 2 });
            lastValues.fill ({ -1.0f, -1.0f, -1.0f });
            reset();
        }
        void process (juce::AudioBuffer<float>& buffer, int numSamples) override
        {
            for (int b = 0; b < BuiltInEffects::numEqBands; ++b)
            {
                const std::array<float, 3> values { getParameter (b * 3), getParameter (b * 3 + 1), getParameter (b * 3 + 2) };
                if (values == lastValues[(size_t) b])
                    continue;
                lastValues[(size_t) b] = values;
                *filters[(size_t) b].state = BuiltInEffects::getEqBandCoefficients (b, sampleRate, values[0], values[2], values[1]);
            }
            auto block = stereoBlock (buffer, numSamples);
            for (auto& filter : filters)
                filter.process (juce::dsp::ProcessContextReplacing<float> (block));
        }
        void reset() override { for (auto& filter : filters) filter.reset(); }
    private:
        using Filter = juce::dsp::ProcessorDuplicator<juce::dsp::IIR::Filter<float>, juce::dsp::IIR::Coefficients<float>>;
        double sampleRate = 44100.0;
        std::array<Filter, BuiltInEffects::numEqBands> filters;
        std::array<std::array<float, 3>, BuiltInEffects::numEqBands> lastValues {};
    };

    class DelayEffect : public AudioEffectModule
    {
    public:
        // Changing the time crossfades from the old delay to the new one (instead of sweeping the read position, which
        // bends the pitch of the echoes while the knob turns)
        void prepare (double newSampleRate, int) override
        {
            sampleRate = newSampleRate;
            lines.setSize (2, (int) (sampleRate * 4.1) + 4);  // Up to 4 s (a bar at 60 BPM, with Sync)
            lines.clear();
            writePosition = 0;
            currentDelay = targetDelay = delayInSamples (timeInMilliseconds());
            fade = 1.0f;
        }
        void process (juce::AudioBuffer<float>& buffer, int numSamples) override
        {
            const int length = lines.getNumSamples();
            if (length < 4)
                return;
            const float feedback = juce::jlimit (0.0f, 0.95f, getParameter (1) * 0.01f);
            const float mix = juce::jlimit (0.0f, 1.0f, getParameter (2) * 0.01f);
            const double requested = delayInSamples (timeInMilliseconds());
            const int channels = juce::jmin (2, buffer.getNumChannels());
            const float fadeStep = 1.0f / (float) juce::jmax (1.0, sampleRate * 0.06);  // 60 ms crossfades
            for (int i = 0; i < numSamples; ++i)
            {
                // A new time: fade to it (after the current fade ends)
                if (fade >= 1.0f && std::abs (requested - targetDelay) >= 1.0)
                {
                    currentDelay = targetDelay;
                    targetDelay = requested;
                    fade = 0.0f;
                }
                for (int c = 0; c < channels; ++c)
                {
                    auto* line = lines.getWritePointer (c);
                    float delayed = read (line, length, fade >= 1.0f ? targetDelay : currentDelay);
                    if (fade < 1.0f)
                        delayed += fade * (read (line, length, targetDelay) - delayed);
                    auto* data = buffer.getWritePointer (c);
                    float toLine = data[i] + delayed * feedback;
                    if (std::abs (toLine) < 1.0e-15f)
                        toLine = 0.0f;  // No denormals in the feedback
                    line[writePosition] = juce::jlimit (-4.0f, 4.0f, toLine);
                    data[i] = data[i] * (1.0f - mix) + delayed * mix;
                }
                if (fade < 1.0f)
                    fade = juce::jmin (1.0f, fade + fadeStep);
                writePosition = (writePosition + 1) % length;
            }
        }
        void reset() override { lines.clear(); }
    private:
        // Time, or with Sync the rate at the session's tempo
        float timeInMilliseconds() const
        {
            return BuiltInEffects::getDelayMilliseconds (getParameter (0), getParameter (3), getParameter (4));
        }
        double delayInSamples (float milliseconds) const
        {
            return juce::jlimit (1.0, (double) lines.getNumSamples() - 3.0, (double) milliseconds * 0.001 * sampleRate);
        }
        float read (const float* line, int length, double delay) const
        {
            double position = (double) writePosition - delay;
            while (position < 0.0)
                position += (double) length;
            const int index = juce::jlimit (0, length - 1, (int) position);
            const float fraction = (float) (position - (double) index);
            return line[index] + fraction * (line[(index + 1) % length] - line[index]);
        }
        double sampleRate = 44100.0;
        juce::AudioBuffer<float> lines;
        int writePosition = 0;
        double currentDelay = 1.0, targetDelay = 1.0;
        float fade = 1.0f;
    };

    class ReverbEffect : public AudioEffectModule
    {
    public:
        void prepare (double sampleRate, int) override { reverb.setSampleRate (sampleRate); reverb.reset(); }
        void process (juce::AudioBuffer<float>& buffer, int numSamples) override
        {
            juce::Reverb::Parameters p;
            p.roomSize = getParameter (0) * 0.01f;
            p.damping = getParameter (1) * 0.01f;
            p.width = getParameter (2) * 0.01f;
            p.wetLevel = getParameter (3) * 0.01f;
            p.dryLevel = 1.0f - p.wetLevel * 0.5f;
            reverb.setParameters (p);
            if (buffer.getNumChannels() >= 2)
                reverb.processStereo (buffer.getWritePointer (0), buffer.getWritePointer (1), numSamples);
            else
                reverb.processMono (buffer.getWritePointer (0), numSamples);
        }
        void reset() override { reverb.reset(); }
    private:
        juce::Reverb reverb;
    };

    class DriveEffect : public AudioEffectModule
    {
    public:
        void prepare (double newSampleRate, int) override { sampleRate = newSampleRate; state = { 0.0f, 0.0f }; }
        void process (juce::AudioBuffer<float>& buffer, int numSamples) override
        {
            const float drive = juce::Decibels::decibelsToGain (getParameter (0));
            const float compensation = 1.0f / std::sqrt (drive);
            const float coefficient = 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi * getParameter (1) / (float) sampleRate);
            const float mix = getParameter (2) * 0.01f;
            for (int c = 0; c < juce::jmin (2, buffer.getNumChannels()); ++c)
            {
                auto* data = buffer.getWritePointer (c);
                for (int i = 0; i < numSamples; ++i)
                {
                    const float shaped = std::tanh (data[i] * drive) * compensation;
                    state[(size_t) c] += coefficient * (shaped - state[(size_t) c]);  // Tone: one pole low-pass
                    data[i] = data[i] * (1.0f - mix) + state[(size_t) c] * mix;
                }
            }
        }
        void reset() override { state = { 0.0f, 0.0f }; }
    private:
        double sampleRate = 44100.0;
        std::array<float, 2> state { 0.0f, 0.0f };
    };

    class CompressorEffect : public AudioEffectModule
    {
    public:
        void prepare (double sampleRate, int maximumBlockSize) override
        {
            compressor.prepare ({ sampleRate, (juce::uint32) maximumBlockSize, 2 });
            compressor.reset();
        }
        void process (juce::AudioBuffer<float>& buffer, int numSamples) override
        {
            compressor.setThreshold (getParameter (0));
            compressor.setRatio (juce::jmax (1.0f, getParameter (1)));
            compressor.setAttack (getParameter (2));
            compressor.setRelease (getParameter (3));
            auto block = stereoBlock (buffer, numSamples);
            compressor.process (juce::dsp::ProcessContextReplacing<float> (block));
            block.multiplyBy (juce::Decibels::decibelsToGain (getParameter (4)));
        }
        void reset() override { compressor.reset(); }
    private:
        juce::dsp::Compressor<float> compressor;
    };

   #if SHEPHERD_AIRWINDOWS
    template <typename Processor>
    class AirwindowsEffect : public AudioEffectModule
    {
    public:
        explicit AirwindowsEffect (const juce::String& type)
        {
            const auto specs = BuiltInEffects::getParameters (type);
            jassert (specs.size() == parameterScales.size());
            for (size_t i = 0; i < parameterScales.size(); ++i)
            {
                parameterMinima[i] = specs[i].minimum;
                parameterScales[i] = 1.0f / (specs[i].maximum - specs[i].minimum);
            }
        }

        void prepare (double newSampleRate, int) override
        {
            sampleRate = newSampleRate;
            reset();
        }

        void process (juce::AudioBuffer<float>& buffer, int numSamples) override
        {
            jassert (buffer.getNumChannels() == 2);
            typename Processor::Parameters controls {};
            for (size_t i = 0; i < controls.size(); ++i)
                controls[i] = (getParameter ((int) i) - parameterMinima[i]) * parameterScales[i];

            processor.process (buffer.getWritePointer (0), buffer.getWritePointer (1), numSamples, sampleRate, controls);
        }

        void reset() override
        {
            // Initialise reverb delay lines in place, without a large temporary on the stack.
            processor.~Processor();
            ::new (&processor) Processor();
        }

    private:
        Processor processor;
        typename Processor::Parameters parameterMinima {}, parameterScales {};
        double sampleRate = 44100.0;
    };

   #endif

    /** The master bus's limiter: the peaks of both channels (linked) are kept under the threshold, with a fast attack
        (0.5 ms) and the release; what still goes over (the attack) is clipped. gainReduction is the block's largest
        reduction (dB). */
    class LimiterEffect : public AudioEffectModule
    {
    public:
        void prepare (double newSampleRate, int) override { sampleRate = newSampleRate; reset(); }
        void reset() override { envelope = 1.0f; }
        void process (juce::AudioBuffer<float>& buffer, int numSamples) override
        {
            const float threshold = juce::Decibels::decibelsToGain (getParameter (0));
            const float attack = 1.0f - std::exp (-1.0f / (float) (sampleRate * 0.0005));
            const float release = 1.0f - std::exp (-1.0f / (float) (sampleRate * juce::jmax (1.0f, getParameter (1)) * 0.001));
            const int channels = juce::jmin (2, buffer.getNumChannels());
            float lowest = 1.0f;
            for (int i = 0; i < numSamples; ++i)
            {
                float peak = 0.0f;
                for (int c = 0; c < channels; ++c)
                    peak = juce::jmax (peak, std::abs (buffer.getSample (c, i)));
                const float target = peak > threshold ? threshold / peak : 1.0f;
                envelope += (target - envelope) * (target < envelope ? attack : release);
                lowest = juce::jmin (lowest, envelope);
                for (int c = 0; c < channels; ++c)
                {
                    auto* data = buffer.getWritePointer (c);
                    data[i] = juce::jlimit (-threshold, threshold, data[i] * envelope);
                }
            }
            gainReduction = -juce::Decibels::gainToDecibels (lowest, -60.0f);
        }
        float gainReduction = 0.0f;
    private:
        double sampleRate = 44100.0;
        float envelope = 1.0f;
    };

    std::unique_ptr<AudioEffectModule> createBuiltInEffect (const juce::String& type)
    {
        if (MidiEffects::isMidiType (type)) return MidiEffects::create (type);
        if (type == "filter") return std::make_unique<FilterEffect>();
        if (type == "eq") return std::make_unique<EqEffect>();
        if (type == "delay") return std::make_unique<DelayEffect>();
        if (type == "reverb") return std::make_unique<ReverbEffect>();
        if (type == "drive") return std::make_unique<DriveEffect>();
        if (type == "compressor") return std::make_unique<CompressorEffect>();
       #if SHEPHERD_AIRWINDOWS
        if (type == "tape") return std::make_unique<AirwindowsEffect<airwindows::Tape>> (type);
        if (type == "stonefirecomp") return std::make_unique<AirwindowsEffect<airwindows::StoneFireComp>> (type);
        if (type == "baxandall") return std::make_unique<AirwindowsEffect<airwindows::Baxandall>> (type);
        if (type == "capacitor2") return std::make_unique<AirwindowsEffect<airwindows::Capacitor2>> (type);
        if (type == "channel9") return std::make_unique<AirwindowsEffect<airwindows::Channel9>> (type);
        if (type == "debess") return std::make_unique<AirwindowsEffect<airwindows::DeBess>> (type);
        if (type == "galactic") return std::make_unique<AirwindowsEffect<airwindows::Galactic>> (type);
        if (type == "pressure5") return std::make_unique<AirwindowsEffect<airwindows::Pressure5>> (type);
        if (type == "srsly2") return std::make_unique<AirwindowsEffect<airwindows::Srsly2>> (type);
        if (type == "verbity") return std::make_unique<AirwindowsEffect<airwindows::Verbity>> (type);
       #endif
        return {};
    }

    /** "1-2" -> (0, 1), "3" -> (2, 2), anything else -> none. */
    std::pair<int, int> parseChannels (const juce::String& text)
    {
        if (text.isEmpty() || text == "none")
            return { -1, -1 };
        const auto first = text.upToFirstOccurrenceOf ("-", false, false).getIntValue() - 1;
        const auto second = text.contains ("-") ? text.fromFirstOccurrenceOf ("-", false, false).getIntValue() - 1 : first;
        if (first < 0 || second < 0)
            return { -1, -1 };
        return { first, second };
    }

    void preparePlugin (PluginSlot& slot, double sampleRate, int blockSize)
    {
        auto& plugin = *slot.instance;
        plugin.setRateAndBufferSizeDetails (sampleRate, blockSize);
        plugin.prepareToPlay (sampleRate, blockSize);
        slot.scratch.setSize (juce::jmax (2, plugin.getTotalNumInputChannels(), plugin.getTotalNumOutputChannels()), blockSize, false, true, false);
        slot.emptyMidi.ensureSize (2048);
    }

    /** A view of the first numSamples of a buffer (no allocation). */
    juce::AudioBuffer<float> viewOf (juce::AudioBuffer<float>& buffer, int numSamples)
    {
        return juce::AudioBuffer<float> (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), numSamples);
    }
}

//==============================================================================

/** The audio recorded by a clip of an audio track, in chunks (added on the message thread, holding the engine lock),
    with the clip's beats of each block. */
struct TrackAudioEngine::AudioTake
{
    static constexpr int chunkSize = 1 << 18;  // ~6 s at 44.1 kHz
    struct Segment { double beatStart = 0.0, beatLength = 0.0; int offset = 0, count = 0; float peak = 0.0f; };

    AudioTake()
    {
        chunks.push_back (std::make_unique<juce::AudioBuffer<float>> (2, chunkSize));
        segments.reserve (4096);
    }
    int capacity() const { return (int) chunks.size() * chunkSize; }

    // Audio thread (and the message thread, holding the engine lock)
    const Clip* clip = nullptr;   // The clip that recorded it (bound on its first block)
    std::vector<std::unique_ptr<juce::AudioBuffer<float>>> chunks;
    std::vector<Segment> segments;
    int written = 0;
    std::atomic<bool> recording { false };

    // Message thread, once the take is finished
    int trackIndex = 0;
    juce::ValueTree clipState;
    double sampleRate = 44100.0;
    int latencySamples = 0;
    bool overdub = false;
    double finishedAt = 0.0;
};

struct TrackAudioEngine::TrackRender
{
    struct Effect
    {
        std::shared_ptr<AudioEffectModule> builtIn;
        std::shared_ptr<PluginSlot> plugin;
    };

    // Set while holding the engine lock
    int trackIndex = 0;
    bool usePlugin = false, useAudio = false;
    std::shared_ptr<PluginSlot> instrument;
    std::shared_ptr<AudioTake> take;  // Audio tracks: where the input is recorded (swapped for a new one when a take ends)
    std::atomic<float> inputPeak { 0.0f };  // Audio tracks: the peak of the input since the UI read it
    std::vector<Effect> effects;
    std::pair<int, int> inputChannels { -1, -1 };
    int inputTrack = -1;  // Audio tracks that record another track: its index (and then inputChannels are not used)
    std::shared_ptr<juce::AudioBuffer<float>> tap;  // Tracks that other tracks record: the block after the effects

    // MPE for the instrument plugin (audio thread, but instrumentMpe)
    std::atomic<bool> instrumentMpe { false };
    MpeConverter mpe;
    juce::MidiBuffer mpeMidi;
    const void* mpeInstrument = nullptr;  // The plugin that got the MPE configuration (a new one gets it again)

    TrackRender() { mpeMidi.ensureSize (8192); }

    std::atomic<float> gain { 1.0f }, pan { 0.0f };
    std::atomic<bool> mute { false }, solo { false };
    juce::SmoothedValue<float> smoothedLeft { 1.0f }, smoothedRight { 1.0f };  // Gain, pan and mute of each channel
    std::atomic<float> peakLeft { 0.0f }, peakRight { 0.0f };
    std::atomic<float> followLevel { 0.0f };  // RMS of its last block after its effects (audio followers)

    // MIDI effects (audio thread): the notes playing after them, stopped when the chain changes
    juce::uint64 midiChainSignature = 0;
    std::array<std::bitset<128>, 16> midiSounding;

    // Modulators (Modulators.h): their types and parameters (set on the message thread), what they play and the notes
    // held (audio thread), their values and steps (for the UI) and their targets (set holding the lock)
    std::array<std::atomic<int>, Modulators::numSlots> modulatorType { -1, -1, -1, -1 };
    std::array<std::array<std::atomic<float>, Modulators::maxParameters>, Modulators::numSlots> modulatorParameters {};
    std::array<Modulators::Runtime, Modulators::numSlots> modulatorRuntime;
    std::array<std::atomic<float>, Modulators::numSlots> modulatorOutput {};
    std::array<std::atomic<int>, Modulators::numSlots> modulatorStep {};
    std::array<std::bitset<128>, 16> notesHeld;
    std::vector<std::shared_ptr<ModTarget>> modTargets;
    juce::String modulatorsText, modulationKeys;  // The property they were made from (message thread)
};

/** A parameter that modulators move (one per parameter, with the depth of each modulator). */
struct TrackAudioEngine::ModTarget
{
    enum class Kind { builtIn, plugin, cc, onOff };
    Kind kind = Kind::builtIn;
    juce::String controller;  // Of its track (the track whose render has it)
    // The modulators that move it: their track (this one or another) and slot, and their depth; their offsets add up
    struct Source { int track = 0, slot = 0; std::atomic<float> depth { 0.0f }; };
    std::vector<std::unique_ptr<Source>> sources;  // (Made in rebuild; the audio thread reads them)
    Source* findSource (int track, int slot) const
    {
        for (const auto& source : sources)
            if (source->track == track && source->slot == slot)
                return source.get();
        return nullptr;
    }
    // An effect's on/off: on when its own state (not bypassed) and the modulation are above the middle
    // Built-in effects: the module and the parameter's index, range and choices
    std::shared_ptr<AudioEffectModule> module;
    int index = 0, numChoices = 0;
    juce::NormalisableRange<float> range;
    // Plugins: the plugin and the parameter's index, the offset the modulators give it (audio thread) and the value
    // written last (message thread: plugins' parameters are set there, see applyPluginModulation)
    std::shared_ptr<PluginSlot> slot;
    std::atomic<float> offset { 0.0f };
    float written = -1.0f;
    // CCs of the track's device: the number, the device's channel and the value sent last (audio thread)
    int cc = 0, channel = 1, lastCc = -1;
    std::atomic<float> base { -1.0f };   // Plugins and CCs: the parameter's own value (0..1; -1: not known yet)
    std::atomic<float> shown { -1.0f };  // The modulated value (0..1), for the UI

    juce::AudioProcessorParameter* getPluginParameter() const
    {
        if (slot == nullptr || slot->instance == nullptr)
            return nullptr;
        const auto& parameters = slot->instance->getParameters();
        return juce::isPositiveAndBelow (index, parameters.size()) ? parameters[index] : nullptr;
    }
};

//==============================================================================

TrackAudioEngine::TrackAudioEngine (Sequencer& sequencerToUse, juce::AudioDeviceManager& deviceManagerToUse)
    : sequencer (sequencerToUse), deviceManager (deviceManagerToUse)
{
    masterEq = createBuiltInEffect ("eq");
    masterLimiter = std::make_unique<LimiterEffect>();
    updateMasterEffects();
    juce::addDefaultFormatsToManager (formatManager);
    scanPlugins();
    state = sequencer.getState();
    state.addListener (this);
    // Undo/redo changed the settings: the built-in effects take their parameters again
    sequencer.onSessionRestored = [this]
    {
        builtInEffects.clear();
        rebuild();
    };
    rebuild();
    sequencer.processMidiEffects = [this] (int trackIndex, juce::MidiBuffer& midi, const MidiEffectContext& context) { processTrackMidi (trackIndex, midi, context); };
    sequencer.afterMidiEffects = [this] { applyModulation(); };
    startTimerHz (50);  // Parameter automation (the rest every 5th tick)
    deviceManager.addChangeListener (this);  // The AUDIO_DEVICE node follows the audio device
    updateAudioDeviceNode();
    sequencer.setAudioActionHandler ([this] (const juce::String& action, const juce::StringArray& parameters, ActionCompletion onFinished)
    {
        return performAction (action, parameters, std::move (onFinished));
    });
    setUpSessionRecorder();
}

void TrackAudioEngine::setUpSessionRecorder()
{
    // Its folder (default: "recordings" in the session's folder, or in the data location for a session not saved yet)
    // and multitrack, from the settings file
    sessionRecorder.getDefaultFolder = [this]
    {
        return sequencer.getSessionFile() != juce::File() ? sequencer.getSessionRecordingsFolder()
                                                          : sequencer.getDataLocation().getChildFile ("recordings");
    };
    const auto folder = sequencer.getStringPropertyFromSettingsFile ("sessionRecordingFolder");
    if (folder.isNotEmpty() && juce::File::isAbsolutePath (folder))
        sessionRecorder.setFolder (juce::File (folder));
    sessionRecorder.setMultitrack (sequencer.getIntPropertyFromSettingsFile ("sessionRecordingMultitrack") == 1);
    sessionRecorder.getSessionName = [this]
    {
        return sequencer.getState().getChildWithName (ShepherdIDs::SESSION).getProperty (ShepherdIDs::name).toString();
    };
    sessionRecorder.getTrackNames = [this]
    {
        juce::StringArray names;
        for (const auto& child : sequencer.getState().getChildWithName (ShepherdIDs::SESSION))
            if (child.hasType (ShepherdIDs::TRACK))
                names.add (child.getProperty (ShepherdIDs::name).toString());
        return names;
    };
    sessionRecorder.onMessage = [this] (const juce::String& message)
    {
        updateRecordingNode();
        if (onMessage != nullptr)
            onMessage (message);
    };
    sessionRecorder.onStatusChanged = [this] { updateRecordingNode(); };
    sequencer.onSessionFileChanged = [this] { updateRecordingNode(); };  // Its default folder is the session's
    updateRecordingNode();
}

void TrackAudioEngine::updateRecordingNode()
{
    const auto status = sessionRecorder.getStatus();
    sequencer.setInfoNodeProperty (ShepherdIDs::RECORDING, "status", status == SessionRecorder::Status::recording ? "recording"
                                                                     : status == SessionRecorder::Status::armed ? "armed" : "off");
    sequencer.setInfoNodeProperty (ShepherdIDs::RECORDING, "folder", sessionRecorder.getFolder().getFullPathName());
    sequencer.setInfoNodeProperty (ShepherdIDs::RECORDING, "multitrack", sessionRecorder.isMultitrack());
    juce::Array<juce::var> files;
    for (const auto& file : sessionRecorder.getLastFiles())
        files.add (file.getFullPathName());
    sequencer.setInfoNodeProperty (ShepherdIDs::RECORDING, "lastFiles", files);
}

TrackAudioEngine::~TrackAudioEngine()
{
    stopTimer();
    {
        const juce::ScopedLock engineLock (ShepherdHelpers::getEngineLock());
        sequencer.processMidiEffects = nullptr;
    }
    deviceManager.removeChangeListener (this);
    sequencer.setAudioActionHandler (nullptr);
    for (auto& completion : pendingCompletions)
        completion.onFinished (ActionResult::fail ("The audio engine was closed"));
    pendingCompletions.clear();
    audioLoader.removeAllJobs (true, 10000);
    state.removeListener (this);
    sequencer.onSessionRestored = nullptr;
    sequencer.onSessionFileChanged = nullptr;
    std::vector<std::shared_ptr<TrackRender>> old;
    {
        const juce::ScopedLock engineLock (ShepherdHelpers::getEngineLock());
        std::swap (old, renderTracks);
    }
    old.clear();
    renderTracksByUuid.clear();
    pluginSlots.clear();
}

void TrackAudioEngine::scanPlugins()
{
    // Audio Units (also AUv3 on iOS): the identifiers of the installed components, described without instantiating
    // them (instantiating each one would be slow, and AUv3s can't be created synchronously on the message thread)
    instrumentPlugins = BundledInstruments::descriptions();
    effectPlugins.clear();
   #if SHEPHERD_CA72
    instrumentPlugins.push_back (LadderSynth::description());
   #endif
    for (auto* format : formatManager.getFormats())
    {
        if (format->getName() != "AudioUnit")
            continue;
        // true: also the plugins that must be instantiated asynchronously, i.e. all AUv3s (loadPlugin creates them
        // asynchronously)
        for (const auto& identifier : format->searchPathsForPlugins ({}, true, true))
        {
            juce::PluginDescription description;
            description.fileOrIdentifier = identifier;
            description.pluginFormatName = format->getName();
            const auto fullName = format->getNameOfPluginFromIdentifier (identifier);
            description.manufacturerName = fullName.containsChar (':') ? fullName.upToFirstOccurrenceOf (":", false, false).trim() : juce::String();
            description.name = description.descriptiveName = fullName.containsChar (':') ? fullName.fromFirstOccurrenceOf (":", false, false).trim() : fullName;
            const auto type = identifier.fromFirstOccurrenceOf ("/", false, false).substring (0, 4);
            description.isInstrument = type == "aumu";
            if (type == "aumu")
                instrumentPlugins.push_back (description);
            else if (type == "aufx" || type == "aumf")
                effectPlugins.push_back (description);
        }
    }
    auto byName = [] (const juce::PluginDescription& a, const juce::PluginDescription& b)
    {
        return (a.manufacturerName + a.name).compareIgnoreCase (b.manufacturerName + b.name) < 0;
    };
    std::sort (instrumentPlugins.begin(), instrumentPlugins.end(), byName);
    std::sort (effectPlugins.begin(), effectPlugins.end(), byName);
    updatePluginsNode();
}

//==============================================================================
// Audio thread

void TrackAudioEngine::prepareToPlay (int samplesPerBlockExpected, double sampleRate)
{
    // Called by the audio device when it starts (holding the engine lock)
    currentSampleRate = sampleRate;
    currentBlockSize = juce::jmax (samplesPerBlockExpected, 2048);
    inputCopy.setSize (32, currentBlockSize, false, true, false);
    trackBuffer.setSize (2, currentBlockSize, false, true, false);
    smoothedMasterGain.reset (sampleRate, 0.05);
    masterGains.assign ((size_t) currentBlockSize, 1.0f);
    masterExtras.setSize (2, currentBlockSize, false, true, false);
    masterEq->prepare (sampleRate, currentBlockSize);
    masterLimiter->prepare (sampleRate, currentBlockSize);
    sessionRecorder.prepare (sampleRate, currentBlockSize);
    for (auto& track : renderTracks)
    {
        if (track->tap != nullptr)
            track->tap->setSize (2, currentBlockSize, false, true, false);
        track->smoothedLeft.reset (sampleRate, 0.05);
        track->smoothedRight.reset (sampleRate, 0.05);
        if (track->instrument != nullptr && track->instrument->instance != nullptr)
            preparePlugin (*track->instrument, sampleRate, currentBlockSize);
        for (auto& effect : track->effects)
        {
            if (effect.builtIn != nullptr)
                effect.builtIn->prepare (sampleRate, currentBlockSize);
            if (effect.plugin != nullptr && effect.plugin->instance != nullptr)
                preparePlugin (*effect.plugin, sampleRate, currentBlockSize);
        }
    }
}

void TrackAudioEngine::releaseResources()
{
    for (auto& slot : pluginSlots)
        if (slot.second->instance != nullptr)
            slot.second->instance->releaseResources();
}

void TrackAudioEngine::processTrackMidi (int trackIndex, juce::MidiBuffer& midi, const MidiEffectContext& context)
{
    if (! juce::isPositiveAndBelow (trackIndex, (int) renderTracks.size()))
        return;
    auto& track = *renderTracks[(size_t) trackIndex];
    // The modulators, after the MIDI effects (their notes are what the track plays)
    struct ModulatorsAfter
    {
        TrackAudioEngine& engine; TrackRender& track; juce::MidiBuffer& midi; const MidiEffectContext& context;
        ~ModulatorsAfter() { engine.processModulators (track, midi, context); }
    } modulatorsAfter { *this, track, midi, context };
    if (track.useAudio)
        return;
    // The chain changed (an effect added, removed, moved, bypassed): the notes its effects play stop, and they start again
    juce::uint64 signature = 0;
    for (const auto& effect : track.effects)
        if (effect.builtIn != nullptr && effect.builtIn->isMidi())
            signature = signature * 31 + (juce::uint64) (juce::pointer_sized_uint) effect.builtIn.get() * 2 + (effect.builtIn->isOff() ? 1 : 0);
    if (signature != track.midiChainSignature)
    {
        track.midiChainSignature = signature;
        for (int channel = 0; channel < 16; ++channel)
            for (int note = 0; note < 128; ++note)
                if (track.midiSounding[(size_t) channel][(size_t) note])
                    midi.addEvent (juce::MidiMessage::noteOff (channel + 1, note), 0);
        for (auto& channel : track.midiSounding)
            channel.reset();
        for (const auto& effect : track.effects)
            if (effect.builtIn != nullptr && effect.builtIn->isMidi())
                effect.builtIn->reset();
    }
    if (signature == 0)
        return;  // No MIDI effects: nothing to follow
    for (const auto& effect : track.effects)
        if (effect.builtIn != nullptr && effect.builtIn->isMidi() && ! effect.builtIn->isOff())
            effect.builtIn->processMidi (midi, context);
    for (const auto metadata : midi)
    {
        const auto message = metadata.getMessage();
        if (message.isNoteOnOrOff() && juce::isPositiveAndBelow (message.getChannel() - 1, 16))
            track.midiSounding[(size_t) message.getChannel() - 1][(size_t) message.getNoteNumber()] = message.isNoteOn();
    }
}

void TrackAudioEngine::process (juce::AudioBuffer<float>& buffer, int startSample, int numSamples, int numInputChannels)
{
    const juce::ScopedNoDenormals noDenormals;
    if (numSamples > trackBuffer.getNumSamples() || currentSampleRate <= 0.0)
    {
        buffer.clear (startSample, numSamples);
        return;
    }

    // Keep the audio input, then clear the output
    const int inputs = juce::jmin (numInputChannels, buffer.getNumChannels(), inputCopy.getNumChannels());
    for (int c = 0; c < inputs; ++c)
        inputCopy.copyFrom (c, 0, buffer, c, startSample, numSamples);
    buffer.clear (startSample, numSamples);
    const int outputs = juce::jmin (2, buffer.getNumChannels());
    const bool recordingSession = sessionRecorder.beginBlock (sequencer.isTransportPlaying());
    bool anySolo = false;
    for (auto& track : renderTracks)
        anySolo = anySolo || track->solo.load();

    for (auto& track : renderTracks)
    {
        trackBuffer.clear (0, numSamples);
        auto* midi = sequencer.getTrackLastSliceMidiBuffer (track->trackIndex);

        // Source
        if (track->usePlugin)
        {
            auto* slot = track->instrument.get();
            if (slot != nullptr && slot->instance != nullptr && midi != nullptr && numSamples <= slot->scratch.getNumSamples())
            {
                auto scratch = viewOf (slot->scratch, numSamples);
                scratch.clear();
                // The notes as MPE, if the plugin takes MPE (and the MPE configuration when it changes)
                track->mpeMidi.clear();
                if (slot != track->mpeInstrument)
                {
                    track->mpe.forceReconfiguration();
                    track->mpeInstrument = slot;
                }
                // (always converted: the note expression that standard MIDI can't take is dropped)
                track->mpe.update (track->instrumentMpe.load(), false, MpeConverter::maxMemberChannels, track->mpeMidi);
                track->mpe.convert (*midi, track->mpeMidi);
                slot->instance->processBlock (scratch, track->mpeMidi);
                const int pluginOutputs = juce::jmax (1, slot->instance->getTotalNumOutputChannels());
                trackBuffer.copyFrom (0, 0, scratch, 0, 0, numSamples);
                trackBuffer.copyFrom (1, 0, scratch, juce::jmin (1, pluginOutputs - 1), 0, numSamples);
            }
        }
        else if (track->useAudio)
        {
            // The clip's audio, and its input recorded (if the clip records)
            // (another track's audio is recorded after all the tracks have played: see below)
            if (auto* clip = sequencer.getTrackPlayingClip (track->trackIndex))
            {
                juce::Range<double> slice;
                double clipLength = 0.0;
                if (clip->audioPlayback != nullptr && clip->getLastSliceInClip (slice, clipLength) && slice.getLength() > 0.0)
                    clip->audioPlayback->render (trackBuffer, slice, clipLength, numSamples, currentSampleRate);
            }
            if (track->inputTrack < 0)
                recordTrackInput (*track, inputCopy, track->inputChannels, inputs, numSamples);
        }
        else
        {
            const auto [left, right] = track->inputChannels;
            if (left >= 0 && left < inputs)
                trackBuffer.copyFrom (0, 0, inputCopy, left, 0, numSamples);
            if (right >= 0 && right < inputs)
                trackBuffer.copyFrom (1, 0, inputCopy, right, 0, numSamples);
        }

        // Frozen clips: the audio of the instrument (before the effects) is recorded while freezing, and played back
        // when the clip is frozen
        if (auto* clip = sequencer.getTrackPlayingClip (track->trackIndex))
        {
            juce::Range<double> slice;
            double clipLength = 0.0;
            if (clip->getLastSliceInClip (slice, clipLength) && slice.getLength() > 0.0)
            {
                for (auto& job : freezeJobs)
                    if (job->clip == clip && ! job->done.load())
                        recordFreeze (*job, trackBuffer, slice, clipLength, numSamples);
                if (clip->frozenAudio != nullptr)
                    addFrozenAudio (*clip->frozenAudio, trackBuffer, slice, clipLength, numSamples);
            }
        }

        // Effects
        for (auto& effect : track->effects)
        {
            if (effect.builtIn != nullptr && effect.builtIn->isMidi())
                continue;  // Processed in processTrackMidi
            if (effect.builtIn != nullptr)
            {
                const float rms = juce::jmax (trackBuffer.getRMSLevel (0, 0, numSamples), trackBuffer.getRMSLevel (1, 0, numSamples));
                effect.builtIn->inputLevelDb.store (juce::Decibels::gainToDecibels (rms, -100.0f));
                if (! effect.builtIn->isOff())
                    effect.builtIn->process (trackBuffer, numSamples);
            }
            else if (auto* slot = effect.plugin.get())
            {
                if (slot->instance == nullptr || slot->isOff() || numSamples > slot->scratch.getNumSamples())
                    continue;
                auto scratch = viewOf (slot->scratch, numSamples);
                scratch.clear();
                for (int c = 0; c < 2; ++c)
                    scratch.copyFrom (c, 0, trackBuffer, c, 0, numSamples);
                slot->emptyMidi.clear();
                slot->instance->processBlock (scratch, slot->emptyMidi);
                const int pluginOutputs = juce::jmax (1, slot->instance->getTotalNumOutputChannels());
                trackBuffer.copyFrom (0, 0, scratch, 0, 0, numSamples);
                trackBuffer.copyFrom (1, 0, scratch, juce::jmin (1, pluginOutputs - 1), 0, numSamples);
            }
        }

        // What other tracks record from this one: after its effects, before its gain, pan and mute
        if (track->tap != nullptr && numSamples <= track->tap->getNumSamples())
            for (int c = 0; c < 2; ++c)
                track->tap->copyFrom (c, 0, trackBuffer, c, 0, numSamples);

        // Its level after the effects (before the gain), for the audio followers
        track->followLevel.store (juce::jmax (trackBuffer.getRMSLevel (0, 0, numSamples), trackBuffer.getRMSLevel (1, 0, numSamples)));

        // Gain, pan (balance), mute and solo, level and mix
        const bool audible = ! track->mute.load() && (! anySolo || track->solo.load());
        const float gain = audible ? track->gain.load() : 0.0f, pan = juce::jlimit (-1.0f, 1.0f, track->pan.load());
        track->smoothedLeft.setTargetValue (gain * (pan > 0.0f ? 1.0f - pan : 1.0f));
        track->smoothedRight.setTargetValue (gain * (pan < 0.0f ? 1.0f + pan : 1.0f));
        int c = 0;
        for (auto* smoothed : { &track->smoothedLeft, &track->smoothedRight })
        {
            if (smoothed->isSmoothing())
                smoothed->applyGain (trackBuffer.getWritePointer (c), numSamples);
            else
                trackBuffer.applyGain (c, 0, numSamples, smoothed->getTargetValue());
            ++c;
        }
        const float left = trackBuffer.getMagnitude (0, 0, numSamples), right = trackBuffer.getMagnitude (1, 0, numSamples);
        if (left > track->peakLeft.load()) track->peakLeft.store (left);
        if (right > track->peakRight.load()) track->peakRight.store (right);
        if (recordingSession)
            sessionRecorder.addTrack (track->trackIndex, trackBuffer, numSamples);
        for (int c = 0; c < outputs; ++c)
            buffer.addFrom (c, startSample, trackBuffer, outputs == 1 ? 0 : c, 0, numSamples);
    }
    // Audio tracks that record another track (it has played now, whatever the order of the tracks: the input is
    // never heard, so a track can't feed back into what it records)
    for (auto& track : renderTracks)
    {
        if (! track->useAudio || track->inputTrack < 0)
            continue;
        if (track->inputTrack < (int) renderTracks.size() && renderTracks[(size_t) track->inputTrack]->tap != nullptr
            && numSamples <= renderTracks[(size_t) track->inputTrack]->tap->getNumSamples())
            recordTrackInput (*track, *renderTracks[(size_t) track->inputTrack]->tap, { 0, 1 }, 2, numSamples);
    }

    // The master bus, on the tracks' mix: EQ, volume and limiter
    {
        juce::AudioBuffer<float> mix (buffer.getArrayOfWritePointers(), outputs, startSample, numSamples);
        if (masterEqOn.load())
            masterEq->process (mix, numSamples);
        smoothedMasterGain.setTargetValue (masterGain.load());
        for (int i = 0; i < numSamples; ++i)
            masterGains[(size_t) i] = smoothedMasterGain.getNextValue();
        for (int ch = 0; ch < outputs; ++ch)
            juce::FloatVectorOperations::multiply (mix.getWritePointer (ch), masterGains.data(), numSamples);
        if (masterLimiterOn.load())
        {
            masterLimiter->process (mix, numSamples);
            const float reduction = static_cast<LimiterEffect*> (masterLimiter.get())->gainReduction;
            if (reduction > limiterReduction.load())
                limiterReduction.store (reduction);
        }
    }

    // The session recording: the mix after the master bus (not the metronome or the preview)
    if (recordingSession)
    {
        sessionRecorder.addMix (buffer, startSample, numSamples, outputs, 1.0f);
        sessionRecorder.endBlock (numSamples);
    }

    // The metronome and the preview, with the master volume (not the EQ or the limiter)
    masterExtras.clear (0, numSamples);
    // Metronome: a click for each tick of the sequencer's metronome (its MIDI notes; the high one is above 72)
    int position = 0;
    for (const auto metadata : sequencer.getLastSliceMetronomeMidiBuffer())
    {
        const auto message = metadata.getMessage();
        if (! message.isNoteOn())
            continue;
        const int tickPosition = juce::jlimit (0, numSamples, metadata.samplePosition);
        metronomeClick.render (masterExtras, position, tickPosition - position, outputs, metronomeGain.load());
        position = tickPosition;
        metronomeClick.start (message.getNoteNumber() > 72, currentSampleRate);
    }
    metronomeClick.render (masterExtras, position, numSamples - position, outputs, metronomeGain.load());

    // The preview (resampled to the output's rate)
    if (preview != nullptr && previewPlaying.load())
    {
        const auto& audio = *preview;
        const int length = audio.getNumSamples();
        const double step = previewRate / currentSampleRate;
        for (int i = 0; i < numSamples; ++i, previewPosition += step)
        {
            const int index = (int) previewPosition;
            if (index + 1 >= length)
            {
                previewPlaying.store (false);
                break;
            }
            const float fraction = (float) (previewPosition - index);
            for (int c = 0; c < outputs; ++c)
            {
                const auto* in = audio.getReadPointer (juce::jmin (c, audio.getNumChannels() - 1));
                masterExtras.getWritePointer (c)[i] += in[index] + fraction * (in[index + 1] - in[index]);
            }
        }
    }
    for (int ch = 0; ch < outputs; ++ch)
        juce::FloatVectorOperations::addWithMultiply (buffer.getWritePointer (ch, startSample), masterExtras.getReadPointer (ch), masterGains.data(), numSamples);

    // Master level
    const float masterLeft = buffer.getMagnitude (0, startSample, numSamples);
    const float masterRight = buffer.getMagnitude (outputs > 1 ? 1 : 0, startSample, numSamples);
    if (masterLeft > masterPeakLeft.load()) masterPeakLeft.store (masterLeft);
    if (masterRight > masterPeakRight.load()) masterPeakRight.store (masterRight);
}

void TrackAudioEngine::recordTrackInput (TrackRender& track, const juce::AudioBuffer<float>& source, std::pair<int, int> channels, int inputs, int numSamples)
{
    // The clip that records takes the input; the input is never heard (it is recorded only): its level, for the meter
    const auto [left, right] = channels;
    if (auto* clip = sequencer.getTrackPlayingClip (track.trackIndex))
    {
        juce::Range<double> slice, recorded;
        if (track.take != nullptr && clip->getLastSliceRecorded (recorded, slice) && slice.getLength() > 0.0)
            recordTake (*track.take, *clip, source, left, right, inputs, recorded, slice, numSamples);
    }
    float level = 0.0f;
    for (int input : { left, right })
        if (input >= 0 && input < inputs)
            level = juce::jmax (level, source.getMagnitude (input, 0, numSamples));
    if (level > track.inputPeak.load())
        track.inputPeak.store (level);
}

void TrackAudioEngine::recordTake (AudioTake& take, Clip& clip, const juce::AudioBuffer<float>& source, int left, int right, int inputs, juce::Range<double> recorded, juce::Range<double> slice, int numSamples)
{
    if (take.clip != nullptr && take.clip != &clip)
        return;  // Another clip's take, not finished yet
    // The samples of the block in the recorded part of the slice
    const double samplesPerBeat = numSamples / slice.getLength();
    const int from = juce::jlimit (0, numSamples, juce::roundToInt ((recorded.getStart() - slice.getStart()) * samplesPerBeat));
    const int to = juce::jlimit (from, numSamples, juce::roundToInt ((recorded.getEnd() - slice.getStart()) * samplesPerBeat));
    const int count = juce::jmin (to - from, take.capacity() - take.written);
    if (count <= 0 || take.segments.size() == take.segments.capacity())
        return;  // Full (the message thread makes room)
    take.clip = &clip;
    take.recording.store (true);
    clip.hasAudio.store (true);
    for (int i = 0; i < count;)
    {
        const int position = take.written + i;
        auto& chunk = *take.chunks[(size_t) (position / AudioTake::chunkSize)];
        const int offset = position % AudioTake::chunkSize;
        const int n = juce::jmin (count - i, AudioTake::chunkSize - offset);
        for (int c = 0; c < 2; ++c)
        {
            const int input = c == 0 ? left : right;
            if (input >= 0 && input < inputs)
                chunk.copyFrom (c, offset, source, input, from + i, n);
            else
                chunk.clear (c, offset, n);
        }
        i += n;
    }
    float peak = 0.0f;
    for (int input : { left, right })
        if (input >= 0 && input < inputs)
            peak = juce::jmax (peak, source.getMagnitude (input, from, count));
    take.segments.push_back ({ slice.getStart() + from / samplesPerBeat, count / samplesPerBeat, take.written, count, peak });
    take.written += count;
}

void TrackAudioEngine::recordFreeze (FreezeJob& job, const juce::AudioBuffer<float>& source, juce::Range<double> slice, double clipLength, int numSamples)
{
    // One cycle of the clip, in a circular buffer: each sample at its position in the clip
    // As long as the clip at its tempo when the freeze started (the first block may have the clip for part of it only)
    const double samplesPerBeat = job.samplesPerBeat > 0.0 ? job.samplesPerBeat : numSamples / slice.getLength();
    if (job.length == 0)
        job.length = juce::jlimit (1, job.buffer.getNumSamples(), juce::roundToInt (clipLength * samplesPerBeat));
    const int length = job.length;
    double position = std::fmod (slice.getStart(), clipLength);
    if (position < 0.0)
        position += clipLength;
    int index = juce::jlimit (0, length - 1, (int) (position / clipLength * length));
    // Continuous with the last block (no gaps from rounding)
    if (job.nextIndex >= 0)
    {
        const int difference = (index - job.nextIndex + length) % length;
        if (difference <= 2 || difference >= length - 2)
            index = job.nextIndex;
    }
    for (int c = 0; c < 2; ++c)
    {
        const auto* in = source.getReadPointer (juce::jmin (c, source.getNumChannels() - 1));
        auto* out = job.buffer.getWritePointer (c);
        for (int i = 0, j = index; i < numSamples; ++i, j = (j + 1 == length ? 0 : j + 1))
            out[j] = in[i];
    }
    if (job.written == 0)
        job.start.store ((float) index / (float) length);
    job.nextIndex = (index + numSamples) % length;
    job.written += numSamples;
    job.progress.store (juce::jmin (1.0f, (float) job.written / (float) length));
    if (job.written >= length)
        job.done.store (true);
}

void TrackAudioEngine::addFrozenAudio (const juce::AudioBuffer<float>& audio, juce::AudioBuffer<float>& destination, juce::Range<double> slice, double clipLength, int numSamples)
{
    // Read at the clip's position (following the tempo, interpolated)
    const int length = audio.getNumSamples();
    if (length < 2)
        return;
    double position = std::fmod (slice.getStart(), clipLength);
    if (position < 0.0)
        position += clipLength;
    const double start = position / clipLength * length;
    const double step = slice.getLength() / numSamples / clipLength * length;
    for (int c = 0; c < 2; ++c)
    {
        const auto* in = audio.getReadPointer (juce::jmin (c, audio.getNumChannels() - 1));
        auto* out = destination.getWritePointer (c);
        double p = start;
        for (int i = 0; i < numSamples; ++i, p += step)
        {
            if (p >= length)
                p -= length;
            const int i0 = (int) p;
            const int i1 = i0 + 1 == length ? 0 : i0 + 1;
            const float fraction = (float) (p - i0);
            out[i] += in[i0] + fraction * (in[i1] - in[i0]);
        }
    }
}

//==============================================================================
// Freezing (message thread)

juce::File TrackAudioEngine::getFrozenAudioFolder()
{
    return sequencer.getSessionFreezeFolder();
}

bool TrackAudioEngine::freezeClip (int trackIndex, int clipIndex)
{
    auto* clip = sequencer.getClipAt (trackIndex, clipIndex);
    if (clip == nullptr || clip->getLengthInBeats() <= 0.0 || clip->isFrozen())
        return false;
    cancelFreeze (trackIndex);
    auto job = std::make_shared<FreezeJob>();
    job->trackIndex = trackIndex;
    job->clip = clip;
    job->clipState = clip->state;
    // Room for the clip at the current tempo (and some more, if the tempo goes down before it starts)
    const double sampleRate = currentSampleRate > 0.0 ? currentSampleRate : 44100.0;
    const double seconds = clip->getLengthInBeats() * 60.0 / juce::jmax (1.0, clip->getClipBpm());
    job->bpm = juce::jmax (1.0, clip->getClipBpm());
    job->samplesPerBeat = sampleRate * 60.0 / job->bpm;
    job->buffer.setSize (2, (int) std::ceil (seconds * sampleRate * 1.5) + 16);
    job->buffer.clear();
    {
        const juce::ScopedLock engineLock (ShepherdHelpers::getEngineLock());
        freezeJobs.push_back (job);
    }
    clip->state.setProperty (ShepherdIDs::freezing, true, nullptr);
    return true;
}

void TrackAudioEngine::cancelFreeze (int trackIndex)
{
    std::vector<std::shared_ptr<FreezeJob>> removed;
    {
        const juce::ScopedLock engineLock (ShepherdHelpers::getEngineLock());
        for (auto it = freezeJobs.begin(); it != freezeJobs.end();)
        {
            if ((*it)->trackIndex == trackIndex)
            {
                removed.push_back (*it);
                it = freezeJobs.erase (it);
            }
            else
                ++it;
        }
    }
    for (auto& job : removed)
        job->clipState.removeProperty (ShepherdIDs::freezing, nullptr);
}

void TrackAudioEngine::unfreezeClip (int trackIndex, int clipIndex)
{
    if (auto* clip = sequencer.getClipAt (trackIndex, clipIndex))
    {
        clip->state.removeProperty (ShepherdIDs::frozenAudioFile, nullptr);
        clip->state.removeProperty (ShepherdIDs::frozenBpm, nullptr);
    }
    updateFreezing();
}

float TrackAudioEngine::getFreezeProgress (int trackIndex, float* start) const
{
    for (const auto& job : freezeJobs)
        if (job->trackIndex == trackIndex)
        {
            if (start != nullptr)
                *start = job->start.load();
            return job->progress.load();
        }
    if (start != nullptr)
        *start = 0.0f;
    return -1.0f;
}

void TrackAudioEngine::updateFreezing()
{
    // Finished freezes (or whose clip went away)
    auto clipExists = [this] (const FreezeJob& job)
    {
        for (int c = 0;; ++c)
        {
            auto* clip = sequencer.getClipAt (job.trackIndex, c);
            if (clip == nullptr)
                return false;
            if (clip == job.clip)
                return clip->state == job.clipState;
        }
    };
    std::vector<std::shared_ptr<FreezeJob>> finished;
    {
        const juce::ScopedLock engineLock (ShepherdHelpers::getEngineLock());
        for (auto it = freezeJobs.begin(); it != freezeJobs.end();)
        {
            auto& job = *it;
            const bool clipGone = ! clipExists (*job);
            if (job->done.load() || clipGone)
            {
                if (clipGone)
                    job->clip = nullptr;
                finished.push_back (job);
                it = freezeJobs.erase (it);
            }
            else
                ++it;
        }
    }
    for (auto& job : finished)
    {
        job->clipState.removeProperty (ShepherdIDs::freezing, nullptr);
        if (job->clip == nullptr || job->length <= 0)
            continue;
        // Saved as a WAV (a new file each time: undo can go back to an earlier one)
        auto audio = std::make_shared<juce::AudioBuffer<float>> (2, job->length);
        for (int c = 0; c < 2; ++c)
            audio->copyFrom (c, 0, job->buffer, c, 0, job->length);
        auto folder = getFrozenAudioFolder();
        folder.createDirectory();
        const auto name = job->clipState.getProperty (ShepherdIDs::uuid).toString() + "-"
                        + juce::String (juce::Time::currentTimeMillis()) + ".wav";
        const auto file = folder.getChildFile (name);
        bool saved = false;
        if (auto stream = std::unique_ptr<juce::FileOutputStream> (file.createOutputStream()))
        {
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::AudioFormatWriter> writer (wav.createWriterFor (stream.get(), currentSampleRate > 0.0 ? currentSampleRate : 44100.0, 2, 24, {}, 0));
            if (writer != nullptr)
            {
                stream.release();  // Owned by the writer
                saved = writer->writeFromAudioSampleBuffer (*audio, 0, audio->getNumSamples());
            }
        }
        if (! saved)
        {
            if (onMessage) onMessage ("Could not save the frozen audio");
            continue;
        }
        frozenAudioCache[folder.getChildFile (name).getFullPathName()] = audio;
        // The clip's tempo when it was recorded (its audio is stretched to the clip's tempo when that changes)
        job->clipState.setProperty (ShepherdIDs::frozenBpm, std::round (job->bpm * 1000.0) / 1000.0, nullptr);
        job->clipState.setProperty (ShepherdIDs::frozenAudioFile, name, nullptr);
    }

    // Frozen audio stretched in the background
    {
        const juce::ScopedLock stretchesLock (frozenStretches->lock);
        for (auto& [key, audio] : frozenStretches->done)
        {
            frozenStretched[key] = audio;
            frozenStretching.erase (key);
        }
        frozenStretches->done.clear();
    }
    std::set<juce::String> usedStretches;

    // The clips get the audio of their frozen files (loaded once), stretched to their tempo now (until it's ready,
    // they play it faster or slower, which changes its pitch)
    for (int t = 0;; ++t)
    {
        bool trackExists = false;
        for (int c = 0;; ++c)
        {
            auto* clip = sequencer.getClipAt (t, c);
            if (clip == nullptr)
                break;
            trackExists = true;
            // (by the file's path: files of different sessions can have the same name)
            const auto frozenName = clip->state.getProperty (ShepherdIDs::frozenAudioFile).toString();
            const auto name = frozenName.isEmpty() ? juce::String() : sequencer.findSessionAudioFile (frozenName, true).getFullPathName();
            const double frozenBpm = clip->state.getProperty (ShepherdIDs::frozenBpm, 0.0);
            const double stretch = name.isNotEmpty() && frozenBpm > 0.0 ? roundedStretch (frozenBpm / getSettledClipBpm (*clip)) : 1.0;
            const auto stretchKey = name + "|" + juce::String (stretch, 3);
            if (stretch != 1.0)
                usedStretches.insert (stretchKey);
            const auto loadedFrom = stretch != 1.0 ? stretchKey : name;
            if (loadedFrom == clip->frozenAudioLoadedFrom)
                continue;
            std::shared_ptr<const juce::AudioBuffer<float>> audio;
            if (name.isNotEmpty())
            {
                auto it = frozenAudioCache.find (name);
                if (it != frozenAudioCache.end())
                    audio = it->second;
                else
                {
                    juce::WavAudioFormat wav;
                    if (auto* stream = juce::File (name).createInputStream().release())
                    {
                        std::unique_ptr<juce::AudioFormatReader> reader (wav.createReaderFor (stream, true));
                        if (reader != nullptr && reader->lengthInSamples > 1)
                        {
                            auto loaded = std::make_shared<juce::AudioBuffer<float>> (2, (int) reader->lengthInSamples);
                            reader->read (loaded.get(), 0, (int) reader->lengthInSamples, 0, true, true);
                            audio = loaded;
                            frozenAudioCache[name] = audio;
                        }
                    }
                    if (audio == nullptr && onMessage)
                        onMessage ("Could not load the frozen audio of a clip");
                }
            }
            if (audio != nullptr && stretch != 1.0)
            {
                auto stretched = frozenStretched.find (stretchKey);
                if (stretched == frozenStretched.end())
                {
                    // Stretched in the background: the clip keeps what it plays until then
                    if (frozenStretching.insert (stretchKey).second)
                    {
                        const double sampleRate = currentSampleRate > 0.0 ? currentSampleRate : 44100.0;
                        audioLoader.addJob ([stretches = frozenStretches, audio, sampleRate, stretch, stretchKey]
                        {
                            auto made = stretchAudio (*audio, sampleRate, stretch, 0.0f);
                            const juce::ScopedLock stretchesLock (stretches->lock);
                            stretches->done[stretchKey] = made;
                        });
                    }
                    if (clip->frozenAudio != nullptr)
                        continue;
                }
                else
                {
                    audio = stretched->second;
                }
            }
            if (audio == nullptr || stretch == 1.0 || frozenStretched.count (stretchKey) > 0)
                clip->frozenAudioLoadedFrom = loadedFrom;
            std::shared_ptr<const juce::AudioBuffer<float>> old;
            {
                const juce::ScopedLock engineLock (ShepherdHelpers::getEngineLock());
                old = std::move (clip->frozenAudio);
                clip->frozenAudio = audio;
            }
        }
        if (! trackExists)
            break;
    }
    for (auto it = frozenStretched.begin(); it != frozenStretched.end();)
        it = usedStretches.count (it->first) > 0 ? std::next (it) : frozenStretched.erase (it);
}

//==============================================================================
// Audio tracks (message thread)

juce::File TrackAudioEngine::getAudioFolder()
{
    return sequencer.getSessionAudioClipsFolder();
}

bool TrackAudioEngine::isAudioTrack (int trackIndex) const
{
    return getTrackState (trackIndex).getChildWithName (TrackAudioIDs::TRACK_AUDIO).getProperty (TrackAudioIDs::source).toString() == "audio";
}

void TrackAudioEngine::setAudioRecordMode (int trackIndex, const juce::String& mode)
{
    auto audio = getTrackAudioState (trackIndex);
    if (audio.isValid())
        audio.setProperty (TrackAudioIDs::audioRecordMode, mode, nullptr);
}

juce::String TrackAudioEngine::getAudioRecordMode (int trackIndex)
{
    const auto mode = getTrackAudioState (trackIndex, false).getProperty (TrackAudioIDs::audioRecordMode).toString();
    return mode == "overdub" ? mode : juce::String ("replace");
}

void TrackAudioEngine::playPreview (std::shared_ptr<const juce::AudioBuffer<float>> audio, double sampleRate)
{
    std::shared_ptr<const juce::AudioBuffer<float>> old;
    {
        const juce::ScopedLock engineLock (ShepherdHelpers::getEngineLock());
        old = std::move (preview);
        preview = std::move (audio);
        previewRate = sampleRate > 0.0 ? sampleRate : 44100.0;
        previewPosition = 0.0;
        previewPlaying.store (preview != nullptr && preview->getNumSamples() > 1);
    }
}

void TrackAudioEngine::stopPreview()
{
    playPreview (nullptr, 44100.0);
}

float TrackAudioEngine::getAndResetInputLevel (int trackIndex)
{
    if (! juce::isPositiveAndBelow (trackIndex, (int) renderTracks.size()) || ! renderTracks[(size_t) trackIndex]->useAudio)
        return 0.0f;
    return renderTracks[(size_t) trackIndex]->inputPeak.exchange (0.0f);
}

std::vector<std::pair<juce::Range<double>, float>> TrackAudioEngine::getRecordedPeaks (const Clip* clip) const
{
    // The take the clip records (or recorded, while it isn't composed yet), in beats of the clip
    std::vector<std::pair<juce::Range<double>, float>> peaks;
    if (clip == nullptr)
        return peaks;
    auto add = [&peaks] (const AudioTake& take)
    {
        for (const auto& segment : take.segments)
            peaks.push_back ({ { segment.beatStart, segment.beatStart + segment.beatLength }, segment.peak });
    };
    for (const auto& take : finishedTakes)
        if (take->clip == clip)
            add (*take);
    const juce::ScopedLock engineLock (ShepherdHelpers::getEngineLock());
    for (const auto& track : renderTracks)
        if (track->take != nullptr && track->take->clip == clip)
            add (*track->take);
    return peaks;
}

bool TrackAudioEngine::isClipAudioLoading (const Clip* clip) const
{
    if (clip == nullptr)
        return false;
    const auto file = clip->state.getProperty (AudioClipIDs::audioFile).toString();
    if (file.isEmpty())
        return false;
    const auto key = AudioClipSource::keyFor (sequencer.findSessionAudioFile (file, false).getFullPathName(), (float) getAudioClipStretch (*const_cast<Clip*> (clip)),
                                              juce::jlimit (-24.0f, 24.0f, (float) clip->state.getProperty (AudioClipIDs::audioPitch, 0.0f)));
    return audioLoading.count (key) > 0;
}

bool TrackAudioEngine::loadAudioFile (int trackIndex, int clipIndex, const juce::File& file)
{
    auto* clip = sequencer.getClipAt (trackIndex, clipIndex);
    if (clip == nullptr || ! file.existsAsFile())
        return false;
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    double seconds = 0.0;
    {
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
        if (reader == nullptr || reader->sampleRate <= 0.0 || reader->lengthInSamples < 2)
        {
            if (onMessage) onMessage ("Could not read the audio file");
            return false;
        }
        seconds = reader->lengthInSamples / reader->sampleRate;
    }
    auto folder = getAudioFolder();
    folder.createDirectory();
    auto destination = file;
    if (file.getParentDirectory() != folder)
    {
        destination = folder.getNonexistentChildFile (file.getFileNameWithoutExtension(), file.getFileExtension(), false);
        if (! file.copyFileTo (destination))
        {
            if (onMessage) onMessage ("Could not copy the audio file");
            return false;
        }
    }
    auto& clipState = clip->state;
    clipState.removeProperty ("audioFreesoundId", nullptr);  // Of a sound from Freesound (set again if this one is)
    clipState.removeProperty ("audioAttribution", nullptr);
    clipState.setProperty (AudioClipIDs::audioFile, destination.getFileName(), nullptr);
    clipState.setProperty (AudioClipIDs::audioStart, 0.0, nullptr);
    clipState.setProperty (AudioClipIDs::audioSpeed, 1.0, nullptr);
    clipState.setProperty (AudioClipIDs::audioStretch, 1.0, nullptr);
    clipState.setProperty (AudioClipIDs::audioPitch, 0.0, nullptr);
    clipState.setProperty (AudioClipIDs::audioGain, 0.0, nullptr);
    clipState.setProperty (AudioClipIDs::audioBpm, std::round (clip->getClipBpm() * 100.0) / 100.0, nullptr);  // Until told otherwise
    clipState.removeProperty (AudioClipIDs::audioFollowTempo, nullptr);
    clip->hasAudio.store (true);
    // As long as the file, in whole beats
    const double beats = juce::jmax (1.0, (double) juce::roundToInt (seconds * juce::jmax (1.0, clip->getClipBpm()) / 60.0));
    {
        const juce::ScopedLock engineLock (ShepherdHelpers::getEngineLock());
        clip->setClipLength (beats);
    }
    updateAudioClips();
    return true;
}

void TrackAudioEngine::updateAudioClips()
{
    // The sources loaded in the background
    {
        const juce::ScopedLock loadsLock (audioLoads->lock);
        for (auto& [key, source] : audioLoads->done)
        {
            audioSources[key] = source;
            audioLoading.erase (key);
            if (source == nullptr && onMessage)
                onMessage ("Could not load the audio of a clip");
        }
        audioLoads->done.clear();
    }

    // Clips with a take not composed yet (they keep hasAudio, for their length). The audio thread sets a take's clip:
    // read holding the lock
    std::set<const Clip*> withTakes;
    {
        const juce::ScopedLock engineLock (ShepherdHelpers::getEngineLock());
        for (auto& track : renderTracks)
            if (track->take != nullptr && track->take->clip != nullptr)
                withTakes.insert (track->take->clip);
        for (auto& take : finishedTakes)
            withTakes.insert (take->clip);
    }

    std::set<juce::String> usedKeys;
    std::set<const Clip*> seenClips;
    for (int t = 0;; ++t)
    {
        if (! getTrackState (t).isValid())
            break;
        const bool audioTrack = isAudioTrack (t);
        for (int c = 0;; ++c)
        {
            auto* clip = sequencer.getClipAt (t, c);
            if (clip == nullptr)
                break;
            seenClips.insert (clip);
            const auto file = audioTrack ? clip->state.getProperty (AudioClipIDs::audioFile).toString() : juce::String();
            clip->hasAudio.store (file.isNotEmpty() || withTakes.count (clip) > 0);
            const float stretch = (float) getAudioClipStretch (*clip);  // With the tempo, if it follows it
            const float pitch = juce::jlimit (-24.0f, 24.0f, (float) clip->state.getProperty (AudioClipIDs::audioPitch, 0.0f));
            const auto path = file.isEmpty() ? juce::File() : sequencer.findSessionAudioFile (file, false);  // (by its path, see updateFreezing)
            const auto key = AudioClipSource::keyFor (path.getFullPathName(), stretch, pitch);
            const double start = juce::jmax (0.0, (double) clip->state.getProperty (AudioClipIDs::audioStart, 0.0));
            const double speed = juce::jlimit (0.25, 4.0, (double) clip->state.getProperty (AudioClipIDs::audioSpeed, 1.0));
            const float gainDb = clip->state.getProperty (AudioClipIDs::audioGain, 0.0f);
            const auto signature = file.isEmpty() ? juce::String()
                                 : key + "|" + juce::String (start, 6) + "|" + juce::String (speed, 4) + "|" + juce::String (gainDb, 2);
            if (file.isNotEmpty())
                usedKeys.insert (key);
            auto it = audioClipSignatures.find (clip);
            // (a clip with audio that has none: a new clip where a removed one was, at the same address)
            if (it != audioClipSignatures.end() && it->second == signature && (signature.isEmpty() || clip->audioPlayback != nullptr))
                continue;
            if (it == audioClipSignatures.end() && signature.isEmpty() && clip->audioPlayback == nullptr)
                continue;
            std::shared_ptr<const AudioClipPlayback> playback;
            if (file.isNotEmpty())
            {
                auto source = audioSources.find (key);
                if (source == audioSources.end())
                {
                    // Loaded in the background (the clip keeps what it plays until then)
                    if (audioLoading.insert (key).second)
                    {
                        audioLoader.addJob ([loads = audioLoads, path, stretch, pitch, key]
                        {
                            auto made = AudioClipSource::make (path, stretch, pitch);
                            const juce::ScopedLock loadsLock (loads->lock);
                            loads->done[key] = made;
                        });
                    }
                    continue;
                }
                if (source->second != nullptr)
                {
                    auto made = std::make_shared<AudioClipPlayback>();
                    made->source = source->second;
                    made->start = start;
                    made->speed = speed;
                    made->gain = juce::Decibels::decibelsToGain (gainDb, -80.0f);
                    playback = made;
                }
            }
            audioClipSignatures[clip] = signature;
            std::shared_ptr<const AudioClipPlayback> old;
            {
                const juce::ScopedLock engineLock (ShepherdHelpers::getEngineLock());
                old = std::move (clip->audioPlayback);
                clip->audioPlayback = playback;
            }
        }
    }
    for (auto it = audioClipSignatures.begin(); it != audioClipSignatures.end();)
        it = seenClips.count (it->first) > 0 ? std::next (it) : audioClipSignatures.erase (it);
    for (auto it = audioSources.begin(); it != audioSources.end();)
        it = usedKeys.count (it->first) > 0 ? std::next (it) : audioSources.erase (it);
}

void TrackAudioEngine::updateAudioTakes()
{
    auto findClip = [this] (int trackIndex, const void* pointer) -> Clip*
    {
        for (int c = 0;; ++c)
        {
            auto* clip = sequencer.getClipAt (trackIndex, c);
            if (clip == nullptr || clip == pointer)
                return clip;
        }
    };
    for (auto& track : renderTracks)
    {
        auto take = track->take;
        if (take == nullptr)
            continue;
        // What the audio thread wrote (it writes holding the lock)
        bool needsChunk = false, needsSegments = false;
        size_t segmentsCapacity = 0;
        const Clip* takeClip = nullptr;
        {
            const juce::ScopedLock engineLock (ShepherdHelpers::getEngineLock());
            needsChunk = take->capacity() - take->written < AudioTake::chunkSize / 2;
            segmentsCapacity = take->segments.capacity();
            needsSegments = take->segments.size() + 512 > segmentsCapacity;
            takeClip = take->clip;
        }
        // Room for more (made here, added holding the lock)
        if (needsChunk)
        {
            auto chunk = std::make_unique<juce::AudioBuffer<float>> (2, AudioTake::chunkSize);
            const juce::ScopedLock engineLock (ShepherdHelpers::getEngineLock());
            take->chunks.push_back (std::move (chunk));
        }
        if (needsSegments)
        {
            std::vector<AudioTake::Segment> bigger;
            bigger.reserve (segmentsCapacity * 2);
            const juce::ScopedLock engineLock (ShepherdHelpers::getEngineLock());
            bigger.insert (bigger.end(), take->segments.begin(), take->segments.end());
            std::swap (bigger, take->segments);
        }
        // A take ends when its clip stops recording
        if (takeClip == nullptr)
            continue;
        auto* clip = findClip (track->trackIndex, takeClip);
        {
            // The audio thread stops the recording: read holding the lock
            const juce::ScopedLock engineLock (ShepherdHelpers::getEngineLock());
            if (clip != nullptr && (clip->isRecording() || clip->isCuedToStopRecording()))
                continue;
        }
        auto fresh = std::make_shared<AudioTake>();
        {
            const juce::ScopedLock engineLock (ShepherdHelpers::getEngineLock());
            if (clip != nullptr && clip->isRecording())
                continue;
            track->take = fresh;
        }
        if (clip == nullptr)
            continue;  // Deleted
        take->trackIndex = track->trackIndex;
        take->clipState = clip->state;
        take->sampleRate = currentSampleRate > 0.0 ? currentSampleRate : 44100.0;
        if (auto* device = deviceManager.getCurrentAudioDevice())
            take->latencySamples = device->getInputLatencyInSamples() + device->getOutputLatencyInSamples();
        take->overdub = getAudioRecordMode (track->trackIndex) == "overdub";
        take->finishedAt = juce::Time::getMillisecondCounterHiRes();
        finishedTakes.push_back (take);
    }

    // Finished takes: composed when their clip has its length (set after it stops recording)
    for (auto it = finishedTakes.begin(); it != finishedTakes.end();)
    {
        auto& take = **it;
        auto* clip = findClip (take.trackIndex, take.clip);
        const bool clipGone = clip == nullptr || clip->state != take.clipState;
        const bool ready = ! clipGone && (clip->getLengthInBeats() > 0.0 || juce::Time::getMillisecondCounterHiRes() - take.finishedAt > 3000.0);
        if (! clipGone && ! ready)
        {
            ++it;
            continue;
        }
        auto finished = *it;
        it = finishedTakes.erase (it);
        if (! clipGone && ! composeTake (*finished) && onMessage)
            onMessage ("Could not save the recorded audio");
    }
}

bool TrackAudioEngine::composeTake (AudioTake& take)
{
    auto* clip = const_cast<Clip*> (take.clip);
    if (take.written <= 0 || take.segments.empty())
        return true;
    double recordedBeats = 0.0;
    for (const auto& segment : take.segments)
        recordedBeats += segment.beatLength;
    if (recordedBeats <= 0.0)
        return true;
    const double samplesPerBeat = take.written / recordedBeats;
    double length = clip->getLengthInBeats();
    if (length <= 0.0)
    {
        length = juce::jmax (1.0, std::ceil (recordedBeats));
        const juce::ScopedLock engineLock (ShepherdHelpers::getEngineLock());
        clip->setClipLength (length);
    }
    const int numSamples = juce::jlimit (1, 48000 * 60 * 20, juce::roundToInt (length * samplesPerBeat));

    // What the clip had (as it sounds), then the take over it (or added to it), at its beats (minus the latency)
    juce::AudioBuffer<float> audio (2, numSamples);
    audio.clear();
    if (clip->audioPlayback != nullptr)
        clip->audioPlayback->render (audio, { 0.0, length }, length, numSamples, take.sampleRate);
    const double latencyBeats = take.latencySamples / samplesPerBeat;
    for (const auto& segment : take.segments)
    {
        for (int k = 0; k < segment.count; ++k)
        {
            const int position = segment.offset + k;
            const auto& chunk = *take.chunks[(size_t) (position / AudioTake::chunkSize)];
            const int offset = position % AudioTake::chunkSize;
            double beat = std::fmod (segment.beatStart + k * segment.beatLength / segment.count - latencyBeats, length);
            if (beat < 0.0)
                beat += length;
            const int index = juce::jlimit (0, numSamples - 1, (int) (beat / length * numSamples));
            for (int c = 0; c < 2; ++c)
            {
                auto* out = audio.getWritePointer (c);
                const float in = chunk.getSample (c, offset);
                out[index] = take.overdub ? out[index] + in : in;
            }
        }
    }

    // Saved as a WAV (a new file each time), which the clip plays from its start, as it is
    auto folder = getAudioFolder();
    folder.createDirectory();
    const auto name = take.clipState.getProperty (ShepherdIDs::uuid).toString() + "-" + juce::String (juce::Time::currentTimeMillis()) + ".wav";
    const auto file = folder.getChildFile (name);
    bool saved = false;
    if (auto stream = std::unique_ptr<juce::FileOutputStream> (file.createOutputStream()))
    {
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatWriter> writer (wav.createWriterFor (stream.get(), take.sampleRate, 2, 24, {}, 0));
        if (writer != nullptr)
        {
            stream.release();  // Owned by the writer
            saved = writer->writeFromAudioSampleBuffer (audio, 0, numSamples);
        }
    }
    if (! saved)
        return false;
    auto& state = clip->state;
    state.setProperty (AudioClipIDs::audioFile, name, nullptr);
    state.setProperty (AudioClipIDs::audioStart, 0.0, nullptr);
    state.setProperty (AudioClipIDs::audioSpeed, 1.0, nullptr);
    state.setProperty (AudioClipIDs::audioStretch, 1.0, nullptr);
    state.setProperty (AudioClipIDs::audioPitch, 0.0, nullptr);
    state.setProperty (AudioClipIDs::audioGain, 0.0, nullptr);
    state.setProperty (AudioClipIDs::audioBpm, std::round (clip->getClipBpm() * 100.0) / 100.0, nullptr);  // Recorded at it
    return true;
}

//==============================================================================
// Parameter automation (message thread)

juce::NormalisableRange<float> TrackAudioEngine::rangeFor (const EffectParameterSpec& spec)
{
    juce::NormalisableRange<float> range (spec.minimum, spec.maximum);
    if (spec.isSkewed())
        range.setSkewForCentre (spec.centre);
    return range;
}

void TrackAudioEngine::parameterChangedByUser (int trackIndex, const juce::String& controller, float normalisedValue)
{
    // The preset of the instrument or effect is now modified
    auto modified = controller.startsWith ("fx:") ? getEffectState (trackIndex, controller.fromFirstOccurrenceOf (":", false, false).upToFirstOccurrenceOf (":", false, false))
                                                  : getTrackAudioState (trackIndex);
    if (modified.isValid() && ! (bool) modified.getProperty (TrackAudioIDs::presetModified, false))
        modified.setProperty (TrackAudioIDs::presetModified, true, nullptr);
    const auto key = juce::String (trackIndex) + "|" + controller;
    laneTouchedAt[key] = juce::Time::getMillisecondCounterHiRes();
    lanePlayback[key].lastValue = normalisedValue;
    for (int c = 0;; ++c)
    {
        auto* clip = sequencer.getClipAt (trackIndex, c);
        if (clip == nullptr)
            break;
        clip->recordLaneValue (controller, normalisedValue);  // Only if it records
    }
}

juce::File TrackAudioEngine::getUserPresetsFolder (int trackIndex, const juce::String& effectUuid)
{
    // A folder per built-in effect type, or per plugin (by its maker and name)
    juce::String name;
    if (effectUuid.isNotEmpty())
    {
        const auto effect = getEffectState (trackIndex, effectUuid);
        const auto type = effect.getProperty (TrackAudioIDs::effectType).toString();
        if (! effect.isValid())
            return {};
        if (type != "plugin")
            name = "Shepherd - " + BuiltInEffects::getName (type);
    }
    if (name.isEmpty())
    {
        const auto slot = effectUuid.isEmpty() ? getInstrumentSlot (trackIndex) : getEffectPluginSlot (trackIndex, effectUuid);
        if (slot == nullptr || slot->instance == nullptr)
            return {};
        name = (slot->description.manufacturerName.isNotEmpty() ? slot->description.manufacturerName + " - " : juce::String()) + slot->description.name;
    }
    return sequencer.getDataLocation().getChildFile ("presets").getChildFile (juce::File::createLegalFileName (name));
}

juce::StringArray TrackAudioEngine::getUserPresets (int trackIndex, const juce::String& effectUuid)
{
    juce::StringArray names;
    const auto folder = getUserPresetsFolder (trackIndex, effectUuid);
    if (folder != juce::File())
        for (const auto& file : folder.findChildFiles (juce::File::findFiles, false, "*.xml"))
            names.add (file.getFileNameWithoutExtension());
    names.sortNatural();
    return names;
}

juce::String TrackAudioEngine::getUserPreset (int trackIndex, const juce::String& effectUuid)
{
    const auto node = effectUuid.isEmpty() ? getTrackAudioState (trackIndex, false) : getEffectState (trackIndex, effectUuid);
    const auto name = node.getProperty (TrackAudioIDs::userPreset).toString();
    return name.isNotEmpty() && getUserPresetsFolder (trackIndex, effectUuid).getChildFile (name + ".xml").existsAsFile() ? name : juce::String();
}

juce::StringArray TrackAudioEngine::getFactoryPresets (int trackIndex, const juce::String& effectUuid)
{
    juce::StringArray names;
    const auto effect = effectUuid.isEmpty() ? juce::ValueTree() : getEffectState (trackIndex, effectUuid);
    if (effect.isValid() && effect.getProperty (TrackAudioIDs::effectType).toString() != "plugin")
    {
        for (const auto& preset : BuiltInEffects::getPresets (effect.getProperty (TrackAudioIDs::effectType).toString()))
            names.add (preset.name);
        return names;
    }
    const auto slot = effectUuid.isEmpty() ? getInstrumentSlot (trackIndex) : getEffectPluginSlot (trackIndex, effectUuid);
    if (slot == nullptr || slot->instance == nullptr)
        return names;
    const juce::ScopedLock engineLock (ShepherdHelpers::getEngineLock());
    const int count = slot->instance->getNumPrograms();
    for (int i = 0; i < count && count > 1; ++i)
    {
        const auto name = slot->instance->getProgramName (i).trim();
        names.add (name.isNotEmpty() ? name : "Preset " + juce::String (i + 1));
    }
    return names;
}

int TrackAudioEngine::getFactoryPreset (int trackIndex, const juce::String& effectUuid)
{
    // None once a user preset was chosen (even one this device doesn't have)
    const auto node = effectUuid.isEmpty() ? getTrackAudioState (trackIndex, false) : getEffectState (trackIndex, effectUuid);
    if (node.getProperty (TrackAudioIDs::userPreset).toString().isNotEmpty())
        return -1;
    if (node.isValid() && effectUuid.isNotEmpty() && node.getProperty (TrackAudioIDs::effectType).toString() != "plugin")
        return BuiltInEffects::findPreset (node);
    const auto slot = effectUuid.isEmpty() ? getInstrumentSlot (trackIndex) : getEffectPluginSlot (trackIndex, effectUuid);
    if (slot == nullptr || slot->instance == nullptr)
        return -1;
    const juce::ScopedLock engineLock (ShepherdHelpers::getEngineLock());
    return slot->instance->getNumPrograms() > 1 ? slot->instance->getCurrentProgram() : -1;
}

juce::String TrackAudioEngine::getPresetLabel (int trackIndex, const juce::String& effectUuid)
{
    auto name = getUserPreset (trackIndex, effectUuid);
    if (const int index = name.isEmpty() ? getFactoryPreset (trackIndex, effectUuid) : -1; index >= 0)
    {
        // The factory preset's name (only that one: a built-in effect's, or the plugin's program)
        const auto effect = effectUuid.isEmpty() ? juce::ValueTree() : getEffectState (trackIndex, effectUuid);
        if (effect.isValid() && effect.getProperty (TrackAudioIDs::effectType).toString() != "plugin")
        {
            const auto presets = BuiltInEffects::getPresets (effect.getProperty (TrackAudioIDs::effectType).toString());
            name = juce::isPositiveAndBelow (index, (int) presets.size()) ? presets[(size_t) index].name : juce::String();
        }
        else if (const auto slot = effectUuid.isEmpty() ? getInstrumentSlot (trackIndex) : getEffectPluginSlot (trackIndex, effectUuid); slot != nullptr && slot->instance != nullptr)
        {
            const juce::ScopedLock engineLock (ShepherdHelpers::getEngineLock());
            name = slot->instance->getProgramName (index).trim();
            if (name.isEmpty())
                name = "Preset " + juce::String (index + 1);
        }
    }
    return name.isNotEmpty() && isPresetModified (trackIndex, effectUuid) ? name + " *" : name;
}

bool TrackAudioEngine::isPresetModified (int trackIndex, const juce::String& effectUuid)
{
    const auto node = effectUuid.isEmpty() ? getTrackAudioState (trackIndex, false) : getEffectState (trackIndex, effectUuid);
    return node.isValid() && (bool) node.getProperty (TrackAudioIDs::presetModified, false);
}

void TrackAudioEngine::applyLaneValue (int trackIndex, const juce::String& controller, float value)
{
    value = juce::jlimit (0.0f, 1.0f, value);
    if (auto target = findModTarget (trackIndex, controller); target != nullptr && target->kind == ModTarget::Kind::plugin)
    {
        target->base = value;  // (the audio thread adds the modulation)
        return;
    }
    auto setPluginParameter = [value] (PluginSlot* slot, int index)
    {
        if (slot == nullptr || slot->instance == nullptr)
            return;
        const auto& parameters = slot->instance->getParameters();
        if (juce::isPositiveAndBelow (index, parameters.size()) && std::abs (parameters[index]->getValue() - value) > 1.0e-5f)
            parameters[index]->setValueNotifyingHost (value);
    };
    if (controller.startsWith ("param:"))
    {
        setPluginParameter (getInstrumentSlot (trackIndex).get(), controller.substring (6).getIntValue());
    }
    else if (controller.startsWith ("mod:"))
    {
        const auto parts = juce::StringArray::fromTokens (controller, ":", "");
        const int m = Modulators::slotIndex (parts[1]);
        auto render = getRenderTrack (trackIndex);
        const auto specs = Modulators::getParameters (m >= 0 && render != nullptr ? render->modulatorType[(size_t) m].load() : Modulators::none);
        for (int i = 0; i < (int) specs.size() && i < Modulators::maxParameters; ++i)
            if (specs[(size_t) i].id == parts[2])
            {
                const auto& spec = specs[(size_t) i];
                float v = spec.choices.isEmpty() ? rangeFor (spec).convertFrom0to1 (value) : (float) juce::roundToInt (value * (float) (spec.choices.size() - 1));
                if (Modulators::isInteger (spec))
                    v = std::round (v);
                render->modulatorParameters[(size_t) m][(size_t) i] = v;
            }
    }
    else if (controller.startsWith ("fx:"))
    {
        const auto rest = controller.substring (3);
        const auto effectUuid = rest.upToFirstOccurrenceOf (":", false, false);
        const auto id = rest.fromFirstOccurrenceOf (":", false, false);
        const auto effect = getEffectState (trackIndex, effectUuid);
        if (! effect.isValid())
            return;
        const auto type = effect.getProperty (TrackAudioIDs::effectType).toString();
        if (id == "on")
        {
            // (the audio thread's flag only, as the other lanes: the state keeps the effect's own on/off)
            if (auto it = builtInEffects.find (effectUuid); it != builtInEffects.end())
                it->second->bypassed = value < 0.5f;
            else if (auto slot = getEffectPluginSlot (trackIndex, effectUuid))
                slot->bypassed = value < 0.5f;
            return;
        }
        if (type == "plugin")
        {
            setPluginParameter (getEffectPluginSlot (trackIndex, effectUuid).get(), id.getIntValue());
            return;
        }
        const auto it = builtInEffects.find (effectUuid);
        if (it == builtInEffects.end())
            return;
        const auto specs = BuiltInEffects::getParameters (type);
        for (int i = 0; i < (int) specs.size(); ++i)
        {
            const auto& spec = specs[(size_t) i];
            if (spec.id == id)
                it->second->setParameter (i, spec.choices.isEmpty() ? rangeFor (spec).convertFrom0to1 (value)
                                                                    : (float) juce::roundToInt (value * (float) (spec.choices.size() - 1)));
        }
    }
}

void TrackAudioEngine::playAutomation()
{
    // The lanes of the parameters in the playing clips, at their position (a knob that touched a lane in the last
    // moment wins: it is being recorded or tweaked)
    const double now = juce::Time::getMillisecondCounterHiRes();
    for (int t = 0;; ++t)
    {
        if (sequencer.getClipAt (t, 0) == nullptr)
            break;
        for (int c = 0;; ++c)
        {
            auto* clip = sequencer.getClipAt (t, c);
            if (clip == nullptr)
                break;
            double position = 0.0;
            bool playing = false;
            {
                const juce::ScopedLock engineLock (ShepherdHelpers::getEngineLock());
                playing = clip->isPlaying();
                position = clip->getPlayheadPosition();
            }
            const double length = clip->getLengthInBeats();
            if (! playing || length <= 0.0)
                continue;
            position = std::fmod (position, length);
            if (position < 0.0)
                position += length;
            for (const auto& event : clip->state)
            {
                if (! event.hasType (ShepherdIDs::SEQUENCE_EVENT) || (int) event.getProperty (ShepherdIDs::type, -1) != SequenceEventType::automation)
                    continue;
                const auto controller = event.getProperty (ShepherdIDs::controller).toString();
                if (! (controller.startsWith ("param:") || controller.startsWith ("fx:")))
                    continue;
                const auto key = juce::String (t) + "|" + controller;
                const auto touched = laneTouchedAt.find (key);
                if (touched != laneTouchedAt.end() && now - touched->second < 600.0)
                    continue;
                auto& lane = lanePlayback[key];
                const auto points = event.getProperty (ShepherdIDs::points).toString();
                if (points != lane.points)
                {
                    lane.points = points;
                    lane.curve = ClipExpression::parse (points);
                }
                if (lane.curve.empty())
                    continue;
                const float value = ClipExpression::valueAt (lane.curve, position, lane.curve.front().value);
                if (std::abs (value - lane.lastValue) < 1.0e-4f)
                    continue;
                lane.lastValue = value;
                applyLaneValue (t, controller, value);
            }
        }
    }
}

void TrackAudioEngine::MetronomeClick::start (bool high, double sampleRate)
{
    // 1760 Hz on the first beat of the bar, 1320 Hz on the others, decaying in about 40 ms
    phase = 0.0;
    phaseIncrement = juce::MathConstants<double>::twoPi * (high ? 1760.0 : 1320.0) / sampleRate;
    level = high ? 0.45f : 0.3f;
    samplesLeft = (int) (0.04 * sampleRate);
    decay = std::pow (0.001f, 1.0f / (float) juce::jmax (1, samplesLeft));  // -60 dB at the end
}

void TrackAudioEngine::MetronomeClick::render (juce::AudioBuffer<float>& buffer, int startSample, int numSamples, int numChannels, float gain)
{
    for (int i = 0; i < numSamples && samplesLeft > 0; ++i, --samplesLeft)
    {
        const float sample = gain * level * (float) std::sin (phase);
        phase += phaseIncrement;
        level *= decay;
        for (int c = 0; c < numChannels; ++c)
            buffer.addSample (c, startSample + i, sample);
    }
}

//==============================================================================
// Message thread

juce::ValueTree TrackAudioEngine::getTrackState (int trackIndex) const
{
    const auto tracks = sequencer.getState().getChildWithName (ShepherdIDs::SESSION);
    int index = 0;
    for (const auto& child : tracks)
        if (child.hasType (ShepherdIDs::TRACK) && index++ == trackIndex)
            return child;
    return {};
}

juce::ValueTree TrackAudioEngine::getTrackAudioState (int trackIndex, bool createIfNeeded)
{
    auto track = getTrackState (trackIndex);
    if (! track.isValid())
        return {};
    auto audio = track.getChildWithName (TrackAudioIDs::TRACK_AUDIO);
    if (! audio.isValid() && createIfNeeded)
    {
        // At the end of the track (after the clips)
        audio = juce::ValueTree (TrackAudioIDs::TRACK_AUDIO);
        audio.setProperty (TrackAudioIDs::source, "device", nullptr);
        audio.setProperty (TrackAudioIDs::gain, 0.0f, nullptr);
        audio.setProperty (TrackAudioIDs::audioInput, "", nullptr);
        track.appendChild (audio, nullptr);
    }
    return audio;
}

juce::ValueTree TrackAudioEngine::getEffectState (int trackIndex, const juce::String& effectUuid)
{
    auto audio = getTrackAudioState (trackIndex, false);
    for (auto effect : audio)
        if (effect.hasType (TrackAudioIDs::AUDIO_EFFECT) && effect.getProperty (TrackAudioIDs::uuid).toString() == effectUuid)
            return effect;
    return {};
}

std::optional<juce::PluginDescription> TrackAudioEngine::descriptionFromXml (const juce::String& xml)
{
    if (auto element = juce::parseXML (xml))
    {
        juce::PluginDescription description;
        if (description.loadFromXml (*element))
        {
           #if SHEPHERD_CA72
            if (description.pluginFormatName == "Shepherd" && description.fileOrIdentifier == LadderSynth::identifier)
                return LadderSynth::description();  // (Sessions saved when it was Circuit Mono)
           #endif
            return description;
        }
    }
    return {};
}

std::shared_ptr<PluginSlot> TrackAudioEngine::loadPlugin (const juce::PluginDescription& description, const juce::String& stateBase64)
{
    auto slot = std::make_shared<PluginSlot>();
    slot->description = description;
    slot->loading = true;
    const double sampleRate = currentSampleRate > 0.0 ? currentSampleRate : 44100.0;
    const int blockSize = currentBlockSize > 0 ? currentBlockSize : 512;
    std::weak_ptr<PluginSlot> weakSlot = slot;
    auto finishLoading = [this, weakSlot, stateBase64, sampleRate, blockSize] (std::unique_ptr<juce::AudioPluginInstance> instance, const juce::String& error)
    {
        auto slot = weakSlot.lock();
        if (slot == nullptr)
            return;  // Removed while loading (the instance is deleted here, on the message thread)
        slot->loading = false;
        if (instance == nullptr)
        {
            slot->error = error.isNotEmpty() ? error : juce::String ("Could not load the plugin");
            if (onMessage)
                onMessage (slot->description.name + ": " + slot->error);
            return;
        }
        if (stateBase64.isNotEmpty())
        {
            juce::MemoryBlock data;
            if (data.fromBase64Encoding (stateBase64))
                instance->setStateInformation (data.getData(), (int) data.getSize());
        }
        {
            // Prepare and publish it (the audio thread starts using it once it holds the lock again)
            const juce::ScopedLock engineLock (ShepherdHelpers::getEngineLock());
            slot->instance = std::move (instance);
            preparePlugin (*slot, currentSampleRate > 0.0 ? currentSampleRate : sampleRate, currentBlockSize > 0 ? currentBlockSize : blockSize);
        }
    };

    if (description.pluginFormatName == "Shepherd" && description.fileOrIdentifier == "shepherd:circuit-mono")
    {
       #if SHEPHERD_CA72
        auto instance = std::make_unique<LadderSynth>();
        // Calibrate the circuit before taking the engine lock to publish it.
        instance->prepareToPlay (sampleRate, blockSize);
        finishLoading (std::move (instance), {});
       #else
        finishLoading (nullptr, "Ladder Synth is disabled in this build");
       #endif
    }
    else if (BundledInstruments::recognises (description))
    {
        auto instrument = BundledInstruments::create (description);
        finishLoading (std::move (instrument), description.name + " is disabled in this build");
    }
    else
    {
        formatManager.createPluginInstanceAsync (description, sampleRate, blockSize, std::move (finishLoading));
    }
    return slot;
}

std::shared_ptr<AudioEffectModule> TrackAudioEngine::getOrCreateBuiltInEffect (const juce::ValueTree& effect)
{
    const auto uuid = effect.getProperty (TrackAudioIDs::uuid).toString();
    auto it = builtInEffects.find (uuid);
    if (it != builtInEffects.end())
        return it->second;
    const auto type = effect.getProperty (TrackAudioIDs::effectType).toString();
    std::shared_ptr<AudioEffectModule> module = createBuiltInEffect (type);
    if (module == nullptr)
        return {};
    const auto specs = BuiltInEffects::getParameters (type);
    for (int i = 0; i < (int) specs.size(); ++i)
        module->setParameter (i, effect.getProperty (specs[(size_t) i].id, specs[(size_t) i].defaultValue));
    module->bypassed = (bool) effect.getProperty (TrackAudioIDs::bypassed, false);
    if (currentSampleRate > 0.0)
        module->prepare (currentSampleRate, currentBlockSize);
    builtInEffects[uuid] = module;
    return module;
}

void TrackAudioEngine::rebuild()
{
    needsRebuild = false;
    // Sessions saved when Shepherd had a test synth: those tracks play Macro Oscillator instead
    for (int t = 0;; ++t)
    {
        const auto track = getTrackState (t);
        if (! track.isValid())
            break;
        auto audio = track.getChildWithName (TrackAudioIDs::TRACK_AUDIO);
        if (audio.getProperty (TrackAudioIDs::source).toString() != "synth")
            continue;
        for (int i = audio.getNumProperties(); --i >= 0;)
            if (audio.getPropertyName (i).toString().startsWith ("synth_"))
                audio.removeProperty (audio.getPropertyName (i), nullptr);
        juce::String source = "none";
        for (const auto& description : BundledInstruments::descriptions())
            if (BundledInstruments::kindOf (description) == BundledInstruments::Kind::macroOscillator)
                if (auto xml = description.createXml())
                {
                    audio.setProperty (TrackAudioIDs::pluginDescription, xml->toString (juce::XmlElement::TextFormat().singleLine()), nullptr);
                    audio.setProperty (TrackAudioIDs::pluginState, "", nullptr);
                    source = "plugin";
                }
        audio.setProperty (TrackAudioIDs::source, source, nullptr);
    }
    // Sessions with the old track option "fixed velocity": a Velocity effect (127) instead
    for (int t = 0;; ++t)
    {
        auto track = getTrackState (t);
        if (! track.isValid())
            break;
        if (! track.hasProperty (ShepherdIDs::fixedVelocity))
            continue;
        const bool fixed = track.getProperty (ShepherdIDs::fixedVelocity);
        track.removeProperty (ShepherdIDs::fixedVelocity, nullptr);
        if (! fixed)
            continue;
        getTrackAudioState (t);  // Created if needed
        const auto uuid = addEffect (t, "velocity");  // (It rebuilds: the rest of this one finds it)
        setEffectParameter (t, uuid, "minimum", 127.0f);
        setEffectParameter (t, uuid, "maximum", 127.0f);
        return;
    }
    struct Config
    {
        juce::String uuid;
        bool usePlugin = false, useAudio = false;
        std::shared_ptr<PluginSlot> instrument;
        std::vector<TrackRender::Effect> effects;
        std::pair<int, int> inputChannels { -1, -1 };
        juce::String inputTrackUuid;  // Audio tracks that record another track
        float gain = 1.0f, pan = 0.0f;
        bool mute = false, solo = false;
        bool sendMidiToDevice = true;
        bool instrumentMpe = false;
        std::vector<std::shared_ptr<ModTarget>> modTargets;
    };
    std::vector<Config> configs;
    std::map<juce::String, std::shared_ptr<PluginSlot>> usedSlots;
    std::map<juce::String, std::shared_ptr<AudioEffectModule>> usedEffects;
    for (int t = 0;; ++t)
    {
        const auto track = getTrackState (t);
        if (! track.isValid())
            break;
        Config config;
        config.uuid = track.getProperty (ShepherdIDs::uuid).toString();
        const auto audio = track.getChildWithName (TrackAudioIDs::TRACK_AUDIO);
        const auto source = audio.getProperty (TrackAudioIDs::source, "device").toString();
        config.usePlugin = source == "plugin";
        config.useAudio = source == "audio";
        const bool noSource = source == "none";  // The track plays nothing (new sessions start so)
        if (config.useAudio || noSource)
            config.sendMidiToDevice = false;
        config.instrumentMpe = audio.getProperty (TrackAudioIDs::instrumentMpe, false);
        config.gain = juce::Decibels::decibelsToGain ((float) audio.getProperty (TrackAudioIDs::gain, 0.0f), -80.0f);
        config.pan = audio.getProperty (TrackAudioIDs::pan, 0.0f);
        config.mute = audio.getProperty (TrackAudioIDs::mute, false);
        config.solo = audio.getProperty (TrackAudioIDs::solo, false);
        if (config.usePlugin)
        {
            config.sendMidiToDevice = false;
            const auto key = config.uuid + "/instrument";
            const auto descriptionXml = audio.getProperty (TrackAudioIDs::pluginDescription).toString();
            if (const auto description = descriptionFromXml (descriptionXml))
            {
                auto it = pluginSlots.find (key);
                if (it != pluginSlots.end() && it->second->description.fileOrIdentifier == description->fileOrIdentifier)
                    config.instrument = it->second;
                else
                    config.instrument = loadPlugin (*description, audio.getProperty (TrackAudioIDs::pluginState).toString());
                usedSlots[key] = config.instrument;
            }
        }
        else if (config.useAudio)
        {
            // The input recorded (and monitored): its own, or the first two
            const auto own = audio.getProperty (TrackAudioIDs::audioInput).toString();
            if (own.startsWith ("track:"))
                config.inputTrackUuid = own.fromFirstOccurrenceOf ("track:", false, false);
            else
                config.inputChannels = parseChannels (own.isEmpty() ? juce::String ("1-2") : own);
        }
        else if (! noSource)
        {
            config.inputChannels = parseChannels (getEffectiveAudioInput (t));
        }
        for (const auto& effect : audio)
        {
            if (! effect.hasType (TrackAudioIDs::AUDIO_EFFECT))
                continue;
            const auto uuid = effect.getProperty (TrackAudioIDs::uuid).toString();
            TrackRender::Effect entry;
            if (effect.getProperty (TrackAudioIDs::effectType).toString() == "plugin")
            {
                if (const auto description = descriptionFromXml (effect.getProperty (TrackAudioIDs::pluginDescription).toString()))
                {
                    auto it = pluginSlots.find (uuid);
                    entry.plugin = it != pluginSlots.end() ? it->second
                                 : loadPlugin (*description, effect.getProperty (TrackAudioIDs::pluginState).toString());
                    entry.plugin->bypassed = (bool) effect.getProperty (TrackAudioIDs::bypassed, false);
                    usedSlots[uuid] = entry.plugin;
                }
            }
            else
            {
                entry.builtIn = getOrCreateBuiltInEffect (effect);
                if (entry.builtIn != nullptr)
                    usedEffects[uuid] = entry.builtIn;
            }
            if (entry.builtIn != nullptr || entry.plugin != nullptr)
                config.effects.push_back (entry);
        }
        config.modTargets = makeModTargets (t, config.instrument, usedSlots, usedEffects);
        configs.push_back (std::move (config));
    }

    // The render objects (kept per track across rebuilds)
    std::vector<std::shared_ptr<TrackRender>> newRenderTracks;
    std::map<juce::String, std::shared_ptr<TrackRender>> newByUuid;
    for (const auto& config : configs)
    {
        auto it = renderTracksByUuid.find (config.uuid);
        auto render = it != renderTracksByUuid.end() ? it->second : std::make_shared<TrackRender>();
        newRenderTracks.push_back (render);
        newByUuid[config.uuid] = render;
    }
    // The tracks that other tracks record: their index, and a buffer for their audio (made here, not holding the lock)
    std::vector<int> inputTracks (configs.size(), -1);
    std::vector<std::shared_ptr<juce::AudioBuffer<float>>> taps (configs.size());
    for (size_t i = 0; i < configs.size(); ++i)
    {
        if (configs[i].inputTrackUuid.isEmpty())
            continue;
        for (size_t j = 0; j < configs.size(); ++j)
            if (j != i && configs[j].uuid == configs[i].inputTrackUuid)
                inputTracks[i] = (int) j;
        const int source = inputTracks[i];
        if (source >= 0 && taps[(size_t) source] == nullptr)
            taps[(size_t) source] = newRenderTracks[(size_t) source]->tap != nullptr
                ? newRenderTracks[(size_t) source]->tap
                : std::make_shared<juce::AudioBuffer<float>> (2, juce::jmax (currentBlockSize, 2048));
    }
    // Takes for the audio tracks (created here, not while holding the lock)
    std::vector<std::shared_ptr<AudioTake>> newTakes (configs.size());
    for (size_t i = 0; i < configs.size(); ++i)
        if (configs[i].useAudio && newRenderTracks[i]->take == nullptr)
            newTakes[i] = std::make_shared<AudioTake>();
    // Swap (holding the engine lock: the audio thread is not rendering); what is not used anymore is deleted after
    std::vector<std::shared_ptr<TrackRender>> oldRenderTracks;
    std::vector<std::shared_ptr<juce::AudioBuffer<float>>> oldTaps;  // (deleted after, not holding the lock)
    std::vector<std::shared_ptr<ModTarget>> unmodulated;  // Plugin parameters to set back to their own values (after)
    {
        const juce::ScopedLock engineLock (ShepherdHelpers::getEngineLock());
        for (size_t i = 0; i < configs.size(); ++i)
        {
            auto& render = *newRenderTracks[i];
            const bool isNew = render.instrument == nullptr && render.effects.empty() && ! render.usePlugin && render.inputChannels.first < 0;
            render.trackIndex = (int) i;
            render.usePlugin = configs[i].usePlugin;
            render.useAudio = configs[i].useAudio;
            if (newTakes[i] != nullptr)
                render.take = newTakes[i];
            render.instrumentMpe = configs[i].instrumentMpe;
            render.instrument = configs[i].instrument;
            render.effects = configs[i].effects;
            render.inputChannels = configs[i].inputChannels;
            render.inputTrack = inputTracks[i];
            if (render.tap != taps[i])
                oldTaps.push_back (std::exchange (render.tap, taps[i]));
            // The modulation targets: those that stay keep what the audio thread knows of them; the others give the
            // parameters back their own values
            for (auto& target : configs[i].modTargets)
                for (const auto& old : render.modTargets)
                    if (old->controller == target->controller && old->kind == target->kind && old->slot == target->slot && old->module == target->module)
                    {
                        target->written = old->written;
                        target->lastCc = old->lastCc;
                        if (target->kind == ModTarget::Kind::plugin)
                            target->base = old->base.load();
                        target->shown = old->shown.load();
                    }
            for (const auto& old : render.modTargets)
            {
                const bool stays = std::any_of (configs[i].modTargets.begin(), configs[i].modTargets.end(), [&old] (const auto& target)
                    { return target->controller == old->controller && target->slot == old->slot && target->module == old->module; });
                if (stays)
                    continue;
                if (old->kind == ModTarget::Kind::onOff)
                {
                    if (old->module != nullptr)
                        old->module->modulatedOn = -1;
                    else if (old->slot != nullptr)
                        old->slot->modulatedOn = -1;
                }
                else if (old->kind == ModTarget::Kind::builtIn && old->module != nullptr)
                    old->module->setModulatedParameter (old->index, std::numeric_limits<float>::quiet_NaN());
                else if (old->kind == ModTarget::Kind::plugin && old->base >= 0.0f)
                    unmodulated.push_back (old);
            }
            render.modTargets = configs[i].modTargets;
            render.modulatorsText = getTrackAudioState ((int) i, false).getProperty (TrackAudioIDs::modulators).toString();
            render.modulationKeys = modulationKeys ((int) i);
            render.gain = configs[i].gain;
            render.pan = configs[i].pan;
            render.mute = configs[i].mute;
            render.solo = configs[i].solo;
            for (auto* smoothed : { &render.smoothedLeft, &render.smoothedRight })
            {
                if (isNew)
                    smoothed->setCurrentAndTargetValue (configs[i].mute ? 0.0f : configs[i].gain);
                smoothed->reset (currentSampleRate > 0.0 ? currentSampleRate : 44100.0, 0.05);
            }
        }
        std::swap (oldRenderTracks, renderTracks);
        renderTracks = newRenderTracks;
    }
    oldRenderTracks.clear();
    oldTaps.clear();
    masterGain = juce::Decibels::decibelsToGain (getMasterGain(), -80.0f);
    metronomeGain = juce::Decibels::decibelsToGain (getMetronomeVolume(), -60.0f);
    updateMasterEffects();
    for (const auto& target : unmodulated)
        if (auto* parameter = target->getPluginParameter())
            parameter->setValue (target->base);
    renderTracksByUuid = std::move (newByUuid);
    pluginSlots = std::move (usedSlots);
    builtInEffects = std::move (usedEffects);
    for (size_t i = 0; i < configs.size(); ++i)
        updateModulatorParameters ((int) i);
    updateModulationBases();

    // MIDI of the tracks that play a plugin does not go to their devices
    for (size_t i = 0; i < configs.size(); ++i)
    {
        sequencer.setTrackSendsMidiToOutputDevice ((int) i, configs[i].sendMidiToDevice);
        sequencer.setTrackIsAudio ((int) i, configs[i].useAudio);
    }
}

void TrackAudioEngine::valueTreeChildAdded (juce::ValueTree& parent, juce::ValueTree& child)
{
    // New tracks or a new session (loaded): rebuild (later, in the timer)
    if (parent.hasType (ShepherdIDs::STATE) || child.hasType (ShepherdIDs::TRACK) || child.hasType (ShepherdIDs::SESSION))
        needsRebuild = true;
}

void TrackAudioEngine::valueTreeChildRemoved (juce::ValueTree& parent, juce::ValueTree& child, int)
{
    if (parent.hasType (ShepherdIDs::STATE) || child.hasType (ShepherdIDs::TRACK) || child.hasType (ShepherdIDs::SESSION))
        needsRebuild = true;
}

void TrackAudioEngine::valueTreeChildOrderChanged (juce::ValueTree& parent, int, int)
{
    // Tracks moved: the modulators' targets on other tracks know them by index (rebuild)
    if (parent.hasType (ShepherdIDs::SESSION))
        needsRebuild = true;
}

void TrackAudioEngine::valueTreeRedirected (juce::ValueTree&)
{
    needsRebuild = true;
}

void TrackAudioEngine::timerCallback()
{
    if (! pendingCompletions.empty())
        checkPendingCompletions();
    playAutomation();
    applyPluginModulation();
    updateAudioTakes();
    if (++timerTicks % 5 != 0)
        return;
    updateModulationBases();
    syncModulators();
    // Also rebuild if the output devices changed
    juce::StringArray devices;
    for (int t = 0;; ++t)
    {
        const auto track = getTrackState (t);
        if (! track.isValid())
            break;
        devices.add (track.getProperty (ShepherdIDs::outputHardwareDeviceName).toString());
    }
    const auto signature = devices.joinIntoString ("|");
    if (signature != lastDeviceSignature)
    {
        lastDeviceSignature = signature;
        needsRebuild = true;
    }
    if (needsRebuild)
        rebuild();
    updateSettledBpm();
    AudioEffectModule::tempoBpm.store (juce::jmax (1.0, lastSeenBpm));
    updateFreezing();
    updateAudioClips();
}

void TrackAudioEngine::updateSettledBpm()
{
    const double bpm = sequencer.getState().getChildWithName (ShepherdIDs::SESSION).getProperty (ShepherdIDs::bpm, ShepherdDefaults::bpm);
    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    if (bpm != lastSeenBpm)
    {
        lastSeenBpm = bpm;
        lastBpmChangeTime = now;
    }
    if (settledBpm <= 0.0 || (settledBpm != lastSeenBpm && now - lastBpmChangeTime > 0.4))
        settledBpm = lastSeenBpm;
}

double TrackAudioEngine::getSettledClipBpm (Clip& clip) const
{
    return juce::jmax (1.0, settledBpm) * (double) clip.state.getProperty (ShepherdIDs::bpmMultiplier, 1.0);
}

double TrackAudioEngine::getAudioClipStretch (Clip& clip) const
{
    double stretch = juce::jlimit (0.25, 4.0, (double) clip.state.getProperty (AudioClipIDs::audioStretch, 1.0));
    const double audioBpm = clip.state.getProperty (AudioClipIDs::audioBpm, 0.0);
    if ((bool) clip.state.getProperty (AudioClipIDs::audioFollowTempo, false) && audioBpm > 0.0)
        stretch *= audioBpm / getSettledClipBpm (clip);
    return roundedStretch (stretch);
}

//==============================================================================
// Settings (message thread)

void TrackAudioEngine::setSource (int trackIndex, const juce::String& source)
{
    auto audio = getTrackAudioState (trackIndex);
    if (! audio.isValid())
        return;
    if (audio.getProperty (TrackAudioIDs::source).toString() != source)
    {
        // The instrument's and the device's parameters are not there anymore
        removeModulationsOf (trackIndex, "param:");
        removeModulationsOf (trackIndex, "cc:");
    }
    audio.setProperty (TrackAudioIDs::source, source, nullptr);
    rebuild();
}

void TrackAudioEngine::setInstrumentMpe (int trackIndex, bool shouldBeMpe)
{
    auto audio = getTrackAudioState (trackIndex);
    if (! audio.isValid())
        return;
    audio.setProperty (TrackAudioIDs::instrumentMpe, shouldBeMpe, nullptr);
    // Straight to the renderer (no rebuild): it sends the MPE configuration with the next block
    const auto it = renderTracksByUuid.find (getTrackState (trackIndex).getProperty (ShepherdIDs::uuid).toString());
    if (it != renderTracksByUuid.end())
        it->second->instrumentMpe = shouldBeMpe;
}

bool TrackAudioEngine::getInstrumentMpe (int trackIndex)
{
    return getTrackAudioState (trackIndex, false).getProperty (TrackAudioIDs::instrumentMpe, false);
}

void TrackAudioEngine::setInstrument (int trackIndex, const juce::PluginDescription& description)
{
    auto audio = getTrackAudioState (trackIndex);
    if (! audio.isValid())
        return;
    if (auto xml = description.createXml())
        audio.setProperty (TrackAudioIDs::pluginDescription, xml->toString (juce::XmlElement::TextFormat().singleLine()), nullptr);
    audio.setProperty (TrackAudioIDs::pluginState, "", nullptr);
    audio.removeProperty (TrackAudioIDs::shownParameters, nullptr);
    audio.removeProperty (TrackAudioIDs::presetModified, nullptr);
    audio.removeProperty (TrackAudioIDs::parameterPage, nullptr);  // The first page of the new plugin
    audio.setProperty (TrackAudioIDs::source, "plugin", nullptr);
    removeModulationsOf (trackIndex, "param:");  // The new plugin's parameters are others
    removeModulationsOf (trackIndex, "cc:");
    pluginSlots.erase (getTrackState (trackIndex).getProperty (ShepherdIDs::uuid).toString() + "/instrument");
    rebuild();
}

void TrackAudioEngine::setAudioInput (int trackIndex, const juce::String& channels)
{
    auto audio = getTrackAudioState (trackIndex);
    if (! audio.isValid())
        return;
    audio.setProperty (TrackAudioIDs::audioInput, channels, nullptr);
    rebuild();
}

void TrackAudioEngine::setGain (int trackIndex, float decibels)
{
    auto audio = getTrackAudioState (trackIndex);
    if (! audio.isValid())
        return;
    audio.setProperty (TrackAudioIDs::gain, decibels, nullptr);
    if (juce::isPositiveAndBelow (trackIndex, (int) renderTracks.size()))
        renderTracks[(size_t) trackIndex]->gain = juce::Decibels::decibelsToGain (decibels, -80.0f);
}

void TrackAudioEngine::setPan (int trackIndex, float pan)
{
    auto audio = getTrackAudioState (trackIndex);
    if (! audio.isValid())
        return;
    pan = juce::jlimit (-1.0f, 1.0f, pan);
    audio.setProperty (TrackAudioIDs::pan, pan, nullptr);
    if (juce::isPositiveAndBelow (trackIndex, (int) renderTracks.size()))
        renderTracks[(size_t) trackIndex]->pan = pan;
}

void TrackAudioEngine::setMute (int trackIndex, bool shouldBeMuted)
{
    auto audio = getTrackAudioState (trackIndex);
    if (! audio.isValid())
        return;
    audio.setProperty (TrackAudioIDs::mute, shouldBeMuted, nullptr);
    if (juce::isPositiveAndBelow (trackIndex, (int) renderTracks.size()))
        renderTracks[(size_t) trackIndex]->mute = shouldBeMuted;
}

void TrackAudioEngine::setSolo (int trackIndex, bool shouldBeSoloed)
{
    auto audio = getTrackAudioState (trackIndex);
    if (! audio.isValid())
        return;
    audio.setProperty (TrackAudioIDs::solo, shouldBeSoloed, nullptr);
    if (juce::isPositiveAndBelow (trackIndex, (int) renderTracks.size()))
        renderTracks[(size_t) trackIndex]->solo = shouldBeSoloed;
}

void TrackAudioEngine::setMasterGain (float decibels)
{
    auto session = sequencer.getState().getChildWithName (ShepherdIDs::SESSION);
    if (session.isValid())
        session.setProperty (TrackAudioIDs::masterGain, decibels, nullptr);
    masterGain = juce::Decibels::decibelsToGain (decibels, -80.0f);
}

void TrackAudioEngine::setMetronomeVolume (float decibels)
{
    decibels = juce::jlimit (-60.0f, 6.0f, decibels);
    auto session = sequencer.getState().getChildWithName (ShepherdIDs::SESSION);
    if (session.isValid())
        session.setProperty (ShepherdIDs::metronomeVolume, decibels, nullptr);
    metronomeGain = juce::Decibels::decibelsToGain (decibels, -60.0f);
}

float TrackAudioEngine::getMetronomeVolume() const
{
    return sequencer.getState().getChildWithName (ShepherdIDs::SESSION).getProperty (ShepherdIDs::metronomeVolume, 0.0f);
}

namespace
{
    bool isMasterEffect (const juce::String& effect) { return effect == "eq" || effect == "limiter"; }
}

float TrackAudioEngine::getMasterEffectValue (const juce::String& effect, const juce::String& parameter) const
{
    const auto json = juce::JSON::parse (sequencer.getState().getChildWithName (ShepherdIDs::SESSION).getProperty (TrackAudioIDs::masterEffects).toString());
    const auto value = json[juce::Identifier (effect)][juce::Identifier (parameter)];
    if (! value.isVoid())
        return (float) value;
    if (parameter == "on")
        return 0.0f;
    for (const auto& spec : BuiltInEffects::getParameters (effect))
        if (spec.id == parameter)
            return spec.defaultValue;
    return 0.0f;
}

ActionResult TrackAudioEngine::setMasterEffect (const juce::String& effect, const juce::String& parameter, float value)
{
    if (! isMasterEffect (effect))
        return ActionResult::fail ("No master effect " + effect + " (eq or limiter)");
    const auto specs = BuiltInEffects::getParameters (effect);
    const auto spec = std::find_if (specs.begin(), specs.end(), [&] (const auto& s) { return s.id == parameter; });
    if (parameter == "on")
        value = value > 0.5f ? 1.0f : 0.0f;
    else if (spec == specs.end())
        return ActionResult::fail ("No parameter " + parameter + " in the master " + effect);
    else
        value = juce::jlimit (spec->minimum, spec->maximum, value);
    auto session = sequencer.getState().getChildWithName (ShepherdIDs::SESSION);
    if (! session.isValid())
        return ActionResult::fail ("No session");
    auto json = juce::JSON::parse (session.getProperty (TrackAudioIDs::masterEffects).toString());
    if (! json.isObject())
        json = new juce::DynamicObject();
    auto values = json[juce::Identifier (effect)];
    if (! values.isObject())
    {
        values = new juce::DynamicObject();
        json.getDynamicObject()->setProperty (effect, values);
    }
    values.getDynamicObject()->setProperty (parameter, value);
    session.setProperty (TrackAudioIDs::masterEffects, juce::JSON::toString (json, true), nullptr);
    updateMasterEffects();
    return ActionResult::ok();
}

float TrackAudioEngine::getLimiterReductionForDisplay()
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    const double elapsed = now - limiterReductionTime;
    if (elapsed >= 30.0)
    {
        limiterReductionTime = now;
        const float peak = masterLimiterOn.load() ? limiterReduction.exchange (0.0f) : 0.0f;
        limiterReductionShown = juce::jmax (peak, limiterReductionShown - (float) (elapsed * 0.02));
    }
    return limiterReductionShown;
}

void TrackAudioEngine::updateMasterEffects()
{
    // The modules' parameters (atomics) from the session
    for (const auto& [effect, module] : { std::pair<juce::String, AudioEffectModule*> { "eq", masterEq.get() }, { "limiter", masterLimiter.get() } })
    {
        const auto specs = BuiltInEffects::getParameters (effect);
        for (int i = 0; i < (int) specs.size(); ++i)
            module->setParameter (i, getMasterEffectValue (effect, specs[(size_t) i].id));
    }
    masterEqOn = isMasterEffectOn ("eq");
    masterLimiterOn = isMasterEffectOn ("limiter");
}

float TrackAudioEngine::getMasterGain() const
{
    return sequencer.getState().getChildWithName (ShepherdIDs::SESSION).getProperty (TrackAudioIDs::masterGain, 0.0f);
}

std::pair<float, float> TrackAudioEngine::getAndResetMasterPeakLevels()
{
    return { masterPeakLeft.exchange (0.0f), masterPeakRight.exchange (0.0f) };
}

int TrackAudioEngine::getNumPluginParameterPages (int trackIndex, const juce::String& effectUuid) const
{
    const auto slot = effectUuid.isEmpty() ? getInstrumentSlot (trackIndex) : getEffectPluginSlot (trackIndex, effectUuid);
    if (slot == nullptr || slot->instance == nullptr)
        return 1;
    return juce::jmax (1, (slot->instance->getParameters().size() + 7) / 8);
}

int TrackAudioEngine::getPluginParameterPage (int trackIndex, const juce::String& effectUuid)
{
    const auto audio = effectUuid.isEmpty() ? getTrackAudioState (trackIndex, false) : getEffectState (trackIndex, effectUuid);
    return juce::jlimit (0, getNumPluginParameterPages (trackIndex, effectUuid) - 1, (int) audio.getProperty (TrackAudioIDs::parameterPage, 0));
}

void TrackAudioEngine::setPluginParameterPage (int trackIndex, const juce::String& effectUuid, int page)
{
    auto audio = effectUuid.isEmpty() ? getTrackAudioState (trackIndex) : getEffectState (trackIndex, effectUuid);
    if (audio.isValid())
        audio.setProperty (TrackAudioIDs::parameterPage, juce::jlimit (0, getNumPluginParameterPages (trackIndex, effectUuid) - 1, page), nullptr);
}

juce::Array<int> TrackAudioEngine::getShownPluginParameters (int trackIndex, const juce::String& effectUuid)
{
    const auto slot = effectUuid.isEmpty() ? getInstrumentSlot (trackIndex) : getEffectPluginSlot (trackIndex, effectUuid);
    juce::Array<int> indices;
    if (slot == nullptr || slot->instance == nullptr)
        return indices;
    const int numParameters = slot->instance->getParameters().size();
    const int first = getPluginParameterPage (trackIndex, effectUuid) * 8;
    for (int i = first; i < juce::jmin (numParameters, first + 8); ++i)
        indices.add (i);
    return indices;
}

juce::String TrackAudioEngine::getEffectName (int trackIndex, const juce::String& effectUuid)
{
    const auto effect = getEffectState (trackIndex, effectUuid);
    const auto type = effect.getProperty (TrackAudioIDs::effectType).toString();
    if (type != "plugin")
        return BuiltInEffects::getName (type);
    const auto description = descriptionFromXml (effect.getProperty (TrackAudioIDs::pluginDescription).toString());
    return description ? description->name : juce::String ("Plugin");
}

TrackAudioEngine::ControllerInfo TrackAudioEngine::getControllerInfo (int trackIndex, const juce::String& controller)
{
    ControllerInfo info;
    auto fromPlugin = [&info] (PluginSlot* slot, int index)
    {
        if (slot == nullptr || slot->instance == nullptr || ! juce::isPositiveAndBelow (index, slot->instance->getParameters().size()))
            return;
        auto* parameter = slot->instance->getParameters()[index];
        const auto label = parameter->getLabel();
        info.valid = true;
        info.name = parameter->getName (30);
        info.value = parameter->getValue();
        info.valueText = parameter->getCurrentValueAsText() + (label.isNotEmpty() ? " " + label : juce::String());
        info.numSteps = parameter->getNumSteps() > 1 && parameter->getNumSteps() < 128 ? parameter->getNumSteps() : 0;
    };
    auto fromSpec = [&info] (const EffectParameterSpec& spec, float value)
    {
        info.valid = true;
        info.name = spec.name;
        info.value = spec.choices.isEmpty() ? rangeFor (spec).convertTo0to1 (juce::jlimit (spec.minimum, spec.maximum, value))
                                            : value / (float) juce::jmax (1, spec.choices.size() - 1);
        info.numSteps = spec.choices.size();
        const int index = juce::roundToInt (value);
        info.valueText = spec.choices.isEmpty() ? juce::String (value, std::abs (spec.maximum - spec.minimum) > 50.0f ? 0 : 2) + spec.suffix
                                                : spec.choices[juce::jlimit (0, spec.choices.size() - 1, index)];
    };
    // A modulated plugin parameter: its own value (not the modulated one)
    auto ownValue = [this, trackIndex, &controller, &info] (PluginSlot* slot, int index)
    {
        const auto target = findModTarget (trackIndex, controller);
        if (! info.valid || target == nullptr || target->base < 0.0f || slot == nullptr || slot->instance == nullptr)
            return;
        auto* parameter = slot->instance->getParameters()[index];
        const auto label = parameter->getLabel();
        info.value = target->base;
        info.valueText = parameter->getText (info.value, 30) + (label.isNotEmpty() ? " " + label : juce::String());
    };
    if (controller.startsWith ("param:"))
    {
        fromPlugin (getInstrumentSlot (trackIndex).get(), controller.substring (6).getIntValue());
        ownValue (getInstrumentSlot (trackIndex).get(), controller.substring (6).getIntValue());
    }
    else if (controller.startsWith ("mod:"))
    {
        // A modulator's parameter ("mod:1:rate"), or a target's depth ("mod:1:target:2": -1..1 as 0..1)
        const auto parts = juce::StringArray::fromTokens (controller, ":", "");
        const int slot = Modulators::slotIndex (parts[1]);
        const int type = getModulatorType (trackIndex, slot);
        if (type == Modulators::none)
            return info;
        if (parts[2] == "target")
        {
            const auto targets = getModulations (trackIndex, slot);
            const int n = parts[3].getIntValue();
            if (! juce::isPositiveAndBelow (n, (int) targets.size()))
                return info;
            const float depth = targets[(size_t) n].second;
            // (Another track's parameter: "T3 " and its name)
            const auto resolved = resolveModulationTarget (trackIndex, targets[(size_t) n].first);
            const auto target = resolved.track >= 0 ? getControllerInfo (resolved.track, resolved.controller) : ControllerInfo();
            info.valid = true;
            info.name = (resolved.track >= 0 && resolved.track != trackIndex ? "T" + juce::String (resolved.track + 1) + " " : juce::String())
                      + (target.valid ? target.name : resolved.track < 0 ? juce::String ("Missing") : resolved.controller);
            info.value = (depth + 1.0f) * 0.5f;
            info.valueText = (depth > 0.0f ? "+" : "") + juce::String (juce::roundToInt (depth * 100.0f)) + " %";
            return info;
        }
        for (const auto& spec : Modulators::getParameters (type))
            if (spec.id == parts[2])
            {
                fromSpec (spec, getModulatorParameter (trackIndex, slot, spec.id));
                if (const auto text = Modulators::valueText (spec, getModulatorParameter (trackIndex, slot, spec.id)); text.isNotEmpty())
                    info.valueText = text;
                if (Modulators::isInteger (spec))
                    info.numSteps = juce::roundToInt (spec.maximum - spec.minimum) + 1;
                info.name = Modulators::getName (slot, type) + " " + spec.name;
            }
    }
    else if (controller.startsWith ("fx:"))
    {
        const auto rest = controller.substring (3);
        const auto effectUuid = rest.upToFirstOccurrenceOf (":", false, false);
        const auto id = rest.fromFirstOccurrenceOf (":", false, false);
        const auto effect = getEffectState (trackIndex, effectUuid);
        if (! effect.isValid())
            return info;
        const auto type = effect.getProperty (TrackAudioIDs::effectType).toString();
        if (id == "on")
        {
            // Its on/off (not bypassed)
            const bool on = ! (bool) effect.getProperty (TrackAudioIDs::bypassed, false);
            info.valid = true;
            info.name = getEffectName (trackIndex, effectUuid) + " On";
            info.value = on ? 1.0f : 0.0f;
            info.valueText = on ? "On" : "Off";
            info.numSteps = 2;
        }
        else if (type == "plugin")
        {
            fromPlugin (getEffectPluginSlot (trackIndex, effectUuid).get(), id.getIntValue());
            ownValue (getEffectPluginSlot (trackIndex, effectUuid).get(), id.getIntValue());
        }
        else
            for (const auto& spec : BuiltInEffects::getParameters (type))
                if (spec.id == id)
                {
                    fromSpec (spec, (float) effect.getProperty (spec.id, spec.defaultValue));
                    info.name = BuiltInEffects::getName (type) + " " + spec.name;
                }
    }
    return info;
}

void TrackAudioEngine::setControllerValue (int trackIndex, const juce::String& controller, float value)
{
    value = juce::jlimit (0.0f, 1.0f, value);
    auto setPlugin = [this, trackIndex, controller, value] (PluginSlot* slot, int index)
    {
        if (slot == nullptr || slot->instance == nullptr || ! juce::isPositiveAndBelow (index, slot->instance->getParameters().size()))
            return;
        auto* parameter = slot->instance->getParameters()[index];
        if (auto target = findModTarget (trackIndex, controller); target != nullptr && target->kind == ModTarget::Kind::plugin)
        {
            // Modulated: its own value (the audio thread adds the modulation)
            target->base = value;
            parameterChangedByUser (trackIndex, controller, value);
            return;
        }
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost (value);
        parameter->endChangeGesture();
        parameterChangedByUser (trackIndex, controller, parameter->getValue());
    };
    auto denormalise = [value] (const EffectParameterSpec& spec)
    {
        return spec.choices.isEmpty() ? rangeFor (spec).convertFrom0to1 (value) : (float) juce::roundToInt (value * (float) (spec.choices.size() - 1));
    };
    if (controller.startsWith ("param:"))
        setPlugin (getInstrumentSlot (trackIndex).get(), controller.substring (6).getIntValue());
    else if (controller.startsWith ("mod:"))
    {
        const auto parts = juce::StringArray::fromTokens (controller, ":", "");
        const int slot = Modulators::slotIndex (parts[1]);
        if (parts[2] == "target")
        {
            const auto targets = getModulations (trackIndex, slot);
            const int n = parts[3].getIntValue();
            if (juce::isPositiveAndBelow (n, (int) targets.size()))
                setModulation (trackIndex, slot, targets[(size_t) n].first, std::round ((value * 2.0f - 1.0f) * 100.0f) / 100.0f);
            return;
        }
        for (const auto& spec : Modulators::getParameters (getModulatorType (trackIndex, slot)))
            if (spec.id == parts[2])
                setModulatorParameter (trackIndex, slot, spec.id, Modulators::isInteger (spec) ? std::round (rangeFor (spec).convertFrom0to1 (value))
                                                                                              : denormalise (spec));
    }
    else if (controller.startsWith ("fx:"))
    {
        const auto rest = controller.substring (3);
        const auto effectUuid = rest.upToFirstOccurrenceOf (":", false, false);
        const auto id = rest.fromFirstOccurrenceOf (":", false, false);
        const auto effect = getEffectState (trackIndex, effectUuid);
        if (! effect.isValid())
            return;
        const auto type = effect.getProperty (TrackAudioIDs::effectType).toString();
        if (id == "on")
        {
            const bool on = value >= 0.5f;
            if (on == (bool) effect.getProperty (TrackAudioIDs::bypassed, false))
                setEffectBypassed (trackIndex, effectUuid, ! on);
            parameterChangedByUser (trackIndex, controller, on ? 1.0f : 0.0f);
        }
        else if (type == "plugin")
            setPlugin (getEffectPluginSlot (trackIndex, effectUuid).get(), id.getIntValue());
        else
            for (const auto& spec : BuiltInEffects::getParameters (type))
                if (spec.id == id)
                    setEffectParameter (trackIndex, effectUuid, id, denormalise (spec));
    }
}

static juce::StringArray eightOf (const juce::ValueTree& audio, const juce::Identifier& property)
{
    auto knobs = juce::StringArray::fromTokens (audio.getProperty (property).toString(), "|", "");
    while (knobs.size() < 8)
        knobs.add ({});
    knobs.removeRange (8, knobs.size());
    return knobs;
}

juce::String TrackAudioEngine::getMasterKnob (int trackIndex, int knob)
{
    return eightOf (getTrackAudioState (trackIndex, false), TrackAudioIDs::masterKnobs)[knob];
}

int TrackAudioEngine::getMasterKnobOf (int trackIndex, const juce::String& controller)
{
    return controller.isEmpty() ? -1 : eightOf (getTrackAudioState (trackIndex, false), TrackAudioIDs::masterKnobs).indexOf (controller);
}

void TrackAudioEngine::setMasterKnob (int trackIndex, int knob, const juce::String& controller)
{
    auto audio = getTrackAudioState (trackIndex);
    if (! audio.isValid() || ! juce::isPositiveAndBelow (knob, 8))
        return;
    auto knobs = eightOf (audio, TrackAudioIDs::masterKnobs);
    auto names = eightOf (audio, TrackAudioIDs::masterKnobNames);
    for (int k = 0; k < 8; ++k)
        if (controller.isNotEmpty() && knobs[k] == controller)
        {
            knobs.set (k, {});  // One knob per parameter
            names.set (k, {});
        }
    knobs.set (knob, controller);
    names.set (knob, {});
    audio.setProperty (TrackAudioIDs::masterKnobs, knobs.joinIntoString ("|"), nullptr);
    audio.setProperty (TrackAudioIDs::masterKnobNames, names.joinIntoString ("|"), nullptr);
}

juce::String TrackAudioEngine::getMasterKnobName (int trackIndex, int knob)
{
    return eightOf (getTrackAudioState (trackIndex, false), TrackAudioIDs::masterKnobNames)[knob];
}

void TrackAudioEngine::setMasterKnobName (int trackIndex, int knob, const juce::String& name)
{
    auto audio = getTrackAudioState (trackIndex);
    if (! audio.isValid() || ! juce::isPositiveAndBelow (knob, 8))
        return;
    auto names = eightOf (audio, TrackAudioIDs::masterKnobNames);
    names.set (knob, name.removeCharacters ("|").trim());
    audio.setProperty (TrackAudioIDs::masterKnobNames, names.joinIntoString ("|"), nullptr);
}

void TrackAudioEngine::resetMasterKnobs (int trackIndex, const juce::StringArray& controllers, const juce::String& sourceSignature)
{
    auto audio = getTrackAudioState (trackIndex);
    if (! audio.isValid())
        return;
    juce::StringArray knobs (controllers);
    while (knobs.size() < 8)
        knobs.add ({});
    knobs.removeRange (8, knobs.size());
    audio.setProperty (TrackAudioIDs::masterKnobs, knobs.joinIntoString ("|"), nullptr);
    audio.removeProperty (TrackAudioIDs::masterKnobNames, nullptr);
    audio.setProperty (TrackAudioIDs::masterKnobsSource, sourceSignature, nullptr);
}

juce::String TrackAudioEngine::getMasterKnobsSignature (int trackIndex)
{
    return getTrackAudioState (trackIndex, false).getProperty (TrackAudioIDs::masterKnobsSource).toString();
}

juce::StringArray TrackAudioEngine::getDefaultMasterControllers (int trackIndex, int limit)
{
    juce::StringArray controllers;
    const auto audio = getTrackAudioState (trackIndex, false);
    const auto source = audio.getProperty (TrackAudioIDs::source).toString();
    if (source == "plugin")
    {
        if (auto slot = getInstrumentSlot (trackIndex); slot != nullptr && slot->instance != nullptr)
        {
           #if SHEPHERD_CA72
            if (slot->description.fileOrIdentifier == LadderSynth::identifier)  // Its main controls, not its first ones
            {
                for (const auto index : LadderSynth::macroParameters)
                    if (controllers.size() < limit)
                        controllers.add ("param:" + juce::String (index));
                return controllers;
            }
           #endif
            for (int i = 0; i < juce::jmin (limit, slot->instance->getParameters().size()); ++i)
                controllers.add ("param:" + juce::String (i));
        }
        return controllers;
    }
    if (source == "device" || source == "none" || source.isEmpty())
        return controllers;  // See TrackControllers::getDefaults
    // Audio tracks: the parameters of the effects, in order
    for (const auto& effect : audio)
    {
        if (! effect.hasType (TrackAudioIDs::AUDIO_EFFECT))
            continue;
        const auto uuid = effect.getProperty (TrackAudioIDs::uuid).toString();
        const auto type = effect.getProperty (TrackAudioIDs::effectType).toString();
        if (type == "plugin")
        {
            if (auto slot = getEffectPluginSlot (trackIndex, uuid); slot != nullptr && slot->instance != nullptr)
                for (int i = 0; i < slot->instance->getParameters().size() && controllers.size() < limit; ++i)
                    controllers.add ("fx:" + uuid + ":" + juce::String (i));
        }
        else
            for (const auto& spec : BuiltInEffects::getParameters (type))
                if (controllers.size() < limit)
                    controllers.add ("fx:" + uuid + ":" + spec.id);
    }
    return controllers;
}

float TrackAudioEngine::getEffectInputLevel (const juce::String& effectUuid) const
{
    const auto it = builtInEffects.find (effectUuid);
    return it != builtInEffects.end() ? it->second->inputLevelDb.load() : -100.0f;
}

juce::String TrackAudioEngine::addEffect (int trackIndex, const juce::String& type, const juce::PluginDescription* plugin)
{
    auto audio = getTrackAudioState (trackIndex);
    if (! audio.isValid())
        return {};
    juce::ValueTree effect (TrackAudioIDs::AUDIO_EFFECT);
    const auto uuid = juce::Uuid().toString();
    effect.setProperty (TrackAudioIDs::uuid, uuid, nullptr);
    effect.setProperty (TrackAudioIDs::effectType, type, nullptr);
    effect.setProperty (TrackAudioIDs::bypassed, false, nullptr);
    if (plugin != nullptr)
    {
        if (auto xml = plugin->createXml())
            effect.setProperty (TrackAudioIDs::pluginDescription, xml->toString (juce::XmlElement::TextFormat().singleLine()), nullptr);
    }
    else
    {
        for (const auto& spec : BuiltInEffects::getParameters (type))
            effect.setProperty (spec.id, spec.defaultValue, nullptr);
    }
    // MIDI effects after the other MIDI effects, before the audio effects (they play first); the others at the end
    int position = -1;
    if (MidiEffects::isMidiType (type))
    {
        int firstEffect = -1, afterMidi = -1;
        for (int i = 0; i < audio.getNumChildren(); ++i)
        {
            const auto child = audio.getChild (i);
            if (! child.hasType (TrackAudioIDs::AUDIO_EFFECT))
                continue;
            if (firstEffect < 0)
                firstEffect = i;
            if (MidiEffects::isMidiType (child.getProperty (TrackAudioIDs::effectType).toString()))
                afterMidi = i + 1;
        }
        position = afterMidi >= 0 ? afterMidi : firstEffect;
    }
    audio.addChild (effect, position, nullptr);
    rebuild();
    return uuid;
}

void TrackAudioEngine::removeEffect (int trackIndex, const juce::String& effectUuid)
{
    auto effect = getEffectState (trackIndex, effectUuid);
    if (! effect.isValid())
        return;
    effect.getParent().removeChild (effect, nullptr);
    removeModulationsOf (trackIndex, "fx:" + effectUuid + ":");
    rebuild();
}

void TrackAudioEngine::moveEffect (int trackIndex, const juce::String& effectUuid, int delta)
{
    auto effect = getEffectState (trackIndex, effectUuid);
    if (! effect.isValid())
        return;
    auto parent = effect.getParent();
    const int index = parent.indexOf (effect);
    // Effects are the only children of TRACK_AUDIO
    const int newIndex = juce::jlimit (0, parent.getNumChildren() - 1, index + delta);
    if (newIndex != index)
    {
        parent.moveChild (index, newIndex, nullptr);
        rebuild();
    }
}

void TrackAudioEngine::setEffectBypassed (int trackIndex, const juce::String& effectUuid, bool shouldBeBypassed)
{
    auto effect = getEffectState (trackIndex, effectUuid);
    if (! effect.isValid())
        return;
    effect.setProperty (TrackAudioIDs::bypassed, shouldBeBypassed, nullptr);
    auto it = builtInEffects.find (effectUuid);
    if (it != builtInEffects.end())
    {
        it->second->bypassed = shouldBeBypassed;
    }
    else if (auto slot = getEffectPluginSlot (trackIndex, effectUuid))
    {
        slot->bypassed = shouldBeBypassed;
    }
}

void TrackAudioEngine::setEffectParameter (int trackIndex, const juce::String& effectUuid, const juce::String& parameterId, float value)
{
    auto effect = getEffectState (trackIndex, effectUuid);
    if (! effect.isValid())
        return;
    effect.setProperty (parameterId, value, nullptr);
    const auto specs = BuiltInEffects::getParameters (effect.getProperty (TrackAudioIDs::effectType).toString());
    for (const auto& spec : specs)
        if (spec.id == parameterId)
            parameterChangedByUser (trackIndex, "fx:" + effectUuid + ":" + parameterId,
                                    spec.choices.isEmpty() ? rangeFor (spec).convertTo0to1 (juce::jlimit (spec.minimum, spec.maximum, value))
                                                           : value / (float) juce::jmax (1, spec.choices.size() - 1));
    auto it = builtInEffects.find (effectUuid);
    if (it == builtInEffects.end())
        return;
    for (int i = 0; i < (int) specs.size(); ++i)
        if (specs[(size_t) i].id == parameterId)
            it->second->setParameter (i, value);
}

std::shared_ptr<PluginSlot> TrackAudioEngine::getInstrumentSlot (int trackIndex) const
{
    const auto it = pluginSlots.find (getTrackState (trackIndex).getProperty (ShepherdIDs::uuid).toString() + "/instrument");
    return it != pluginSlots.end() ? it->second : nullptr;
}

juce::String TrackAudioEngine::getInstrumentNoteName (int trackIndex, int note) const
{
    const auto slot = getInstrumentSlot (trackIndex);
    return slot != nullptr && slot->instance != nullptr ? BundledInstruments::getNoteName (*slot->instance, note) : juce::String();
}

std::shared_ptr<PluginSlot> TrackAudioEngine::getEffectPluginSlot (int, const juce::String& effectUuid) const
{
    const auto it = pluginSlots.find (effectUuid);
    return it != pluginSlots.end() ? it->second : nullptr;
}

void TrackAudioEngine::storePluginStates()
{
    // The modulated parameters with their own values while their states are taken (the modulation goes on in the
    // next timer tick: applyPluginModulation, on this thread too)
    for (const auto& render : renderTracks)
        for (auto& target : render->modTargets)
            if (auto* parameter = target->getPluginParameter(); parameter != nullptr && target->base >= 0.0f)
            {
                parameter->setValue (target->base);
                target->written = parameter->getValue();
            }
    for (int t = 0;; ++t)
    {
        const auto track = getTrackState (t);
        if (! track.isValid())
            break;
        auto audio = track.getChildWithName (TrackAudioIDs::TRACK_AUDIO);
        if (! audio.isValid())
            continue;
        auto store = [] (juce::ValueTree tree, const std::shared_ptr<PluginSlot>& slot)
        {
            if (slot == nullptr || slot->instance == nullptr)
                return;
            juce::MemoryBlock data;
            slot->instance->getStateInformation (data);
            tree.setProperty (TrackAudioIDs::pluginState, data.toBase64Encoding(), nullptr);
        };
        store (audio, getInstrumentSlot (t));
        for (auto effect : audio)
            if (effect.getProperty (TrackAudioIDs::effectType).toString() == "plugin")
                store (effect, getEffectPluginSlot (t, effect.getProperty (TrackAudioIDs::uuid).toString()));
    }
}

std::pair<float, float> TrackAudioEngine::getAndResetPeakLevels (int trackIndex)
{
    if (! juce::isPositiveAndBelow (trackIndex, (int) renderTracks.size()))
        return { 0.0f, 0.0f };
    auto& track = *renderTracks[(size_t) trackIndex];
    return { track.peakLeft.exchange (0.0f), track.peakRight.exchange (0.0f) };
}

juce::StringArray TrackAudioEngine::getInputChannelNames() const
{
    if (auto* device = deviceManager.getCurrentAudioDevice())
    {
        juce::StringArray names;
        const auto active = device->getActiveInputChannels();
        const auto all = device->getInputChannelNames();
        for (int i = 0; i < all.size(); ++i)
            if (active[i])
                names.add (all[i]);
        return names;
    }
    return {};
}

juce::String TrackAudioEngine::getEffectiveAudioInput (int trackIndex) const
{
    const auto track = getTrackState (trackIndex);
    const auto own = track.getChildWithName (TrackAudioIDs::TRACK_AUDIO).getProperty (TrackAudioIDs::audioInput).toString();
    if (own == "none")
        return {};
    if (own.startsWith ("track:"))
        return {};  // (another track: audio tracks only)
    if (own.isNotEmpty())
        return own;
    // The inputs of the track's output device (hardwareDevices.json, "audioInputChannels")
    const auto deviceName = track.getProperty (ShepherdIDs::outputHardwareDeviceName).toString();
    for (const auto& device : sequencer.getState().getChildWithName (ShepherdIDs::HARDWARE_DEVICES))
        if (device.getProperty (ShepherdIDs::shortName).toString() == deviceName || device.getProperty (ShepherdIDs::name).toString() == deviceName)
            return device.getProperty (ShepherdIDs::audioInputChannels).toString();
    return {};
}

//==============================================================================
// Modulators (Modulators.h)

bool TrackAudioEngine::canBeModulated (const juce::String& controller)
{
    const auto local = controller.startsWith ("track:") ? controller.fromFirstOccurrenceOf ("/", false, false) : controller;
    return local.startsWith ("param:") || local.startsWith ("fx:") || local.startsWith ("cc:");
}

bool TrackAudioEngine::isModulatedByOtherTracks (int trackIndex) const
{
    if (auto render = getRenderTrack (trackIndex))
        for (const auto& target : render->modTargets)
            for (const auto& source : target->sources)
                if (source->track != trackIndex)
                    return true;
    return false;
}

int TrackAudioEngine::getTrackIndexOf (const juce::String& uuid) const
{
    for (int t = 0;; ++t)
    {
        const auto track = getTrackState (t);
        if (! track.isValid())
            return -1;
        if (track.getProperty (ShepherdIDs::uuid).toString() == uuid)
            return t;
    }
}

TrackAudioEngine::ModulationTarget TrackAudioEngine::resolveModulationTarget (int trackIndex, const juce::String& key) const
{
    // "track:<uuid>/<controller>": that track's (-1 if there is none); otherwise the modulator's own track's
    if (! key.startsWith ("track:"))
        return { trackIndex, key };
    const auto uuid = key.fromFirstOccurrenceOf ("track:", false, false).upToFirstOccurrenceOf ("/", false, false);
    return { getTrackIndexOf (uuid), key.fromFirstOccurrenceOf ("/", false, false) };
}

juce::String TrackAudioEngine::modulationTargetKey (int trackIndex, int targetTrack, const juce::String& controller) const
{
    if (targetTrack == trackIndex)
        return controller;
    return "track:" + getTrackState (targetTrack).getProperty (ShepherdIDs::uuid).toString() + "/" + controller;
}

juce::Colour TrackAudioEngine::modulatorColour (int slot)
{
    static const juce::Colour colours[] { juce::Colour (0xff3ec8ff), juce::Colour (0xffc77dff), juce::Colour (0xffffb02e), juce::Colour (0xff5ee08a) };
    return colours[juce::jlimit (0, Modulators::numSlots - 1, slot)];
}

juce::var TrackAudioEngine::getModulatorsJson (int trackIndex)
{
    const auto text = getTrackAudioState (trackIndex, false).getProperty (TrackAudioIDs::modulators).toString();
    if (text.isEmpty())
        return {};
    const auto it = modulatorsJsonCache.find (text);
    if (it != modulatorsJsonCache.end())
        return it->second;
    if (modulatorsJsonCache.size() > 64)
        modulatorsJsonCache.clear();
    return modulatorsJsonCache[text] = juce::JSON::parse (text);
}

void TrackAudioEngine::setModulatorsJson (int trackIndex, const juce::var& json)
{
    auto audio = getTrackAudioState (trackIndex);
    if (! audio.isValid())
        return;
    const bool empty = ! json.isObject() || json.getDynamicObject()->getProperties().isEmpty();
    if (empty)
        audio.removeProperty (TrackAudioIDs::modulators, nullptr);
    else
        audio.setProperty (TrackAudioIDs::modulators, juce::JSON::toString (json, true), nullptr);
}

juce::var TrackAudioEngine::getSlotJson (const juce::var& json, int slot)
{
    return juce::isPositiveAndBelow (slot, Modulators::numSlots) ? json[juce::Identifier (Modulators::slotId (slot))] : juce::var();
}

std::shared_ptr<TrackAudioEngine::TrackRender> TrackAudioEngine::getRenderTrack (int trackIndex) const
{
    return juce::isPositiveAndBelow (trackIndex, (int) renderTracks.size()) ? renderTracks[(size_t) trackIndex] : nullptr;
}

int TrackAudioEngine::getModulatorType (int trackIndex, int slot)
{
    return Modulators::typeIndex (getSlotJson (getModulatorsJson (trackIndex), slot)["type"].toString());
}

std::array<float, Modulators::maxParameters> TrackAudioEngine::getModulatorValues (int trackIndex, int slot)
{
    std::array<float, Modulators::maxParameters> values {};
    const auto specs = Modulators::getParameters (getModulatorType (trackIndex, slot));
    for (int i = 0; i < (int) specs.size() && i < Modulators::maxParameters; ++i)
        values[(size_t) i] = getModulatorParameter (trackIndex, slot, specs[(size_t) i].id);
    return values;
}

int TrackAudioEngine::getFirstEmptyModulatorSlot (int trackIndex)
{
    for (int slot = 0; slot < Modulators::numSlots; ++slot)
        if (getModulatorType (trackIndex, slot) == Modulators::none)
            return slot;
    return -1;
}

float TrackAudioEngine::getModulatorParameter (int trackIndex, int slot, const juce::String& parameter)
{
    const auto values = getSlotJson (getModulatorsJson (trackIndex), slot);
    const auto value = values[juce::Identifier (parameter)];
    if (! value.isVoid() && ! value.isObject() && ! value.isString())
        return (float) value;
    for (const auto& spec : Modulators::getParameters (Modulators::typeIndex (values["type"].toString())))
        if (spec.id == parameter)
            return spec.defaultValue;
    return 0.0f;
}

void TrackAudioEngine::updateModulatorParameters (int trackIndex)
{
    auto render = getRenderTrack (trackIndex);
    if (render == nullptr)
        return;
    for (int slot = 0; slot < Modulators::numSlots; ++slot)
    {
        const int type = getModulatorType (trackIndex, slot);
        const auto specs = Modulators::getParameters (type);
        for (int i = 0; i < (int) specs.size() && i < Modulators::maxParameters; ++i)
            render->modulatorParameters[(size_t) slot][(size_t) i] = getModulatorParameter (trackIndex, slot, specs[(size_t) i].id);
        render->modulatorType[(size_t) slot] = type;  // (after its parameters)
    }
}

namespace
{
    /** A slot's object in the modulators' JSON (made if missing). */
    juce::var slotObject (juce::var& json, int slot)
    {
        if (! json.isObject())
            json = new juce::DynamicObject();
        auto values = json[juce::Identifier (Modulators::slotId (slot))];
        if (! values.isObject())
        {
            values = new juce::DynamicObject();
            json.getDynamicObject()->setProperty (Modulators::slotId (slot), values);
        }
        return values;
    }
}

ActionResult TrackAudioEngine::setModulatorType (int trackIndex, int slot, const juce::String& type)
{
    if (! juce::isPositiveAndBelow (slot, Modulators::numSlots))
        return ActionResult::fail ("No modulator slot " + juce::String (slot + 1) + " (1 to " + juce::String (Modulators::numSlots) + ")");
    const int typeIndex = Modulators::typeIndex (type);
    if (typeIndex < 0 && type != "none" && type.isNotEmpty())
        return ActionResult::fail ("Unknown modulator type: " + type + " (" + Modulators::types().joinIntoString (", ") + " or none)");
    auto json = getModulatorsJson (trackIndex).clone();
    if (typeIndex < 0)
    {
        // Empty: its targets go back to their own values
        if (auto* object = json.getDynamicObject())
            object->removeProperty (Modulators::slotId (slot));
    }
    else if (getModulatorType (trackIndex, slot) != typeIndex)
    {
        // Another type: its parameters start from their defaults; it keeps its targets
        const auto targets = getSlotJson (json, slot)["targets"];
        auto* values = new juce::DynamicObject();
        values->setProperty ("type", Modulators::types()[typeIndex]);
        if (targets.isObject())
            values->setProperty ("targets", targets);
        if (! json.isObject())
            json = new juce::DynamicObject();
        json.getDynamicObject()->setProperty (Modulators::slotId (slot), juce::var (values));
    }
    setModulatorsJson (trackIndex, json);
    updateModulatorParameters (trackIndex);
    rebuild();
    return ActionResult::ok();
}

ActionResult TrackAudioEngine::setModulatorParameter (int trackIndex, int slot, const juce::String& parameter, float value)
{
    const int type = getModulatorType (trackIndex, slot);
    if (type == Modulators::none)
        return ActionResult::fail ("Modulator slot " + juce::String (slot + 1) + " is empty (set its type first)");
    const auto specs = Modulators::getParameters (type);
    const auto spec = std::find_if (specs.begin(), specs.end(), [&parameter] (const auto& s) { return s.id == parameter; });
    if (spec == specs.end())
        return ActionResult::fail ("No parameter " + parameter + " in " + Modulators::typeName (type));
    value = juce::jlimit (spec->minimum, spec->maximum, value);
    if (! spec->choices.isEmpty() || Modulators::isInteger (*spec))
        value = (float) juce::roundToInt (value);
    auto json = getModulatorsJson (trackIndex).clone();
    slotObject (json, slot).getDynamicObject()->setProperty (parameter, std::round ((double) value * 1000.0) / 1000.0);
    setModulatorsJson (trackIndex, json);
    updateModulatorParameters (trackIndex);
    parameterChangedByUser (trackIndex, "mod:" + Modulators::slotId (slot) + ":" + parameter,
                            spec->choices.isEmpty() ? rangeFor (*spec).convertTo0to1 (value) : value / (float) juce::jmax (1, spec->choices.size() - 1));
    return ActionResult::ok();
}

std::vector<std::pair<juce::String, float>> TrackAudioEngine::getModulations (int trackIndex, int slot)
{
    std::vector<std::pair<juce::String, float>> targets;
    const auto object = getSlotJson (getModulatorsJson (trackIndex), slot)["targets"];
    if (auto* dynamic = object.getDynamicObject())
        for (const auto& property : dynamic->getProperties())
            targets.push_back ({ property.name.toString(), (float) property.value });
    return targets;
}

ActionResult TrackAudioEngine::setModulation (int trackIndex, int slot, const juce::String& controller, float depth)
{
    if (! juce::isPositiveAndBelow (slot, Modulators::numSlots))
        return ActionResult::fail ("No modulator slot " + juce::String (slot + 1) + " (1 to " + juce::String (Modulators::numSlots) + ")");
    const int type = getModulatorType (trackIndex, slot);
    if (type == Modulators::none)
        return ActionResult::fail ("Modulator slot " + juce::String (slot + 1) + " is empty (set its type first)");
    if (! canBeModulated (controller))
        return ActionResult::fail ("Can't modulate " + controller + " (a parameter of the instrument, an effect or the device: param:, fx: or cc:;"
                                   " of another track: track:<uuid>/<parameter>)");
    // The parameter, of this track or another
    const auto target = resolveModulationTarget (trackIndex, controller);
    if (target.track < 0)
        return ActionResult::fail ("No track " + controller.fromFirstOccurrenceOf ("track:", false, false).upToFirstOccurrenceOf ("/", false, false));
    if (! target.controller.startsWith ("cc:") && ! getControllerInfo (target.track, target.controller).valid)
        return ActionResult::fail ((target.track == trackIndex ? juce::String ("The track") : "Track " + juce::String (target.track + 1))
                                   + " has no parameter " + target.controller);
    return setModulationKey (trackIndex, slot, modulationTargetKey (trackIndex, target.track, target.controller), depth);
}

ActionResult TrackAudioEngine::setModulationKey (int trackIndex, int slot, const juce::String& controller, float depth)
{
    const int type = getModulatorType (trackIndex, slot);
    depth = juce::jlimit (-1.0f, 1.0f, depth);
    const auto targets = getModulations (trackIndex, slot);
    const bool existed = std::any_of (targets.begin(), targets.end(), [&controller] (const auto& t) { return t.first == controller; });
    if (! existed && (int) targets.size() >= Modulators::maxTargets)
        return ActionResult::fail (Modulators::getName (slot, type) + " has " + juce::String (Modulators::maxTargets) + " targets already");
    auto json = getModulatorsJson (trackIndex).clone();
    auto values = slotObject (json, slot);
    auto targetsObject = values["targets"];
    if (! targetsObject.isObject())
    {
        targetsObject = new juce::DynamicObject();
        values.getDynamicObject()->setProperty ("targets", targetsObject);
    }
    targetsObject.getDynamicObject()->setProperty (controller, std::round ((double) depth * 1000.0) / 1000.0);
    setModulatorsJson (trackIndex, json);
    // A new target: the engine finds its parameter; one there: only its depth
    const auto resolved = resolveModulationTarget (trackIndex, controller);
    auto target = existed ? findModTarget (resolved.track, resolved.controller) : nullptr;
    if (auto* source = target != nullptr ? target->findSource (trackIndex, slot) : nullptr)
        source->depth = depth;
    else
        rebuild();
    return ActionResult::ok();
}

ActionResult TrackAudioEngine::removeModulation (int trackIndex, int slot, const juce::String& controller)
{
    if (! juce::isPositiveAndBelow (slot, Modulators::numSlots))
        return ActionResult::fail ("No modulator slot " + juce::String (slot + 1) + " (1 to " + juce::String (Modulators::numSlots) + ")");
    auto json = getModulatorsJson (trackIndex).clone();
    auto* targets = getSlotJson (json, slot)["targets"].getDynamicObject();
    // (Another track's parameter: as its key, or with this track's uuid for one of its own)
    const auto resolved = resolveModulationTarget (trackIndex, controller);
    const auto key = resolved.track >= 0 ? modulationTargetKey (trackIndex, resolved.track, resolved.controller) : controller;
    if (targets == nullptr || ! targets->hasProperty (key))
        return ActionResult::fail ("Modulator " + juce::String (slot + 1) + " does not modulate " + controller);
    targets->removeProperty (key);
    setModulatorsJson (trackIndex, json);
    rebuild();
    return ActionResult::ok();
}

void TrackAudioEngine::removeModulationsOf (int trackIndex, const juce::String& prefix)
{
    // The targets of the track's parameters that start with it, by the modulators of all the tracks
    for (int t = 0; getTrackState (t).isValid(); ++t)
    {
        auto json = getModulatorsJson (t).clone();
        bool changed = false;
        for (int slot = 0; slot < Modulators::numSlots; ++slot)
            if (auto* targets = getSlotJson (json, slot)["targets"].getDynamicObject())
                for (int i = targets->getProperties().size(); --i >= 0;)
                {
                    const auto name = targets->getProperties().getName (i).toString();
                    const auto target = resolveModulationTarget (t, name);
                    if (target.track == trackIndex && target.controller.startsWith (prefix))
                    {
                        targets->removeProperty (name);
                        changed = true;
                    }
                }
        if (changed)
            setModulatorsJson (t, json);
    }
}

std::shared_ptr<TrackAudioEngine::ModTarget> TrackAudioEngine::findModTarget (int trackIndex, const juce::String& controller) const
{
    if (auto render = getRenderTrack (trackIndex))
        for (const auto& target : render->modTargets)
            if (target->controller == controller)
                return target;
    return nullptr;
}

float TrackAudioEngine::getModulatorOutput (int trackIndex, int slot)
{
    auto render = getRenderTrack (trackIndex);
    return render != nullptr && juce::isPositiveAndBelow (slot, Modulators::numSlots) ? render->modulatorOutput[(size_t) slot].load() : 0.0f;
}

int TrackAudioEngine::getModulatorStep (int trackIndex, int slot)
{
    auto render = getRenderTrack (trackIndex);
    return render != nullptr && juce::isPositiveAndBelow (slot, Modulators::numSlots) ? render->modulatorStep[(size_t) slot].load() : 0;
}

TrackAudioEngine::ModulationInfo TrackAudioEngine::getModulationInfo (int trackIndex, const juce::String& controller)
{
    ModulationInfo info;
    float low = 0.0f, high = 0.0f;
    int count = 0;
    // By the modulators of this track and of the others
    for (int t = 0; getTrackState (t).isValid(); ++t)
    for (int slot = 0; slot < Modulators::numSlots; ++slot)
    {
        const int type = getModulatorType (t, slot);
        if (type == Modulators::none)
            continue;
        for (const auto& [key, depth] : getModulations (t, slot))
        {
            const auto target = resolveModulationTarget (t, key);
            if (target.track != trackIndex || target.controller != controller || depth == 0.0f)
                continue;
            const auto range = Modulators::outputRange (Modulators::isUnipolar (type, getModulatorValues (t, slot)));
            low += juce::jmin (depth * range.getStart(), depth * range.getEnd());
            high += juce::jmax (depth * range.getStart(), depth * range.getEnd());
            info.colour = count++ == 0 ? modulatorColour (slot) : juce::Colours::white;
        }
    }
    if (count == 0)
        return info;
    float base = -1.0f;
    const auto target = findModTarget (trackIndex, controller);
    if (target != nullptr && target->kind != ModTarget::Kind::onOff && target->base >= 0.0f)
        base = target->base;
    else if (controller.startsWith ("cc:"))
        base = getExternalControllerValue != nullptr ? getExternalControllerValue (trackIndex, controller) : -1.0f;
    else
        base = getControllerInfo (trackIndex, controller).value;
    if (base < 0.0f)
        return info;
    info.modulated = true;
    info.base = base;
    info.minimum = juce::jlimit (0.0f, 1.0f, base + low);
    info.maximum = juce::jlimit (0.0f, 1.0f, base + high);
    info.current = target != nullptr ? target->shown.load() : -1.0f;
    return info;
}

std::vector<std::shared_ptr<TrackAudioEngine::ModTarget>> TrackAudioEngine::makeModTargets (int trackIndex, const std::shared_ptr<PluginSlot>& instrument,
    const std::map<juce::String, std::shared_ptr<PluginSlot>>& slots, const std::map<juce::String, std::shared_ptr<AudioEffectModule>>& effects)
{
    std::vector<std::shared_ptr<ModTarget>> targets;
    const auto trackState = getTrackState (trackIndex);
    const auto source = trackState.getChildWithName (TrackAudioIDs::TRACK_AUDIO).getProperty (TrackAudioIDs::source, "device").toString();
    // The parameters of this track that the modulators of any track move
    for (int s = 0; getTrackState (s).isValid(); ++s)
    for (int slot = 0; slot < Modulators::numSlots; ++slot)
    {
        if (getModulatorType (s, slot) == Modulators::none)
            continue;
        for (const auto& [key, depth] : getModulations (s, slot))
        {
            const auto resolved = resolveModulationTarget (s, key);
            if (resolved.track != trackIndex)
                continue;
            const auto& controller = resolved.controller;
            auto addSource = [s, slot, depth = depth] (ModTarget& target)
            {
                auto source = std::make_unique<ModTarget::Source>();
                source->track = s;
                source->slot = slot;
                source->depth = depth;
                target.sources.push_back (std::move (source));
            };
            auto existing = std::find_if (targets.begin(), targets.end(), [&controller] (const auto& t) { return t->controller == controller; });
            if (existing != targets.end())
            {
                addSource (**existing);
                continue;
            }
            auto target = std::make_shared<ModTarget>();
            target->controller = controller;
            addSource (*target);
            if (controller.startsWith ("param:"))
            {
                if (instrument == nullptr)
                    continue;
                target->kind = ModTarget::Kind::plugin;
                target->slot = instrument;
                target->index = controller.substring (6).getIntValue();
            }
            else if (controller.startsWith ("fx:"))
            {
                const auto rest = controller.substring (3);
                const auto effectUuid = rest.upToFirstOccurrenceOf (":", false, false);
                const auto id = rest.fromFirstOccurrenceOf (":", false, false);
                const auto effect = getEffectState (trackIndex, effectUuid);
                const auto type = effect.getProperty (TrackAudioIDs::effectType).toString();
                const auto pluginIt = slots.find (effectUuid);
                const auto moduleIt = effects.find (effectUuid);
                if (id == "on")
                {
                    // Its on/off (a plugin's or a built-in effect's)
                    target->kind = ModTarget::Kind::onOff;
                    if (type == "plugin" && pluginIt != slots.end())
                        target->slot = pluginIt->second;
                    else if (type != "plugin" && moduleIt != effects.end())
                        target->module = moduleIt->second;
                    else
                        continue;
                }
                else if (type == "plugin")
                {
                    if (pluginIt == slots.end())
                        continue;
                    target->kind = ModTarget::Kind::plugin;
                    target->slot = pluginIt->second;
                    target->index = id.getIntValue();
                }
                else
                {
                    if (moduleIt == effects.end())
                        continue;
                    const auto specs = BuiltInEffects::getParameters (type);
                    const auto spec = std::find_if (specs.begin(), specs.end(), [&id] (const auto& s) { return s.id == id; });
                    if (spec == specs.end())
                        continue;
                    target->kind = ModTarget::Kind::builtIn;
                    target->module = moduleIt->second;
                    target->index = (int) std::distance (specs.begin(), spec);
                    target->range = rangeFor (*spec);
                    target->numChoices = spec->choices.size();
                }
            }
            else if (controller.startsWith ("cc:"))
            {
                if (source != "device")
                    continue;
                target->kind = ModTarget::Kind::cc;
                target->cc = juce::jlimit (0, 127, controller.substring (3).getIntValue());
                target->channel = juce::jlimit (1, 16, sequencer.getTrackMidiOutputChannel (trackIndex));
                if (getExternalControllerValue != nullptr)
                    target->base = getExternalControllerValue (trackIndex, controller);
            }
            else
                continue;
            targets.push_back (target);
        }
    }
    return targets;
}

juce::String TrackAudioEngine::modulationKeys (int trackIndex)
{
    juce::String keys;
    for (int slot = 0; slot < Modulators::numSlots; ++slot)
    {
        keys << slot << getModulatorType (trackIndex, slot) << ":";
        for (const auto& target : getModulations (trackIndex, slot))
            keys << target.first << ",";
        keys << "|";
    }
    return keys;
}

void TrackAudioEngine::syncModulators()
{
    for (int t = 0; t < (int) renderTracks.size(); ++t)
    {
        auto& render = *renderTracks[(size_t) t];
        const auto text = getTrackAudioState (t, false).getProperty (TrackAudioIDs::modulators).toString();
        if (text == render.modulatorsText)
            continue;
        render.modulatorsText = text;
        updateModulatorParameters (t);
        if (modulationKeys (t) != render.modulationKeys)
        {
            needsRebuild = true;
            continue;
        }
        for (int slot = 0; slot < Modulators::numSlots; ++slot)
            for (const auto& [key, depth] : getModulations (t, slot))
            {
                const auto resolved = resolveModulationTarget (t, key);
                auto target = findModTarget (resolved.track, resolved.controller);
                if (auto* source = target != nullptr ? target->findSource (t, slot) : nullptr)
                    source->depth = depth;
            }
    }
}

void TrackAudioEngine::applyPluginModulation()
{
    // The plugins' modulated parameters (their offsets come from the audio thread), at the timer's rate as automation
    for (const auto& render : renderTracks)
        for (auto& target : render->modTargets)
        {
            auto* parameter = target->kind == ModTarget::Kind::plugin ? target->getPluginParameter() : nullptr;
            if (parameter == nullptr)
                continue;
            // Changed by someone else (its own UI, a preset): that is its own value now
            const float current = parameter->getValue();
            if (target->written < 0.0f || std::abs (current - target->written) > 1.0e-5f)
                target->base = current;
            const float value = juce::jlimit (0.0f, 1.0f, target->base.load() + target->offset.load());
            if (std::abs (value - current) > 1.0e-5f)
                parameter->setValue (value);
            target->written = parameter->getValue();  // (as the plugin keeps it: it may round it)
            target->shown = value;
        }
}

void TrackAudioEngine::updateModulationBases()
{
    // The CCs' own values (their knobs may have moved them)
    if (getExternalControllerValue == nullptr)
        return;
    for (int t = 0; t < (int) renderTracks.size(); ++t)
        for (auto& target : renderTracks[(size_t) t]->modTargets)
            if (target->kind == ModTarget::Kind::cc)
                if (const float value = getExternalControllerValue (t, target->controller); value >= 0.0f)
                    target->base = value;
}

void TrackAudioEngine::processModulators (TrackRender& track, juce::MidiBuffer& midi, const MidiEffectContext& context)
{
    // Audio thread: the notes (after the MIDI effects), the modulators' values, then their targets
    Modulators::Input notes;
    bool heldBefore = false;
    for (const auto& channel : track.notesHeld)
        heldBefore = heldBefore || channel.any();
    for (const auto metadata : midi)
    {
        const auto message = metadata.getMessage();
        if (! message.isNoteOnOrOff() || ! juce::isPositiveAndBelow (message.getChannel() - 1, 16))
            continue;
        track.notesHeld[(size_t) message.getChannel() - 1][(size_t) message.getNoteNumber()] = message.isNoteOn();
        if (message.isNoteOn())
        {
            notes.noteOn = true;
            notes.lastNote = message.getNoteNumber();
            notes.lastVelocity = message.getFloatVelocity();
        }
    }
    for (const auto& channel : track.notesHeld)
        notes.numHeld += (int) channel.count();
    notes.held = notes.numHeld > 0;
    notes.firstNoteOn = notes.noteOn && ! heldBefore;

    for (int slot = 0; slot < Modulators::numSlots; ++slot)
    {
        const int type = track.modulatorType[(size_t) slot].load();
        if (type == Modulators::none)
        {
            track.modulatorOutput[(size_t) slot] = 0.0f;
            continue;
        }
        std::array<float, Modulators::maxParameters> parameters {};
        for (int i = 0; i < Modulators::maxParameters; ++i)
            parameters[(size_t) i] = track.modulatorParameters[(size_t) slot][(size_t) i].load();
        auto& runtime = track.modulatorRuntime[(size_t) slot];
        if (type == Modulators::audio)
        {
            // The level of the track followed (its last block): this one (0) or another (1...)
            const int followed = juce::roundToInt (parameters[Modulators::audioTrack]);
            const auto* source = followed <= 0 ? &track
                               : juce::isPositiveAndBelow (followed - 1, (int) renderTracks.size()) ? renderTracks[(size_t) (followed - 1)].get() : nullptr;
            notes.audioLevel = source != nullptr ? source->followLevel.load() : 0.0f;
        }
        track.modulatorOutput[(size_t) slot] = Modulators::advance (type, runtime, parameters, context, currentSampleRate, notes);
        track.modulatorStep[(size_t) slot] = runtime.step;
    }

}

void TrackAudioEngine::applyModulation()
{
    // Audio thread, after all the tracks' MIDI effects and modulators (processModulators): each track's targets, by
    // the modulators of any track (their offsets add up)
    for (const auto& render : renderTracks)
    for (auto& target : render->modTargets)
    {
        float offset = 0.0f;
        for (const auto& source : target->sources)
            if (juce::isPositiveAndBelow (source->track, (int) renderTracks.size()))
                offset += source->depth.load() * renderTracks[(size_t) source->track]->modulatorOutput[(size_t) source->slot].load();
        switch (target->kind)
        {
            case ModTarget::Kind::builtIn:
            {
                const float base = target->module->getBaseParameter (target->index);
                const float normalised = target->numChoices > 1 ? base / (float) (target->numChoices - 1)
                                                                : target->range.convertTo0to1 (juce::jlimit (target->range.start, target->range.end, base));
                const float value = juce::jlimit (0.0f, 1.0f, normalised + offset);
                target->module->setModulatedParameter (target->index, target->numChoices > 1 ? (float) juce::roundToInt (value * (float) (target->numChoices - 1))
                                                                                             : target->range.convertFrom0to1 (value));
                target->shown = value;
                break;
            }
            case ModTarget::Kind::plugin:
                // Set on the message thread (setting a plugin's parameter here can wait for it: hosted Audio Units
                // take a lock that their parameter notifications on the message thread hold)
                target->offset = offset;
                break;
            case ModTarget::Kind::onOff:
            {
                // On while its own state (on: 1) and the modulation are above the middle
                const bool bypassed = target->module != nullptr ? target->module->bypassed.load() : target->slot->bypassed.load();
                const float value = juce::jlimit (0.0f, 1.0f, (bypassed ? 0.0f : 1.0f) + offset);
                const int on = value >= 0.5f ? 1 : 0;
                if (target->module != nullptr)
                    target->module->modulatedOn = on;
                else
                    target->slot->modulatedOn = on;
                target->shown = value;
                break;
            }
            case ModTarget::Kind::cc:
            {
                const float base = target->base.load();
                if (base < 0.0f)
                    break;
                const float value = juce::jlimit (0.0f, 1.0f, base + offset);
                const int cc = juce::roundToInt (value * 127.0f);
                auto* midi = sequencer.getTrackLastSliceMidiBuffer (render->trackIndex);
                if (cc != target->lastCc && midi != nullptr)
                {
                    midi->addEvent (juce::MidiMessage::controllerEvent (target->channel, target->cc, cc), 0);
                    target->lastCc = cc;
                }
                target->shown = value;
                break;
            }
        }
    }
}
