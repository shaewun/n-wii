// Turns every kind of controller into the game's Pad, and picks which one is
// playing. Buttons arrive as plain bits, so all of it runs on a PC.
#pragma once
#include "game.h"
#include "usb_pad_parse.h"

namespace n {

struct RemoteInput {             // Wii Remote, with what is plugged into it
    enum Extension : uint8_t { None, Nunchuk, Classic } extension = None;
    // The remote's own buttons, named as printed on it held upright.
    bool up = false, down = false, left = false, right = false;
    bool a = false, b = false, one = false, two = false, plus = false, minus = false, home = false;
    float stickX = 0, stickY = 0;       // Nunchuk or Classic left stick, -1..1, up positive
    bool c = false, z = false;          // Nunchuk
    bool cUp = false, cDown = false, cLeft = false, cRight = false;     // Classic Controller
    bool cA = false, cB = false, cX = false, cY = false, cPlus = false, cMinus = false, cHome = false;
};

struct GameCubeInput {
    bool up = false, down = false, left = false, right = false;
    bool a = false, b = false, x = false, y = false, z = false, start = false;
    float stickX = 0, stickY = 0;
};

Pad FromRemote(const RemoteInput&);
Pad FromGameCube(const GameCubeInput&);
Pad FromUsb(const UsbPad::State&);

// There is one player, and any controller can take over at any time. The one
// playing keeps control while it is pressing something; after a frame of
// nothing, another that is pressing gets it from the next frame. An unplugged
// one is replaced at once. HOME works from any controller.
class PadMixer {
public:
    static constexpr int kDevices = 12;         // 4 remotes, 4 GameCube, 4 USB
    void Begin();
    void Add(int device, bool connected, const Pad& pad);
    void End();                                 // after every device has been added
    const Pad& pad() const { return mOut; }
    int playing() const { return mOwner; }      // device in control, or -1
private:
    int mOwner = -1, mQuiet = 0;                // frames the owner has pressed nothing
    bool mThere[kDevices] = {};
    Pad mIn[kDevices], mOut;
};

}  // namespace n
