/*
  ==============================================================================

    TrackPanel.h

    The track panel, sliding up from the bottom when a track is selected
    (tap on its button). From left to right:

    - The source: the external device the track plays (its MIDI output and
      the audio inputs where its audio comes in, its device definition, which
      can be a new one, and knobs for the MIDI CCs of a page of its
      definition's sections; see DeviceDefinitions), or an instrument plugin
      (AUv3 / Audio Unit), with a button to show its UI and knobs for up to 8
      of its parameters (the first 8, or the ones ticked in the "Parameters"
      menu).
    - The audio effects: built-in ones (filter, EQ, delay, reverb, drive,
      compressor), each with a visualization (FxVisualizations.h), and effect
      plugins, which can be bypassed, moved and removed; and buttons to add
      more. With many effects the row scrolls.
    - The output: volume, pan, mute, solo and a level meter (always visible, on
      the right), as in the mixer.

    And a floating panel (for plugin UIs and the audio settings).

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "Sequencer.h"
#include "ShepherdWidgets.h"
#include "TrackAudioEngine.h"
#include "DeviceDefinitions.h"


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
    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    class Card;

    void rebuildCards();
    juce::String getStructureSignature() const;
    void sliderValueChanged (juce::Slider* slider) override;
    void layoutCards();
    /** The menu to choose the (up to 8) parameters shown of a plugin: the instrument (effectUuid empty) or an effect. */
    void showParametersMenu (std::shared_ptr<PluginSlot> slot, juce::Component* target, const juce::String& effectUuid = {});
    /** Knobs (and their names) for the shown parameters of a plugin, added to a card. */
    std::vector<std::pair<juce::Slider*, juce::Label*>> addPluginParameterKnobs (Card& card, std::shared_ptr<PluginSlot> slot, const juce::String& effectUuid, juce::Colour colour);
    /** Refreshes plugin parameter knobs from the plugin (its own UI and automation change them too). */
    static void refreshPluginParameterKnobs (const std::vector<std::pair<juce::Slider*, juce::Label*>>& knobs, PluginSlot& slot);
    void createDeviceDefinition (const juce::String& deviceName);
    void renameControl (const juce::String& deviceName, const juce::String& section, int cc, const juce::String& name);

    Sequencer& sequencer;
    TrackAudioEngine& engine;
    DeviceDefinitions* deviceDefinitions = nullptr;
    int track = 0;
    juce::String structureSignature;
    std::map<juce::String, int> eqSelectedBands;  // The band shown by each EQ card (by effect uuid)

    LedButton closeButton { "Close" };
    juce::Viewport viewport;
    juce::Component cardsHolder;
    juce::OwnedArray<Card> cards;
    juce::OwnedArray<Card> retiredCards;  // Replaced cards, hidden until the next rebuild (deleting the component
                                          // under the last touch made iOS lose the next tap)

    // Output: volume, pan, mute, solo and meter (as in the mixer)
    juce::Slider gainSlider, panSlider;
    juce::Label gainLabel, panLabel;
    LedButton muteButton { "M" }, soloButton { "S" };
    std::unique_ptr<LevelMeter> meter;

    std::unique_ptr<juce::LookAndFeel_V4> lookAndFeel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TrackPanel)
};
