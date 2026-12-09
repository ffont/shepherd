/*
  ==============================================================================

    ShepherdPushDisplay.cpp

  ==============================================================================
*/

#include <os/log.h>
#include <DriverKit/IOLib.h>
#include <DriverKit/IOUserServer.h>
#include <DriverKit/IOBufferMemoryDescriptor.h>
#include <DriverKit/IOUserClient.h>
#include <USBDriverKit/IOUSBHostInterface.h>
#include <USBDriverKit/IOUSBHostPipe.h>

#include "ShepherdPushDisplay.h"

namespace
{
    constexpr uint8_t displayEndpoint = 0x01;
    constexpr uint32_t chunkBytes = 16384, timeoutMs = 1000;
    constexpr uint8_t header[16] = { 0xff, 0xcc, 0xaa, 0x88 };
}

struct ShepherdPushDisplay_IVars
{
    IOUSBHostInterface* interface = nullptr;
    IOUSBHostPipe* pipe = nullptr;
    IOBufferMemoryDescriptor* buffer = nullptr;  // A chunk of the frame at a time
    uint8_t* bufferAddress = nullptr;
    IOLock* lock = nullptr;                      // One frame at a time
};

bool ShepherdPushDisplay::init()
{
    if (! super::init())
        return false;
    ivars = IONewZero (ShepherdPushDisplay_IVars, 1);
    return ivars != nullptr;
}

void ShepherdPushDisplay::free()
{
    if (ivars != nullptr)
    {
        OSSafeReleaseNULL (ivars->buffer);
        OSSafeReleaseNULL (ivars->pipe);
        OSSafeReleaseNULL (ivars->interface);
        if (ivars->lock != nullptr)
            IOLockFree (ivars->lock);
    }
    IOSafeDeleteNULL (ivars, ShepherdPushDisplay_IVars, 1);
    super::free();
}

kern_return_t IMPL (ShepherdPushDisplay, Start)
{
    kern_return_t result = Start (provider, SUPERDISPATCH);
    if (result != kIOReturnSuccess)
        return result;
    ivars->interface = OSDynamicCast (IOUSBHostInterface, provider);
    if (ivars->interface == nullptr)
        return kIOReturnNoDevice;
    ivars->interface->retain();
    ivars->lock = IOLockAlloc();
    result = ivars->interface->Open (this, 0, nullptr);
    if (result == kIOReturnSuccess)
        result = ivars->interface->CopyPipe (displayEndpoint, &ivars->pipe);
    if (result == kIOReturnSuccess)
        // In and out: with only out, the driver's mapping of the buffer is read-only (it writes the chunks to it)
        result = ivars->interface->CreateIOBuffer (kIOMemoryDirectionInOut, chunkBytes, &ivars->buffer);
    if (result == kIOReturnSuccess)
    {
        IOAddressSegment range {};
        result = ivars->buffer->GetAddressRange (&range);
        ivars->bufferAddress = reinterpret_cast<uint8_t*> (range.address);
    }
    if (result != kIOReturnSuccess)
    {
        os_log (OS_LOG_DEFAULT, "ShepherdPushDisplay: can't open the display (0x%x)", result);
        Stop (provider, SUPERDISPATCH);
        return result;
    }
    // Visible to the app (IOServiceGetMatchingServices with the class name)
    RegisterService();
    os_log (OS_LOG_DEFAULT, "ShepherdPushDisplay: started");
    return kIOReturnSuccess;
}

kern_return_t IMPL (ShepherdPushDisplay, Stop)
{
    if (ivars->interface != nullptr)
        ivars->interface->Close (this, 0);
    return Stop (provider, SUPERDISPATCH);
}

kern_return_t IMPL (ShepherdPushDisplay, NewUserClient)
{
    IOService* client = nullptr;
    const kern_return_t result = Create (this, "UserClientProperties", &client);
    if (result != kIOReturnSuccess)
        return result;
    *userClient = OSDynamicCast (IOUserClient, client);
    if (*userClient == nullptr)
    {
        client->release();
        return kIOReturnError;
    }
    return kIOReturnSuccess;
}

kern_return_t ShepherdPushDisplay::SendFrame (const uint8_t* frame, uint64_t length)
{
    if (ivars->pipe == nullptr || ivars->bufferAddress == nullptr)
        return kIOReturnNotOpen;
    IOLockLock (ivars->lock);
    uint32_t transferred = 0;
    memcpy (ivars->bufferAddress, header, sizeof (header));
    kern_return_t result = ivars->pipe->IO (ivars->buffer, sizeof (header), &transferred, timeoutMs);
    for (uint64_t offset = 0; result == kIOReturnSuccess && offset < length; offset += chunkBytes)
    {
        const uint32_t size = (uint32_t) (length - offset < chunkBytes ? length - offset : chunkBytes);
        memcpy (ivars->bufferAddress, frame + offset, size);
        result = ivars->pipe->IO (ivars->buffer, size, &transferred, timeoutMs);
    }
    IOLockUnlock (ivars->lock);
    if (result != kIOReturnSuccess)
        os_log (OS_LOG_DEFAULT, "ShepherdPushDisplay: can't send a frame of %llu bytes (0x%x)", length, result);
    return result;
}
