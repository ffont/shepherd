/*
  ==============================================================================

    TrackPanel.h

    The track panel, sliding up from the bottom when a track is selected
    (tap on its button). From left to right:

    - The source: the external device the track plays (its MIDI output and
      the audio inputs where its audio comes in), or an instrument plugin
      (AUv3 / Audio Unit), with a button to show its UI.
    - The audio effects: built-in ones (filter, delay, reverb, drive,
      compressor) and effect plugins, which can be bypassed, moved and
      removed; and buttons to add more. With many effects the row scrolls.
    - The gain and a level meter (always visible, on the right).

    And a floating panel (for plugin UIs and the audio settings).

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "Sequencer.h"
#include "ShepherdWidgets.h"
#include "TrackAudioEngine.h"


/** A panel that floats over the UI (plugin UIs, audio settings): a title bar to drag it and a close button. */
class FloatingPanel : public juce::Component,
                      private juce::ComponentListener
{
public:
    FloatingPanel (const juce::String& title, std::unique_ptr<juce::Component> content, std::shared_ptr<PluginSlot> slotToKeep = {});
    ~FloatingPanel() override;

    std::function<void()> onClose;
    PluginSlot* getSlot() const { return slot.get(); }

    /** Sizes the panel to its content (limited to the parent) and places it centred. */
    void fitToContent (bool centre);

    void paint (juce::Graphics& g) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;

    static constexpr int titleHeight = 34;

private:
    void componentMovedOrResized (juce::Component&, bool wasMoved, bool wasResized) override;  // The content resized itself

    juce::String title;
    std::shared_ptr<PluginSlot> slot;  // Keeps the plugin alive while its UI is shown (declared before the content)
    std::unique_ptr<juce::Component> content;
    juce::Viewport viewport;
    LedButton closeButton { "Close" };
    juce::ComponentDragger dragger;
    bool fitting = false;
};


class TrackPanel : public BottomSheet,
                   private juce::Slider::Listener
{
public:
    TrackPanel (Sequencer& sequencerToUse, TrackAudioEngine& engineToUse, int trackIndex);
    ~TrackPanel() override;

    int getTrack() const { return track; }

    std::function<void (std::shared_ptr<PluginSlot>, const juce::String& title)> showPluginEditor;
    std::function<void (PluginSlot*)> closePluginEditor;
    std::function<void()> showAudioSettings;

    void update() override;
    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    class Card;
    class Meter;

    void rebuildCards();
    juce::String getStructureSignature() const;
    void sliderValueChanged (juce::Slider* slider) override;
    void layoutCards();

    Sequencer& sequencer;
    TrackAudioEngine& engine;
    int track = 0;
    juce::String structureSignature;

    LedButton audioSettingsButton { "Audio settings" }, closeButton { "Close" };
    juce::Viewport viewport;
    juce::Component cardsHolder;
    juce::OwnedArray<Card> cards;
    juce::OwnedArray<Card> retiredCards;  // Replaced cards, hidden until the next rebuild (deleting the component
                                          // under the last touch made iOS lose the next tap)

    // Output: gain and meter
    juce::Slider gainSlider;
    juce::Label gainLabel;
    std::unique_ptr<Meter> meter;

    std::unique_ptr<juce::LookAndFeel_V4> lookAndFeel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TrackPanel)
};
