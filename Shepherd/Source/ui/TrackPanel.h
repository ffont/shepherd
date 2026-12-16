/*
  ==============================================================================

    TrackPanel.h

    The track panel, sliding up from the bottom when a track is selected
    (tap on its button). From left to right:

    - The modulators: a column of 4 slots on the left, each empty or an
      LFO, an envelope, steps, random values, notes or an audio follower
      (Modulators.h), drawn as its shape.
      A tap on an empty slot chooses its type, on another opens its card (or
      closes it): its type, shape, parameters (steps: their values or their
      chances drawn on the shape) and targets. Long press on a slot: change its type, or clear it.
    - The source: the external device the track plays (its MIDI output and
      the audio inputs where its audio comes in, its device definition (the
      device's, chosen in Setup > Hardware devices), and knobs for the MIDI CCs of a page of its
      definition's sections; see DeviceDefinitions), or an instrument plugin
      (AUv3 / Audio Unit), with a button to show its UI and knobs for its
      parameters, a page of 8 at a time.
    - The MIDI (note) effects first, their controls in rows, then "+ Note
      effect" (a narrow bar: a menu of them), the source, the audio effects:
      built-in ones (filter, EQ, delay, reverb, drive, compressor...), each
      with a visualization (FxVisualizations.h), and effect plugins, and
      "+ Audio effect". Effects can be bypassed, moved and removed. A tap on
      a card's title collapses it to a bar with its title sideways (and back),
      remembered while the app runs. With an audio source, the MIDI effects
      are disabled. With many effects the row scrolls.
    - The output: the track's strip of the mixer without its name (pan, mute,
      solo, volume fader and level meter), always visible on the right.

    The knobs of the parameters (of plugins, effects and modulators) and the
    effects' On buttons can be assigned to the 8 knobs at the top, and
    modulated (right click or long press on one).

    And a floating panel (for plugin UIs and the audio settings).

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "Sequencer.h"
#include "ShepherdWidgets.h"
#include "TrackAudioEngine.h"
#include "DeviceDefinitions.h"
#include "MixerPanel.h"


/** A panel that floats over the UI (plugin UIs, audio settings): a title bar to drag it, a close button and a corner
    to resize it (plugin UIs follow its size; the ones that can't resize keep theirs). */
class FloatingPanel : public juce::Component,
                      private juce::ComponentListener
{
public:
    FloatingPanel (const juce::String& title, std::unique_ptr<juce::Component> content, std::shared_ptr<PluginSlot> slotToKeep = {});
    ~FloatingPanel() override;

    std::function<void()> onClose;
    PluginSlot* getSlot() const { return slot.get(); }
    const juce::String& getPanelTitle() const { return title; }

    /** Sizes the panel to its content (limited to the parent) and places it centred. */
    void fitToContent (bool centre);
    /** Resizes the content to fit a panel of this size (the corner was dragged); the panel follows the size it takes. */
    void resizeByUser (int width, int height);

    void paint (juce::Graphics& g) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;

    static constexpr int titleHeight = 34;
    // Around the content: the borders, and the title bar and the resize corner's strip (see resized)
    static constexpr int marginWidth = 12, marginHeight = titleHeight + 12 + 16;

private:
    class ResizeCorner;

    void componentMovedOrResized (juce::Component&, bool wasMoved, bool wasResized) override;  // The content resized itself

    juce::String title;
    std::shared_ptr<PluginSlot> slot;  // Keeps the plugin alive while its UI is shown (declared before the content)
    std::unique_ptr<juce::Component> content;
    SmoothViewport viewport;
    LedButton closeButton { "Close" };
    std::unique_ptr<juce::Component> resizeCorner;
    juce::ComponentDragger dragger;
    bool fitting = false, sizedByUser = false;
};



class TrackPanel : public BottomSheet,
                   private juce::Slider::Listener
{
public:
    TrackPanel (Sequencer& sequencerToUse, TrackAudioEngine& engineToUse, int trackIndex, DeviceDefinitions* deviceDefinitionsToUse = nullptr);
    ~TrackPanel() override;

    int getTrack() const { return track; }

    std::function<void (std::shared_ptr<PluginSlot>, const juce::String& title)> showPluginEditor;
    std::function<void (PluginSlot*)> closePluginEditor;
    std::function<void (int track, const juce::String& effectUuid, juce::Rectangle<int> screenTarget)> showPresetMenu;

    void update() override;
    /** Debug: the master knob menu of a parameter knob (by its order in the panel), as a right click on it. */
    void debugShowAssignMenu (int index);
    /** Debug: opens a modulator slot's card. */
    void debugOpenModulator (int slot) { setOpenModulator (slot); }
    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    class Card;

    void rebuildCards();
    /** The effects that can be added (MIDI or audio), as a menu next to the target. */
    void showAddEffectMenu (bool midi, juce::Component* target);
    /** The track's modulators (Modulators.h): the card of the slot open (its type, shape, parameters and targets),
        first in the row; and the slots' column (left), its menus. */
    void addModulatorCard (juce::Colour colour);
    void showAddModulationMenu (int slot, juce::Component* target);
    void modulatorSlotTapped (int slot);
    void showModulatorSlotMenu (int slot, juce::Component* target);
    /** A menu of the modulator types; onType gets the type chosen. */
    void showModulatorTypeMenu (int slot, juce::Component* target, std::function<void (int)> onType);
    int getOpenModulator() const;  // The slot whose card is shown (-1: none)
    void setOpenModulator (int slot);
    /** The knobs' modulation arcs (and modulated plugin knobs at their own values), at 30 Hz. */
    void refreshModulation();
    static inline std::map<juce::String, int> openModulators;  // The slot open, by track uuid (while the app runs)
    static inline bool editingChances = false;
    // The modulator card's parameters: the height of a list's cell and a knob's (at least), and how they go in columns
    static constexpr int listCellHeight = 48, knobCellHeight = 84;
    static std::vector<std::vector<int>> flowColumns (const std::vector<int>& heights, int height, int maxColumns);  // Steps: a drag edits their chances (not their values)
    class ModulatorSlotButton;
    juce::OwnedArray<ModulatorSlotButton> modulatorSlots;
    static constexpr int modulatorColumnWidth = 58;
    std::vector<juce::Component::SafePointer<juce::Slider>> assignableSliders;  // The knobs that can be modulated
    struct ModulatedButton { juce::Component::SafePointer<LedButton> button; juce::String controller; juce::Colour colour; bool on; };
    std::vector<ModulatedButton> modulatedButtons;  // The effects' On buttons (lit by their state with the modulation)
    /** The cards collapsed (see rebuildCards), while the app runs. */
    static inline std::set<juce::String> collapsedPanels;
    juce::String getStructureSignature() const;
    void sliderValueChanged (juce::Slider* slider) override;
    void layoutCards();
    /** The page selector ("Page 2/9", with previous and next) for the parameters of a plugin with more than 8 (the
        instrument: effectUuid empty, or an effect): added to the card (nullptr if it has 8 or fewer). */
    juce::Component* makePageBox (Card& card, std::shared_ptr<PluginSlot> slot, const juce::String& effectUuid);
    /** The presets of a built-in effect (effect: its state) or a plugin (slot; effectUuid empty: the instrument), as a
        menu (nullptr if it has none); refresh shows the current one. */
    juce::Component* makePresetBox (Card& card, const juce::String& effectUuid);
    void refreshPresetBox (juce::Component* box, const juce::String& effectUuid);
    /** Parameter knobs can be assigned to the 8 knobs at the top (right click or long press): their menu. */
    void makeAssignable (juce::Slider& slider, const juce::String& controller);
    void showAssignMenu (const juce::String& controller, juce::Component* target);
    /** "  ->K3" if the parameter is assigned to a knob at the top. */
    juce::String knobSuffix (const juce::String& controller);
    /** Knobs (and their names) for the shown parameters of a plugin (its page), added to a card. */
    std::vector<std::pair<juce::Slider*, juce::Label*>> addPluginParameterKnobs (Card& card, std::shared_ptr<PluginSlot> slot, const juce::String& effectUuid, juce::Colour colour);
    /** Refreshes plugin parameter knobs from the plugin (its own UI and automation change them too). */
    static void refreshPluginParameterKnobs (const std::vector<std::pair<juce::Slider*, juce::Label*>>& knobs, PluginSlot& slot);
    void renameControl (const juce::String& deviceName, const juce::String& section, int cc, const juce::String& name);

    Sequencer& sequencer;
    TrackAudioEngine& engine;
    DeviceDefinitions* deviceDefinitions = nullptr;
    int track = 0;
    juce::String structureSignature;
    std::vector<juce::ValueTree> builtFrom;  // The TRACK_AUDIO and effects the cards read (undo replaces them: rebuilt)
    std::vector<juce::ValueTree> getAudioNodes() const;
    std::map<juce::String, int> eqSelectedBands;  // The band shown by each EQ card (by effect uuid)

    LedButton closeButton { "Close" };
    SmoothViewport viewport;
    juce::Component cardsHolder;
    juce::OwnedArray<Card> cards;
    juce::OwnedArray<Card> retiredCards;  // Replaced cards, hidden until the next rebuild (deleting the component
                                          // under the last touch made iOS lose the next tap)

    // Output: the track's strip of the mixer (pan, mute, solo, volume fader and meter), without its name
    std::unique_ptr<ChannelStrip> outputStrip;

    std::unique_ptr<juce::LookAndFeel_V4> lookAndFeel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TrackPanel)
};
