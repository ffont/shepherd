/*
  ==============================================================================

    PluginWindow.h

    A plugin's UI in a window of its own (macOS): plugin UIs are native views
    drawn over the app's components, so inside the main window they can't be
    clipped or overlapped (e.g. by a corner to resize them). Their own window
    is as big as the UI wants (also bigger than the main window), and can be
    resized with its edges if the plugin can be resized by its host: AUv3s
    (their views adapt to the size they're given) and editors that say so.
    JUCE-made AUv2 plugins can't be resized by their host (their view goes
    back to the plugin's size): only with their own resize corner, if they
    have one, and the window follows. On iOS plugin UIs are
    shown in a FloatingPanel (AUv3 views adapt to its size).

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "TrackAudioEngine.h"

#if JUCE_MAC || JUCE_IOS
bool isAudioUnitV3 (void* audioUnit);  // AudioUnitInfo.mm
#endif

class PluginWindow : public juce::DocumentWindow
{
public:
    PluginWindow (const juce::String& title, std::unique_ptr<juce::Component> editor, std::shared_ptr<PluginSlot> slotToKeep)
        : juce::DocumentWindow (title, juce::Colours::black, juce::DocumentWindow::closeButton | juce::DocumentWindow::minimiseButton),
          slot (std::move (slotToKeep))
    {
        setUsingNativeTitleBar (true);
        auto* processorEditor = dynamic_cast<juce::AudioProcessorEditor*> (editor.get());
        bool resizable = processorEditor == nullptr || processorEditor->isResizable();
       #if JUCE_MAC
        if (slot != nullptr && slot->instance != nullptr)
            if (auto* audioUnit = slot->instance->getAudioUnitClient())
                resizable = resizable || isAudioUnitV3 ((void*) audioUnit->getAudioUnitHandle());
       #endif
        // The window follows the size the plugin UI takes (also when the plugin resizes it itself)
        setContentOwned (editor.release(), true);
        setResizable (resizable, false);
        if (processorEditor != nullptr && processorEditor->getConstrainer() != nullptr)
            setConstrainer (processorEditor->getConstrainer());
        centreWithSize (getWidth(), getHeight());
        setVisible (true);
    }

    ~PluginWindow() override
    {
        // The plugin's UI goes before the plugin
        setConstrainer (nullptr);
        clearContentComponent();
    }

    std::function<void()> onClose;
    PluginSlot* getSlot() const { return slot.get(); }

    void closeButtonPressed() override { if (onClose) onClose(); }

private:
    std::shared_ptr<PluginSlot> slot;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginWindow)
};
