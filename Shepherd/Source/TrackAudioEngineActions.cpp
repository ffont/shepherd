/*
  ==============================================================================

    TrackAudioEngineActions.cpp

    The audio engine's actions (see Sequencer::performAction): the /track/...
    actions of a track's audio (source, instrument, mixer, parameters,
    effects, master knobs, audio input) and /session/setMasterGain. The UI and
    API clients both call them. Actions that load a plugin answer "started"
    and finish when it has loaded (checked by the timer).

  ==============================================================================
*/

#include "TrackAudioEngine.h"
#include "MidiEffects.h"
#include "Modulators.h"
#if SHEPHERD_SPECTRAL_STRETCH
#include "SpectralStretch.h"
#endif

namespace
{
    bool isNumber (const juce::String& text)
    {
        return text.trim().isNotEmpty() && text.trim().containsOnly ("0123456789.-+eE");
    }

    bool isBoolean (const juce::String& text)
    {
        return text == "0" || text == "1";
    }
}

ActionResult TrackAudioEngine::performTrackAction (const juce::String& action, int trackIndex, juce::StringArray parameters)
{
    parameters.insert (0, getTrackState (trackIndex).getProperty (ShepherdIDs::uuid).toString());
    return performUiAction (action, parameters);
}

ActionResult TrackAudioEngine::performUiAction (const juce::String& action, const juce::StringArray& parameters)
{
    auto result = sequencer.performAction (action, parameters);
    if (result.isError() && onMessage != nullptr)
        onMessage (result.error);
    return result;
}

float TrackAudioEngine::normalisedValueOf (const EffectParameterSpec& spec, float value)
{
    if (! spec.choices.isEmpty())
        return spec.choices.size() > 1 ? juce::jlimit (0.0f, 1.0f, value / (float) (spec.choices.size() - 1)) : 0.0f;
    return rangeFor (spec).convertTo0to1 (juce::jlimit (spec.minimum, spec.maximum, value));
}

float TrackAudioEngine::normalisedValueOf (int trackIndex, const juce::String& controller, float value)
{
    std::vector<EffectParameterSpec> specs;
    juce::String id;
    if (controller.startsWith ("fx:"))
    {
        const auto rest = controller.substring (3);
        const auto effect = getEffectState (trackIndex, rest.upToFirstOccurrenceOf (":", false, false));
        specs = BuiltInEffects::getParameters (effect.getProperty (TrackAudioIDs::effectType).toString());
        id = rest.fromFirstOccurrenceOf (":", false, false);
    }
    for (const auto& spec : specs)
        if (spec.id == id)
            return normalisedValueOf (spec, value);
    return value;
}

ActionResult TrackAudioEngine::setParameterAction (int trackIndex, const juce::String& controller, float value)
{
    return performTrackAction (ACTION_ADDRESS_TRACK_SET_PARAMETER, trackIndex, { controller, juce::String (normalisedValueOf (trackIndex, controller, value), 6) });
}

std::optional<juce::PluginDescription> TrackAudioEngine::findPlugin (const juce::String& identifierOrName, bool instrument) const
{
    const auto& plugins = instrument ? instrumentPlugins : effectPlugins;
    for (const auto& description : plugins)
        if (description.createIdentifierString() == identifierOrName)
            return description;
    for (const auto& description : plugins)
        if (description.name == identifierOrName || (identifierOrName == "Circuit Mono" && description.name == "Ladder Synth"))  // Its old name
            return description;
    return std::nullopt;
}

void TrackAudioEngine::finishWhenPluginLoaded (std::function<std::shared_ptr<PluginSlot>()> getSlot, juce::var result, ActionCompletion onFinished)
{
    if (onFinished == nullptr)
        return;
    pendingCompletions.push_back ({ [getSlot = std::move (getSlot), result]() -> std::optional<ActionResult>
    {
        const auto slot = getSlot();
        if (slot == nullptr || slot->loading)
            return std::nullopt;
        if (slot->instance == nullptr)
            return ActionResult::fail (slot->error.isNotEmpty() ? slot->error : "The plugin could not be loaded");
        return ActionResult::ok (result);
    }, std::move (onFinished), juce::Time::getMillisecondCounterHiRes() + 120000.0 });
}

void TrackAudioEngine::checkPendingCompletions()
{
    // Completions may add others (or the engine may be gone after one), so take them out first
    auto pending = std::move (pendingCompletions);
    pendingCompletions.clear();
    const auto now = juce::Time::getMillisecondCounterHiRes();
    std::vector<std::pair<ActionCompletion, ActionResult>> finished;
    for (auto& completion : pending)
    {
        if (auto result = completion.check())
            finished.emplace_back (std::move (completion.onFinished), *result);
        else if (now > completion.deadline)
            finished.emplace_back (std::move (completion.onFinished), ActionResult::fail ("The action did not finish in time"));
        else
            pendingCompletions.push_back (std::move (completion));
    }
    for (auto& [onFinished, result] : finished)
        onFinished (result);
}

std::optional<ActionResult> TrackAudioEngine::performAction (const juce::String& action, const juce::StringArray& parameters, ActionCompletion onFinished)
{
    if (action == ACTION_ADDRESS_METRONOME_SET_VOLUME)
    {
        if (parameters.size() < 1 || ! isNumber (parameters[0]))
            return ActionResult::fail ("Missing the volume (dB)");
        setMetronomeVolume (parameters[0].getFloatValue());
        return ActionResult::ok();
    }
    if (action == ACTION_ADDRESS_SESSION_SET_MASTER_EFFECT)
    {
        if (parameters.size() < 3 || ! isNumber (parameters[2]))
            return ActionResult::fail ("Missing the effect (eq or limiter), the parameter and the value");
        return setMasterEffect (parameters[0], parameters[1], parameters[2].getFloatValue());
    }

    if (action == ACTION_ADDRESS_SESSION_SET_MASTER_GAIN)
    {
        if (parameters.size() < 1 || ! isNumber (parameters[0]))
            return ActionResult::fail ("Missing the gain (dB)");
        setMasterGain (parameters[0].getFloatValue());
        return ActionResult::ok();
    }

    if (action.startsWith (ACTION_ADDRESS_RECORDING))
    {
        // (the folder may be empty: the default one)
        if (parameters.size() < 1 && action != ACTION_ADDRESS_RECORDING_SET_FOLDER)
            return ActionResult::fail ("Missing the value");
        if (action == ACTION_ADDRESS_RECORDING_ARM)
            sessionRecorder.setArmed (parameters[0].getIntValue() != 0);
        else if (action == ACTION_ADDRESS_RECORDING_SET_MULTITRACK)
        {
            sessionRecorder.setMultitrack (parameters[0].getIntValue() != 0);
            sequencer.setSettingsFileProperty ("sessionRecordingMultitrack", sessionRecorder.isMultitrack() ? 1 : 0);
        }
        else if (action == ACTION_ADDRESS_RECORDING_SET_FOLDER)
        {
            const auto path = parameters.joinIntoString (";").trim();  // A path with ; was split
            if (path.isNotEmpty() && ! juce::File::isAbsolutePath (path))
                return ActionResult::fail ("The folder must be an absolute path");
            const auto folder = path.isEmpty() ? juce::File() : juce::File (path);
            if (folder != juce::File() && ! folder.createDirectory())
                return ActionResult::fail ("Can't create the folder " + path);
            sessionRecorder.setFolder (folder);
            sequencer.setSettingsFileProperty ("sessionRecordingFolder", sessionRecorder.usesDefaultFolder() ? juce::String() : folder.getFullPathName());
        }
        else
            return ActionResult::fail ("Unknown action: " + action);
        updateRecordingNode();
        return ActionResult::ok();
    }

    if (action == ACTION_ADDRESS_AUDIO_SET_DEVICE)
    {
        // The JSON may have been split at its ; characters (the separator of an API message's parameters)
        const auto setup = juce::JSON::parse (parameters.joinIntoString (";"));
        if (! setup.isObject())
            return ActionResult::fail ("Missing the setup (a JSON object)");
        return setAudioDevice (setup);
    }

    if (action == ACTION_ADDRESS_CLIP_FREEZE || action == ACTION_ADDRESS_CLIP_UNFREEZE || action == ACTION_ADDRESS_CLIP_CANCEL_FREEZE
        || action == ACTION_ADDRESS_CLIP_LOAD_AUDIO_FILE || action == ACTION_ADDRESS_CLIP_SPECTRAL_STRETCH)
        return performClipAction (action, parameters, std::move (onFinished));

    static const juce::StringArray trackActions {
        ACTION_ADDRESS_TRACK_SET_SOURCE, ACTION_ADDRESS_TRACK_SET_INSTRUMENT, ACTION_ADDRESS_TRACK_SET_INSTRUMENT_MPE,
        ACTION_ADDRESS_TRACK_SET_GAIN, ACTION_ADDRESS_TRACK_SET_PAN, ACTION_ADDRESS_TRACK_SET_MUTE, ACTION_ADDRESS_TRACK_SET_SOLO,
        ACTION_ADDRESS_TRACK_SET_PARAMETER, ACTION_ADDRESS_TRACK_SET_PARAMETER_PAGE, ACTION_ADDRESS_TRACK_SET_PLUGIN_PROGRAM, ACTION_ADDRESS_TRACK_LIST_PRESETS,
        ACTION_ADDRESS_TRACK_SAVE_PRESET, ACTION_ADDRESS_TRACK_LOAD_PRESET, ACTION_ADDRESS_TRACK_RENAME_PRESET, ACTION_ADDRESS_TRACK_DELETE_PRESET,
        ACTION_ADDRESS_TRACK_ADD_EFFECT,
        ACTION_ADDRESS_TRACK_REMOVE_EFFECT, ACTION_ADDRESS_TRACK_MOVE_EFFECT, ACTION_ADDRESS_TRACK_SET_EFFECT_BYPASSED,
        ACTION_ADDRESS_TRACK_SET_MASTER_KNOB, ACTION_ADDRESS_TRACK_SET_MASTER_KNOB_NAME, ACTION_ADDRESS_TRACK_RESET_MASTER_KNOBS,
        ACTION_ADDRESS_TRACK_SET_AUDIO_INPUT, ACTION_ADDRESS_TRACK_SET_AUDIO_RECORD_MODE,
        ACTION_ADDRESS_TRACK_SET_MODULATOR_TYPE, ACTION_ADDRESS_TRACK_SET_MODULATOR_PARAMETER, ACTION_ADDRESS_TRACK_SET_MODULATION,
        ACTION_ADDRESS_TRACK_REMOVE_MODULATION };
    if (! trackActions.contains (action))
        return std::nullopt;

    if (parameters.size() < 1)
        return ActionResult::fail ("Missing the track");
    const int track = sequencer.getTrackIndexWithUUID (parameters[0]);
    if (track < 0)
        return ActionResult::fail ("No track with uuid " + parameters[0]);
    auto need = [&parameters] (int count, const juce::String& what) -> std::optional<ActionResult>
    {
        if (parameters.size() < count + 1)
            return ActionResult::fail ("Missing " + what);
        return std::nullopt;
    };
    auto effectOf = [this, track, &parameters]() -> std::optional<ActionResult>
    {
        if (parameters.size() < 2)
            return ActionResult::fail ("Missing the effect");
        if (! getEffectState (track, parameters[1]).isValid())
            return ActionResult::fail ("No effect with uuid " + parameters[1]);
        return std::nullopt;
    };
    const auto trackUuid = parameters[0];

    // Modulators: their slot, 1 to 4
    const int modulatorSlot = parameters[1].getIntValue() - 1;
    auto badSlot = [&parameters]() -> std::optional<ActionResult>
    {
        if (Modulators::slotIndex (parameters[1]) < 0)
            return ActionResult::fail ("No modulator slot " + parameters[1] + " (1 to " + juce::String (Modulators::numSlots) + ")");
        return std::nullopt;
    };
    if (action == ACTION_ADDRESS_TRACK_SET_MODULATOR_TYPE)
    {
        if (auto error = need (2, "the slot (1 to 4) and the type (lfo, envelope, steps, random, notes, audio or none)")) return error;
        if (auto error = badSlot()) return error;
        return setModulatorType (track, modulatorSlot, parameters[2]);
    }
    if (action == ACTION_ADDRESS_TRACK_SET_MODULATOR_PARAMETER)
    {
        if (parameters.size() < 4 || ! isNumber (parameters[3]))
            return ActionResult::fail ("Missing the slot (1 to 4), the parameter and its value");
        if (auto error = badSlot()) return error;
        return setModulatorParameter (track, modulatorSlot, parameters[2], parameters[3].getFloatValue());
    }
    if (action == ACTION_ADDRESS_TRACK_SET_MODULATION)
    {
        if (parameters.size() < 4 || ! isNumber (parameters[3]))
            return ActionResult::fail ("Missing the slot (1 to 4), the parameter (a controller) and the depth (-1..1)");
        if (auto error = badSlot()) return error;
        return setModulation (track, modulatorSlot, parameters[2], parameters[3].getFloatValue());
    }
    if (action == ACTION_ADDRESS_TRACK_REMOVE_MODULATION)
    {
        if (auto error = need (2, "the slot (1 to 4) and the parameter (a controller)")) return error;
        if (auto error = badSlot()) return error;
        return removeModulation (track, modulatorSlot, parameters[2]);
    }
    if (action == ACTION_ADDRESS_TRACK_SET_SOURCE)
    {
        if (auto error = need (1, "the source")) return error;
        if (! juce::StringArray { "none", "device", "plugin", "audio" }.contains (parameters[1]))
            return ActionResult::fail ("Unknown source: " + parameters[1] + " (none, device, plugin or audio)");
        setSource (track, parameters[1]);
        if (parameters[1] == "plugin" && getTrackAudioState (track).getProperty (TrackAudioIDs::pluginDescription).toString().isNotEmpty() && onFinished != nullptr)
        {
            finishWhenPluginLoaded ([this, trackUuid] { return getInstrumentSlot (sequencer.getTrackIndexWithUUID (trackUuid)); }, {}, std::move (onFinished));
            return ActionResult::started();
        }
        return ActionResult::ok();
    }
    if (action == ACTION_ADDRESS_TRACK_SET_INSTRUMENT)
    {
        if (auto error = need (1, "the plugin")) return error;
        const auto description = findPlugin (parameters[1], true);
        if (! description)
            return ActionResult::fail ("No instrument plugin " + parameters[1]);
        setInstrument (track, *description);
        if (onFinished == nullptr)
            return ActionResult::ok();
        finishWhenPluginLoaded ([this, trackUuid] { return getInstrumentSlot (sequencer.getTrackIndexWithUUID (trackUuid)); }, {}, std::move (onFinished));
        return ActionResult::started();
    }
    if (action == ACTION_ADDRESS_TRACK_SET_INSTRUMENT_MPE || action == ACTION_ADDRESS_TRACK_SET_MUTE || action == ACTION_ADDRESS_TRACK_SET_SOLO)
    {
        if (parameters.size() < 2 || ! isBoolean (parameters[1]))
            return ActionResult::fail ("Missing 0 or 1");
        const bool on = parameters[1] == "1";
        if (action == ACTION_ADDRESS_TRACK_SET_INSTRUMENT_MPE) setInstrumentMpe (track, on);
        else if (action == ACTION_ADDRESS_TRACK_SET_MUTE) setMute (track, on);
        else setSolo (track, on);
        return ActionResult::ok();
    }
    if (action == ACTION_ADDRESS_TRACK_SET_GAIN || action == ACTION_ADDRESS_TRACK_SET_PAN)
    {
        if (parameters.size() < 2 || ! isNumber (parameters[1]))
            return ActionResult::fail (action == ACTION_ADDRESS_TRACK_SET_GAIN ? "Missing the gain (dB)" : "Missing the pan (-1..1)");
        if (action == ACTION_ADDRESS_TRACK_SET_GAIN) setGain (track, parameters[1].getFloatValue());
        else setPan (track, parameters[1].getFloatValue());
        return ActionResult::ok();
    }
    if (action == ACTION_ADDRESS_TRACK_SET_PARAMETER)
    {
        if (parameters.size() < 3 || ! isNumber (parameters[2]))
            return ActionResult::fail ("Missing the controller and its value (0..1)");
        const auto controller = parameters[1];
        const float value = juce::jlimit (0.0f, 1.0f, parameters[2].getFloatValue());
        if (controller.startsWith ("cc:"))
        {
            if (setExternalController == nullptr || ! setExternalController (track, controller, value))
                return ActionResult::fail ("The track has no device definition with " + controller);
            return ActionResult::ok();
        }
        if (! getControllerInfo (track, controller).valid)
            return ActionResult::fail ("The track has no parameter " + controller);
        setControllerValue (track, controller, value);
        return ActionResult::ok();
    }
    if (action == ACTION_ADDRESS_TRACK_SET_PARAMETER_PAGE)
    {
        if (parameters.size() < 3 || ! isNumber (parameters[2]))
            return ActionResult::fail ("Missing the effect (empty for the instrument) and the page");
        if (parameters[1].isNotEmpty() && ! getEffectState (track, parameters[1]).isValid())
            return ActionResult::fail ("No effect with uuid " + parameters[1]);
        setPluginParameterPage (track, parameters[1], parameters[2].getIntValue());
        return ActionResult::ok();
    }
    if (action == ACTION_ADDRESS_TRACK_SET_PLUGIN_PROGRAM)
    {
        if (auto error = need (2, "the effect (empty for the instrument) and the preset index")) return error;
        if (parameters[2].isEmpty() || parameters[2].length() > 10 || ! parameters[2].containsOnly ("0123456789"))
            return ActionResult::fail ("The preset index must be a non-negative integer");
        if (parameters[1].isNotEmpty())
            if (auto error = effectOf()) return error;
        if (const auto effect = getEffectState (track, parameters[1]); effect.isValid() && effect.getProperty (TrackAudioIDs::effectType).toString() != "plugin")
        {
            // A built-in effect: its preset's values
            const auto type = effect.getProperty (TrackAudioIDs::effectType).toString();
            const auto presets = BuiltInEffects::getPresets (type);
            const auto index = parameters[2].getLargeIntValue();
            if (index >= (juce::int64) presets.size())
                return ActionResult::fail ("No preset at index " + parameters[2]);
            for (const auto& spec : BuiltInEffects::getParameters (type))
                setEffectParameter (track, parameters[1], spec.id, BuiltInEffects::getPresetValue (presets[(size_t) index], spec));
            auto changed = getEffectState (track, parameters[1]);
            changed.setProperty (TrackAudioIDs::preset, (int) index, nullptr);
            changed.removeProperty (TrackAudioIDs::userPreset, nullptr);
            changed.setProperty (TrackAudioIDs::presetModified, false, nullptr);
            return ActionResult::ok();
        }
        const auto slot = parameters[1].isEmpty() ? getInstrumentSlot (track) : getEffectPluginSlot (track, parameters[1]);
        if (slot == nullptr || slot->instance == nullptr)
            return ActionResult::fail ("The plugin is unavailable");
        const auto program = parameters[2].getLargeIntValue();
        {
            const juce::ScopedLock engineLock (ShepherdHelpers::getEngineLock());
            if (program >= slot->instance->getNumPrograms())
                return ActionResult::fail ("No plugin preset at index " + parameters[2]);
            slot->instance->setCurrentProgram ((int) program);
        }
        auto node = parameters[1].isEmpty() ? getTrackAudioState (track) : getEffectState (track, parameters[1]);
        node.setProperty (TrackAudioIDs::presetModified, false, nullptr);
        node.removeProperty (TrackAudioIDs::userPreset, nullptr);
        return ActionResult::ok();
    }
    if (action == ACTION_ADDRESS_TRACK_LIST_PRESETS || action == ACTION_ADDRESS_TRACK_SAVE_PRESET || action == ACTION_ADDRESS_TRACK_LOAD_PRESET
        || action == ACTION_ADDRESS_TRACK_RENAME_PRESET || action == ACTION_ADDRESS_TRACK_DELETE_PRESET)
        return performPresetAction (action, track, parameters);
    if (action == ACTION_ADDRESS_TRACK_ADD_EFFECT)
    {
        if (auto error = need (1, "the effect type")) return error;
        const auto type = parameters[1];
        if (type == "plugin")
        {
            if (auto error = need (2, "the plugin")) return error;
            const auto description = findPlugin (parameters[2], false);
            if (! description)
                return ActionResult::fail ("No effect plugin " + parameters[2]);
            const auto uuid = addEffect (track, type, &*description);
            const auto result = ActionResult::object ("effect", uuid);
            if (onFinished == nullptr)
                return ActionResult::ok (result);
            finishWhenPluginLoaded ([this, trackUuid, uuid] { return getEffectPluginSlot (sequencer.getTrackIndexWithUUID (trackUuid), uuid); }, result, std::move (onFinished));
            return ActionResult::started();
        }
        if (! BuiltInEffects::getTypes().contains (type) && ! MidiEffects::isMidiType (type))
            return ActionResult::fail ("Unknown effect type: " + type + " (" + BuiltInEffects::getTypes().joinIntoString (", ") + ", "
                                       + MidiEffects::getTypes().joinIntoString (", ") + " or plugin)");
        return ActionResult::ok (ActionResult::object ("effect", addEffect (track, type)));
    }
    if (action == ACTION_ADDRESS_TRACK_REMOVE_EFFECT)
    {
        if (auto error = effectOf()) return error;
        removeEffect (track, parameters[1]);
        return ActionResult::ok();
    }
    if (action == ACTION_ADDRESS_TRACK_MOVE_EFFECT)
    {
        if (auto error = effectOf()) return error;
        if (parameters.size() < 3 || ! isNumber (parameters[2]))
            return ActionResult::fail ("Missing how many places to move it");
        moveEffect (track, parameters[1], parameters[2].getIntValue());
        return ActionResult::ok();
    }
    if (action == ACTION_ADDRESS_TRACK_SET_EFFECT_BYPASSED)
    {
        if (auto error = effectOf()) return error;
        if (parameters.size() < 3 || ! isBoolean (parameters[2]))
            return ActionResult::fail ("Missing 0 or 1");
        setEffectBypassed (track, parameters[1], parameters[2] == "1");
        return ActionResult::ok();
    }
    if (action == ACTION_ADDRESS_TRACK_SET_MASTER_KNOB || action == ACTION_ADDRESS_TRACK_SET_MASTER_KNOB_NAME)
    {
        if (parameters.size() < 2 || ! isNumber (parameters[1]) || ! juce::isPositiveAndBelow (parameters[1].getIntValue(), 8))
            return ActionResult::fail ("Missing the knob (0..7)");
        const int knob = parameters[1].getIntValue();
        const auto value = parameters.size() > 2 ? parameters[2] : juce::String();
        if (action == ACTION_ADDRESS_TRACK_SET_MASTER_KNOB)
        {
            if (value.isNotEmpty() && ! value.startsWith ("cc:") && ! getControllerInfo (track, value).valid)
                return ActionResult::fail ("The track has no parameter " + value);
            setMasterKnob (track, knob, value);
        }
        else
        {
            setMasterKnobName (track, knob, value);
        }
        return ActionResult::ok();
    }
    if (action == ACTION_ADDRESS_TRACK_RESET_MASTER_KNOBS)
    {
        juce::StringArray controllers;
        if (parameters.size() > 1 && parameters[1].isNotEmpty())
            controllers.addTokens (parameters[1], "|", "");
        else
            controllers = getDefaultMasterControllersForTrack != nullptr ? getDefaultMasterControllersForTrack (track) : getDefaultMasterControllers (track);
        resetMasterKnobs (track, controllers, getMasterKnobsSignatureForTrack != nullptr ? getMasterKnobsSignatureForTrack (track) : juce::String());
        return ActionResult::ok();
    }
    if (action == ACTION_ADDRESS_TRACK_SET_AUDIO_INPUT)
    {
        // "" (the device's), "none", channels from 1 ("1", "1-2"), or another track ("track:<uuid>", audio tracks)
        const auto channels = parameters.size() > 1 ? parameters[1] : juce::String();
        if (channels.startsWith ("track:"))
        {
            const auto uuid = channels.fromFirstOccurrenceOf ("track:", false, false);
            if (getTrackAudioState (track, false).getProperty (TrackAudioIDs::source).toString() != "audio")
                return ActionResult::fail ("Only audio tracks can record another track");
            if (uuid == getTrackState (track).getProperty (ShepherdIDs::uuid).toString())
                return ActionResult::fail ("A track can't record itself");
            bool found = false;
            for (int t = 0; getTrackState (t).isValid(); ++t)
                found = found || getTrackState (t).getProperty (ShepherdIDs::uuid).toString() == uuid;
            if (! found)
                return ActionResult::fail ("No track with the uuid " + uuid);
        }
        else if (channels.isNotEmpty() && channels != "none" && ! channels.containsOnly ("0123456789-"))
            return ActionResult::fail ("Unknown audio input: " + channels + " (\"\", none, 1, 1-2..., track:<uuid>)");
        setAudioInput (track, channels);
        return ActionResult::ok();
    }
    if (action == ACTION_ADDRESS_TRACK_SET_AUDIO_RECORD_MODE)
    {
        if (parameters.size() < 2 || (parameters[1] != "replace" && parameters[1] != "overdub"))
            return ActionResult::fail ("Missing the mode (replace or overdub)");
        setAudioRecordMode (track, parameters[1]);
        return ActionResult::ok();
    }
    return std::nullopt;
}

Clip* TrackAudioEngine::getClipWithUuids (const juce::String& trackUuid, const juce::String& clipUuid, int* trackIndex, int* clipIndex)
{
    const int track = sequencer.getTrackIndexWithUUID (trackUuid);
    const int clip = sequencer.getClipIndexWithUUID (track, clipUuid);
    if (trackIndex != nullptr) *trackIndex = track;
    if (clipIndex != nullptr) *clipIndex = clip;
    return clip >= 0 ? sequencer.getClipAt (track, clip) : nullptr;
}

std::optional<ActionResult> TrackAudioEngine::performClipAction (const juce::String& action, const juce::StringArray& parameters, ActionCompletion onFinished)
{
    if (parameters.size() < 2)
        return ActionResult::fail ("Missing the track and the clip");
    const auto trackUuid = parameters[0], clipUuid = parameters[1];
    int track = -1, scene = -1;
    auto* clip = getClipWithUuids (trackUuid, clipUuid, &track, &scene);
    if (track < 0)
        return ActionResult::fail ("No track with uuid " + trackUuid);
    if (clip == nullptr)
        return ActionResult::fail ("No clip with uuid " + clipUuid);

    if (action == ACTION_ADDRESS_CLIP_FREEZE)
    {
        // The clip plays (if it isn't) and its instrument is recorded for one cycle
        if (isAudioTrack (track))
            return ActionResult::fail ("Audio clips can't be frozen (they play audio already)");
        if (clip->isFrozen())
            return ActionResult::fail ("The clip is frozen already");
        if ((bool) clip->state.getProperty (ShepherdIDs::freezing, false))
            return ActionResult::fail ("The clip is being frozen");
        if (clip->getLengthInBeats() <= 0.0 || clip->state.getNumChildren() == 0)
            return ActionResult::fail ("The clip is empty");
        if (! freezeClip (track, scene))
            return ActionResult::fail ("The clip can't be frozen");
        if (! clip->isPlaying() && ! clip->isCuedToPlay())
            sequencer.performAction (ACTION_ADDRESS_CLIP_PLAY, { trackUuid, clipUuid });
        if (! (bool) sequencer.getState().getChildWithName (ShepherdIDs::SESSION).getProperty (ShepherdIDs::playing, false))
            sequencer.performAction (ACTION_ADDRESS_TRANSPORT_PLAY, {});
        if (onFinished == nullptr)
            return ActionResult::ok();
        pendingCompletions.push_back ({ [this, trackUuid, clipUuid]() -> std::optional<ActionResult>
        {
            auto* frozenClip = getClipWithUuids (trackUuid, clipUuid);
            if (frozenClip == nullptr)
                return ActionResult::fail ("The clip is gone");
            if ((bool) frozenClip->state.getProperty (ShepherdIDs::freezing, false))
                return std::nullopt;
            return frozenClip->isFrozen() ? ActionResult::ok() : ActionResult::fail ("Freezing was cancelled");
        }, std::move (onFinished), juce::Time::getMillisecondCounterHiRes() + 600000.0 });  // As long as a cycle of the clip
        return ActionResult::started();
    }
    if (action == ACTION_ADDRESS_CLIP_UNFREEZE)
    {
        if (! clip->isFrozen())
            return ActionResult::fail ("The clip is not frozen");
        unfreezeClip (track, scene);
        return ActionResult::ok();
    }
    if (action == ACTION_ADDRESS_CLIP_CANCEL_FREEZE)
    {
        if (! (bool) clip->state.getProperty (ShepherdIDs::freezing, false))
            return ActionResult::fail ("The clip is not being frozen");
        cancelFreeze (track);
        return ActionResult::ok();
    }
    if (action == ACTION_ADDRESS_CLIP_SPECTRAL_STRETCH)
    {
       #if SHEPHERD_SPECTRAL_STRETCH
        if (parameters.size() != 4 || ! isNumber (parameters[2]) || ! isNumber (parameters[3]))
            return ActionResult::fail ("Expected a stretch factor and a window size in seconds");
        const double factor = parameters[2].getDoubleValue(), window = parameters[3].getDoubleValue();
        if (! std::isfinite (factor) || ! std::isfinite (window) || factor < 2.0 || factor > 128.0 || window < 0.02 || window > 1.0)
            return ActionResult::fail ("Spectral Stretch accepts 2–128× and windows from 0.02 to 1 second");
        if (! isAudioTrack (track))
            return ActionResult::fail ("Select an audio clip");

        auto emptySlot = [this] (int t, int after) -> Clip*
        {
            for (int offset = 1; offset <= MAX_NUM_SCENES; ++offset)
                if (auto* candidate = sequencer.getClipAt (t, (after + offset) % MAX_NUM_SCENES);
                    candidate != nullptr && candidate->state.getProperty (AudioClipIDs::audioFile).toString().isEmpty()
                    && candidate->getLengthInBeats() <= 0.0 && ! candidate->isRecording() && ! candidate->isCuedToStartRecording())
                    return candidate;
            return nullptr;
        };
        if (emptySlot (track, scene) == nullptr)
            return ActionResult::fail ("Spectral Stretch needs an empty clip slot on this track");
        std::shared_ptr<const AudioClipPlayback> playback;
        {
            const juce::ScopedLock lock (ShepherdHelpers::getEngineLock());
            playback = clip->audioPlayback;
        }
        const double beats = clip->getLengthInBeats(), bpm = clip->getClipBpm();
        if (playback == nullptr || playback->source == nullptr || beats <= 0.0 || bpm <= 0.0)
            return ActionResult::fail ("The clip audio is not ready");
        if (beats * 60.0 / bpm * factor > 1800.0)
            return ActionResult::fail ("The stretched clip would exceed 30 minutes");

        struct RenderResult
        {
            juce::TemporaryFile file { juce::File::getSpecialLocation (juce::File::tempDirectory)
                                          .getNonexistentChildFile ("Spectral Stretch", ".wav") };
            std::atomic<int> status { 0 };
        };
        struct RenderJob final : juce::ThreadPoolJob
        {
            RenderJob (std::shared_ptr<const AudioClipPlayback> source, std::shared_ptr<RenderResult> destination,
                       double length, double tempo, double ratio, double grain)
                : ThreadPoolJob ("Spectral Stretch"), playback (std::move (source)), result (std::move (destination)),
                  beats (length), bpm (tempo), factor (ratio), window (grain) {}

            JobStatus runJob() override
            {
                result->status.store (SpectralStretch::render (*playback, beats, bpm, factor, window, result->file.getFile(), *this) ? 1 : -1);
                return jobHasFinished;
            }

            std::shared_ptr<const AudioClipPlayback> playback;
            std::shared_ptr<RenderResult> result;
            double beats, bpm, factor, window;
        };
        const auto result = std::make_shared<RenderResult>();
        const auto sourceState = clip->state;
        auto attribution = juce::DynamicObject::Ptr (new juce::DynamicObject());
        for (const auto& [source, target] : { std::pair { "audioFreesoundId", "freesoundId" }, std::pair { "audioAttribution", "attribution" } })
            if (sourceState.hasProperty (source))
                attribution->setProperty (target, sourceState.getProperty (source));

        if (onFinished == nullptr)
            onFinished = [this] (const ActionResult& completion)
            {
                if (onMessage)
                    onMessage (completion.isError() ? completion.error : juce::String ("Spectral Stretch rendered to a new clip"));
            };
        pendingCompletions.push_back ({ [this, trackUuid, clipUuid, result, emptySlot, sourceState, attribution]() -> std::optional<ActionResult>
        {
            const int status = result->status.load();
            if (status == 0)
                return std::nullopt;
            if (status < 0)
                return ActionResult::fail ("Could not render Spectral Stretch");
            int t = -1, s = -1;
            const auto* original = getClipWithUuids (trackUuid, clipUuid, &t, &s);
            if (original == nullptr || original->state != sourceState || ! isAudioTrack (t))
                return ActionResult::fail ("The source session or track changed");
            auto* target = emptySlot (t, s);
            if (target == nullptr)
                return ActionResult::fail ("The track has no empty clip slot");
            const auto targetUuid = target->state.getProperty (ShepherdIDs::uuid).toString();
            const auto imported = sequencer.performAction (ACTION_ADDRESS_CLIP_LOAD_AUDIO_FILE,
                { trackUuid, targetUuid, result->file.getFile().getFullPathName(), juce::JSON::toString (juce::var (attribution.get()), true) });
            return imported.isOk() ? ActionResult::ok (ActionResult::object ("clip", targetUuid)) : imported;
        }, std::move (onFinished), juce::Time::getMillisecondCounterHiRes() + 600000.0 });
        audioLoader.addJob (new RenderJob (std::move (playback), result, beats, bpm, factor, window), true);
        return ActionResult::started();
       #else
        return ActionResult::fail ("Spectral Stretch is disabled in this build");
       #endif
    }
    if (action == ACTION_ADDRESS_CLIP_LOAD_AUDIO_FILE)
    {
        // A file on this machine (copied to the audio folder), and optionally where it comes from: {"attribution": "...",
        // "freesoundId": 1234, "bpm": 120} (the tempo of the audio, if known)
        if (parameters.size() < 3 || parameters[2].isEmpty())
            return ActionResult::fail ("Missing the file");
        if (! isAudioTrack (track))
            return ActionResult::fail ("The track doesn't play audio clips (its source must be audio)");
        const juce::File file (juce::File::isAbsolutePath (parameters[2]) ? juce::File (parameters[2]) : getAudioFolder().getChildFile (parameters[2]));
        if (! file.existsAsFile())
            return ActionResult::fail ("No file " + parameters[2]);
        juce::String messageText;
        auto previousOnMessage = onMessage;
        onMessage = [&messageText] (const juce::String& text) { messageText = text; };
        const bool loaded = loadAudioFile (track, scene, file);
        onMessage = previousOnMessage;
        if (! loaded)
            return ActionResult::fail (messageText.isNotEmpty() ? messageText : "Could not load the audio file");
        if (parameters.size() > 3 && parameters[3].isNotEmpty())
        {
            // The JSON might have had ; characters (the separator of an API message's parameters)
            const auto attribution = juce::JSON::parse (juce::StringArray (parameters.begin() + 3, parameters.size() - 3).joinIntoString (";"));
            if (attribution.hasProperty ("freesoundId"))
                clip->state.setProperty ("audioFreesoundId", attribution["freesoundId"], nullptr);  // "audio...": cleared and copied with the audio
            if (attribution.hasProperty ("attribution"))
                clip->state.setProperty ("audioAttribution", attribution["attribution"].toString(), nullptr);
            // The tempo of the audio, if known (Freesound's estimate)
            if ((double) attribution.getProperty ("bpm", 0.0) > 0.0)
                clip->state.setProperty (AudioClipIDs::audioBpm, (double) attribution["bpm"], nullptr);
        }
        if (onFinished == nullptr || ! isClipAudioLoading (clip))
            return ActionResult::ok();
        pendingCompletions.push_back ({ [this, trackUuid, clipUuid]() -> std::optional<ActionResult>
        {
            auto* loadingClip = getClipWithUuids (trackUuid, clipUuid);
            if (loadingClip == nullptr)
                return ActionResult::fail ("The clip is gone");
            if (isClipAudioLoading (loadingClip))
                return std::nullopt;
            return ActionResult::ok();
        }, std::move (onFinished), juce::Time::getMillisecondCounterHiRes() + 120000.0 });
        return ActionResult::started();
    }
    return std::nullopt;
}

//==============================================================================
// Read-only state nodes: the plugins and the audio device (for API clients and the setup panel)

void TrackAudioEngine::updatePluginsNode()
{
    auto list = [] (const std::vector<juce::PluginDescription>& plugins)
    {
        juce::Array<juce::var> array;
        for (const auto& description : plugins)
        {
            auto* object = new juce::DynamicObject();
            object->setProperty ("name", description.name);
            object->setProperty ("manufacturer", description.manufacturerName);
            object->setProperty ("format", description.pluginFormatName);
            object->setProperty ("identifier", description.createIdentifierString());
            array.add (juce::var (object));
        }
        return juce::var (array);
    };
    sequencer.setInfoNodeProperty (ShepherdIDs::PLUGINS, "instruments", list (instrumentPlugins));
    sequencer.setInfoNodeProperty (ShepherdIDs::PLUGINS, "effects", list (effectPlugins));
}

namespace
{
    juce::var channelList (const juce::BigInteger& channels)
    {
        juce::Array<juce::var> array;
        for (int i = 0; i <= channels.getHighestBit(); ++i)
            if (channels[i])
                array.add (i);
        return array;
    }

    juce::var stringList (const juce::StringArray& strings)
    {
        juce::Array<juce::var> array;
        for (const auto& text : strings)
            array.add (text);
        return array;
    }
}

void TrackAudioEngine::updateAudioDeviceNode()
{
    const auto setup = deviceManager.getAudioDeviceSetup();
    auto* current = new juce::DynamicObject();
    current->setProperty ("type", deviceManager.getCurrentAudioDeviceType());
    current->setProperty ("outputDevice", setup.outputDeviceName);
    current->setProperty ("inputDevice", setup.inputDeviceName);
    current->setProperty ("sampleRate", setup.sampleRate);
    current->setProperty ("bufferSize", setup.bufferSize);
    juce::Array<juce::var> sampleRates, bufferSizes;
    juce::StringArray inputNames, outputNames;
    if (auto* device = deviceManager.getCurrentAudioDevice())
    {
        current->setProperty ("outputChannels", channelList (device->getActiveOutputChannels()));
        current->setProperty ("inputChannels", channelList (device->getActiveInputChannels()));
        current->setProperty ("sampleRate", device->getCurrentSampleRate());
        current->setProperty ("bufferSize", device->getCurrentBufferSizeSamples());
        for (auto rate : device->getAvailableSampleRates())
            sampleRates.add (rate);
        for (auto size : device->getAvailableBufferSizes())
            bufferSizes.add (size);
        inputNames = device->getInputChannelNames();
        outputNames = device->getOutputChannelNames();
    }
    juce::Array<juce::var> types;
    for (auto* type : deviceManager.getAvailableDeviceTypes())
    {
        auto* object = new juce::DynamicObject();
        object->setProperty ("name", type->getTypeName());
        object->setProperty ("outputs", stringList (type->getDeviceNames (false)));
        object->setProperty ("inputs", stringList (type->getDeviceNames (true)));
        types.add (juce::var (object));
    }
    sequencer.setInfoNodeProperty (ShepherdIDs::AUDIO_DEVICE, "current", juce::var (current));
    sequencer.setInfoNodeProperty (ShepherdIDs::AUDIO_DEVICE, "types", types);
    sequencer.setInfoNodeProperty (ShepherdIDs::AUDIO_DEVICE, "sampleRates", sampleRates);
    sequencer.setInfoNodeProperty (ShepherdIDs::AUDIO_DEVICE, "bufferSizes", bufferSizes);
    sequencer.setInfoNodeProperty (ShepherdIDs::AUDIO_DEVICE, "inputChannelNames", stringList (inputNames));
    sequencer.setInfoNodeProperty (ShepherdIDs::AUDIO_DEVICE, "outputChannelNames", stringList (outputNames));
}

static juce::File audioDeviceSettingsFile (Sequencer& sequencer)
{
    return sequencer.getDataLocation().getChildFile ("audioDeviceSettings.xml");
}

std::unique_ptr<juce::XmlElement> TrackAudioEngine::getSavedAudioDeviceSettings (Sequencer& sequencer)
{
    const auto file = audioDeviceSettingsFile (sequencer);
    return file.existsAsFile() ? juce::XmlDocument::parse (file) : nullptr;
}

ActionResult TrackAudioEngine::setAudioDevice (const juce::var& json)
{
    // {"type", "outputDevice", "inputDevice", "sampleRate", "bufferSize", "outputChannels": [0, 1], "inputChannels": [...]}:
    // what is not given stays as it is
    if (json.hasProperty ("type"))
    {
        const auto typeName = json["type"].toString();
        bool known = false;
        for (auto* type : deviceManager.getAvailableDeviceTypes())
            known = known || type->getTypeName() == typeName;
        if (! known)
            return ActionResult::fail ("Unknown audio device type: " + typeName);
        if (typeName != deviceManager.getCurrentAudioDeviceType())
            deviceManager.setCurrentAudioDeviceType (typeName, true);
    }
    auto setup = deviceManager.getAudioDeviceSetup();
    auto* type = deviceManager.getCurrentDeviceTypeObject();
    auto checkDevice = [type] (const juce::var& value, bool input) -> std::optional<juce::String>
    {
        const auto name = value.toString();
        if (name.isNotEmpty() && type != nullptr && ! type->getDeviceNames (input).contains (name))
            return "No audio " + juce::String (input ? "input" : "output") + " device named " + name;
        return std::nullopt;
    };
    if (json.hasProperty ("outputDevice"))
    {
        if (auto error = checkDevice (json["outputDevice"], false)) return ActionResult::fail (*error);
        setup.outputDeviceName = json["outputDevice"].toString();
    }
    if (json.hasProperty ("inputDevice"))
    {
        if (auto error = checkDevice (json["inputDevice"], true)) return ActionResult::fail (*error);
        setup.inputDeviceName = json["inputDevice"].toString();
    }
    if (json.hasProperty ("sampleRate"))
        setup.sampleRate = (double) json["sampleRate"];
    if (json.hasProperty ("bufferSize"))
        setup.bufferSize = (int) json["bufferSize"];
    auto channels = [] (const juce::var& list)
    {
        juce::BigInteger bits;
        if (auto* array = list.getArray())
            for (const auto& channel : *array)
                if (juce::isPositiveAndBelow ((int) channel, 256))
                    bits.setBit ((int) channel);
        return bits;
    };
    if (json.hasProperty ("outputChannels"))
    {
        setup.outputChannels = channels (json["outputChannels"]);
        setup.useDefaultOutputChannels = false;
    }
    if (json.hasProperty ("inputChannels"))
    {
        setup.inputChannels = channels (json["inputChannels"]);
        setup.useDefaultInputChannels = false;
    }
    const auto error = deviceManager.setAudioDeviceSetup (setup, true);
    updateAudioDeviceNode();
    if (error.isNotEmpty())
        return ActionResult::fail (error);
    // Kept for the next launches (see MainComponent)
    if (auto xml = deviceManager.createStateXml())
        xml->writeTo (audioDeviceSettingsFile (sequencer));
    return ActionResult::ok (juce::JSON::parse (sequencer.getState().getChildWithName (ShepherdIDs::AUDIO_DEVICE)["current"].toString()));
}

ActionResult TrackAudioEngine::performPresetAction (const juce::String& action, int track, const juce::StringArray& parameters)
{
    // User presets: parameters[1] the effect ("" for the instrument), [2] the name, [3] the new name (rename)
    if (parameters.size() < 2)
        return ActionResult::fail ("Missing the effect (empty for the instrument)");
    const auto effectUuid = parameters[1];
    if (effectUuid.isNotEmpty() && ! getEffectState (track, effectUuid).isValid())
        return ActionResult::fail ("No effect with uuid " + effectUuid);
    const auto folder = getUserPresetsFolder (track, effectUuid);
    if (folder == juce::File())
        return ActionResult::fail ("This instrument has no presets");
    if (action == ACTION_ADDRESS_TRACK_LIST_PRESETS)
    {
        juce::Array<juce::var> names;
        for (const auto& name : getUserPresets (track, effectUuid))
            names.add (name);
        return ActionResult::ok (ActionResult::object ("presets", names));
    }
    auto checkedName = [] (const juce::String& name) { return name.trim().isNotEmpty() && juce::File::createLegalFileName (name.trim()) == name.trim(); };
    if (parameters.size() < 3 || ! checkedName (parameters[2]))
        return ActionResult::fail ("The preset name is missing or has characters a file name can't have");
    const auto name = parameters[2].trim();
    const auto file = folder.getChildFile (name + ".xml");
    auto node = effectUuid.isEmpty() ? getTrackAudioState (track) : getEffectState (track, effectUuid);
    const auto effect = effectUuid.isEmpty() ? juce::ValueTree() : node;
    const bool builtIn = effect.isValid() && effect.getProperty (TrackAudioIDs::effectType).toString() != "plugin";
    const auto slot = builtIn ? nullptr : effectUuid.isEmpty() ? getInstrumentSlot (track) : getEffectPluginSlot (track, effectUuid);

    if (action == ACTION_ADDRESS_TRACK_SAVE_PRESET)
    {
        // A built-in effect: its values; a plugin: its state
        juce::XmlElement xml ("SHEPHERD_PRESET");
        if (builtIn)
        {
            xml.setAttribute ("effectType", effect.getProperty (TrackAudioIDs::effectType).toString());
            for (const auto& spec : BuiltInEffects::getParameters (effect.getProperty (TrackAudioIDs::effectType).toString()))
                xml.setAttribute (spec.id, (double) (float) effect.getProperty (spec.id, spec.defaultValue));
        }
        else
        {
            if (slot == nullptr || slot->instance == nullptr)
                return ActionResult::fail ("The plugin is unavailable");
            juce::MemoryBlock data;
            {
                const juce::ScopedLock engineLock (ShepherdHelpers::getEngineLock());
                slot->instance->getStateInformation (data);
            }
            xml.setAttribute ("plugin", slot->description.name);
            xml.setAttribute ("state", data.toBase64Encoding());
        }
        if (! folder.createDirectory() || ! xml.writeTo (file))
            return ActionResult::fail ("Could not write " + file.getFullPathName());
    }
    else if (action == ACTION_ADDRESS_TRACK_LOAD_PRESET)
    {
        const auto xml = juce::XmlDocument::parse (file);
        if (xml == nullptr || ! xml->hasTagName ("SHEPHERD_PRESET"))
            return ActionResult::fail ("No preset " + name);
        if (builtIn)
        {
            for (const auto& spec : BuiltInEffects::getParameters (effect.getProperty (TrackAudioIDs::effectType).toString()))
                setEffectParameter (track, effectUuid, spec.id, (float) xml->getDoubleAttribute (spec.id, spec.defaultValue));
            node.removeProperty (TrackAudioIDs::preset, nullptr);
        }
        else
        {
            if (slot == nullptr || slot->instance == nullptr)
                return ActionResult::fail ("The plugin is unavailable");
            juce::MemoryBlock data;
            if (! data.fromBase64Encoding (xml->getStringAttribute ("state")))
                return ActionResult::fail ("The preset " + name + " is damaged");
            const juce::ScopedLock engineLock (ShepherdHelpers::getEngineLock());
            slot->instance->setStateInformation (data.getData(), (int) data.getSize());
        }
    }
    else if (action == ACTION_ADDRESS_TRACK_RENAME_PRESET)
    {
        if (parameters.size() < 4 || ! checkedName (parameters[3]))
            return ActionResult::fail ("The new name is missing or has characters a file name can't have");
        const auto newName = parameters[3].trim();
        if (! file.existsAsFile())
            return ActionResult::fail ("No preset " + name);
        if (newName != name && folder.getChildFile (newName + ".xml").exists())
            return ActionResult::fail ("There is already a preset " + newName);
        if (! file.moveFileTo (folder.getChildFile (newName + ".xml")))
            return ActionResult::fail ("Could not rename " + name);
        if (node.getProperty (TrackAudioIDs::userPreset).toString() == name)
            node.setProperty (TrackAudioIDs::userPreset, newName, nullptr);
        return ActionResult::ok();
    }
    else if (action == ACTION_ADDRESS_TRACK_DELETE_PRESET)
    {
        if (! file.existsAsFile() || ! file.deleteFile())
            return ActionResult::fail ("Could not delete " + name);
        if (node.getProperty (TrackAudioIDs::userPreset).toString() == name)
            node.removeProperty (TrackAudioIDs::userPreset, nullptr);
        return ActionResult::ok();
    }
    // Saved or loaded: it is the preset chosen, not modified
    node.setProperty (TrackAudioIDs::userPreset, name, nullptr);
    node.setProperty (TrackAudioIDs::presetModified, false, nullptr);
    return ActionResult::ok();
}
