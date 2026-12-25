#include "controls.h"
#include <gccore.h>
#include <wiiuse/wpad.h>
#include "usb_pads.h"

using namespace n;

namespace {
PadMixer sMixer;

float Axis(const joystick_t& j, bool y) {
    const int c = y ? j.center.y : j.center.x, lo = y ? j.min.y : j.min.x, hi = y ? j.max.y : j.max.x;
    const int p = y ? j.pos.y : j.pos.x;
    const int span = p < c ? c - lo : hi - c;
    return span > 0 ? float(p - c) / float(span) : 0;
}

bool ReadRemote(int i, Pad& out) {
    u32 type;
    if (WPAD_Probe(i, &type) != WPAD_ERR_NONE) return false;
    const u32 b = WPAD_ButtonsHeld(i);
    RemoteInput r;
    r.up = b & WPAD_BUTTON_UP; r.down = b & WPAD_BUTTON_DOWN; r.left = b & WPAD_BUTTON_LEFT; r.right = b & WPAD_BUTTON_RIGHT;
    r.a = b & WPAD_BUTTON_A; r.b = b & WPAD_BUTTON_B; r.one = b & WPAD_BUTTON_1; r.two = b & WPAD_BUTTON_2;
    r.plus = b & WPAD_BUTTON_PLUS; r.minus = b & WPAD_BUTTON_MINUS; r.home = b & WPAD_BUTTON_HOME;
    expansion_t e;
    WPAD_Expansion(i, &e);
    if (e.type == WPAD_EXP_NUNCHUK) {
        r.extension = RemoteInput::Nunchuk;
        r.stickX = Axis(e.nunchuk.js, false);
        r.stickY = Axis(e.nunchuk.js, true);
        r.c = b & WPAD_NUNCHUK_BUTTON_C;
        r.z = b & WPAD_NUNCHUK_BUTTON_Z;
    } else if (e.type == WPAD_EXP_CLASSIC) {
        r.extension = RemoteInput::Classic;
        r.stickX = Axis(e.classic.ljs, false);
        r.stickY = Axis(e.classic.ljs, true);
        r.cUp = b & WPAD_CLASSIC_BUTTON_UP; r.cDown = b & WPAD_CLASSIC_BUTTON_DOWN;
        r.cLeft = b & WPAD_CLASSIC_BUTTON_LEFT; r.cRight = b & WPAD_CLASSIC_BUTTON_RIGHT;
        r.cA = b & WPAD_CLASSIC_BUTTON_A; r.cB = b & WPAD_CLASSIC_BUTTON_B;
        r.cX = b & WPAD_CLASSIC_BUTTON_X; r.cY = b & WPAD_CLASSIC_BUTTON_Y;
        r.cPlus = b & WPAD_CLASSIC_BUTTON_PLUS; r.cMinus = b & WPAD_CLASSIC_BUTTON_MINUS; r.cHome = b & WPAD_CLASSIC_BUTTON_HOME;
    }
    out = FromRemote(r);
    return true;
}
}  // namespace

void Controls::Start() { UsbPads::Start(); }

const Pad* Controls::Read(int players) {
    sMixer.Begin(players);
    PADStatus cube[4];
    PAD_Read(cube);
    static Pad last[4];
    static int probe = 0;
    u32 empty = 0;
    for (int i = 0; i < 4; i++) {
        Pad p;
        const bool remote = ReadRemote(i, p);
        sMixer.Add(i, remote, p);

        const PADStatus& c = cube[i];
        if (c.err == PAD_ERR_NONE) {
            GameCubeInput g;
            g.up = c.button & PAD_BUTTON_UP; g.down = c.button & PAD_BUTTON_DOWN;
            g.left = c.button & PAD_BUTTON_LEFT; g.right = c.button & PAD_BUTTON_RIGHT;
            g.a = c.button & PAD_BUTTON_A; g.b = c.button & PAD_BUTTON_B; g.x = c.button & PAD_BUTTON_X; g.y = c.button & PAD_BUTTON_Y;
            g.z = c.button & PAD_TRIGGER_Z; g.start = c.button & PAD_BUTTON_START;
            g.stickX = float(c.stickX) / 98; g.stickY = float(c.stickY) / 98;       // real sticks stop near 98
            last[i] = FromGameCube(g);
        } else if (c.err == PAD_ERR_NO_CONTROLLER) {
            last[i] = Pad();
            empty |= PAD_CHAN0_BIT >> i;
        }                                   // else busy this frame: keep what it held
        sMixer.Add(4 + i, c.err != PAD_ERR_NO_CONTROLLER, last[i]);

        UsbPad::State s;
        const bool usb = UsbPads::Read(i, s);
        sMixer.Add(8 + i, usb, usb ? FromUsb(s) : Pad());
    }
    // PAD_Read never looks again at a port that was empty at start.
    if (empty && probe++ % 30 == 0) PAD_Reset(empty);
    sMixer.End();
    return sMixer.pads();
}
