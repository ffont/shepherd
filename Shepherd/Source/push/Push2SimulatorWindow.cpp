/*
  ==============================================================================

    Push2SimulatorWindow.cpp

  ==============================================================================
*/

#include "Push2SimulatorWindow.h"

#if JUCE_MAC && JUCE_WEB_BROWSER

#include "BinaryData.h"

/** The web view: it tells when the page is loaded (then the device connects to the simulator). */
class Push2SimulatorWindow::Browser : public juce::WebBrowserComponent
{
public:
    Browser (const Options& options, std::function<void()> onPageLoadedToUse)
        : juce::WebBrowserComponent (options), onPageLoaded (std::move (onPageLoadedToUse)) {}

    void pageFinishedLoading (const juce::String&) override { if (onPageLoaded) onPageLoaded(); }

    // Only the simulator page (no navigation elsewhere)
    bool pageAboutToLoad (const juce::String& url) override { return url.startsWith (getResourceProviderRoot()); }

private:
    std::function<void()> onPageLoaded;
};

Push2SimulatorWindow::Push2SimulatorWindow (Push2Device& deviceToUse)
    : juce::DocumentWindow ("Push 2 simulator", juce::Colours::black, juce::DocumentWindow::closeButton | juce::DocumentWindow::minimiseButton),
      device (deviceToUse)
{
    auto options = juce::WebBrowserComponent::Options()
        .withNativeIntegrationEnabled()
        .withKeepPageLoadedWhenBrowserIsHidden()
        .withResourceProvider ([this] (const juce::String& path) { return getResource (path); })
        .withEventListener ("pushMidiIn", [this] (const juce::var& bytes) { messageFromPage (bytes); })
        .withEventListener ("pushSimulatorReady", [this] (const juce::var&)
        {
            // The page listens to the app: connect (the palette and all the colours are sent)
            device.setTransport (this);
        });
    browser = std::make_unique<Browser> (options, [] {});
    browser->setSize (1000, 680);
    setUsingNativeTitleBar (true);
    setContentNonOwned (browser.get(), true);
    setResizable (true, false);
    setResizeLimits (500, 340, 4000, 3000);
    centreWithSize (getWidth(), getHeight());
    browser->goToURL (juce::WebBrowserComponent::getResourceProviderRoot());
    setVisible (true);
}

Push2SimulatorWindow::~Push2SimulatorWindow()
{
    device.setTransport (nullptr);
    clearContentComponent();
    browser.reset();
}

void Push2SimulatorWindow::runScript (const juce::String& script, std::function<void (const juce::String&)> callback)
{
    browser->evaluateJavascript (script, [callback] (juce::WebBrowserComponent::EvaluationResult result)
    {
        if (const auto* value = result.getResult())
            callback (juce::JSON::toString (*value, true));
        else
            callback ("error: " + (result.getError() != nullptr ? result.getError()->message : juce::String()));
    });
}

std::optional<juce::WebBrowserComponent::Resource> Push2SimulatorWindow::getResource (const juce::String& url)
{
    const auto path = url.upToFirstOccurrenceOf ("?", false, false);
    auto toBytes = [] (const void* data, size_t size)
    {
        std::vector<std::byte> bytes (size);
        std::memcpy (bytes.data(), data, size);
        return bytes;
    };
    if (path == "/" || path == "/index.html")
        return juce::WebBrowserComponent::Resource { toBytes (BinaryData::push2_simulator_html, (size_t) BinaryData::push2_simulator_htmlSize), "text/html" };
    if (path == "/display.png")
    {
        const juce::ScopedLock lock (frameLock);
        if (displayPng.empty())
            return std::nullopt;
        return juce::WebBrowserComponent::Resource { displayPng, "image/png" };
    }
    return std::nullopt;
}

void Push2SimulatorWindow::messageFromPage (const juce::var& bytes)
{
    // A MIDI message as the Push 2 sends it
    if (! bytes.isArray() || bytes.size() < 1)
        return;
    juce::uint8 data[3] = { 0, 0, 0 };
    for (int i = 0; i < juce::jmin (3, bytes.size()); ++i)
        data[i] = (juce::uint8) (int) bytes[i];
    device.handleIncomingMidi (juce::MidiMessage (data, juce::jmin (3, bytes.size())));
}

void Push2SimulatorWindow::sendMidi (const juce::MidiMessage& message)
{
    juce::Array<juce::var> bytes;
    for (int i = 0; i < message.getRawDataSize(); ++i)
        bytes.add ((int) message.getRawData()[i]);
    pendingMessages.add (bytes);
}

void Push2SimulatorWindow::flush()
{
    if (! browser->isShowing())
    {
        // The page doesn't get events while the window is hidden (minimised): send everything again when it shows
        pendingMessages.clearQuick();
        needsResync = true;
        return;
    }
    if (needsResync)
    {
        needsResync = false;
        pendingMessages.clearQuick();
        device.setTransport (this);  // Sends everything (and calls flush again)
        return;
    }
    if (pendingMessages.isEmpty())
        return;
    browser->emitEventIfBrowserIsVisible ("pushMidiOut", juce::var (pendingMessages));
    pendingMessages.clearQuick();
}

void Push2SimulatorWindow::sendDisplayFrame (const juce::Image& frame)
{
    // At most 20 frames per second (the page reloads it continuously)
    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    if (now - lastFrameTime < 0.05)
        return;
    lastFrameTime = now;
    juce::MemoryOutputStream stream;
    juce::PNGImageFormat png;
    if (! png.writeImageToStream (frame, stream))
        return;
    const auto* data = static_cast<const std::byte*> (stream.getData());
    const juce::ScopedLock lock (frameLock);
    displayPng.assign (data, data + stream.getDataSize());
}

#endif
