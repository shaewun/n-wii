#include "pads.h"

namespace n {

namespace {
constexpr float kPush = 0.45f;           // stick travel that counts as a direction
void Stick(Pad& p, float x, float y) {
    p.left |= x < -kPush;
    p.right |= x > kPush;
    p.up |= y > kPush;
    p.down |= y < -kPush;
}
}

Pad FromRemote(const RemoteInput& r) {
    Pad p;
    if (r.extension == RemoteInput::None) {
        // Held sideways: the D-pad is on the left, so its "up" points left.
        p.left = r.up;
        p.right = r.down;
        p.up = r.right;
        p.down = r.left;
        p.jump = r.two || r.a;
        p.back = r.one || r.b;
    } else {
        p.left = r.left;
        p.right = r.right;
        p.up = r.up;
        p.down = r.down;
        p.jump = r.a || r.two || r.z;
        p.back = r.b || r.one || r.c;
        Stick(p, r.stickX, r.stickY);
    }
    p.pause = r.plus;
    p.suicide = r.minus;
    p.home = r.home;
    if (r.extension == RemoteInput::Classic) {
        p.left |= r.cLeft;
        p.right |= r.cRight;
        p.up |= r.cUp;
        p.down |= r.cDown;
        p.jump |= r.cA || r.cX;
        p.back |= r.cB || r.cY;
        p.pause |= r.cPlus;
        p.suicide |= r.cMinus;
        p.home |= r.cHome;
    }
    return p;
}

Pad FromGameCube(const GameCubeInput& g) {
    Pad p;
    p.left = g.left;
    p.right = g.right;
    p.up = g.up;
    p.down = g.down;
    Stick(p, g.stickX, g.stickY);
    p.jump = g.a || g.x || g.y;
    p.back = g.b;
    p.pause = g.start;
    p.suicide = g.z;
    return p;
}

Pad FromUsb(const UsbPad::State& s) {
    auto On = [&](uint32_t b) { return (s.mButtons & b) != 0; };
    Pad p;
    p.left = On(UsbPad::ButtonLeft);
    p.right = On(UsbPad::ButtonRight);
    p.up = On(UsbPad::ButtonUp);
    p.down = On(UsbPad::ButtonDown);
    Stick(p, s.mLeftX, s.mLeftY);
    p.jump = On(UsbPad::ButtonA | UsbPad::ButtonX);
    p.back = On(UsbPad::ButtonB);
    p.pause = On(UsbPad::ButtonStart);
    p.suicide = On(UsbPad::ButtonSelect);
    p.home = On(UsbPad::ButtonHome);
    return p;
}

namespace {
bool Any(const Pad& p) {
    return p.left || p.right || p.up || p.down || p.jump || p.back || p.pause || p.suicide || p.home;
}
}

void PadMixer::Begin() {
    for (int d = 0; d < kDevices; d++) mThere[d] = false;
}

void PadMixer::Add(int d, bool connected, const Pad& in) {
    mThere[d] = connected;
    mIn[d] = connected ? in : Pad();
}

void PadMixer::End() {
    if (mOwner >= 0 && !mThere[mOwner]) mOwner = -1;
    if (mOwner >= 0) mQuiet = Any(mIn[mOwner]) ? 0 : mQuiet < 2 ? mQuiet + 1 : mQuiet;
    if (mOwner < 0 || mQuiet > 1)
        for (int d = 0; d < kDevices; d++)
            if (d != mOwner && Any(mIn[d])) { mOwner = d; mQuiet = 0; break; }
    mOut = mOwner >= 0 ? mIn[mOwner] : Pad();
    for (int d = 0; d < kDevices; d++) mOut.home |= mIn[d].home;
}

}  // namespace n
