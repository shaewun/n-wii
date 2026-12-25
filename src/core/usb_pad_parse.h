#pragma once

#include <stdint.h>

// Wired USB game controllers: which ones we know, and how to read the reports they send.
// This file has no engine or console code in it, so it is tested on a PC (tests/pads_test.cpp).
// The report layouts are the published ones for each controller family.
namespace UsbPad
{
    enum Kind : uint8_t
    {
        KindNone,
        KindDualShock4,     // Sony DualShock 4 (both revisions) and its USB wireless adapter
        KindDualSense,      // Sony DualSense and DualSense Edge
        KindDualShock3,     // Sony DualShock 3 / Sixaxis
        KindSwitchPro,      // Nintendo Switch Pro Controller
        KindXbox360,        // Xbox 360 wired pads and the many pads that speak the same protocol
        KindXboxOne,        // Xbox One and Xbox Series pads
        KindCount
    };

    // Buttons by the letter printed on them where there is one (Xbox, Switch). PlayStation pads:
    // Cross = A, Circle = B, Square = X, Triangle = Y. L1/R1 are the bumpers; the triggers are
    // the two analogue values.
    enum Button : uint32_t
    {
        ButtonA = 1u << 0,
        ButtonB = 1u << 1,
        ButtonX = 1u << 2,
        ButtonY = 1u << 3,
        ButtonL1 = 1u << 4,
        ButtonR1 = 1u << 5,
        ButtonStart = 1u << 6,      // Options, Start, Menu, Plus
        ButtonSelect = 1u << 7,     // Share, Create, Select, Back, View, Minus
        ButtonHome = 1u << 8,       // PS, Guide, Home
        ButtonThumbL = 1u << 9,
        ButtonThumbR = 1u << 10,
        ButtonUp = 1u << 11,
        ButtonDown = 1u << 12,
        ButtonLeft = 1u << 13,
        ButtonRight = 1u << 14,
    };

    struct State
    {
        uint32_t mButtons = 0;
        float mLeftX = 0.0f;        // sticks: -1 to 1, right and up are positive
        float mLeftY = 0.0f;
        float mRightX = 0.0f;
        float mRightY = 0.0f;
        float mLeftTrigger = 0.0f;  // 0 to 1
        float mRightTrigger = 0.0f;
    };

    // The Switch Pro Controller sends raw stick readings that differ from pad to pad. The
    // centre is taken from the first report (the stick is at rest when the pad is plugged in).
    struct Calibration
    {
        bool mHaveCentre = false;
        float mCentre[4] = { 2048.0f, 2048.0f, 2048.0f, 2048.0f };
    };

    const char* KindName(Kind kind);

    // Which controller a USB device is. Sony and Nintendo pads go by their vendor and product
    // numbers. Xbox pads go by the class of the interface (pass the class, subclass and protocol
    // of an interface, or zeros when they are not known yet).
    Kind Identify(uint16_t vendor, uint16_t product, uint8_t interfaceClass, uint8_t interfaceSubClass, uint8_t interfaceProtocol);

    // True for a device worth opening to look at its interfaces: a vendor that makes Xbox-type
    // pads. (Opening every USB device to look would disturb drives and network adapters.)
    bool MayBeXboxPad(uint16_t vendor);

    // Reads one report into `state`. Returns false, and leaves `state` alone, for a report that
    // carries no buttons (a status or acknowledge packet, or one that is too short).
    bool Parse(Kind kind, const uint8_t* report, int32_t length, State& state, Calibration* calibration = nullptr);
}
