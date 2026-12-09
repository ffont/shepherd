/*
  ==============================================================================

    Push2Usb.h

    The USB connection to the display of a Push 2 or Push 3 (Ableton, vendor
    0x2982; Push 2 0x1967, Push 3 0x1969): bulk transfers to endpoint 0x01 of
    interface 0. Only the platform's own APIs: IOKit on macOS, usbfs on Linux
    (the user needs access to the device, e.g. a udev rule), WinUSB on
    Windows (the display interface asks Windows for the WinUSB driver itself:
    its device interface GUID is in the registry). On iPad, apps can't use
    USB devices: the app's DriverKit extension (Source/ios/PushDisplayDriver)
    has the display, and gets the frames through IOKit.

    It doesn't use JUCE, so that the system headers don't clash with JUCE's
    names. Push2Hardware's display thread uses it.

  ==============================================================================
*/

#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

namespace Push2Usb
{
    /** An open display interface (closed when deleted). */
    class Connection
    {
    public:
        virtual ~Connection() = default;
        /** Sends a frame: the 16-byte header, then the frame (960x160 pixels in lines of 2048 bytes, already
            "shaped"), in bulk transfers of 16 KB. False if it failed (e.g. the Push was disconnected). */
        virtual bool sendFrame (const std::uint8_t* frame, std::size_t size);

        /** Why the last frame failed, if known (empty: disconnected). */
        std::string error;

    protected:
        /** A bulk transfer to the display. */
        virtual bool write (const std::uint8_t* data, std::size_t size) = 0;
    };

    /** Whether this platform can send frames to the display. */
    bool isSupported();

    /** Opens the display of the first Push found. On success, productName is "Push 2" or "Push 3"; on failure, error
        says why (empty: no Push found). */
    std::unique_ptr<Connection> open (std::string& productName, std::string& error);
}
