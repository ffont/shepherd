/*
  ==============================================================================

    TrackPanel.h

    The track panel, sliding up from the bottom when a track is selected
    (tap on its button). From left to right:

    - The source: the external device the track plays (its MIDI output and
      the audio inputs where its audio comes in, its device definition (the
      device's, chosen in Setup > Hardware devices), and knobs for the MIDI CCs of a page of its
      definition's sections; see DeviceDefinitions), or an instrument plugin
      (AUv3 / Audio Unit), with a button to show its UI and knobs for its
      parameters, a page of 8 at a time.
    - The audio effects: built-in ones (filter, EQ, delay, reverb, drive,
      compressor), each with a visualization (FxVisualizations.h), and effect
      plugins, which can be bypassed, moved and removed; and buttons to add
      more. With many effects the row scrolls.
    - The output: the track's strip of the mixer without its name (pan, mute,
      solo, volume fader and level meter), always visible on the right.

    The knobs of the parameters (of plugins, effects and the test synth) can be
    assigned to the 8 knobs at the top (right click or long press on one).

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

private:
    class ResizeCorner;

    void componentMovedOrResized (juce::Component&, bool wasMoved, bool wasResized) override;  // The content resized itself

    juce::String title;
    std::shared_ptr<PluginSlot> slot;  // Keeps the plugin alive while its UI is shown (declared before the content)
    std::unique_ptr<juce::Component> content;
    juce::Viewport viewport;
    LedButton closeButton { "Close" };
    std::unique_ptr<juce::Component> resizeCorner;
    juce::ComponentDragger dragger;
    bool fitting = false, sizedByUser = false;
};


static constexpr int testSynthItem = 10000;  // The test synth in the instrument choice (plugins: 1 to n)

class TrackPanel : public BottomSheet,
                   private juce::Slider::Listener
{
public:
    TrackPanel (Sequencer& sequencerToUse, TrackAudioEngine& engineToUse, int trackIndex, DeviceDefinitions* deviceDefinitionsToUse = nullptr);
    ~TrackPanel() override;

    int getTrack() const { return track; }

    std::function<void (std::shared_ptr<PluginSlot>, const juce::String& title)> showPluginEditor;
    std::function<void (PluginSlot*)> closePluginEditor;

    void update() override;
    /** Debug: the master knob menu of a parameter knob (by its order in the panel), as a right click on it. */
    void debugShowAssignMenu (int index);
    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    class Card;

    void rebuildCards();
    juce::String getStructureSignature() const;
    void sliderValueChanged (juce::Slider* slider) override;
    void layoutCards();
    /** The page selector ("Page 2/9", with previous and next) for the parameters of a plugin with more than 8 (the
        instrument: effectUuid empty, or an effect): added to the card (nullptr if it has 8 or fewer). */
    juce::Component* makePageBox (Card& card, std::shared_ptr<PluginSlot> slot, const juce::String& effectUuid);
    /** The presets of a built-in effect (effect: its state) or a plugin (slot; effectUuid empty: the instrument), as a
        menu (nullptr if it has none); refresh shows the current one. */
    juce::ComboBox* makePresetBox (Card& card, const juce::String& effectUuid, std::shared_ptr<PluginSlot> slot,
                                   const juce::ValueTree& effect, std::function<void()>& refresh);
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
    std::map<juce::String, int> eqSelectedBands;  // The band shown by each EQ card (by effect uuid)

    LedButton closeButton { "Close" };
    juce::Viewport viewport;
    juce::Viewport* addEffectsViewport = nullptr;  // Owned by the Add Effect card.
    juce::Component cardsHolder;
    juce::OwnedArray<Card> cards;
    juce::OwnedArray<Card> retiredCards;  // Replaced cards, hidden until the next rebuild (deleting the component
                                          // under the last touch made iOS lose the next tap)

    // Output: the track's strip of the mixer (pan, mute, solo, volume fader and meter), without its name
    std::unique_ptr<ChannelStrip> outputStrip;

    std::unique_ptr<juce::LookAndFeel_V4> lookAndFeel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TrackPanel)
};
