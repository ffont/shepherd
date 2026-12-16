#pragma once

#include <JuceHeader.h>

namespace BundledInstruments
{
    enum class Kind { none, fmSix, macroOscillator, macroDrums, soundFont };
    struct FmRoute { unsigned inputs = 0; bool output = false, feedback = false; };
    std::array<FmRoute, 6> getFmRouting (int algorithm);
    Kind kindOf (const juce::PluginDescription&);
    std::vector<juce::PluginDescription> descriptions();
    bool recognises (const juce::PluginDescription&);
    std::unique_ptr<juce::AudioPluginInstance> create (const juce::PluginDescription&);

    /** The controls of the bundled instruments (and Ladder Synth), as the app's editor and the Push show them: pages
        of up to 8 parameters (a page of knobs on the Push, a row in the editor), in groups with a graph. */
    struct ControlGroup
    {
        enum class Graph { none, fmRouting, waveform, panelWave, macroWave, filter, envelope, dx7Envelope };
        juce::String name;
        std::vector<int> parameters;  // Indices of the plugin's parameters
        uint32_t colour = 0xffa7d588;
        Graph graph = Graph::none;
        std::array<int, 4> graphParameters { -1, -1, -1, -1 };  // What the graph shows (see drawControlGraph)
    };
    struct ControlPage
    {
        juce::String name;
        std::vector<ControlGroup> groups;
        juce::String tab;  // The editor's tab it is in, with many pages (none: a tab of its own)
        std::vector<int> parameters() const;  // Of all its groups, in order
    };
    std::vector<ControlPage> getControlPages (const juce::PluginDescription&);
    bool isLadderSynth (const juce::PluginDescription&);
    /** The name a bundled instrument gives a note (Macro Drums: its pad's model), or empty (message thread). */
    juce::String getNoteName (juce::AudioPluginInstance&, int note);
}
