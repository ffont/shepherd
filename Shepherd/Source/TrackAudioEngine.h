/*
  ==============================================================================

    TrackAudioEngine.h

    The audio of each track in the native app (macOS and iPad):

    - A source: the track's external device (its MIDI goes to the device and
      its audio comes in through the audio interface inputs set for the
      device or the track), or
      a hosted instrument plugin (AUv3 / Audio Unit) that plays the track's
      MIDI.
    - A chain of audio effects: built-in ones (filter, EQ, delay, reverb,
      drive, compressor) and effect plugins.
    - A gain, pan (balance), mute and solo, and a level meter. The tracks are
      mixed to the audio output, through the master volume (with its meter).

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
#include <set>
#include "Sequencer.h"
#include "AudioClip.h"
#include "SessionRecorder.h"

namespace TrackAudioIDs
{
    #define DECLARE_TRACK_AUDIO_ID(name) const juce::Identifier name (#name);
    DECLARE_TRACK_AUDIO_ID (TRACK_AUDIO)
    DECLARE_TRACK_AUDIO_ID (AUDIO_EFFECT)
    DECLARE_TRACK_AUDIO_ID (source)             // "none", "device", "plugin" or "audio" (audio clips)
    DECLARE_TRACK_AUDIO_ID (audioRecordMode)    // Audio tracks: "replace" (default) or "overdub"
    DECLARE_TRACK_AUDIO_ID (pluginDescription)  // PluginDescription as XML
    DECLARE_TRACK_AUDIO_ID (pluginState)        // Base64
    DECLARE_TRACK_AUDIO_ID (audioInput)         // "" (the device's), "none", "1", "1-2"... or "track:<uuid>" (audio tracks)
    DECLARE_TRACK_AUDIO_ID (gain)               // dB
    DECLARE_TRACK_AUDIO_ID (pan)                // -1 (left) .. 1 (right)
    DECLARE_TRACK_AUDIO_ID (mute)
    DECLARE_TRACK_AUDIO_ID (solo)
    DECLARE_TRACK_AUDIO_ID (instrumentMpe)      // Whether the instrument plugin receives MPE (see MpeConverter)
    DECLARE_TRACK_AUDIO_ID (shownParameters)    // Old: the plugin parameters chosen to be shown (now all are, in pages)
    DECLARE_TRACK_AUDIO_ID (parameterPage)      // The page (of 8) of a plugin's parameters shown (instrument or effect plugin)
    DECLARE_TRACK_AUDIO_ID (masterKnobs)        // The parameters assigned to the 8 knobs at the top ("|"-separated controllers; "": none)
    DECLARE_TRACK_AUDIO_ID (masterKnobNames)    // Their names, if renamed ("|"-separated; "": the parameter's)
    DECLARE_TRACK_AUDIO_ID (masterKnobsSource)  // What they started from (see TrackControllers::getSourceSignature)
    DECLARE_TRACK_AUDIO_ID (masterGain)         // dB (a property of the SESSION)
    DECLARE_TRACK_AUDIO_ID (modulators)         // The track's modulators (Modulators.h), JSON: see TrackAudioEngine::setModulatorType
    DECLARE_TRACK_AUDIO_ID (masterEffects)      // The master bus's EQ and limiter (SESSION, JSON: see TrackAudioEngine::setMasterEffect)
    DECLARE_TRACK_AUDIO_ID (preset)             // Built-in effects: the preset chosen last (index)
    DECLARE_TRACK_AUDIO_ID (userPreset)         // The instrument (TRACK_AUDIO) or effect: the user preset chosen last (its name)
    DECLARE_TRACK_AUDIO_ID (presetModified)     // The instrument (TRACK_AUDIO) or effect: a control changed since its preset was chosen
    DECLARE_TRACK_AUDIO_ID (effectType)         // "filter", "eq", "delay", "reverb", "drive", "compressor", "plugin"
    DECLARE_TRACK_AUDIO_ID (bypassed)
    DECLARE_TRACK_AUDIO_ID (uuid)
    #undef DECLARE_TRACK_AUDIO_ID
}


/** A parameter of a built-in effect. */
/** The modulators' sizes (the rest is in Modulators.h). */
namespace Modulators
{
    constexpr int numSlots = 4, maxParameters = 40;
}

struct EffectParameterSpec
{
    juce::String id, name, suffix;
    float minimum = 0.0f, maximum = 1.0f, defaultValue = 0.0f, centre = -1.0f;  // centre: skew (-1: linear)
    juce::StringArray choices;  // For choice parameters (the value is the index)

    /** Whether the control is skewed around the centre (-1 means linear, even if it is in the range). */
    bool isSkewed() const { return centre != -1.0f && centre > minimum && centre < maximum; }
};

/** The built-in effects and their parameters. */
struct BuiltInEffects
{
    static juce::StringArray getTypes();
    static juce::String getName (const juce::String& type);
    static std::vector<EffectParameterSpec> getParameters (const juce::String& type);
    /** The delay's time in ms: its Time, or with Sync its Rate at the session's tempo. */
    static float getDelayMilliseconds (float time, float sync, float rate);

    /** Presets of an effect: values of its parameters (in their units; the others: their defaults). The first is
        "Default" (all the defaults). */
    struct Preset { juce::String name; std::vector<std::pair<juce::String, float>> values; };
    static std::vector<Preset> getPresets (const juce::String& type);
    /** The value of a parameter in a preset. */
    static float getPresetValue (const Preset& preset, const EffectParameterSpec& spec);
    /** The preset whose values the effect has (its state, an AUDIO_EFFECT node), or -1. */
    static int findPreset (const juce::ValueTree& effect);  // (The one chosen last, or, in old sessions, the one it matches)

    // EQ: 4 bands (low shelf, two peaks, high shelf), each with 3 parameters (frequency, gain and Q, in this order)
    static constexpr int numEqBands = 4;
    static juce::String getEqBandName (int band);
    /** Biquad coefficients of a band ({ b0, b1, b2, a0, a1, a2 }, no allocation). */
    static std::array<float, 6> getEqBandCoefficients (int band, double sampleRate, float frequency, float q, float gainDb);
    /** Magnitude response (linear) of biquad coefficients at a frequency. */
    static double getBiquadMagnitude (const std::array<float, 6>& coefficients, double frequency, double sampleRate);
};


/** An effect of a track's chain (rendered on the audio thread). */
class AudioEffectModule
{
public:
    AudioEffectModule() { for (auto& value : modulated) value.store (std::numeric_limits<float>::quiet_NaN()); }
    virtual ~AudioEffectModule() = default;
    virtual void prepare (double sampleRate, int maximumBlockSize) = 0;
    virtual void process (juce::AudioBuffer<float>& buffer, int numSamples) = 0;
    virtual void reset() {}
    /** MIDI effects (MidiEffects.h): they process the track's MIDI, not its audio. */
    virtual bool isMidi() const { return false; }
    virtual void processMidi (juce::MidiBuffer&, const MidiEffectContext&) {}

    /** Parameter values (set on the message thread). getParameter is the value with its modulation (Modulators.h),
        if it has one; getBaseParameter its own. */
    void setParameter (int index, float value) { if (juce::isPositiveAndBelow (index, (int) parameters.size())) parameters[(size_t) index].store (value); }
    float getParameter (int index) const
    {
        const float value = modulated[(size_t) index].load();
        return std::isnan (value) ? parameters[(size_t) index].load() : value;
    }
    float getBaseParameter (int index) const { return parameters[(size_t) index].load(); }
    /** The modulated value of a parameter (audio thread; NaN: none). */
    void setModulatedParameter (int index, float value) { if (juce::isPositiveAndBelow (index, (int) modulated.size())) modulated[(size_t) index].store (value); }

    std::atomic<bool> bypassed { false };
    std::atomic<int> modulatedOn { -1 };  // Its on/off moved by a modulator (audio thread; -1: none)
    bool isOff() const { const int on = modulatedOn.load(); return on >= 0 ? on == 0 : bypassed.load(); }
    std::atomic<float> inputLevelDb { -100.0f };  // RMS level at the input of the effect (last block), for the UI
    /** The session's tempo, for effects that follow it (set by the engine's timer). */
    static inline std::atomic<double> tempoBpm { 120.0 };

protected:
    std::array<std::atomic<float>, 16> parameters {};
    std::array<std::atomic<float>, 16> modulated;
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
    std::atomic<int> modulatedOn { -1 };  // Its on/off moved by a modulator (audio thread; -1: none)
    bool isOff() const { const int on = modulatedOn.load(); return on >= 0 ? on == 0 : bypassed.load(); }
};


class TrackAudioEngine : private juce::ValueTree::Listener,
                         private juce::Timer,
                         private juce::ChangeListener
{
public:
    TrackAudioEngine (Sequencer& sequencerToUse, juce::AudioDeviceManager& deviceManagerToUse);
    ~TrackAudioEngine() override;

    // Audio thread (holding the engine lock, after Sequencer::getNextMIDISlice)
    void prepareToPlay (int samplesPerBlockExpected, double sampleRate);
    /** Renders the tracks and mixes them into the buffer, whose first channels hold the audio input on entry. */
    void process (juce::AudioBuffer<float>& buffer, int startSample, int numSamples, int numInputChannels);
    void releaseResources();
    /** Audio thread (from Sequencer::getNextMIDISlice): a track's MIDI through its MIDI effects. */
    void processTrackMidi (int trackIndex, juce::MidiBuffer& midi, const MidiEffectContext& context);

    // Message thread ------------------------------------------------------------------------------------------------

    /** The settings of a track (created if needed). */
    juce::ValueTree getTrackAudioState (int trackIndex, bool createIfNeeded = true);

    void setSource (int trackIndex, const juce::String& source);          // "none", "device", "plugin" or "audio"
    bool isAudioTrack (int trackIndex) const;

    // Audio tracks (see AudioClip.h) ---------------------------------------------------------------------------------

    /** Copies an audio file to the data location's audio folder and makes it the clip's audio (from its start, and the
        clip as long as the file, in whole beats at the clip's tempo). */
    bool loadAudioFile (int trackIndex, int clipIndex, const juce::File& file);
    juce::File getAudioFolder();
    /** How the clips of an audio track record: "replace" what they had, or "overdub" (added to it). */
    void setAudioRecordMode (int trackIndex, const juce::String& mode);
    juce::String getAudioRecordMode (int trackIndex);
    /** The peak level (0..1) of an audio track's record input since the last call (it is never heard). */
    float getAndResetInputLevel (int trackIndex);
    /** The audio a clip is recording (not saved yet): the peak of each part (beats of the clip, not wrapped). */
    std::vector<std::pair<juce::Range<double>, float>> getRecordedPeaks (const Clip* clip) const;
    /** Plays a sound to the output (e.g. a Freesound preview), from its start, in place of the one playing (if any). */
    void playPreview (std::shared_ptr<const juce::AudioBuffer<float>> audio, double sampleRate);
    void stopPreview();
    bool isPreviewPlaying() const { return previewPlaying.load(); }
    /** Whether a clip's audio is being loaded or stretched (in the background). */
    bool isClipAudioLoading (const Clip* clip) const;
    /** Whether the track's instrument plugin receives the notes as MPE (each in a channel of its own, lower zone) or
        as standard MIDI. */
    void setInstrumentMpe (int trackIndex, bool shouldBeMpe);
    bool getInstrumentMpe (int trackIndex);
    void setInstrument (int trackIndex, const juce::PluginDescription& description);
    void setAudioInput (int trackIndex, const juce::String& channels);
    void setGain (int trackIndex, float decibels);
    void setPan (int trackIndex, float pan);  // -1..1
    void setMute (int trackIndex, bool shouldBeMuted);
    void setSolo (int trackIndex, bool shouldBeSoloed);
    void setMasterGain (float decibels);
    float getMasterGain() const;  // dB
    /** The master bus's effects, on the tracks' mix (not the metronome or the preview): an EQ ("eq", the parameters
        of the built-in EQ), then the master volume, then a limiter ("limiter": threshold and release). Their
        parameters, and "on" (0 or 1, off by default), are kept in the session's masterEffects property as JSON
        ({"eq": {"on": 1, "lowGain": 3, ...}, "limiter": {...}}; missing values are the defaults). */
    ActionResult setMasterEffect (const juce::String& effect, const juce::String& parameter, float value);
    float getMasterEffectValue (const juce::String& effect, const juce::String& parameter) const;
    bool isMasterEffectOn (const juce::String& effect) const { return getMasterEffectValue (effect, "on") > 0.5f; }
    /** The limiter's gain reduction for the meters (dB, 0 or more; message thread): the peak, falling 20 dB/s. */
    float getLimiterReductionForDisplay();
    /** The metronome's volume (dB, -60: silent, up to +6; a property of the session, not an undo step). */
    void setMetronomeVolume (float decibels);
    float getMetronomeVolume() const;
    juce::String addEffect (int trackIndex, const juce::String& type, const juce::PluginDescription* plugin = nullptr);
    void removeEffect (int trackIndex, const juce::String& effectUuid);
    void moveEffect (int trackIndex, const juce::String& effectUuid, int delta);
    void setEffectBypassed (int trackIndex, const juce::String& effectUuid, bool shouldBeBypassed);
    void setEffectParameter (int trackIndex, const juce::String& effectUuid, const juce::String& parameterId, float value);

    /** The instrument plugin of a track, or an effect plugin (nullptr if none). */
    std::shared_ptr<PluginSlot> getInstrumentSlot (int trackIndex) const;
    /** The name the track's instrument gives a note (bundled instruments: Macro Drums' pads), or empty. */
    juce::String getInstrumentNoteName (int trackIndex, int note) const;
    std::shared_ptr<PluginSlot> getEffectPluginSlot (int trackIndex, const juce::String& effectUuid) const;

    /** The parameters of a plugin of the track (its instrument, effectUuid empty, or an effect plugin) are shown in
        pages of 8 (in the track panel and on the Push 2): the page shown, the number of pages and its parameters. */
    int getPluginParameterPage (int trackIndex, const juce::String& effectUuid);
    void setPluginParameterPage (int trackIndex, const juce::String& effectUuid, int page);
    int getNumPluginParameterPages (int trackIndex, const juce::String& effectUuid) const;
    juce::Array<int> getShownPluginParameters (int trackIndex, const juce::String& effectUuid);
    juce::Array<int> getShownInstrumentParameters (int trackIndex) { return getShownPluginParameters (trackIndex, {}); }

    /** A parameter of the track by its controller (see parameterChangedByUser): its name, value (0..1) and text. */
    struct ControllerInfo
    {
        bool valid = false;
        juce::String name, valueText;
        float value = 0.0f;
        int numSteps = 0;  // > 1: discrete (choices or steps)
    };
    ControllerInfo getControllerInfo (int trackIndex, const juce::String& controller);
    /** An effect's name: its type's, or its plugin's. */
    juce::String getEffectName (int trackIndex, const juce::String& effectUuid);
    /** Sets a parameter by its controller (0..1), as its knob in the track panel does (automation recording included). */
    void setControllerValue (int trackIndex, const juce::String& controller, float normalisedValue);

    /** The track's modulators (Modulators.h): 4 slots (0..3 here, "1" to "4" in actions and controllers), each
        empty or a type of Modulators::Type (LFO, envelope, steps, random, notes, audio follower). Their types, parameters (in their own ranges, e.g. Hz)
        and targets are kept in the TRACK_AUDIO property "modulators", JSON: {"1": {"type": "lfo", "rate": 5,
        "targets": {"fx:<uuid>:cutoff": 0.4, "param:3": -0.2}}, "3": {...}} (missing values: the defaults). A
        target's depth is -1..1 of the parameter's range. Changing a slot's type keeps its targets; "none" empties it. */
    ActionResult setModulatorType (int trackIndex, int slot, const juce::String& type);
    int getModulatorType (int trackIndex, int slot);
    int getFirstEmptyModulatorSlot (int trackIndex);  // -1 if all 4 are used
    ActionResult setModulatorParameter (int trackIndex, int slot, const juce::String& parameter, float value);
    float getModulatorParameter (int trackIndex, int slot, const juce::String& parameter);
    /** All of a slot's parameters (Modulators::getParameters order). */
    std::array<float, Modulators::maxParameters> getModulatorValues (int trackIndex, int slot);
    ActionResult setModulation (int trackIndex, int slot, const juce::String& controller, float depth);
    ActionResult removeModulation (int trackIndex, int slot, const juce::String& controller);
    /** A modulator's targets (controllers) and their depths, in the order they were added. */
    std::vector<std::pair<juce::String, float>> getModulations (int trackIndex, int slot);
    /** How a parameter is modulated, for its knob (0..1): the range the modulators move it in and its value now. */
    struct ModulationInfo
    {
        bool modulated = false;
        float base = 0.0f;  // The parameter's own value
        float minimum = 0.0f, maximum = 0.0f, current = -1.0f;  // current: -1 while not known yet
        juce::Colour colour;
    };
    ModulationInfo getModulationInfo (int trackIndex, const juce::String& controller);
    /** A modulator's value now (-1..1, or 0..1 unipolar) and, for steps, the step playing; for their pictures. */
    float getModulatorOutput (int trackIndex, int slot);
    int getModulatorStep (int trackIndex, int slot);
    /** Whether a parameter can be modulated: a parameter of the track's instrument plugin or its effects (or an
        effect's on/off, "fx:<uuid>:on"), or a CC of its device (not the modulators' own). */
    static bool canBeModulated (const juce::String& controller);
    /** A modulator's target: the track whose parameter it is (-1: no such track) and the parameter there. Targets on
        another track are "track:<uuid>/<controller>" (the controller as that track names it). */
    struct ModulationTarget { int track = -1; juce::String controller; };
    ModulationTarget resolveModulationTarget (int trackIndex, const juce::String& key) const;
    /** The key a modulator of a track gives a parameter of a track (its own: the controller). */
    juce::String modulationTargetKey (int trackIndex, int targetTrack, const juce::String& controller) const;
    int getTrackIndexOf (const juce::String& uuid) const;  // -1 if there is none
    bool isModulatedByOtherTracks (int trackIndex) const;  // Whether other tracks' modulators move its parameters
    /** The colour of each slot (the knobs' arcs). */
    static juce::Colour modulatorColour (int slot);

    /** The 8 knobs at the top (master knobs): the parameter assigned to each (a controller; "" if none). A parameter is
        assigned to one knob at most (assigning it moves it). Assigning one clears the knob's name. */
    juce::String getMasterKnob (int trackIndex, int knob);
    void setMasterKnob (int trackIndex, int knob, const juce::String& controller);
    /** A name of the user's for a master knob ("" for the parameter's). */
    juce::String getMasterKnobName (int trackIndex, int knob);
    void setMasterKnobName (int trackIndex, int knob, const juce::String& name);
    /** All the knobs at once (the first parameters of a new instrument; names cleared), and what they come from. */
    void resetMasterKnobs (int trackIndex, const juce::StringArray& controllers, const juce::String& sourceSignature);
    juce::String getMasterKnobsSignature (int trackIndex);
    /** The knob a parameter is assigned to (-1 if none). */
    int getMasterKnobOf (int trackIndex, const juce::String& controller);
    /** The default parameters of the knobs (the first 8 it finds): the instrument plugin's or, for
        tracks without them, the ones of the first effects. Empty for external devices (see TrackControllers::getDefaults). */
    juce::StringArray getDefaultMasterControllers (int trackIndex, int limit = 8);

    /** Input level (RMS dBFS of the last block) of a built-in effect, -100 if none. */
    float getEffectInputLevel (const juce::String& effectUuid) const;

    /** Stores the state of the plugins in the session (call it before saving the session). */
    void storePluginStates();

    /** Peak levels (0..1) since the last call, for the meters (left, right). */
    std::pair<float, float> getAndResetPeakLevels (int trackIndex);
    std::pair<float, float> getAndResetMasterPeakLevels();

    /** Audio inputs of the current audio device, its names and the effective inputs of a track ("" if none). */
    juce::StringArray getInputChannelNames() const;
    juce::String getEffectiveAudioInput (int trackIndex) const;

    // Plugins found on the system (Audio Units, including AUv3)
    const std::vector<juce::PluginDescription>& getInstrumentPlugins() const { return instrumentPlugins; }
    const std::vector<juce::PluginDescription>& getEffectPlugins() const { return effectPlugins; }
    /** Finds the installed plugins again (on the message thread; e.g. AUv3s installed while the app runs). */
    void scanPlugins();

    juce::AudioDeviceManager& getDeviceManager() { return deviceManager; }
    /** The audio device setup saved by /audio/setDevice (null if none), to open the device with at startup. */
    static std::unique_ptr<juce::XmlElement> getSavedAudioDeviceSettings (Sequencer& sequencer);

    /** Freezes (bounces) a clip: records the track's instrument (before the effects) for one full cycle of the clip
        while it plays, starting wherever the clip is, without stopping it. The audio is saved as a WAV file in the data
        location (the clip's frozenAudioFile), and from then on the clip plays it instead of sending MIDI. The clip
        must be playing (or about to) and have a length. Message thread. */
    bool freezeClip (int trackIndex, int clipIndex);
    /** The clip plays its MIDI again (its frozen audio file is kept, for undo). */
    void unfreezeClip (int trackIndex, int clipIndex);
    void cancelFreeze (int trackIndex);
    /** 0..1 while a clip of the track is freezing, -1 if none is. With start, where in the clip (0..1) the freeze
        started (it records one cycle from there, wrapping at the clip's end). */
    float getFreezeProgress (int trackIndex, float* start = nullptr) const;

    /** Parameter automation: a parameter changed with a knob (message thread). If a clip of the track records, the value
        (0..1) goes to its lane of that parameter: "param:<index>" (the instrument plugin), "fx:<effect uuid>:<index or
        id>" (an effect plugin's parameter index, or a built-in effect's parameter id). The engine plays the lanes of the playing clips (except for a moment after a knob touches them). */
    void parameterChangedByUser (int trackIndex, const juce::String& controller, float normalisedValue);
    /** Whether a control of the instrument ("" ) or of an effect changed since its preset was chosen (the UI shows a "*"). */
    bool isPresetModified (int trackIndex, const juce::String& effectUuid);

    /** User presets: files in "presets/<instrument or effect>" in the data location, for every session. A built-in
        effect's hold its values, a plugin's its state. */
    juce::File getUserPresetsFolder (int trackIndex, const juce::String& effectUuid);  // Invalid if it has no presets
    juce::StringArray getUserPresets (int trackIndex, const juce::String& effectUuid);
    /** The user preset chosen last, if this device has it (otherwise ""). */
    juce::String getUserPreset (int trackIndex, const juce::String& effectUuid);
    /** The factory presets (a built-in effect's, or the plugin's programs), and the one chosen (-1: none, or a user preset). */
    juce::StringArray getFactoryPresets (int trackIndex, const juce::String& effectUuid);
    int getFactoryPreset (int trackIndex, const juce::String& effectUuid);
    /** The preset's name to show: the one chosen (with " *" if modified), or "" if none. */
    juce::String getPresetLabel (int trackIndex, const juce::String& effectUuid);
    ActionResult performPresetAction (const juce::String& action, int track, const juce::StringArray& parameters);
    static juce::NormalisableRange<float> rangeFor (const EffectParameterSpec& spec);

    std::function<void (const juce::String&)> onMessage;  // Errors and notifications for the UI

    /** The session recording (the mix and, with multitrack, each track, to WAV files while the transport plays). Its
        settings are kept in backendSettings.json, and its status in the RECORDING node. Change it with the
        /recording/... actions. */
    SessionRecorder& getSessionRecorder() { return sessionRecorder; }

    /** Performs a /track/... action of the track (Sequencer::performAction, with the track's uuid first), as the UI
        changes the session. Errors go to onMessage. */
    ActionResult performTrackAction (const juce::String& action, int trackIndex, juce::StringArray parameters = {});
    /** The same for other actions (e.g. /session/setMasterGain). */
    ActionResult performUiAction (const juce::String& action, const juce::StringArray& parameters = {});

    /** The value (0..1) of a built-in effect's parameter, for /track/setParameter. */
    static float normalisedValueOf (const EffectParameterSpec& spec, float value);
    /** The same for a controller of the track ("fx:<uuid>:<id>" of a built-in effect); other
        controllers' values are already 0..1. */
    float normalisedValueOf (int trackIndex, const juce::String& controller, float value);
    /** Sets a parameter from a value in its own range (e.g. Hz), with /track/setParameter. */
    ActionResult setParameterAction (int trackIndex, const juce::String& controller, float value);
    /** An installed plugin by its identifier (PluginDescription::createIdentifierString) or its name. */
    std::optional<juce::PluginDescription> findPlugin (const juce::String& identifierOrName, bool instrument) const;

    // Set by the UI, which knows the device definitions: the first 8 parameters of a track and what they start from
    // (see TrackControllers), for /track/resetMasterKnobs, and setting a "cc:<n>" parameter of the track's device.
    std::function<juce::StringArray (int)> getDefaultMasterControllersForTrack;
    std::function<juce::String (int)> getMasterKnobsSignatureForTrack;
    std::function<bool (int, const juce::String&, float)> setExternalController;
    std::function<float (int, const juce::String&)> getExternalControllerValue;  // A CC's value (0..1; -1: unknown)

private:
    struct TrackRender;
    struct ModTarget;
    // Modulators (see setModulatorType)
    juce::var getModulatorsJson (int trackIndex);
    void setModulatorsJson (int trackIndex, const juce::var& json);
    std::shared_ptr<TrackRender> getRenderTrack (int trackIndex) const;
    void updateModulatorParameters (int trackIndex);  // The audio thread's copies, from the state
    void removeModulationsOf (int trackIndex, const juce::String& prefix);  // Targets that start with it
    void processModulators (TrackRender& track, juce::MidiBuffer& midi, const MidiEffectContext& context);  // Their values
    void applyModulation();  // Their targets, on all tracks (after all the tracks' modulators)
    ActionResult setModulationKey (int trackIndex, int slot, const juce::String& key, float depth);
    std::vector<std::shared_ptr<ModTarget>> makeModTargets (int trackIndex, const std::shared_ptr<PluginSlot>& instrument,
                                                            const std::map<juce::String, std::shared_ptr<PluginSlot>>& slots,
                                                            const std::map<juce::String, std::shared_ptr<AudioEffectModule>>& effects);
    void updateModulationBases();  // Timer: the CCs' values
    void applyPluginModulation();  // Timer: the plugins' modulated parameters
    void syncModulators();  // Timer: the property changed elsewhere (undo): parameters and depths, or a rebuild
    juce::String modulationKeys (int trackIndex);  // The types and targets, to know if they changed
    juce::var getSlotJson (const juce::var& json, int slot);
    std::shared_ptr<ModTarget> findModTarget (int trackIndex, const juce::String& controller) const;
    std::map<juce::String, juce::var> modulatorsJsonCache;  // Parsed, by their JSON


    /** The actions of the engine (TrackAudioEngineActions.cpp), registered with the Sequencer. */
    std::optional<ActionResult> performAction (const juce::String& action, const juce::StringArray& parameters, ActionCompletion onFinished);
    /** Long actions: their completion is called (by the timer) when check gives a result. */
    struct PendingCompletion
    {
        std::function<std::optional<ActionResult>()> check;
        ActionCompletion onFinished;
        double deadline;
    };
    std::vector<PendingCompletion> pendingCompletions;
    void finishWhenPluginLoaded (std::function<std::shared_ptr<PluginSlot>()> getSlot, juce::var result, ActionCompletion onFinished);
    void checkPendingCompletions();
    // The read-only state nodes the engine keeps (see ShepherdIDs::AUDIO_DEVICE) and /audio/setDevice
    void updatePluginsNode();
    void updateAudioDeviceNode();
    void changeListenerCallback (juce::ChangeBroadcaster*) override { updateAudioDeviceNode(); }
    ActionResult setAudioDevice (const juce::var& setup);
    std::optional<ActionResult> performClipAction (const juce::String& action, const juce::StringArray& parameters, ActionCompletion onFinished);
    Clip* getClipWithUuids (const juce::String& trackUuid, const juce::String& clipUuid, int* trackIndex = nullptr, int* clipIndex = nullptr);

    void rebuild();
    void valueTreeChildAdded (juce::ValueTree&, juce::ValueTree&) override;
    void valueTreeChildRemoved (juce::ValueTree&, juce::ValueTree&, int) override;
    void valueTreeChildOrderChanged (juce::ValueTree&, int, int) override;
    void valueTreeRedirected (juce::ValueTree&) override;
    void timerCallback() override;

    juce::ValueTree getTrackState (int trackIndex) const;
    juce::ValueTree getEffectState (int trackIndex, const juce::String& effectUuid);
    std::shared_ptr<PluginSlot> loadPlugin (const juce::PluginDescription& description, const juce::String& stateBase64);
    std::shared_ptr<AudioEffectModule> getOrCreateBuiltInEffect (const juce::ValueTree& effect);
    static std::optional<juce::PluginDescription> descriptionFromXml (const juce::String& xml);

    // Freezing clips
    struct FreezeJob
    {
        int trackIndex = 0;
        const void* clip = nullptr;  // Compared with the playing clip on the audio thread (never dereferenced there)
        juce::ValueTree clipState;
        juce::AudioBuffer<float> buffer;  // Bigger than needed: the audio thread sets the length on the first block
        int length = 0, written = 0, nextIndex = -1;  // Audio thread
        double bpm = 120.0, samplesPerBeat = 0.0;     // The clip's tempo when the freeze started (its frozenBpm)
        std::atomic<bool> done { false };
        std::atomic<float> progress { 0.0f };
        std::atomic<float> start { 0.0f };  // Where in the clip (0..1) the first block was recorded
    };
    std::vector<std::shared_ptr<FreezeJob>> freezeJobs;  // Changed holding the engine lock
    std::map<juce::String, std::shared_ptr<const juce::AudioBuffer<float>>> frozenAudioCache;  // By file (message thread)
    void recordFreeze (FreezeJob& job, const juce::AudioBuffer<float>& source, juce::Range<double> slice, double clipLength, int numSamples);
    static void addFrozenAudio (const juce::AudioBuffer<float>& audio, juce::AudioBuffer<float>& destination, juce::Range<double> slice, double clipLength, int numSamples);
    void updateFreezing();  // Timer: finished freezes are saved, and the clips get the audio of their frozen files
    // Frozen audio stretched to the clip's tempo (see frozenBpm), made in the background. By file and stretch
    struct FrozenStretches
    {
        juce::CriticalSection lock;
        std::map<juce::String, std::shared_ptr<const juce::AudioBuffer<float>>> done;
    };
    std::shared_ptr<FrozenStretches> frozenStretches = std::make_shared<FrozenStretches>();
    std::set<juce::String> frozenStretching;                                                     // Message thread
    std::map<juce::String, std::shared_ptr<const juce::AudioBuffer<float>>> frozenStretched;     // Message thread

    // The session's tempo once it stays the same for a moment (the audio is stretched again only then, not while
    // the tempo is being changed), and a clip's tempo with it
    double settledBpm = 0.0, lastSeenBpm = 0.0, lastBpmChangeTime = 0.0;
    void updateSettledBpm();
    double getSettledClipBpm (Clip& clip) const;
    /** The stretch of an audio clip's audio: its audioStretch, and, if it follows the tempo, audioBpm / its tempo. */
    double getAudioClipStretch (Clip& clip) const;

    // Audio tracks: the clips' audio (loaded and stretched in the background) and the recorded takes
    struct AudioTake;
    struct AudioLoads
    {
        juce::CriticalSection lock;
        std::map<juce::String, std::shared_ptr<const AudioClipSource>> done;  // By key (nullptr: failed)
    };
    std::shared_ptr<AudioLoads> audioLoads = std::make_shared<AudioLoads>();
    std::set<juce::String> audioLoading;                                             // Keys (message thread)
    std::map<juce::String, std::shared_ptr<const AudioClipSource>> audioSources;     // By key (message thread)
    std::map<const Clip*, juce::String> audioClipSignatures;                         // What each clip's audioPlayback is
    std::vector<std::shared_ptr<AudioTake>> finishedTakes;                           // Waiting for their clip's length
    juce::ThreadPool audioLoader { 1 };
    void updateAudioClips();
    void updateAudioTakes();
    bool composeTake (AudioTake& take);
    void recordTrackInput (TrackRender& track, const juce::AudioBuffer<float>& source, std::pair<int, int> channels, int inputs, int numSamples);
    void recordTake (AudioTake& take, Clip& clip, const juce::AudioBuffer<float>& source, int left, int right, int inputs, juce::Range<double> recorded, juce::Range<double> slice, int numSamples);

    // Parameter automation (message thread)
    void playAutomation();
    void applyLaneValue (int trackIndex, const juce::String& controller, float normalisedValue);
    struct LanePlayback { juce::String points; std::vector<ClipExpression::Point> curve; float lastValue = -1.0f; };
    std::map<juce::String, LanePlayback> lanePlayback;   // By "<track index>|<controller>"
    std::map<juce::String, double> laneTouchedAt;        // By "<track index>|<controller>": when a knob last changed it
    int timerTicks = 0;
    juce::File getFrozenAudioFolder();

    Sequencer& sequencer;
    juce::AudioDeviceManager& deviceManager;
    SessionRecorder sessionRecorder;
    void setUpSessionRecorder();
    void updateRecordingNode();
    juce::AudioPluginFormatManager formatManager;
    std::vector<juce::PluginDescription> instrumentPlugins, effectPlugins;

    // Message thread: the plugins and effects of each track, by key ("<track uuid>/instrument", effect uuid)
    std::map<juce::String, std::shared_ptr<PluginSlot>> pluginSlots;
    std::map<juce::String, std::shared_ptr<AudioEffectModule>> builtInEffects;

    // Rendered by the audio thread (swapped holding the engine lock)
    std::vector<std::shared_ptr<TrackRender>> renderTracks;
    std::map<juce::String, std::shared_ptr<TrackRender>> renderTracksByUuid;  // Kept across rebuilds (gain smoothing, meters)
    juce::AudioBuffer<float> inputCopy, trackBuffer;
    double currentSampleRate = 0.0;
    int currentBlockSize = 0;
    bool needsRebuild = false;

    // Preview (audio thread, set holding the engine lock)
    std::shared_ptr<const juce::AudioBuffer<float>> preview;
    double previewRate = 44100.0, previewPosition = 0.0;
    std::atomic<bool> previewPlaying { false };

    // Master bus
    std::unique_ptr<AudioEffectModule> masterEq, masterLimiter;  // Their parameters set on the message thread (atomics)
    std::atomic<bool> masterEqOn { false }, masterLimiterOn { false };
    std::atomic<float> limiterReduction { 0.0f };  // The peak since the display read it
    float limiterReductionShown = 0.0f;
    double limiterReductionTime = 0.0;
    std::vector<float> masterGains;               // The master volume of each sample of the block (smoothed)
    juce::AudioBuffer<float> masterExtras;        // The metronome and the preview, before the master volume
    void updateMasterEffects();                   // From the session
    std::atomic<float> masterGain { 1.0f }, metronomeGain { 1.0f };
    juce::SmoothedValue<float> smoothedMasterGain { 1.0f };
    std::atomic<float> masterPeakLeft { 0.0f }, masterPeakRight { 0.0f };
    juce::String lastDeviceSignature;

    /** The metronome's sound: a short sine "click" per tick (higher on the first beat of the bar). Audio thread. */
    struct MetronomeClick
    {
        void start (bool high, double sampleRate);
        void render (juce::AudioBuffer<float>& buffer, int startSample, int numSamples, int numChannels, float gain);
        double phase = 0.0, phaseIncrement = 0.0;
        float level = 0.0f, decay = 0.0f;
        int samplesLeft = 0;
    } metronomeClick;

    juce::ValueTree state;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TrackAudioEngine)
};
