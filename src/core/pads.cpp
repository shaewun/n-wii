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

void PadMixer::Begin(int players) {
    mPlayers = players;
    for (int d = 0; d < kDevices; d++) mThere[d] = false;
}

void PadMixer::Add(int d, bool connected, const Pad& in) {
    mThere[d] = connected;
    mIn[d] = connected ? in : Pad();
}

void PadMixer::End() {
    for (int p = 0; p < 2; p++) {
        if (mOwner[p] >= 0 && (p >= mPlayers || !mThere[mOwner[p]])) mOwner[p] = -1;
        if (mOwner[p] >= 0) mIdle[p] = Any(mIn[mOwner[p]]) ? 0 : mIdle[p] < 1000000 ? mIdle[p] + 1 : mIdle[p];
    }
    for (int d = 0; d < kDevices; d++) {
        if (!Any(mIn[d]) || playerOf(d) >= 0) continue;
        int take = -1;                          // an empty place first, else the one quiet longest
        for (int p = 0; p < mPlayers; p++) {
            if (mOwner[p] < 0) { take = p; break; }
            if (mIdle[p] > 1 && (take < 0 || mIdle[p] > mIdle[take])) take = p;
        }
        if (take >= 0) { mOwner[take] = d; mIdle[take] = 0; }
    }
    for (int p = 0; p < 2; p++) mOut[p] = mOwner[p] >= 0 ? mIn[mOwner[p]] : Pad();
    for (int d = 0; d < kDevices; d++) mOut[0].home |= mIn[d].home;
}

}  // namespace n
