/*
    AssignMenus.h

    The menus that assign parameters, the same on the screen and on the Push:
    - forParameter: a parameter's (long press on its knob): "Assign to macro" (the track's 8 macro knobs) and
      "Modulate with" (the track's 4 modulators, then those of the other tracks), and Clear for those it has.
    - parameters: the track's parameters by group (the instrument or device, each effect), to choose one (e.g. for a
      macro knob).
*/

#pragma once

#include <JuceHeader.h>
#include "PushPages.h"
#include "TrackControllers.h"
#include "ShepherdModel.h"
#include "Modulators.h"

namespace AssignMenus
{
    struct Context
    {
        TrackAudioEngine& engine;
        DeviceDefinitions* definitions = nullptr;
        juce::ValueTree state;                                  // The app's state (for the tracks)
        std::function<void (const juce::String&)> notify;       // A short message (e.g. a toast)
        std::function<void (int track, int slot)> onModulator;  // A modulator now modulates the parameter
        std::function<void()> onChanged;                        // Something assigned or cleared
    };

    /** "Mod 2 (LFO)", or "Mod 2" if empty. */
    inline juce::String modulatorLabel (TrackAudioEngine& engine, int track, int slot)
    {
        const int type = engine.getModulatorType (track, slot);
        return "Mod " + juce::String (slot + 1) + (type == Modulators::none ? juce::String() : " (" + Modulators::typeName (type) + ")");
    }

    inline juce::String trackLabel (const juce::ValueTree& trackState, int track)
    {
        return juce::String (track + 1) + ": " + trackState.getProperty (ShepherdIDs::name).toString();
    }

    /** The modulators (slots) of a track that modulate the parameter, as its key from that track. */
    inline std::vector<int> modulatingSlots (TrackAudioEngine& engine, int sourceTrack, const juce::String& key)
    {
        std::vector<int> slots;
        for (int slot = 0; slot < Modulators::numSlots; ++slot)
        {
            const auto targets = engine.getModulations (sourceTrack, slot);
            if (std::any_of (targets.begin(), targets.end(), [&key] (const auto& target) { return target.first == key; }))
                slots.push_back (slot);
        }
        return slots;
    }

    /** The menu of a parameter (controller) of the track. */
    inline MenuModel forParameter (const Context& context, int track, const juce::String& controller)
    {
        auto& engine = context.engine;
        const auto info = TrackControllers::getInfo (engine, context.definitions, track, controller);
        const auto name = info.name.isNotEmpty() ? info.name : controller;
        MenuModel menu;
        menu.addSectionHeader (name);

        // The macro knobs (one parameter each: it replaces the one there; the one it is on: unassign it)
        MenuModel macros;
        for (int k = 0; k < 8; ++k)
        {
            const auto assigned = engine.getMasterKnob (track, k);
            auto assignedName = engine.getMasterKnobName (track, k);
            if (assignedName.isEmpty() && assigned.isNotEmpty())
                assignedName = TrackControllers::getInfo (engine, context.definitions, track, assigned).name;
            const bool here = assigned == controller;
            macros.addItem ("Macro " + juce::String (k + 1) + (assignedName.isNotEmpty() && ! here ? ": " + assignedName : juce::String()), true, here,
                            [context, track, k, controller, here, name]
            {
                context.engine.performTrackAction (ACTION_ADDRESS_TRACK_SET_MASTER_KNOB, track, { juce::String (k), here ? juce::String() : controller });
                if (context.notify)
                    context.notify ("Macro " + juce::String (k + 1) + ": " + (here ? juce::String ("nothing assigned") : name));
                if (context.onChanged)
                    context.onChanged();
            });
        }
        menu.addSubMenu ("Assign to macro", macros);

        // The modulators: this track's, then the other tracks' (a submenu each, in its colour). An empty one becomes an
        // LFO; one that modulates it already: stop. A quarter of the range at first (an effect's on/off: all of it).
        const auto tracks = ShepherdModel::getTracks (context.state);
        const bool modulatable = TrackAudioEngine::canBeModulated (controller);
        auto modulators = [context, track, controller, name] (int sourceTrack)
        {
            auto& e = context.engine;
            MenuModel sub;
            const auto key = e.modulationTargetKey (sourceTrack, track, controller);
            const juce::String depth = controller.endsWith (":on") ? "-1" : "0.25";
            const auto modulating = modulatingSlots (e, sourceTrack, key);
            for (int slot = 0; slot < Modulators::numSlots; ++slot)
            {
                const bool modulates = std::find (modulating.begin(), modulating.end(), slot) != modulating.end();
                const bool room = (int) e.getModulations (sourceTrack, slot).size() < Modulators::maxTargets;
                sub.addItem (modulatorLabel (e, sourceTrack, slot), modulates || room, modulates, [context, sourceTrack, track, slot, key, depth, modulates, name]
                {
                    auto& en = context.engine;
                    const auto slotText = juce::String (slot + 1);
                    if (modulates)
                        en.performTrackAction (ACTION_ADDRESS_TRACK_REMOVE_MODULATION, sourceTrack, { slotText, key });
                    else
                    {
                        if (en.getModulatorType (sourceTrack, slot) == Modulators::none)
                            en.performTrackAction (ACTION_ADDRESS_TRACK_SET_MODULATOR_TYPE, sourceTrack, { slotText, Modulators::types()[Modulators::lfo] });
                        if (en.performTrackAction (ACTION_ADDRESS_TRACK_SET_MODULATION, sourceTrack, { slotText, key, depth }).isOk())
                        {
                            if (context.notify)
                                context.notify ((sourceTrack != track ? "Track " + juce::String (sourceTrack + 1) + " " : juce::String())
                                                + modulatorLabel (en, sourceTrack, slot) + " modulates " + name);
                            if (context.onModulator)
                                context.onModulator (sourceTrack, slot);
                        }
                    }
                    if (context.onChanged)
                        context.onChanged();
                });
            }
            return sub;
        };
        bool modulated = false;
        if (modulatable)
        {
            auto mods = modulators (track);
            modulated = ! modulatingSlots (engine, track, controller).empty();
            bool header = false;
            for (int t = 0; t < (int) tracks.size(); ++t)
            {
                if (t == track)
                    continue;
                if (! header)
                    mods.addSectionHeader ("Other tracks");
                header = true;
                mods.addSubMenu (trackLabel (tracks[(size_t) t], t), modulators (t), true, ShepherdColours::trackColour (t));
                modulated = modulated || ! modulatingSlots (engine, t, engine.modulationTargetKey (t, track, controller)).empty();
            }
            menu.addSubMenu ("Modulate with", mods);
        }

        // Clear what it has
        if (engine.getMasterKnobOf (track, controller) >= 0 || modulated)
            menu.addSeparator();
        if (engine.getMasterKnobOf (track, controller) >= 0)
            menu.addItem ("Clear macro assignments", [context, track, controller, name]
            {
                for (int k = 0; k < 8; ++k)
                    if (context.engine.getMasterKnob (track, k) == controller)
                        context.engine.performTrackAction (ACTION_ADDRESS_TRACK_SET_MASTER_KNOB, track, { juce::String (k), "" });
                if (context.notify)
                    context.notify (name + ": no macro");
                if (context.onChanged)
                    context.onChanged();
            });
        if (modulated)
            menu.addItem ("Clear modulation sources", [context, track, controller, name, numTracks = (int) tracks.size()]
            {
                for (int t = 0; t < numTracks; ++t)
                {
                    const auto key = context.engine.modulationTargetKey (t, track, controller);
                    for (const int slot : modulatingSlots (context.engine, t, key))
                        context.engine.performTrackAction (ACTION_ADDRESS_TRACK_REMOVE_MODULATION, t, { juce::String (slot + 1), key });
                }
                if (context.notify)
                    context.notify (name + ": no modulation");
                if (context.onChanged)
                    context.onChanged();
            });
        return menu;
    }

    /** The track's parameters by group (a submenu each), to choose one (isChosen: ticked). */
    inline MenuModel parameters (const Context& context, int track, std::function<bool (const juce::String&)> isChosen,
                                 std::function<void (const juce::String& controller, const juce::String& name)> choose)
    {
        MenuModel menu;
        for (const auto& [group, controllers] : TrackControllers::getModulatable (context.engine, context.definitions, track))
        {
            MenuModel sub;
            for (const auto& controller : controllers)
            {
                const auto info = TrackControllers::getInfo (context.engine, context.definitions, track, controller);
                if (! info.valid)
                    continue;
                const auto label = controller.endsWith (":on") ? juce::String ("On/off") : info.name;
                sub.addItem (label, true, isChosen != nullptr && isChosen (controller), [choose, controller, name = controller.endsWith (":on") ? group + " on/off" : info.name]
                {
                    choose (controller, name);
                });
            }
            if (! sub.items.empty())
                menu.addSubMenu (group, sub);
        }
        return menu;
    }
}
