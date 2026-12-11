/*
  ==============================================================================

    Push2Hardware.cpp

  ==============================================================================
*/

#include "Push2Hardware.h"
#include "Push2Usb.h"

namespace
{
    bool isPushPort (const juce::String& name)
    {
        return name.containsIgnoreCase ("Push") && ! name.containsIgnoreCase ("External");
    }

    /** The port of the Push's User mode: "... User Port" (macOS), "MIDIIN2 (...)" / "MIDIOUT2 (...)" (Windows),
        "... MIDI 2" (Linux). */
    bool isUserPort (const juce::String& name)
    {
        return isPushPort (name) && (name.containsIgnoreCase ("User") || name.containsIgnoreCase ("MIDIIN2") || name.containsIgnoreCase ("MIDIOUT2")
                                     || name.trimEnd().endsWithIgnoreCase ("MIDI 2"));
    }

    /** Sets the Push's MIDI mode: F0 00 21 1D 01 01 0A <mode> F7 (0 Live, 1 User). */
    juce::MidiMessage modeMessage (bool user)
    {
        const juce::uint8 data[] = { 0x00, 0x21, 0x1d, 0x01, 0x01, 0x0a, (juce::uint8) (user ? 1 : 0) };
        return juce::MidiMessage::createSysExMessage (data, (int) sizeof (data));
    }

    juce::MidiDeviceInfo findPort (const juce::Array<juce::MidiDeviceInfo>& ports, const juce::String& name)
    {
        for (const auto& info : ports)
            if (info.name == name)
                return info;
        return {};
    }
}

//==============================================================================
/** Sends the frames to the display over USB, from its own thread. */
class Push2Hardware::Display : private juce::Thread
{
public:
    static constexpr int lineBytes = 2048, lines = Push2::displayHeight;

    explicit Display (std::function<void()> onStatusChangedToUse)
        : juce::Thread ("Push display"), onStatusChanged (std::move (onStatusChangedToUse))
    {
        startThread (juce::Thread::Priority::normal);
    }

    ~Display() override
    {
        stopThread (3000);
    }

    /** Copies a frame for the thread, which converts and sends it (message thread). */
    void sendFrame (const juce::Image& frame)
    {
        if (! opened.load())
            return;  // Nobody to send it to (the thread looks for the Push by itself)
        {
            const juce::ScopedLock lock (frameLock);
            // An image of its own (the thread swaps it with the one it converts)
            if (! pending.isValid())
                pending = juce::Image (juce::Image::RGB, Push2::displayWidth, lines, false, juce::SoftwareImageType());
            juce::Graphics g (pending);
            g.drawImageAt (frame, 0, 0);
            hasPending = true;
        }
        notify();
    }

    /** Whether the display is open (frames are wanted), and whether its frames go through (then it is shown as
        connected). */
    bool isOpen() const { return opened.load(); }
    bool isConnected() const { return connected.load(); }

    juce::String getName() const
    {
        const juce::ScopedLock lock (statusLock);
        return name;
    }

    juce::String getError() const
    {
        const juce::ScopedLock lock (statusLock);
        return error;
    }

private:
    std::function<void()> onStatusChanged;  // Called on this thread

    /** BGR565 pixels (little endian), 1024 per line (960 and 64 of filler), then the XOR "shaping" of the protocol. */
    static void convert (const juce::Image& frame, std::vector<std::uint8_t>& out)
    {
        static constexpr std::uint8_t mask[] = { 0xe7, 0xf3, 0xe7, 0xff };
        const juce::Image::BitmapData data (frame, juce::Image::BitmapData::readOnly);
        const int width = juce::jmin (Push2::displayWidth, data.width), height = juce::jmin (lines, data.height);
        std::fill (out.begin(), out.end(), 0);
        for (int y = 0; y < height; ++y)
        {
            auto* line = out.data() + (size_t) (y * lineBytes);
            for (int x = 0; x < width; ++x)
            {
                const auto c = *reinterpret_cast<const juce::PixelRGB*> (data.getPixelPointer (x, y));
                const auto pixel = (std::uint16_t) (((c.getBlue() >> 3) << 11) | ((c.getGreen() >> 2) << 5) | (c.getRed() >> 3));
                line[2 * x] = (std::uint8_t) (pixel & 0xff);
                line[2 * x + 1] = (std::uint8_t) (pixel >> 8);
            }
        }
        for (size_t i = 0; i < out.size(); ++i)
            out[i] ^= mask[i % 4];
    }

    void setStatus (bool isConnected, const juce::String& newName, const juce::String& newError)
    {
        bool changed;
        {
            const juce::ScopedLock lock (statusLock);
            changed = isConnected != connected.load() || newName != name || newError != error;
            name = newName;
            error = newError;
            connected = isConnected;
        }
        if (changed && onStatusChanged)
            onStatusChanged();
    }

    void run() override
    {
        std::unique_ptr<Push2Usb::Connection> connection;
        std::vector<std::uint8_t> sending ((size_t) (lineBytes * lines), 0), converted (sending.size());
        juce::Image frame;
        bool hasFrame = false, frameSent = false;
        double lastSent = 0.0;
        std::string productName;
        while (! threadShouldExit())
        {
            if (connection == nullptr)
            {
                std::string openError;
                connection = Push2Usb::open (productName, openError);
                if (connection == nullptr)
                {
                    setStatus (false, {}, openError);
                    wait (2000);
                    continue;
                }
                hasFrame = false;
                frameSent = false;  // Connected once a frame is sent
                setOpen (true);
            }
            wait (100);
            bool newFrame = false;
            {
                const juce::ScopedLock lock (frameLock);
                if (hasPending)
                {
                    std::swap (frame, pending);
                    hasPending = false;
                    newFrame = true;
                }
            }
            if (newFrame)
            {
                convert (frame, converted);
                newFrame = ! hasFrame || converted != sending;  // The same as the last one: not sent now
                if (newFrame)
                    std::swap (sending, converted);
                hasFrame = true;
            }
            // Nothing new: the last frame again only every half second
            if (! hasFrame || (! newFrame && juce::Time::getMillisecondCounterHiRes() - lastSent < 500.0))
                continue;
            const bool ok = connection->sendFrame (sending.data(), sending.size());
            lastSent = juce::Time::getMillisecondCounterHiRes();
            if (ok && ! frameSent)
            {
                frameSent = true;
                setStatus (true, productName, {});
            }
            else if (! ok)
            {
                // Disconnected, or the frames fail: look for it again (the error stays shown meanwhile)
                setStatus (false, {}, connection->error);
                connection.reset();
                setOpen (false);
                wait (frameSent ? 500 : 2000);
            }
        }
        connection.reset();
        setOpen (false);
    }

    void setOpen (bool nowOpen)
    {
        if (opened.exchange (nowOpen) != nowOpen && onStatusChanged)
            onStatusChanged();
    }

    std::atomic<bool> opened { false }, connected { false };
    juce::CriticalSection frameLock, statusLock;
    juce::Image pending;  // The last frame, not converted yet
    bool hasPending = false;
    juce::String name, error;
};

//==============================================================================
Push2Hardware::Push2Hardware (Push2Device& deviceToUse) : device (deviceToUse)
{
    if (Push2Usb::isSupported())
        display = std::make_unique<Display> ([this] { triggerAsyncUpdate(); });  // See handleAsyncUpdate
}

Push2Hardware::~Push2Hardware()
{
    display.reset();  // Stops its thread
    if (input != nullptr)
        input->stop();
    input.reset();
    cancelPendingUpdate();
    device.removeTransport (this);
    if (output != nullptr)
    {
        // Leaves the Push dark (pads and buttons off), and in Live mode if it was put in User mode
        for (int note = 36; note < 100; ++note)
            output->sendMessageNow (juce::MidiMessage::noteOn (1, note, (juce::uint8) 0));
        for (int cc = 0; cc < 128; ++cc)
            output->sendMessageNow (juce::MidiMessage::controllerEvent (1, cc, 0));
        if (isUserPort (outputInfo.name))
            output->sendMessageNow (modeMessage (false));
    }
    output.reset();
}

bool Push2Hardware::isDisplaySupported() { return Push2Usb::isSupported(); }

juce::String Push2Hardware::getDisplayName() const
{
    return display != nullptr && display->isConnected() ? display->getName() : juce::String();
}

juce::String Push2Hardware::getDisplayError() const
{
    return display != nullptr ? display->getError() : juce::String();
}

juce::String Push2Hardware::findPushPort (const juce::Array<juce::MidiDeviceInfo>& ports)
{
    for (const auto& info : ports)
        if (isUserPort (info.name))
            return info.name;
    for (const auto& info : ports)
        if (isPushPort (info.name))
            return info.name;
    return {};
}

void Push2Hardware::setMidiPorts (const juce::String& inputName, const juce::String& outputName)
{
    bool changed = false;
    const auto inputs = juce::MidiInput::getAvailableDevices();
    const auto wantedInput = findPort (inputs, inputName);
    if (input == nullptr || wantedInput != inputInfo)
    {
        if (input != nullptr)
        {
            input->stop();
            input.reset();
            changed = true;
        }
        inputInfo = {};
        if (wantedInput.identifier.isNotEmpty())
        {
            input = juce::MidiInput::openDevice (wantedInput.identifier, this);
            if (input != nullptr)
            {
                inputInfo = wantedInput;
                device.setPush3 (wantedInput.name.containsIgnoreCase ("Push 3"));  // Its ports: "Ableton Push 3 ..."
                input->start();
                changed = true;
            }
        }
    }
    const auto outputs = juce::MidiOutput::getAvailableDevices();
    const auto wantedOutput = findPort (outputs, outputName);
    bool outputOpened = false;
    if (output == nullptr || wantedOutput != outputInfo)
    {
        changed = changed || output != nullptr;
        output.reset();
        outputInfo = {};
        if (wantedOutput.identifier.isNotEmpty())
        {
            output = juce::MidiOutput::openDevice (wantedOutput.identifier);
            if (output != nullptr)
            {
                outputInfo = wantedOutput;
                outputOpened = changed = true;
                // The User port: User mode, so that the Push uses it
                if (isUserPort (outputInfo.name))
                    output->sendMessageNow (modeMessage (true));
            }
        }
    }
    updateConnection (outputOpened);
    if (changed && onStatusChanged)
        onStatusChanged();
}

void Push2Hardware::updateConnection (bool sendEverything)
{
    const bool displayConnected = display != nullptr && display->isOpen();
    const bool shouldConnect = output != nullptr || displayConnected;
    if (shouldConnect && (! connected || sendEverything))
        device.addTransport (this);
    else if (! shouldConnect && connected)
        device.removeTransport (this);
    connected = shouldConnect;
}

void Push2Hardware::sendMidi (const juce::MidiMessage& message)
{
    if (output != nullptr)
        output->sendMessageNow (message);
}

void Push2Hardware::sendDisplayFrame (const juce::Image& frame)
{
    if (display != nullptr)
        display->sendFrame (frame);
}

void Push2Hardware::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& message)
{
    if (message.isActiveSense() || message.isMidiClock() || message.isSysEx())
        return;
    {
        const juce::ScopedLock lock (incomingLock);
        incoming.push_back (message);
    }
    triggerAsyncUpdate();
}

void Push2Hardware::handleAsyncUpdate()
{
    // The display connected or disconnected
    const bool displayConnected = display != nullptr && display->isOpen();
    if (displayConnected != displayWasConnected)
    {
        displayWasConnected = displayConnected;
        updateConnection (displayConnected);
        if (onStatusChanged)
            onStatusChanged();
    }
    // The MIDI messages received
    std::vector<juce::MidiMessage> messages;
    {
        const juce::ScopedLock lock (incomingLock);
        std::swap (messages, incoming);
    }
    for (const auto& message : messages)
        device.handleIncomingMidi (message);
}
