#pragma once

#include <JuceHeader.h>

namespace BundledInstruments
{
    enum class Kind { none, fmSix, macroOscillator, daisyDrums, soundFont };
    struct FmRoute { unsigned inputs = 0; bool output = false, feedback = false; };
    std::array<FmRoute, 6> getFmRouting (int algorithm);
    Kind kindOf (const juce::PluginDescription&);
    std::vector<juce::PluginDescription> descriptions();
    bool recognises (const juce::PluginDescription&);
    std::unique_ptr<juce::AudioPluginInstance> create (const juce::PluginDescription&);
}
