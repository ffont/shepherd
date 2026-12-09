/*
  ==============================================================================

    ShepherdPushDisplayUserClient.cpp

  ==============================================================================
*/

#include <os/log.h>
#include <DriverKit/IOLib.h>
#include <DriverKit/IOUserServer.h>
#include <DriverKit/IOMemoryDescriptor.h>
#include <DriverKit/IOMemoryMap.h>
#include <DriverKit/OSData.h>

#include "ShepherdPushDisplayUserClient.h"
#include "ShepherdPushDisplay.h"

struct ShepherdPushDisplayUserClient_IVars
{
    ShepherdPushDisplay* display = nullptr;
};

bool ShepherdPushDisplayUserClient::init()
{
    if (! super::init())
        return false;
    ivars = IONewZero (ShepherdPushDisplayUserClient_IVars, 1);
    return ivars != nullptr;
}

void ShepherdPushDisplayUserClient::free()
{
    if (ivars != nullptr)
        OSSafeReleaseNULL (ivars->display);
    IOSafeDeleteNULL (ivars, ShepherdPushDisplayUserClient_IVars, 1);
    super::free();
}

kern_return_t IMPL (ShepherdPushDisplayUserClient, Start)
{
    const kern_return_t result = Start (provider, SUPERDISPATCH);
    if (result != kIOReturnSuccess)
        return result;
    ivars->display = OSDynamicCast (ShepherdPushDisplay, provider);
    if (ivars->display == nullptr)
        return kIOReturnNoDevice;
    ivars->display->retain();
    return kIOReturnSuccess;
}

kern_return_t IMPL (ShepherdPushDisplayUserClient, Stop)
{
    return Stop (provider, SUPERDISPATCH);
}

kern_return_t ShepherdPushDisplayUserClient::ExternalMethod (uint64_t selector, IOUserClientMethodArguments* arguments,
                                                             const IOUserClientMethodDispatch*, OSObject*, void*)
{
    // Method 0: a frame (small structures come as data, large ones as a memory descriptor)
    if (selector != 0 || ivars->display == nullptr)
        return kIOReturnBadArgument;
    if (arguments->structureInput != nullptr)
        return ivars->display->SendFrame (static_cast<const uint8_t*> (arguments->structureInput->getBytesNoCopy()),
                                          arguments->structureInput->getLength());
    if (arguments->structureInputDescriptor == nullptr)
        return kIOReturnBadArgument;
    IOMemoryMap* map = nullptr;
    kern_return_t result = arguments->structureInputDescriptor->CreateMapping (0, 0, 0, 0, 0, &map);
    if (result != kIOReturnSuccess)
    {
        os_log (OS_LOG_DEFAULT, "ShepherdPushDisplay: can't map the frame (0x%x)", result);
        return result;
    }
    result = ivars->display->SendFrame (reinterpret_cast<const uint8_t*> (map->GetAddress()), map->GetLength());
    map->release();
    return result;
}
