#include "usb_pads.h"
#include <gccore.h>
#include <malloc.h>
#include <ogc/usb.h>
#include <string.h>
#include <unistd.h>

// Everything that can wait on a pad (looking for new ones, opening them, their
// start-up messages) happens on a thread of its own, so plugging one in never
// stops the game. Reports arrive by callback; the game only copies the newest.
namespace
{
    const int32_t kMaxPads = UsbPads::kMax;
    const int32_t kReportBytes = 64;
    const int32_t kMaxErrors = 120;         // read failures in a row before a pad counts as gone
    const int32_t kScanSteps = 100;         // look for new pads every two seconds
    const int32_t kMaxEntries = 16;
    const int32_t kMaxIgnored = 16;

    struct Device
    {
        bool mUsed = false;
        s32 mDeviceId = 0;
        u16 mVendor = 0;
        u16 mProduct = 0;
        s32 mFd = -1;
        UsbPad::Kind mKind = UsbPad::KindNone;
        u8 mInterface = 0;
        u8 mEndpointIn = 0;
        u8 mEndpointOut = 0;
        u16 mInSize = 0;
        u8 mPacketCounter = 0;

        // Buffers handed to the console's USB driver must sit on 32-byte boundaries. They are
        // made once for each of the four places and never freed, so a transfer that finishes
        // late always has somewhere valid to write.
        u8* mInBuffer = nullptr;
        u8* mOutBuffer = nullptr;

        // Written by the driver's callbacks (which run from an interrupt), read by the game.
        volatile bool mReading = false;
        volatile bool mGone = false;
        volatile bool mWriteBusy = false;
        volatile s32 mWriteResult = 0;
        volatile u32 mSequence = 0;
        volatile s32 mLength = 0;
        volatile s32 mErrors = 0;
        volatile s32 mLastError = 0;        // the last failed read's result
        volatile u32 mReadsAsked = 0;       // reads handed to the console (callback re-asks too)
        u8 mLatest[kReportBytes];

        bool mWriteStuck = false;
        u8 mConfiguration = 0;
        u8 mConfigBefore = 0xFF;            // what the pad said it was on (0xFF: not asked)
        s32 mConfigGet = 1;                 // results (1: not tried)
        s32 mConfigSet = 1;
        s32 mKickSet = 1;                   // the second try, if no report came
        int32_t mQuietFrames = 0;
        u32 mSeenSequence = 0;
        int32_t mMissingScans = 0;
        int32_t mGoneFrames = 0;
        UsbPad::Calibration mCalibration;
    };

    // Why a device was set aside (shown by Describe).
    enum Reason : u8 { ReasonNotAPad, ReasonOpenFailed, ReasonNoInterface, ReasonNoRoom };

    struct Ignored
    {
        s32 mDeviceId;
        u16 mVendor;
        u16 mProduct;
        u8 mReason;
        s32 mError;
    };

    Device sDevices[kMaxPads];
    Ignored sIgnored[kMaxIgnored];
    int32_t sNumIgnored = 0;
    usb_device_entry sEntries[kMaxEntries];

    // Shared with the game: which places hold a working pad.
    volatile bool sActive[kMaxPads];
    lwp_t sThread = LWP_THREAD_NULL;

    bool IsHidKind(UsbPad::Kind kind)
    {
        return kind == UsbPad::KindDualShock4 || kind == UsbPad::KindDualSense ||
            kind == UsbPad::KindDualShock3 || kind == UsbPad::KindSwitchPro;
    }

    // ---- driver callbacks (interrupt time: keep them short) ----

    s32 ReadCallback(s32 result, void* userdata)
    {
        Device* device = (Device*)userdata;

        if (result > 0)
        {
            const s32 length = (result < kReportBytes) ? result : kReportBytes;
            memcpy(device->mLatest, device->mInBuffer, length);
            device->mLength = length;
            device->mSequence = device->mSequence + 1;
            device->mErrors = 0;

            // Ask for the next report straight away, so the newest one is always waiting when
            // the game looks. (After an error the game asks again itself, once a frame, so a
            // dead pad cannot spin here.)
            device->mReadsAsked = device->mReadsAsked + 1;
            if (!device->mGone &&
                USB_ReadIntrMsgAsync(device->mFd, device->mEndpointIn, device->mInSize, device->mInBuffer, ReadCallback, device) >= 0)
            {
                return 0;
            }
        }
        else
        {
            device->mErrors = device->mErrors + 1;
            device->mLastError = result;
        }

        device->mReading = false;
        return 0;
    }

    s32 WriteCallback(s32 result, void* userdata)
    {
        Device* device = (Device*)userdata;
        device->mWriteResult = result;
        device->mWriteBusy = false;
        return 0;
    }

    s32 RemovalCallback(s32 result, void* userdata)
    {
        Device* device = (Device*)userdata;
        device->mGone = true;
        return 0;
    }

    // ---- start-up messages ----
    // Sent when a pad is plugged in. Each waits for the driver to finish, but never longer than
    // a short limit: a pad that does not answer must not hang the game.

    bool WaitForWrite(Device& device, int32_t milliseconds)
    {
        for (int32_t i = 0; i < milliseconds * 2 && device.mWriteBusy; ++i)
            usleep(500);

        if (device.mWriteBusy)
        {
            // Still out: the buffer belongs to the driver until it comes back, so nothing more
            // is sent to this pad.
            device.mWriteStuck = true;
            return false;
        }
        return device.mWriteResult >= 0;
    }

    bool SendInterrupt(Device& device, const u8* data, u16 length, u16 sendLength = 0)
    {
        if (device.mWriteStuck || device.mEndpointOut == 0 || length > kReportBytes)
            return false;

        memset(device.mOutBuffer, 0, kReportBytes);
        memcpy(device.mOutBuffer, data, length);
        device.mWriteBusy = true;
        if (USB_WriteIntrMsgAsync(device.mFd, device.mEndpointOut, (sendLength != 0) ? sendLength : length, device.mOutBuffer, WriteCallback, &device) < 0)
        {
            device.mWriteBusy = false;
            return false;
        }
        return WaitForWrite(device, 60);
    }

    bool SendControl(Device& device, u8 requestType, u8 request, u16 value, const u8* data, u16 length)
    {
        if (device.mWriteStuck || length > kReportBytes)
            return false;

        memset(device.mOutBuffer, 0, kReportBytes);
        if (data != nullptr)
            memcpy(device.mOutBuffer, data, length);
        device.mWriteBusy = true;

        s32 result;
        if (requestType & USB_CTRLTYPE_DIR_DEVICE2HOST)
            result = USB_ReadCtrlMsgAsync(device.mFd, requestType, request, value, device.mInterface, length, device.mOutBuffer, WriteCallback, &device);
        else
            result = USB_WriteCtrlMsgAsync(device.mFd, requestType, request, value, device.mInterface, length, device.mOutBuffer, WriteCallback, &device);

        if (result < 0)
        {
            device.mWriteBusy = false;
            return false;
        }
        return WaitForWrite(device, 100);
    }

    // The Switch Pro Controller takes its commands as "subcommands" inside output report 0x01,
    // after a counter and eight bytes of (neutral) rumble data.
    void SendSwitchSubcommand(Device& device, u8 subcommand, u8 argument)
    {
        u8 packet[12] = { 0x01, u8(device.mPacketCounter++ & 0x0F), 0x00, 0x01, 0x40, 0x40, 0x00, 0x01, 0x40, 0x40, subcommand, argument };
        SendInterrupt(device, packet, sizeof(packet), kReportBytes);
        usleep(15000);
    }

    void StartPad(Device& device, int32_t index)
    {
        switch (device.mKind)
        {
        case UsbPad::KindDualShock3:
        {
            // A DualShock 3 sends nothing until it is told to: read feature report 0xF2, then
            // write the "operational" command as feature report 0xF4.
            SendControl(device, USB_REQTYPE_INTERFACE_GET, USB_REQ_GETREPORT, (USB_REPTYPE_FEATURE << 8) | 0xF2, nullptr, 17);
            const u8 enable[4] = { 0x42, 0x0C, 0x00, 0x00 };
            SendControl(device, USB_REQTYPE_INTERFACE_SET, USB_REQ_SETREPORT, (USB_REPTYPE_FEATURE << 8) | 0xF4, enable, sizeof(enable));
            break;
        }

        case UsbPad::KindSwitchPro:
        {
            // USB handshake: say hello, switch to the fast link, say hello again, then tell the
            // pad to talk over USB only. After that, ask for the standard report (0x30) and
            // light the player lamp.
            const u8 handshake[2] = { 0x80, 0x02 };
            const u8 fastLink[2] = { 0x80, 0x03 };
            const u8 usbOnly[2] = { 0x80, 0x04 };
            SendInterrupt(device, handshake, 2, kReportBytes);
            usleep(15000);
            SendInterrupt(device, fastLink, 2, kReportBytes);
            usleep(15000);
            SendInterrupt(device, handshake, 2, kReportBytes);
            usleep(15000);
            SendInterrupt(device, usbOnly, 2, kReportBytes);
            usleep(15000);
            SendSwitchSubcommand(device, 0x03, 0x30);
            SendSwitchSubcommand(device, 0x30, u8(1 << (index & 3)));
            break;
        }

        case UsbPad::KindXbox360:
        {
            // Light one quarter of the ring (patterns 6 to 9 are players 1 to 4).
            const u8 led[3] = { 0x01, 0x03, u8(0x06 + (index & 3)) };
            SendInterrupt(device, led, sizeof(led));
            break;
        }

        case UsbPad::KindXboxOne:
        {
            // An Xbox One pad stays silent until it gets the "power on" packet. Some models
            // need a second one, and PDP pads two more.
            const u8 powerOn[5] = { 0x05, 0x20, 0x00, 0x01, 0x00 };
            SendInterrupt(device, powerOn, sizeof(powerOn));

            if (device.mVendor == 0x045E && (device.mProduct == 0x02EA || device.mProduct == 0x0B00))
            {
                const u8 modelS[5] = { 0x05, 0x20, 0x00, 0x0F, 0x06 };
                SendInterrupt(device, modelS, sizeof(modelS));
            }
            if (device.mVendor == 0x0E6F)
            {
                const u8 pdpLed[7] = { 0x0A, 0x20, 0x00, 0x03, 0x00, 0x01, 0x14 };
                const u8 pdpAuth[6] = { 0x06, 0x20, 0x00, 0x02, 0x01, 0x00 };
                SendInterrupt(device, pdpLed, sizeof(pdpLed));
                SendInterrupt(device, pdpAuth, sizeof(pdpAuth));
            }
            break;
        }

        default:
            break;      // the DualShock 4 and DualSense report as soon as they are plugged in
        }
    }

    // ---- finding and opening pads ----

    bool IsIgnored(const usb_device_entry& entry)
    {
        for (int32_t i = 0; i < sNumIgnored; ++i)
        {
            if (sIgnored[i].mDeviceId == entry.device_id && sIgnored[i].mVendor == entry.vid && sIgnored[i].mProduct == entry.pid)
                return true;
        }
        return false;
    }

    void Ignore(const usb_device_entry& entry, u8 reason, s32 error = 0)
    {
        if (sNumIgnored < kMaxIgnored)
            sIgnored[sNumIgnored++] = { entry.device_id, entry.vid, entry.pid, reason, error };
    }

    Device* FindOpen(const usb_device_entry& entry)
    {
        for (int32_t i = 0; i < kMaxPads; ++i)
        {
            if (sDevices[i].mUsed && sDevices[i].mDeviceId == entry.device_id &&
                sDevices[i].mVendor == entry.vid && sDevices[i].mProduct == entry.pid)
            {
                return &sDevices[i];
            }
        }
        return nullptr;
    }

    void TryOpen(const usb_device_entry& entry)
    {
        int32_t index = -1;
        for (int32_t i = 0; i < kMaxPads && index < 0; ++i)
        {
            if (!sDevices[i].mUsed)
                index = i;
        }
        if (index < 0)
            return;

        s32 fd = -1;
        const s32 opened = USB_OpenDevice(entry.device_id, entry.vid, entry.pid, &fd);
        if (opened < 0)
        {
            Ignore(entry, ReasonOpenFailed, opened);
            return;
        }

        // Find the interface that carries the buttons, and its interrupt endpoints.
        UsbPad::Kind kind = UsbPad::KindNone;
        u8 interfaceNumber = 0, endpointIn = 0, endpointOut = 0, configuration = 0;
        u16 inSize = 0;

        usb_devdesc description;
        const s32 described = USB_GetDescriptors(fd, &description);
        if (described >= 0)
        {
            for (u32 c = 0; c < description.bNumConfigurations && description.configurations != nullptr && kind == UsbPad::KindNone; ++c)
            {
                const usb_configurationdesc& config = description.configurations[c];
                for (u32 i = 0; i < config.bNumInterfaces && config.interfaces != nullptr && kind == UsbPad::KindNone; ++i)
                {
                    const usb_interfacedesc& iface = config.interfaces[i];
                    const UsbPad::Kind found = UsbPad::Identify(entry.vid, entry.pid, iface.bInterfaceClass, iface.bInterfaceSubClass, iface.bInterfaceProtocol);
                    if (found == UsbPad::KindNone)
                        continue;
                    if (IsHidKind(found) && iface.bInterfaceClass != USB_CLASS_HID)
                        continue;       // a Sony pad's audio interfaces come first

                    u8 in = 0, out = 0;
                    u16 size = 0;
                    for (u32 e = 0; iface.endpoints != nullptr && e < iface.bNumEndpoints; ++e)
                    {
                        const usb_endpointdesc& endpoint = iface.endpoints[e];
                        if ((endpoint.bmAttributes & 0x03) != USB_ENDPOINT_INTERRUPT)
                            continue;
                        if ((endpoint.bEndpointAddress & USB_ENDPOINT_IN) && in == 0)
                        {
                            in = endpoint.bEndpointAddress;
                            size = endpoint.wMaxPacketSize;
                        }
                        else if (!(endpoint.bEndpointAddress & USB_ENDPOINT_IN) && out == 0)
                        {
                            out = endpoint.bEndpointAddress;
                        }
                    }

                    // The console's HID driver hands over only 0x60 bytes of descriptors, and
                    // libogc starts reading them 36 bytes in: for a DualShock 4 (a HID
                    // descriptor before its endpoints) the endpoints fall past the end, so they
                    // come out as zeros or rubbish. That driver does not need the endpoint
                    // numbers anyway (a HID interrupt message only says in or out), so a HID pad
                    // with no endpoint found gets the usual ones and full-size reads.
                    if (in == 0 && IsHidKind(found) && iface.bInterfaceClass == USB_CLASS_HID)
                    {
                        in = 0x81;
                        out = 0x01;
                        size = kReportBytes;
                    }

                    // (The packet size can be cut off the same way, so HID pads always read in
                    // full 64-byte reports.)
                    if (IsHidKind(found))
                        size = kReportBytes;

                    if (in != 0)
                    {
                        kind = found;
                        interfaceNumber = iface.bInterfaceNumber;
                        endpointIn = in;
                        endpointOut = out;
                        inSize = size;
                        configuration = config.bConfigurationValue;
                    }
                }
            }
            USB_FreeDescriptors(&description);
        }

        if (kind == UsbPad::KindNone)
        {
            USB_CloseDevice(&fd);
            Ignore(entry, ReasonNoInterface, described);
            return;
        }

        // An Xbox pad is not a HID device, so it comes through the console's lower-level driver,
        // which may leave it unconfigured: a pad sends nothing until it is configured (a wired Xbox 360 pad was found, but no report came
        // and its ring kept flashing). HID pads are configured by the console's HID driver and
        // are left alone. What happened goes on the About page.
        s32 configGet = 1, configSet = 1;
        u8 current = 0xFF;
        if (!IsHidKind(kind) && configuration != 0)
        {
            configGet = USB_GetConfiguration(fd, &current);
            if (configGet < 0 || current != configuration)
                configSet = USB_SetConfiguration(fd, configuration);
        }

        Device& device = sDevices[index];
        u8* inBuffer = device.mInBuffer;
        u8* outBuffer = device.mOutBuffer;
        if (inBuffer == nullptr) inBuffer = (u8*)memalign(32, kReportBytes);
        if (outBuffer == nullptr) outBuffer = (u8*)memalign(32, kReportBytes);
        if (inBuffer == nullptr || outBuffer == nullptr)
        {
            USB_CloseDevice(&fd);
            return;
        }

        device = Device();
        device.mInBuffer = inBuffer;
        device.mOutBuffer = outBuffer;
        device.mUsed = true;
        device.mDeviceId = entry.device_id;
        device.mVendor = entry.vid;
        device.mProduct = entry.pid;
        device.mFd = fd;
        device.mKind = kind;
        device.mInterface = interfaceNumber;
        device.mEndpointIn = endpointIn;
        device.mEndpointOut = endpointOut;
        device.mInSize = (inSize == 0 || inSize > kReportBytes) ? u16(kReportBytes) : inSize;
        device.mConfiguration = configuration;
        device.mConfigBefore = current;
        device.mConfigGet = configGet;
        device.mConfigSet = configSet;

        USB_DeviceRemovalNotifyAsync(fd, RemovalCallback, &device);
        StartPad(device, index);

        sActive[index] = true;

    }

    void Close(int32_t index)
    {
        Device& device = sDevices[index];
        if (device.mFd != -1)
        {
            s32 fd = device.mFd;
            device.mFd = -1;
            USB_CloseDevice(&fd);
        }
        device.mUsed = false;
        sActive[index] = false;
    }

    void Scan()
    {
        u8 count = 0;
        if (USB_GetDeviceList(sEntries, kMaxEntries, 0, &count) < 0)
            return;
        if (count > kMaxEntries)
            count = kMaxEntries;

        // A pad that has dropped off the list twice running is gone, even if the driver never
        // said so.
        for (int32_t i = 0; i < kMaxPads; ++i)
        {
            Device& device = sDevices[i];
            if (!device.mUsed)
                continue;

            bool listed = false;
            for (u8 e = 0; e < count && !listed; ++e)
                listed = (FindOpen(sEntries[e]) == &device);

            device.mMissingScans = listed ? 0 : device.mMissingScans + 1;
            if (device.mMissingScans >= 2)
                device.mGone = true;
        }

        // Forget the devices set aside that are no longer plugged in, so plugging one in again
        // gives it another try.
        for (int32_t i = sNumIgnored - 1; i >= 0; --i)
        {
            bool listed = false;
            for (u8 e = 0; e < count && !listed; ++e)
                listed = (sIgnored[i].mDeviceId == sEntries[e].device_id && sIgnored[i].mVendor == sEntries[e].vid && sIgnored[i].mProduct == sEntries[e].pid);
            if (!listed)
                sIgnored[i] = sIgnored[--sNumIgnored];
        }

        for (u8 e = 0; e < count; ++e)
        {
            const usb_device_entry& entry = sEntries[e];
            if (FindOpen(entry) != nullptr || IsIgnored(entry))
                continue;

            // Only devices that can be a pad we know are opened at all: opening a USB drive or
            // a network adapter to look at it could disturb it.
            if (UsbPad::Identify(entry.vid, entry.pid, 0, 0, 0) == UsbPad::KindNone && !UsbPad::MayBeXboxPad(entry.vid))
            {
                Ignore(entry, ReasonNotAPad);
                continue;
            }

            TryOpen(entry);
        }
    }

    // Once every 20 ms on the driver thread.
    void ServiceDevice(int32_t index)
    {
        Device& device = sDevices[index];
        if (device.mGone || device.mErrors > kMaxErrors)
        {
            // Close it once the reads have come back, or after a while if they never do.
            device.mGone = true;
            sActive[index] = false;
            if (!device.mReading || ++device.mGoneFrames > 60)
                Close(index);
            return;
        }
        if (!device.mReading)
        {
            device.mReading = true;
            device.mReadsAsked = device.mReadsAsked + 1;
            if (USB_ReadIntrMsgAsync(device.mFd, device.mEndpointIn, device.mInSize, device.mInBuffer, ReadCallback, &device) < 0)
            {
                device.mReading = false;
                device.mErrors = device.mErrors + 1;
            }
        }
        // Nothing at all from a non-HID pad after three seconds: configure it once more and
        // send its start-up messages again.
        if (device.mSequence == 0 && !IsHidKind(device.mKind) && device.mKickSet == 1 && ++device.mQuietFrames > 150)
        {
            device.mKickSet = USB_SetConfiguration(device.mFd, (device.mConfiguration != 0) ? device.mConfiguration : 1);
            if (device.mKickSet == 1)
                device.mKickSet = 0;
            StartPad(device, index);
        }
    }

    void* DriverThread(void*)
    {
        usleep(1000000);
        if (USB_Initialize() < 0)
            return nullptr;
        for (int32_t step = 0;; ++step)
        {
            if (step % kScanSteps == 0)
                Scan();
            for (int32_t i = 0; i < kMaxPads; ++i)
                if (sDevices[i].mUsed)
                    ServiceDevice(i);
            usleep(20000);
        }
        return nullptr;
    }
}

void UsbPads::Start()
{
    if (sThread == LWP_THREAD_NULL)
        LWP_CreateThread(&sThread, DriverThread, nullptr, nullptr, 32 * 1024, 40);
}

bool UsbPads::Read(int32_t index, UsbPad::State& state)
{
    static UsbPad::State sState[kMaxPads];
    static bool sWasActive[kMaxPads];
    if (!sActive[index])
    {
        sWasActive[index] = false;
        return false;
    }
    if (!sWasActive[index])
    {
        sWasActive[index] = true;
        sState[index] = UsbPad::State();
    }
    Device& device = sDevices[index];
    if (device.mSequence != device.mSeenSequence)
    {
        u8 report[kReportBytes];
        const u32 level = IRQ_Disable();
        const s32 length = device.mLength;
        memcpy(report, device.mLatest, kReportBytes);
        device.mSeenSequence = device.mSequence;
        IRQ_Restore(level);
        UsbPad::Parse(device.mKind, report, length, sState[index], &device.mCalibration);
    }
    state = sState[index];
    return true;
}
