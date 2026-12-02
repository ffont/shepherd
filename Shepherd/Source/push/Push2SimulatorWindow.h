/*
  ==============================================================================

    Push2SimulatorWindow.h

    The Push 2 simulator (macOS, View menu): a window with the simulator page
    (Resources/push2_simulator.html, adapted from push2-python's simulator) in
    a web view. It is a transport of the Push2Device: while the page is
    loaded, the Push 2 MIDI messages go to and come from the page through the
    JUCE WebView bridge, and the display frames are served to it as a PNG
    (display.png) that the page reloads continuously. Nothing is written to
    disk and no server is needed.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "Push2Device.h"

#if JUCE_MAC && JUCE_WEB_BROWSER

class Push2SimulatorWindow : public juce::DocumentWindow,
                             private Push2Transport
{
public:
    explicit Push2SimulatorWindow (Push2Device& deviceToUse);
    ~Push2SimulatorWindow() override;

    std::function<void()> onClose;

    void closeButtonPressed() override { if (onClose) onClose(); }

    /** Runs a script in the page (debug hooks); the callback gets its result as JSON. */
    void runScript (const juce::String& script, std::function<void (const juce::String&)> callback);

private:
    class Browser;

    // Push2Transport
    void sendMidi (const juce::MidiMessage& message) override;
    void sendDisplayFrame (const juce::Image& frame) override;
    void flush() override;

    std::optional<juce::WebBrowserComponent::Resource> getResource (const juce::String& path);
    void messageFromPage (const juce::var& bytes);

    Push2Device& device;
    std::unique_ptr<Browser> browser;
    juce::Array<juce::var> pendingMessages;  // To the page, sent in flush()
    bool needsResync = false;

    juce::CriticalSection frameLock;
    std::vector<std::byte> displayPng;  // The last frame (read by the resource provider)
    double lastFrameTime = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Push2SimulatorWindow)
};

#endif
