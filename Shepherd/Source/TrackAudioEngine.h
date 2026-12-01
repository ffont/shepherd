/*
  ==============================================================================

    TrackAudioEngine.h

    The audio of each track in the native app (macOS and iPad):

    - A source: the track's external device (its MIDI goes to the device and
      its audio comes in through the audio interface inputs set for the
      device or the track; the internal test devices play a sine synth), or
      a hosted instrument plugin (AUv3 / Audio Unit) that plays the track's
      MIDI.
    - A chain of audio effects: built-in ones (filter, delay, reverb, drive,
      compressor) and effect plugins.
    - A gain and a level meter. The tracks are mixed to the audio output.

    The settings are stored in the session, in a TRACK_AUDIO child at the end
    of each TRACK (with an AUDIO_EFFECT child per effect), so they are saved
    and loaded with it. They are changed on the message thread with the
    functions of this class (the native UI), which rebuild what the audio
    thread renders and swap it while holding the engine lock (see
    ShepherdHelpers::getEngineLock). Effect parameters and gains are
    atomics, so changing them does not rebuild anything. Plugins are created
    asynchronously and deleted on the message thread.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "Sequencer.h"

namespace TrackAudioIDs
{
    #define DECLARE_TRACK_AUDIO_ID(name) const juce::Identifier name (#name);
    DECLARE_TRACK_AUDIO_ID (TRACK_AUDIO)
    DECLARE_TRACK_AUDIO_ID (AUDIO_EFFECT)
    DECLARE_TRACK_AUDIO_ID (source)             // "device" or "plugin"
    DECLARE_TRACK_AUDIO_ID (pluginDescription)  // PluginDescription as XML
    DECLARE_TRACK_AUDIO_ID (pluginState)        // Base64
    DECLARE_TRACK_AUDIO_ID (audioInput)         // "" (the device's), "none", "1", "1-2"...
    DECLARE_TRACK_AUDIO_ID (gain)               // dB
    DECLARE_TRACK_AUDIO_ID (effectType)         // "filter", "delay", "reverb", "drive", "compressor", "plugin"
    DECLARE_TRACK_AUDIO_ID (bypassed)
    DECLARE_TRACK_AUDIO_ID (uuid)
    #undef DECLARE_TRACK_AUDIO_ID
}


/** A parameter of a built-in effect. */
struct EffectParameterSpec
{
    juce::String id, name, suffix;
    float minimum = 0.0f, maximum = 1.0f, defaultValue = 0.0f, centre = -1.0f;  // centre: skew (-1: linear)
    juce::StringArray choices;  // For choice parameters (the value is the index)
};

/** The built-in effects and their parameters. */
struct BuiltInEffects
{
    static juce::StringArray getTypes() { return { "filter", "delay", "reverb", "drive", "compressor" }; }
    static juce::String getName (const juce::String& type);
    static std::vector<EffectParameterSpec> getParameters (const juce::String& type);
};


/** An effect of a track's chain (rendered on the audio thread). */
class AudioEffectModule
{
public:
    virtual ~AudioEffectModule() = default;
    virtual void prepare (double sampleRate, int maximumBlockSize) = 0;
    virtual void process (juce::AudioBuffer<float>& buffer, int numSamples) = 0;
    virtual void reset() {}

    /** Parameter values (set on the message thread). */
    void setParameter (int index, float value) { if (juce::isPositiveAndBelow (index, (int) parameters.size())) parameters[(size_t) index].store (value); }
    float getParameter (int index) const { return parameters[(size_t) index].load(); }

    std::atomic<bool> bypassed { false };

protected:
    std::array<std::atomic<float>, 8> parameters {};
};


/** A hosted plugin (instrument or effect), with its loading state. Deleted on the message thread. */
struct PluginSlot
{
    std::unique_ptr<juce::AudioPluginInstance> instance;  // Null while loading or if it failed
    juce::PluginDescription description;
    juce::String error;
    bool loading = false;
    juce::AudioBuffer<float> scratch;  // As many channels as the plugin uses
    juce::MidiBuffer emptyMidi;
    std::atomic<bool> bypassed { false };  // Effect plugins without a bypass parameter
};


class TrackAudioEngine : private juce::ValueTree::Listener,
                         private juce::Timer
{
public:
    TrackAudioEngine (Sequencer& sequencerToUse, juce::AudioDeviceManager& deviceManagerToUse);
    ~TrackAudioEngine() override;

    // Audio thread (holding the engine lock, after Sequencer::getNextMIDISlice)
    void prepareToPlay (int samplesPerBlockExpected, double sampleRate);
    /** Renders the tracks and mixes them into the buffer, whose first channels hold the audio input on entry. */
    void process (juce::AudioBuffer<float>& buffer, int startSample, int numSamples, int numInputChannels);
    void releaseResources();

    // Message thread ------------------------------------------------------------------------------------------------

    /** The settings of a track (created if needed). */
    juce::ValueTree getTrackAudioState (int trackIndex, bool createIfNeeded = true);

    void setSource (int trackIndex, const juce::String& source);          // "device" or "plugin"
    void setInstrument (int trackIndex, const juce::PluginDescription& description);
    void setAudioInput (int trackIndex, const juce::String& channels);
    void setGain (int trackIndex, float decibels);
    juce::String addEffect (int trackIndex, const juce::String& type, const juce::PluginDescription* plugin = nullptr);
    void removeEffect (int trackIndex, const juce::String& effectUuid);
    void moveEffect (int trackIndex, const juce::String& effectUuid, int delta);
    void setEffectBypassed (int trackIndex, const juce::String& effectUuid, bool shouldBeBypassed);
    void setEffectParameter (int trackIndex, const juce::String& effectUuid, const juce::String& parameterId, float value);

    /** The instrument plugin of a track, or an effect plugin (nullptr if none). */
    std::shared_ptr<PluginSlot> getInstrumentSlot (int trackIndex) const;
    std::shared_ptr<PluginSlot> getEffectPluginSlot (int trackIndex, const juce::String& effectUuid) const;

    /** Stores the state of the plugins in the session (call it before saving the session). */
    void storePluginStates();

    /** Peak levels (0..1) since the last call, for the meters (left, right). */
    std::pair<float, float> getAndResetPeakLevels (int trackIndex);

    /** Audio inputs of the current audio device, its names and the effective inputs of a track ("" if none). */
    juce::StringArray getInputChannelNames() const;
    juce::String getEffectiveAudioInput (int trackIndex) const;

    // Plugins found on the system (Audio Units, including AUv3)
    const std::vector<juce::PluginDescription>& getInstrumentPlugins() const { return instrumentPlugins; }
    const std::vector<juce::PluginDescription>& getEffectPlugins() const { return effectPlugins; }
    /** Finds the installed plugins again (on the message thread; e.g. AUv3s installed while the app runs). */
    void scanPlugins();

    juce::AudioDeviceManager& getDeviceManager() { return deviceManager; }

    std::function<void (const juce::String&)> onMessage;  // Errors and notifications for the UI

private:
    struct TrackRender;
    class SineSynth;

    void rebuild();
    void valueTreeChildAdded (juce::ValueTree&, juce::ValueTree&) override;
    void valueTreeChildRemoved (juce::ValueTree&, juce::ValueTree&, int) override;
    void valueTreeRedirected (juce::ValueTree&) override;
    void timerCallback() override;

    juce::ValueTree getTrackState (int trackIndex) const;
    juce::ValueTree getEffectState (int trackIndex, const juce::String& effectUuid);
    std::shared_ptr<PluginSlot> loadPlugin (const juce::PluginDescription& description, const juce::String& stateBase64);
    std::shared_ptr<AudioEffectModule> getOrCreateBuiltInEffect (const juce::ValueTree& effect);
    static std::optional<juce::PluginDescription> descriptionFromXml (const juce::String& xml);

    Sequencer& sequencer;
    juce::AudioDeviceManager& deviceManager;
    juce::AudioPluginFormatManager formatManager;
    std::vector<juce::PluginDescription> instrumentPlugins, effectPlugins;

    // Message thread: the plugins and effects of each track, by key ("<track uuid>/instrument", effect uuid)
    std::map<juce::String, std::shared_ptr<PluginSlot>> pluginSlots;
    std::map<juce::String, std::shared_ptr<AudioEffectModule>> builtInEffects;

    // Rendered by the audio thread (swapped holding the engine lock)
    std::vector<std::shared_ptr<TrackRender>> renderTracks;
    std::map<juce::String, std::shared_ptr<TrackRender>> renderTracksByUuid;  // Kept across rebuilds (gain smoothing, meters, synths)
    juce::AudioBuffer<float> inputCopy, trackBuffer;
    double currentSampleRate = 0.0;
    int currentBlockSize = 0;
    bool needsRebuild = false;
    juce::String lastDeviceSignature;

    /** The metronome's sound: a short sine "click" per tick (higher on the first beat of the bar). Audio thread. */
    struct MetronomeClick
    {
        void start (bool high, double sampleRate);
        void render (juce::AudioBuffer<float>& buffer, int startSample, int numSamples, int numChannels);
        double phase = 0.0, phaseIncrement = 0.0;
        float level = 0.0f, decay = 0.0f;
        int samplesLeft = 0;
    } metronomeClick;

    juce::ValueTree state;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TrackAudioEngine)
};
