/*
  ==============================================================================

    TrackControllers.h

    The parameters of a track by their controller strings: the ones of
    TrackAudioEngine (see parameterChangedByUser: "param:<index>",
    "fx:<effect uuid>:<index or id>", an effect's on/off "fx:<effect uuid>:on",
    the modulators' "mod:<slot>:<parameter id>") and the MIDI CCs of the
    track's external device ("cc:<number>", named by its device definition).
    Used by the 8 knobs at the top (the master knobs: a parameter assigned to
    each) and the track panel (to assign them).

    The master knobs of a track start with the first 8 parameters found (see
    getDefaults), and start again when the track's instrument changes (its
    source, plugin, output device or the device's definition: see
    getSourceSignature); then each can be assigned, cleared or renamed.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "TrackAudioEngine.h"
#include "DeviceDefinitions.h"

namespace TrackControllers
{
    inline juce::String unavailablePluginText (const PluginSlot& slot)
    {
        if (slot.description.name.isEmpty())
            return "Plugin is unavailable in this device";
        return "Plugin \"" + slot.description.name + "\" is unavailable in this device";
    }

    inline juce::String sourceOf (TrackAudioEngine& engine, int track)
    {
        const auto source = engine.getTrackAudioState (track, false).getProperty (TrackAudioIDs::source).toString();
        return source.isEmpty() ? juce::String ("device") : source;
    }

    /** A parameter's name, value (0..1) and its text. */
    inline TrackAudioEngine::ControllerInfo getInfo (TrackAudioEngine& engine, DeviceDefinitions* definitions, int track, const juce::String& controller)
    {
        if (! controller.startsWith ("cc:"))
            return engine.getControllerInfo (track, controller);
        TrackAudioEngine::ControllerInfo info;
        if (definitions == nullptr || sourceOf (engine, track) != "device")
            return info;
        const auto device = definitions->getTrackDeviceName (track);
        if (device.isEmpty())
            return info;
        const int cc = controller.substring (3).getIntValue();
        const auto& definition = definitions->forDevice (device);
        const DeviceDefinition::Control* control = nullptr;
        for (const auto& c : definition.controls)
            if (c.cc == cc)
            {
                control = &c;
                break;
            }
        const int value = definitions->getValue (device, cc);
        info.valid = true;
        info.name = control != nullptr ? control->name : "CC " + juce::String (cc);
        info.value = (float) value / 127.0f;
        info.valueText = control != nullptr ? control->labelFor (value) : juce::String (value);
        info.numSteps = 128;
        return info;
    }

    /** Sets a parameter (0..1). */
    inline void setValue (TrackAudioEngine& engine, DeviceDefinitions* definitions, int track, const juce::String& controller, float value)
    {
        if (! controller.startsWith ("cc:"))
        {
            engine.performTrackAction (ACTION_ADDRESS_TRACK_SET_PARAMETER, track, { controller, juce::String (value, 6) });
            return;
        }
        if (definitions == nullptr)
            return;
        const auto device = definitions->getTrackDeviceName (track);
        if (device.isNotEmpty())
            definitions->sendValue (device, controller.substring (3).getIntValue(), juce::roundToInt (juce::jlimit (0.0f, 1.0f, value) * 127.0f));
    }

    /** The first 8 parameters of the track: its external device's (its definition's first controls), or see
        TrackAudioEngine::getDefaultMasterControllers. */
    inline juce::StringArray getDefaults (TrackAudioEngine& engine, DeviceDefinitions* definitions, int track, int limit = 8)
    {
        if (sourceOf (engine, track) != "device")
            return engine.getDefaultMasterControllers (track, limit);
        juce::StringArray controllers;
        if (definitions == nullptr)
            return controllers;
        const auto device = definitions->getTrackDeviceName (track);
        if (device.isEmpty())
            return controllers;
        for (const auto& control : definitions->forDevice (device).controls)
            if (controllers.size() < limit && ! controllers.contains ("cc:" + juce::String (control.cc)))
                controllers.add ("cc:" + juce::String (control.cc));
        return controllers;
    }

    /** What the master knobs start from: the track's source, its plugin, output device and definition (and, for audio
        tracks, their effects). Empty while it isn't known yet (a plugin loading). */
    inline juce::String getSourceSignature (TrackAudioEngine& engine, DeviceDefinitions* definitions, int track)
    {
        const auto audio = engine.getTrackAudioState (track, false);
        const auto source = sourceOf (engine, track);
        juce::String signature = source;
        if (source == "plugin")
        {
            const auto slot = engine.getInstrumentSlot (track);
            if (slot == nullptr || slot->loading)
                return {};
            signature << "|" << juce::String (audio.getProperty (TrackAudioIDs::pluginDescription).toString().hashCode64());
        }
        else if (source == "device")
        {
            const auto device = definitions != nullptr ? definitions->getTrackDeviceName (track) : juce::String();
            signature << "|" << device << "|" << (definitions != nullptr && device.isNotEmpty() ? definitions->forDevice (device).name : juce::String());
        }
        else if (source == "audio")
        {
            for (const auto& effect : audio)
                if (effect.hasType (TrackAudioIDs::AUDIO_EFFECT))
                    signature << "|" << effect.getProperty (TrackAudioIDs::uuid).toString();
        }
        return signature;
    }

    /** The parameters modulators can move, in groups (the source's, then each effect's, with its on/off), for a
        menu. Plugins: the parameters shown in the panel (their page). */
    inline std::vector<std::pair<juce::String, juce::StringArray>> getModulatable (TrackAudioEngine& engine, DeviceDefinitions* definitions, int track)
    {
        std::vector<std::pair<juce::String, juce::StringArray>> groups;
        const auto source = sourceOf (engine, track);
        if (source == "device")
            groups.push_back ({ "Device", getDefaults (engine, definitions, track, 128) });
        else if (source == "plugin")
        {
            juce::StringArray controllers;
            for (auto index : engine.getShownInstrumentParameters (track))
                controllers.add ("param:" + juce::String (index));
            if (auto slot = engine.getInstrumentSlot (track); slot != nullptr && slot->instance != nullptr)
                groups.push_back ({ slot->description.name, controllers });
        }
        for (const auto& effect : engine.getTrackAudioState (track, false))
        {
            if (! effect.hasType (TrackAudioIDs::AUDIO_EFFECT))
                continue;
            const auto uuid = effect.getProperty (TrackAudioIDs::uuid).toString();
            const auto type = effect.getProperty (TrackAudioIDs::effectType).toString();
            juce::StringArray controllers;
            juce::String name = BuiltInEffects::getName (type);
            if (type == "plugin")
            {
                const auto slot = engine.getEffectPluginSlot (track, uuid);
                if (slot == nullptr || slot->instance == nullptr)
                    continue;
                name = slot->description.name;
                for (auto index : engine.getShownPluginParameters (track, uuid))
                    controllers.add ("fx:" + uuid + ":" + juce::String (index));
            }
            else
                for (const auto& spec : BuiltInEffects::getParameters (type))
                    controllers.add ("fx:" + uuid + ":" + spec.id);
            controllers.add ("fx:" + uuid + ":on");  // Its on/off
            groups.push_back ({ name, controllers });
        }
        return groups;
    }

    /** Starts the track's master knobs again (the first 8 parameters) if its instrument changed. */
    inline void syncMasterKnobs (TrackAudioEngine& engine, DeviceDefinitions* definitions, int track)
    {
        const auto signature = getSourceSignature (engine, definitions, track);
        if (signature.isEmpty() || signature == engine.getMasterKnobsSignature (track))
            return;
        engine.resetMasterKnobs (track, getDefaults (engine, definitions, track), signature);
    }
}
