/*
  ==============================================================================

    Push2Hardware.h

    A real Push 2 or Push 3 as a transport of the Push2Device (Setup > Push):

    - MIDI: the ports chosen (normally the Push's User port). When the output
      is a User port, the Push is put in User mode (sysex), so that it sends
      and receives on that port and Ableton Live (if running) keeps its own.
      The input's messages go to the device on the message thread.
    - Display: the frames go over USB (Push2Usb) from a thread of their own,
      which looks for the Push every 2 seconds while it isn't connected and
      sends the last frame again every half second (the display goes black
      if it gets no frame for 2 seconds). The frames are 960x160 pixels in
      BGR565, lines of 1024 pixels (2048 bytes), "shaped" with a XOR mask, after
      a 16-byte header (Ableton's "Push 2 MIDI and Display Interface").

    It connects to the device while its MIDI output is open or its display is
    connected, and sends everything again when either connects.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "Push2Device.h"


class Push2Hardware : public Push2Transport,
                      private juce::MidiInputCallback,
                      private juce::AsyncUpdater
{
public:
    explicit Push2Hardware (Push2Device& deviceToUse);
    ~Push2Hardware() override;

    /** The MIDI ports to use, by name ("": none). Opens them again if they are not open, or are not the ports with
        those names that are connected now (call it when the MIDI devices change). */
    void setMidiPorts (const juce::String& inputName, const juce::String& outputName);

    bool isMidiInputOpen() const { return input != nullptr; }
    bool isMidiOutputOpen() const { return output != nullptr; }
    /** "Push 2" or "Push 3" when the display is connected, otherwise empty. */
    juce::String getDisplayName() const;
    /** Why the display is not connected (empty: no Push found, or connected). */
    juce::String getDisplayError() const;
    static bool isDisplaySupported();

    /** The Push's User port (or its first port, if none is called "User") among these, "" if there is no Push. */
    static juce::String findPushPort (const juce::Array<juce::MidiDeviceInfo>& ports);

    /** Called when the MIDI ports or the display connect or disconnect (message thread). */
    std::function<void()> onStatusChanged;

private:
    class Display;

    // Push2Transport
    void sendMidi (const juce::MidiMessage& message) override;
    void sendDisplayFrame (const juce::Image& frame) override;

    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& message) override;
    void handleAsyncUpdate() override;
    void updateConnection (bool sendEverything);

    Push2Device& device;
    std::unique_ptr<juce::MidiInput> input;
    std::unique_ptr<juce::MidiOutput> output;
    juce::MidiDeviceInfo inputInfo, outputInfo;
    std::unique_ptr<Display> display;
    bool connected = false, displayWasConnected = false;

    juce::CriticalSection incomingLock;
    std::vector<juce::MidiMessage> incoming;  // From the MIDI thread, handled on the message thread

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Push2Hardware)
};
