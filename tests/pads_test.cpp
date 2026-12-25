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
    auto Frame = [&](int players, const Pad* a, const Pad* b, const Pad* c) {
        m.Begin(players);
        m.Add(0, a, a ? *a : none);
        m.Add(4, b, b ? *b : none);
        m.Add(8, c, c ? *c : none);
        m.End();
    };

    Frame(1, &none, &none, &none);
    CHECK(m.playerOf(0) == -1);                               // plugged in is not playing
    Frame(1, &none, &left, &none);
    CHECK(m.playerOf(4) == 0 && m.pads()[0].left);
    Frame(1, &jump, &left, &none);                            // ignored while 4 is pressing
    CHECK(m.pads()[0].left && !m.pads()[0].jump && m.playerOf(0) == -1);
    Frame(1, &jump, &none, &none);                            // the frame 4 lets go: not yet
    CHECK(m.playerOf(4) == 0 && !m.pads()[0].jump);
    Frame(1, &jump, &left, &none);                            // 4 is back after one frame: still 4's
    CHECK(m.playerOf(4) == 0 && m.pads()[0].left && !m.pads()[0].jump);
    Frame(1, &jump, &none, &none);
    Frame(1, &jump, &none, &none);                            // the next frame: 0's
    CHECK(m.playerOf(0) == 0 && m.pads()[0].jump);
    Frame(1, &none, &left, &none);                            // and the same way back
    CHECK(m.playerOf(0) == 0);
    Frame(1, &none, &left, &none);
    CHECK(m.playerOf(4) == 0 && m.pads()[0].left);
    Frame(1, &jump, nullptr, &none);                          // unplugged
    CHECK(m.playerOf(0) == 0 && m.pads()[0].jump);
    Frame(1, &home, &left, &none);                            // HOME from anyone
    CHECK(m.playerOf(0) == 0 && m.pads()[0].home);

    Frame(2, &none, &left, &jump);                            // co-op: two places
    Frame(2, &none, &left, &jump);                            // (the old one had one quiet frame)
    CHECK(m.playerOf(4) >= 0 && m.playerOf(8) >= 0 && m.playerOf(4) != m.playerOf(8));
    const int four = m.playerOf(4), eight = m.playerOf(8);
    Frame(2, &jump, &left, &jump);                            // both busy: a third waits
    CHECK(m.playerOf(0) == -1);
    Frame(2, &jump, &left, &none);
    CHECK(m.playerOf(0) == -1);                               // one quiet frame first
    Frame(2, &jump, &left, &none);                            // takes the quiet one's place
    CHECK(m.playerOf(0) == eight && m.playerOf(4) == four);
    Frame(1, &jump, &left, &none);                            // back to one player
    CHECK(!m.pads()[1].jump && !m.pads()[1].left);
    printf("pads_test: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
