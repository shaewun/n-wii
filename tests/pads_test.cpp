// Controller mapping, player assignment and USB report reading.
#include <cstdio>
#include <cstring>
#include "../src/core/pads.h"
using namespace n;
static int fails = 0, checks = 0;
#define CHECK(x) do { checks++; if (!(x)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)
int main() {
    RemoteInput r;
    r.up = true; r.two = true;
    Pad p = FromRemote(r);                       // sideways: "up" on the remote is left
    CHECK(p.left && !p.up && !p.right && p.jump);
    r = {}; r.down = true;
    CHECK(FromRemote(r).right && !FromRemote(r).down);
    r.extension = RemoteInput::Nunchuk;          // upright: down is down
    CHECK(FromRemote(r).down && !FromRemote(r).right);
    r = {}; r.extension = RemoteInput::Nunchuk; r.stickX = -0.9f; r.a = true;
    CHECK(FromRemote(r).left && FromRemote(r).jump);
    r = {}; r.extension = RemoteInput::Classic; r.cRight = r.cA = r.cPlus = true;
    CHECK(FromRemote(r).right && FromRemote(r).jump && FromRemote(r).pause && !FromRemote(r).left);
    GameCubeInput g;
    g.stickX = 0.3f; g.stickY = -0.8f; g.z = true;
    p = FromGameCube(g);
    CHECK(!p.right && p.down && !p.up && p.suicide);

    uint8_t ds4[64] = {1, 0, 0x80, 0x80, 0x80, 0x28, 0x20};   // stick left, cross, options
    UsbPad::State s;
    CHECK(UsbPad::Parse(UsbPad::KindDualShock4, ds4, 64, s));
    p = FromUsb(s);
    CHECK(p.left && p.jump && p.pause && !p.right && !p.up && !p.down);
    uint8_t x360[20] = {0, 20, 0x08, 0x10};                   // d-pad right, A
    s = {};
    CHECK(UsbPad::Parse(UsbPad::KindXbox360, x360, 20, s));
    p = FromUsb(s);
    CHECK(p.right && p.jump && !p.left);
    CHECK(!UsbPad::Parse(UsbPad::KindXbox360, x360, 3, s));   // too short: ignored

    PadMixer m;
    Pad jump, left, home, none;
    jump.jump = true;
    left.left = true;
    home.home = true;
    // Devices 0 (remote), 4 (GameCube) and 8 (USB); nullptr means unplugged.
    auto Frame = [&](const Pad* a, const Pad* b, const Pad* c) {
        m.Begin();
        m.Add(0, a, a ? *a : none);
        m.Add(4, b, b ? *b : none);
        m.Add(8, c, c ? *c : none);
        m.End();
    };
    Frame(&none, &none, &none);
    CHECK(m.playing() == -1);                                 // plugged in is not playing
    Frame(&none, &left, &none);
    CHECK(m.playing() == 4 && m.pad().left);
    Frame(&jump, &left, &none);                               // ignored while 4 is pressing
    CHECK(m.playing() == 4 && m.pad().left && !m.pad().jump);
    Frame(&jump, &none, &none);                               // the frame 4 lets go: not yet
    CHECK(m.playing() == 4 && !m.pad().jump);
    Frame(&jump, &left, &none);                               // 4 is back after one frame: still 4's
    CHECK(m.playing() == 4 && m.pad().left && !m.pad().jump);
    Frame(&jump, &none, &none);
    Frame(&jump, &none, &none);                               // the next frame: 0's
    CHECK(m.playing() == 0 && m.pad().jump);
    Frame(&none, &left, &none);                               // and the same way back
    CHECK(m.playing() == 0);
    Frame(&none, &left, &none);
    CHECK(m.playing() == 4 && m.pad().left);
    Frame(&none, nullptr, &jump);                             // unplugged: replaced at once
    CHECK(m.playing() == 8 && m.pad().jump);
    Frame(&home, &left, &jump);                               // HOME from anyone
    CHECK(m.playing() == 8 && m.pad().home && m.pad().jump && !m.pad().left);
    printf("pads_test: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
