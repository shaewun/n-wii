// Wired USB gamepads: DualShock 3 and 4, DualSense, Switch Pro, Xbox 360, Xbox One.
#pragma once
#include "../core/usb_pad_parse.h"

namespace UsbPads
{
    const int32_t kMax = 4;
    void Start();                                       // starts the driver thread
    bool Read(int32_t index, UsbPad::State& state);     // false when no pad is there
}
