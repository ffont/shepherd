/*
  ==============================================================================

    Push2Usb.cpp

  ==============================================================================
*/

#include "Push2Usb.h"

namespace
{
    [[maybe_unused]] constexpr int abletonVendorId = 0x2982, push2ProductId = 0x1967, push3ProductId = 0x1969;
    [[maybe_unused]] constexpr int displayInterface = 0, displayEndpoint = 0x01;
    [[maybe_unused]] constexpr unsigned int timeoutMs = 1000;

    const char* productNameFor (int productId)
    {
        return productId == push2ProductId ? "Push 2" : productId == push3ProductId ? "Push 3" : nullptr;
    }
}

bool Push2Usb::Connection::sendFrame (const std::uint8_t* frame, std::size_t size)
{
    static constexpr std::uint8_t header[16] = { 0xff, 0xcc, 0xaa, 0x88 };
    static constexpr std::size_t chunkBytes = 16384;
    bool ok = write (header, sizeof (header));
    for (std::size_t offset = 0; ok && offset < size; offset += chunkBytes)
        ok = write (frame + offset, size - offset < chunkBytes ? size - offset : chunkBytes);
    return ok;
}

#if defined (__APPLE__)
 #include <TargetConditionals.h>
#endif

#if defined (__APPLE__) && TARGET_OS_OSX

#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/IOCFPlugIn.h>
#include <IOKit/usb/IOUSBLib.h>

namespace
{
    using Interface = IOUSBInterfaceInterface300;

    class MacConnection : public Push2Usb::Connection
    {
    public:
        MacConnection (Interface** i, UInt8 p) : intf (i), pipe (p) {}
        ~MacConnection() override
        {
            (*intf)->USBInterfaceClose (intf);
            (*intf)->Release (intf);
        }

        bool write (const std::uint8_t* data, std::size_t size) override
        {
            return (*intf)->WritePipeTO (intf, pipe, const_cast<std::uint8_t*> (data), (UInt32) size, timeoutMs, timeoutMs) == kIOReturnSuccess;
        }

    private:
        Interface** intf;
        UInt8 pipe;
    };

    int intProperty (io_service_t service, CFStringRef key)
    {
        int value = -1;
        if (auto ref = (CFNumberRef) IORegistryEntryCreateCFProperty (service, key, kCFAllocatorDefault, 0))
        {
            if (CFGetTypeID (ref) == CFNumberGetTypeID())
                CFNumberGetValue (ref, kCFNumberIntType, &value);
            CFRelease (ref);
        }
        return value;
    }

    std::unique_ptr<Push2Usb::Connection> openInterface (io_service_t service, std::string& error)
    {
        IOCFPlugInInterface** plugin = nullptr;
        SInt32 score = 0;
        if (IOCreatePlugInInterfaceForService (service, kIOUSBInterfaceUserClientTypeID, kIOCFPlugInInterfaceID, &plugin, &score) != kIOReturnSuccess
            || plugin == nullptr)
        {
            error = "can't access the display";
            return nullptr;
        }
        Interface** intf = nullptr;
        (*plugin)->QueryInterface (plugin, CFUUIDGetUUIDBytes (kIOUSBInterfaceInterfaceID300), (LPVOID*) &intf);
        IODestroyPlugInInterface (plugin);
        if (intf == nullptr)
        {
            error = "can't access the display";
            return nullptr;
        }
        const auto result = (*intf)->USBInterfaceOpen (intf);
        if (result != kIOReturnSuccess)
        {
            error = result == kIOReturnExclusiveAccess ? "the display is used by another app" : "can't open the display";
            (*intf)->Release (intf);
            return nullptr;
        }
        UInt8 numEndpoints = 0;
        (*intf)->GetNumEndpoints (intf, &numEndpoints);
        for (UInt8 pipe = 1; pipe <= numEndpoints; ++pipe)
        {
            UInt8 direction = 0, number = 0, transferType = 0, interval = 0;
            UInt16 maxPacketSize = 0;
            if ((*intf)->GetPipeProperties (intf, pipe, &direction, &number, &transferType, &maxPacketSize, &interval) == kIOReturnSuccess
                && direction == kUSBOut && number == displayEndpoint && transferType == kUSBBulk)
                return std::make_unique<MacConnection> (intf, pipe);
        }
        error = "the display has no endpoint";
        (*intf)->USBInterfaceClose (intf);
        (*intf)->Release (intf);
        return nullptr;
    }
}

bool Push2Usb::isSupported() { return true; }

std::unique_ptr<Push2Usb::Connection> Push2Usb::open (std::string& productName, std::string& error)
{
    error.clear();
    // The USB interfaces (IOUSBHostInterface, IOUSBInterface before macOS 10.11) of an Ableton device
    for (const char* className : { "IOUSBHostInterface", "IOUSBInterface" })
    {
        io_iterator_t iterator = 0;
        if (IOServiceGetMatchingServices (0, IOServiceMatching (className), &iterator) != kIOReturnSuccess)
            continue;
        std::unique_ptr<Push2Usb::Connection> connection;
        while (io_service_t service = IOIteratorNext (iterator))
        {
            if (connection == nullptr
                && intProperty (service, CFSTR ("idVendor")) == abletonVendorId
                && intProperty (service, CFSTR ("bInterfaceNumber")) == displayInterface)
            {
                if (const auto* name = productNameFor (intProperty (service, CFSTR ("idProduct"))))
                {
                    connection = openInterface (service, error);
                    if (connection != nullptr)
                        productName = name;
                }
            }
            IOObjectRelease (service);
        }
        IOObjectRelease (iterator);
        if (connection != nullptr || ! error.empty())
            return connection;
    }
    return nullptr;
}

#elif defined (__APPLE__) && TARGET_OS_IOS

#include <cstdio>
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <mach/mach.h>

namespace
{
    /** The connection to the app's driver of the display (ShepherdPushDisplay, a DriverKit extension), which sends the
        frames to the Push. */
    class DriverConnection : public Push2Usb::Connection
    {
    public:
        explicit DriverConnection (io_connect_t c) : connection (c) {}
        ~DriverConnection() override { IOServiceClose (connection); }

        bool sendFrame (const std::uint8_t* frame, std::size_t size) override
        {
            // Method 0: the whole frame (the driver adds the header and splits it)
            const kern_return_t result = IOConnectCallStructMethod (connection, 0, frame, size, nullptr, nullptr);
            if (result != kIOReturnSuccess)
            {
                char text[64];
                std::snprintf (text, sizeof (text), "the driver can't send frames (error 0x%x)", (unsigned) result);
                error = text;
            }
            return result == kIOReturnSuccess;
        }

    protected:
        bool write (const std::uint8_t*, std::size_t) override { return false; }

    private:
        io_connect_t connection;
    };
}

bool Push2Usb::isSupported() { return true; }

std::unique_ptr<Push2Usb::Connection> Push2Usb::open (std::string& productName, std::string& error)
{
    error.clear();
    io_iterator_t iterator = 0;
    if (IOServiceGetMatchingServices (kIOMainPortDefault, IOServiceNameMatching ("ShepherdPushDisplay"), &iterator) != kIOReturnSuccess)
        return nullptr;
    std::unique_ptr<Push2Usb::Connection> connection;
    while (io_service_t service = IOIteratorNext (iterator))
    {
        if (connection == nullptr)
        {
            io_connect_t connect = 0;
            const auto result = IOServiceOpen (service, mach_task_self(), 0, &connect);
            if (result == kIOReturnSuccess)
            {
                // Push 2 or Push 3: the product of the interface the driver matched
                int product = 0;
                if (auto ref = (CFNumberRef) IORegistryEntrySearchCFProperty (service, kIOServicePlane, CFSTR ("idProduct"), kCFAllocatorDefault,
                                                                              kIORegistryIterateRecursively | kIORegistryIterateParents))
                {
                    if (CFGetTypeID (ref) == CFNumberGetTypeID())
                        CFNumberGetValue (ref, kCFNumberIntType, &product);
                    CFRelease (ref);
                }
                productName = productNameFor (product) != nullptr ? productNameFor (product) : "Push";
                connection = std::make_unique<DriverConnection> (connect);
            }
            else
            {
                error = "can't connect to the display's driver";
            }
        }
        IOObjectRelease (service);
    }
    IOObjectRelease (iterator);
    if (connection == nullptr && error.empty())
        error = "not found (is Shepherd's driver on? Settings > Shepherd > Drivers)";
    return connection;
}

#elif defined (__linux__)

#include <cstdio>
#include <dirent.h>
#include <fcntl.h>
#include <fstream>
#include <linux/usbdevice_fs.h>
#include <sys/ioctl.h>
#include <unistd.h>

namespace
{
    class LinuxConnection : public Push2Usb::Connection
    {
    public:
        explicit LinuxConnection (int f) : fd (f) {}
        ~LinuxConnection() override
        {
            unsigned int interface = displayInterface;
            ioctl (fd, USBDEVFS_RELEASEINTERFACE, &interface);
            close (fd);
        }

        bool write (const std::uint8_t* data, std::size_t size) override
        {
            usbdevfs_bulktransfer transfer {};
            transfer.ep = displayEndpoint;
            transfer.len = (unsigned int) size;
            transfer.timeout = timeoutMs;
            transfer.data = const_cast<std::uint8_t*> (data);
            return ioctl (fd, USBDEVFS_BULK, &transfer) == (int) size;
        }

    private:
        int fd;
    };

    int readNumber (const std::string& path, bool hex)
    {
        std::ifstream file (path);
        std::string text;
        if (! (file >> text))
            return -1;
        try { return std::stoi (text, nullptr, hex ? 16 : 10); }
        catch (...) { return -1; }
    }
}

bool Push2Usb::isSupported() { return true; }

std::unique_ptr<Push2Usb::Connection> Push2Usb::open (std::string& productName, std::string& error)
{
    error.clear();
    // The USB devices in sysfs, opened through usbfs (/dev/bus/usb/<bus>/<device>)
    DIR* dir = opendir ("/sys/bus/usb/devices");
    if (dir == nullptr)
        return nullptr;
    std::unique_ptr<Push2Usb::Connection> connection;
    while (auto* entry = readdir (dir))
    {
        const std::string path = std::string ("/sys/bus/usb/devices/") + entry->d_name;
        if (readNumber (path + "/idVendor", true) != abletonVendorId)
            continue;
        const auto* name = productNameFor (readNumber (path + "/idProduct", true));
        if (name == nullptr)
            continue;
        char devicePath[64];
        std::snprintf (devicePath, sizeof (devicePath), "/dev/bus/usb/%03d/%03d", readNumber (path + "/busnum", false), readNumber (path + "/devnum", false));
        const int fd = ::open (devicePath, O_RDWR);
        if (fd < 0)
        {
            error = "no permission to use the display (see the udev rule in the README)";
            continue;
        }
        unsigned int interface = displayInterface;
        if (ioctl (fd, USBDEVFS_CLAIMINTERFACE, &interface) != 0)
        {
            error = "the display is used by another app";
            close (fd);
            continue;
        }
        productName = name;
        error.clear();
        connection = std::make_unique<LinuxConnection> (fd);
        break;
    }
    closedir (dir);
    return connection;
}

#elif defined (_WIN32)

#ifndef NOMINMAX
 #define NOMINMAX
#endif
#include <windows.h>
#include <setupapi.h>
#include <winusb.h>
#include <cwchar>
#include <string>
#include <vector>

namespace
{
    class WindowsConnection : public Push2Usb::Connection
    {
    public:
        WindowsConnection (HANDLE f, WINUSB_INTERFACE_HANDLE u) : file (f), usb (u) {}
        ~WindowsConnection() override
        {
            WinUsb_Free (usb);
            CloseHandle (file);
        }

        bool write (const std::uint8_t* data, std::size_t size) override
        {
            ULONG sent = 0;
            return WinUsb_WritePipe (usb, displayEndpoint, const_cast<PUCHAR> (data), (ULONG) size, &sent, nullptr) && sent == size;
        }

    private:
        HANDLE file;
        WINUSB_INTERFACE_HANDLE usb;
    };

    /** A GUID written as {xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx}. */
    bool parseGuid (const wchar_t* text, GUID& guid)
    {
        unsigned long data1 = 0;
        unsigned int data2 = 0, data3 = 0, bytes[8] = {};
        if (std::swscanf (text, L"{%8lx-%4x-%4x-%2x%2x-%2x%2x%2x%2x%2x%2x}", &data1, &data2, &data3, &bytes[0], &bytes[1],
                          &bytes[2], &bytes[3], &bytes[4], &bytes[5], &bytes[6], &bytes[7]) != 11)
            return false;
        guid.Data1 = data1;
        guid.Data2 = (unsigned short) data2;
        guid.Data3 = (unsigned short) data3;
        for (int i = 0; i < 8; ++i)
            guid.Data4[i] = (unsigned char) bytes[i];
        return true;
    }

    struct Display { GUID guid; const char* name; };

    /** The displays connected: interface 0 of a Push (USB\VID_2982&PID_...&MI_00), with the device interface GUID its
        WinUSB descriptors register (DeviceInterfaceGUIDs). */
    std::vector<Display> findDisplays (std::string& error)
    {
        std::vector<Display> displays;
        HDEVINFO devices = SetupDiGetClassDevsW (nullptr, L"USB", nullptr, DIGCF_ALLCLASSES | DIGCF_PRESENT);
        if (devices == INVALID_HANDLE_VALUE)
            return displays;
        SP_DEVINFO_DATA info {};
        info.cbSize = sizeof (info);
        for (DWORD i = 0; SetupDiEnumDeviceInfo (devices, i, &info); ++i)
        {
            wchar_t ids[2048] = {};
            if (! SetupDiGetDeviceRegistryPropertyW (devices, &info, SPDRP_HARDWAREID, nullptr, (PBYTE) ids, sizeof (ids) - 2 * sizeof (wchar_t), nullptr))
                continue;
            const std::wstring id (ids);  // The first one, e.g. USB\VID_2982&PID_1967&REV_0100&MI_00
            const char* name = id.find (L"VID_2982&PID_1967") != std::wstring::npos ? productNameFor (push2ProductId)
                             : id.find (L"VID_2982&PID_1969") != std::wstring::npos ? productNameFor (push3ProductId) : nullptr;
            if (name == nullptr || id.find (L"&MI_00") == std::wstring::npos)
                continue;
            HKEY key = SetupDiOpenDevRegKey (devices, &info, DICS_FLAG_GLOBAL, 0, DIREG_DEV, KEY_READ);
            if (key == INVALID_HANDLE_VALUE)
                continue;
            wchar_t value[1024] = {};
            DWORD size = sizeof (value) - 2 * sizeof (wchar_t);
            bool found = RegQueryValueExW (key, L"DeviceInterfaceGUIDs", nullptr, nullptr, (LPBYTE) value, &size) == ERROR_SUCCESS;
            if (! found)
            {
                size = sizeof (value) - 2 * sizeof (wchar_t);
                found = RegQueryValueExW (key, L"DeviceInterfaceGUID", nullptr, nullptr, (LPBYTE) value, &size) == ERROR_SUCCESS;
            }
            RegCloseKey (key);
            Display display { {}, name };
            if (found && parseGuid (value, display.guid))  // The first of the list
                displays.push_back (display);
            else
                error = "the display has no WinUSB driver";
        }
        SetupDiDestroyDeviceInfoList (devices);
        return displays;
    }

    /** The path of the first device with that interface GUID. */
    std::wstring interfacePath (const GUID& guid)
    {
        std::wstring path;
        HDEVINFO interfaces = SetupDiGetClassDevsW (&guid, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
        if (interfaces == INVALID_HANDLE_VALUE)
            return path;
        SP_DEVICE_INTERFACE_DATA data {};
        data.cbSize = sizeof (data);
        if (SetupDiEnumDeviceInterfaces (interfaces, nullptr, &guid, 0, &data))
        {
            DWORD size = 0;
            SetupDiGetDeviceInterfaceDetailW (interfaces, &data, nullptr, 0, &size, nullptr);
            std::vector<std::uint8_t> buffer (size + sizeof (wchar_t), 0);
            auto* detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*> (buffer.data());
            detail->cbSize = sizeof (SP_DEVICE_INTERFACE_DETAIL_DATA_W);
            if (size > 0 && SetupDiGetDeviceInterfaceDetailW (interfaces, &data, detail, size, nullptr, nullptr))
                path = detail->DevicePath;
        }
        SetupDiDestroyDeviceInfoList (interfaces);
        return path;
    }
}

bool Push2Usb::isSupported() { return true; }

std::unique_ptr<Push2Usb::Connection> Push2Usb::open (std::string& productName, std::string& error)
{
    error.clear();
    for (const auto& display : findDisplays (error))
    {
        const auto path = interfacePath (display.guid);
        if (path.empty())
            continue;
        HANDLE file = CreateFileW (path.c_str(), GENERIC_WRITE | GENERIC_READ, FILE_SHARE_WRITE | FILE_SHARE_READ, nullptr,
                                   OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OVERLAPPED, nullptr);
        if (file == INVALID_HANDLE_VALUE)
        {
            error = "the display is used by another app";
            continue;
        }
        WINUSB_INTERFACE_HANDLE usb = nullptr;
        if (! WinUsb_Initialize (file, &usb))
        {
            error = "the display is used by another app";
            CloseHandle (file);
            continue;
        }
        ULONG timeout = timeoutMs;
        WinUsb_SetPipePolicy (usb, displayEndpoint, PIPE_TRANSFER_TIMEOUT, sizeof (timeout), &timeout);
        productName = display.name;
        error.clear();
        return std::make_unique<WindowsConnection> (file, usb);
    }
    return nullptr;
}

#else

bool Push2Usb::isSupported() { return false; }

std::unique_ptr<Push2Usb::Connection> Push2Usb::open (std::string&, std::string& error)
{
    error.clear();
    return nullptr;
}

#endif
