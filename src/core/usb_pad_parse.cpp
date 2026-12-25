#include "usb_pad_parse.h"

namespace UsbPad
{
    const char* KindName(Kind kind)
    {
        switch (kind)
        {
        case KindDualShock4: return "DualShock 4";
        case KindDualSense: return "DualSense";
        case KindDualShock3: return "DualShock 3";
        case KindSwitchPro: return "Switch Pro";
        case KindXbox360: return "Xbox 360";
        case KindXboxOne: return "Xbox One";
        default: return "";
        }
    }

    Kind Identify(uint16_t vendor, uint16_t product, uint8_t interfaceClass, uint8_t interfaceSubClass, uint8_t interfaceProtocol)
    {
        if (vendor == 0x054C)       // Sony
        {
            switch (product)
            {
            case 0x05C4:            // DualShock 4, first model
            case 0x09CC:            // DualShock 4, second model
            case 0x0BA0:            // DualShock 4 USB wireless adapter
                return KindDualShock4;
            case 0x0CE6:            // DualSense
            case 0x0DF2:            // DualSense Edge
                return KindDualSense;
            case 0x0268:            // DualShock 3 / Sixaxis
                return KindDualShock3;
            default:
                break;
            }
        }

        if (vendor == 0x057E && product == 0x2009)      // Nintendo Switch Pro Controller
            return KindSwitchPro;

        // Xbox pads are not HID devices. They show a vendor-specific interface instead, with
        // these numbers, whoever made the pad.
        if (interfaceClass == 0xFF && interfaceSubClass == 0x5D && interfaceProtocol == 0x01)
            return KindXbox360;
        if (interfaceClass == 0xFF && interfaceSubClass == 0x47 && interfaceProtocol == 0xD0)
            return KindXboxOne;

        return KindNone;
    }

    bool MayBeXboxPad(uint16_t vendor)
    {
        // Makers of Xbox 360 / Xbox One type pads (Microsoft and the usual licensees).
        static const uint16_t kVendors[] =
        {
            0x045E,     // Microsoft
            0x046D,     // Logitech
            0x0738,     // Mad Catz
            0x0E6F,     // PDP
            0x0F0D,     // Hori
            0x1532,     // Razer
            0x24C6,     // PowerA
            0x20D6,     // PowerA (newer)
            0x2DC8,     // 8BitDo
            0x1BAD,     // Harmonix and others
            0x12AB,     // Honey Bee
            0x1430,     // RedOctane
            0x146B,     // BigBen
            0x15E4,     // Numark
            0x162E,     // Joytech
            0x1689,     // Razer (older)
            0x2E24,     // Hyperkin
            0x3285,     // Nacon
            0x3537,     // GameSir
        };

        for (uint32_t i = 0; i < sizeof(kVendors) / sizeof(kVendors[0]); ++i)
        {
            if (kVendors[i] == vendor)
                return true;
        }
        return false;
    }

    // ---- helpers ----

    static float Clamp(float value, float low, float high)
    {
        return (value < low) ? low : ((value > high) ? high : value);
    }

    // A stick axis sent as one byte, 0x80 at rest.
    static float StickByte(uint8_t value, bool invert)
    {
        float axis = Clamp((float(value) - 128.0f) / 127.0f, -1.0f, 1.0f);
        return invert ? -axis : axis;
    }

    // A stick axis sent as a signed 16-bit number, low byte first.
    static float StickWord(const uint8_t* bytes)
    {
        int16_t value = int16_t(uint16_t(bytes[0]) | (uint16_t(bytes[1]) << 8));
        return Clamp(float(value) / 32767.0f, -1.0f, 1.0f);
    }

    // The eight-way "hat" PlayStation pads use for the D-pad: 0 is up, then clockwise; 8 is none.
    static uint32_t HatButtons(uint8_t hat)
    {
        switch (hat & 0x0F)
        {
        case 0: return ButtonUp;
        case 1: return ButtonUp | ButtonRight;
        case 2: return ButtonRight;
        case 3: return ButtonRight | ButtonDown;
        case 4: return ButtonDown;
        case 5: return ButtonDown | ButtonLeft;
        case 6: return ButtonLeft;
        case 7: return ButtonLeft | ButtonUp;
        default: return 0;
        }
    }

    static uint32_t Bit(uint8_t byte, uint8_t mask, uint32_t button)
    {
        return (byte & mask) ? button : 0;
    }

    // Face buttons, bumpers and the rest as both Sony pads with a hat send them: one byte with
    // the hat and the four face buttons, one with the shoulders, Share/Options and stick clicks.
    static uint32_t SonyButtons(uint8_t face, uint8_t shoulder, uint8_t extra)
    {
        uint32_t buttons = HatButtons(face);
        buttons |= Bit(face, 0x10, ButtonX);            // Square
        buttons |= Bit(face, 0x20, ButtonA);            // Cross
        buttons |= Bit(face, 0x40, ButtonB);            // Circle
        buttons |= Bit(face, 0x80, ButtonY);            // Triangle
        buttons |= Bit(shoulder, 0x01, ButtonL1);
        buttons |= Bit(shoulder, 0x02, ButtonR1);
        buttons |= Bit(shoulder, 0x10, ButtonSelect);   // Share / Create
        buttons |= Bit(shoulder, 0x20, ButtonStart);    // Options
        buttons |= Bit(shoulder, 0x40, ButtonThumbL);
        buttons |= Bit(shoulder, 0x80, ButtonThumbR);
        buttons |= Bit(extra, 0x01, ButtonHome);        // PS
        return buttons;
    }

    // ---- one reader per controller family ----

    // DualShock 4 over USB: report 0x01, 64 bytes.
    //   1-4 sticks (LX LY RX RY, 0x80 at rest, Y grows downward)
    //   5   hat (low four bits), Square 0x10, Cross 0x20, Circle 0x40, Triangle 0x80
    //   6   L1 0x01, R1 0x02, L2 0x04, R2 0x08, Share 0x10, Options 0x20, L3 0x40, R3 0x80
    //   7   PS 0x01, touchpad click 0x02
    //   8-9 L2 and R2, 0 to 255
    static bool ParseDualShock4(const uint8_t* r, int32_t length, State& state)
    {
        if (length < 10 || r[0] != 0x01)
            return false;

        state.mLeftX = StickByte(r[1], false);
        state.mLeftY = StickByte(r[2], true);
        state.mRightX = StickByte(r[3], false);
        state.mRightY = StickByte(r[4], true);
        state.mButtons = SonyButtons(r[5], r[6], r[7]);
        state.mLeftTrigger = float(r[8]) / 255.0f;
        state.mRightTrigger = float(r[9]) / 255.0f;
        return true;
    }

    // DualSense over USB: report 0x01, 64 bytes. The same idea with the triggers moved up:
    //   1-4 sticks, 5-6 L2 and R2, 7 counter, 8 hat and face buttons, 9 shoulders, 10 PS 0x01
    static bool ParseDualSense(const uint8_t* r, int32_t length, State& state)
    {
        if (length < 11 || r[0] != 0x01)
            return false;

        state.mLeftX = StickByte(r[1], false);
        state.mLeftY = StickByte(r[2], true);
        state.mRightX = StickByte(r[3], false);
        state.mRightY = StickByte(r[4], true);
        state.mLeftTrigger = float(r[5]) / 255.0f;
        state.mRightTrigger = float(r[6]) / 255.0f;
        state.mButtons = SonyButtons(r[8], r[9], r[10]);
        return true;
    }

    // DualShock 3 over USB: report 0x01, 49 bytes.
    //   2   Select 0x01, L3 0x02, R3 0x04, Start 0x08, Up 0x10, Right 0x20, Down 0x40, Left 0x80
    //   3   L2 0x01, R2 0x02, L1 0x04, R1 0x08, Triangle 0x10, Circle 0x20, Cross 0x40, Square 0x80
    //   4   PS 0x01
    //   6-9 sticks (LX LY RX RY, Y grows downward)
    //   18-19 L2 and R2 pressure, 0 to 255
    static bool ParseDualShock3(const uint8_t* r, int32_t length, State& state)
    {
        if (length < 20 || r[0] != 0x01)
            return false;

        uint32_t buttons = 0;
        buttons |= Bit(r[2], 0x01, ButtonSelect);
        buttons |= Bit(r[2], 0x02, ButtonThumbL);
        buttons |= Bit(r[2], 0x04, ButtonThumbR);
        buttons |= Bit(r[2], 0x08, ButtonStart);
        buttons |= Bit(r[2], 0x10, ButtonUp);
        buttons |= Bit(r[2], 0x20, ButtonRight);
        buttons |= Bit(r[2], 0x40, ButtonDown);
        buttons |= Bit(r[2], 0x80, ButtonLeft);
        buttons |= Bit(r[3], 0x04, ButtonL1);
        buttons |= Bit(r[3], 0x08, ButtonR1);
        buttons |= Bit(r[3], 0x10, ButtonY);            // Triangle
        buttons |= Bit(r[3], 0x20, ButtonB);            // Circle
        buttons |= Bit(r[3], 0x40, ButtonA);            // Cross
        buttons |= Bit(r[3], 0x80, ButtonX);            // Square
        buttons |= Bit(r[4], 0x01, ButtonHome);
        state.mButtons = buttons;

        state.mLeftX = StickByte(r[6], false);
        state.mLeftY = StickByte(r[7], true);
        state.mRightX = StickByte(r[8], false);
        state.mRightY = StickByte(r[9], true);

        // The pressure bytes follow the digital bits; a pad that sends no pressure still pulls
        // the trigger fully through the digital bit.
        state.mLeftTrigger = float(r[18]) / 255.0f;
        state.mRightTrigger = float(r[19]) / 255.0f;
        if ((r[3] & 0x01) && state.mLeftTrigger < 0.05f) state.mLeftTrigger = 1.0f;
        if ((r[3] & 0x02) && state.mRightTrigger < 0.05f) state.mRightTrigger = 1.0f;
        return true;
    }

    // Switch Pro Controller. Two report types carry buttons:
    //  0x30 (standard, after the start-up handshake), 0x21 (a reply that also carries buttons):
    //   3   Y 0x01, X 0x02, B 0x04, A 0x08, R 0x40, ZR 0x80
    //   4   Minus 0x01, Plus 0x02, R stick 0x04, L stick 0x08, Home 0x10, Capture 0x20
    //   5   Down 0x01, Up 0x02, Right 0x04, Left 0x08, L 0x40, ZL 0x80
    //   6-8 left stick, 9-11 right stick: two 12-bit numbers each (X then Y), Y grows upward
    //  0x3F (simple, before the handshake takes):
    //   1   B 0x01, A 0x02, Y 0x04, X 0x08, L 0x10, R 0x20, ZL 0x40, ZR 0x80
    //   2   Minus 0x01, Plus 0x02, L stick 0x04, R stick 0x08, Home 0x10, Capture 0x20
    //   3   hat;  4-11 sticks as four 16-bit numbers (LX LY RX RY), 0x8000 at rest, Y grows downward
    static bool ParseSwitchPro(const uint8_t* r, int32_t length, State& state, Calibration* calibration)
    {
        if (length >= 12 && (r[0] == 0x30 || r[0] == 0x21))
        {
            uint32_t buttons = 0;
            buttons |= Bit(r[3], 0x01, ButtonY);
            buttons |= Bit(r[3], 0x02, ButtonX);
            buttons |= Bit(r[3], 0x04, ButtonB);
            buttons |= Bit(r[3], 0x08, ButtonA);
            buttons |= Bit(r[3], 0x40, ButtonR1);
            buttons |= Bit(r[4], 0x01, ButtonSelect);
            buttons |= Bit(r[4], 0x02, ButtonStart);
            buttons |= Bit(r[4], 0x04, ButtonThumbR);
            buttons |= Bit(r[4], 0x08, ButtonThumbL);
            buttons |= Bit(r[4], 0x10, ButtonHome);
            buttons |= Bit(r[5], 0x01, ButtonDown);
            buttons |= Bit(r[5], 0x02, ButtonUp);
            buttons |= Bit(r[5], 0x04, ButtonRight);
            buttons |= Bit(r[5], 0x08, ButtonLeft);
            buttons |= Bit(r[5], 0x40, ButtonL1);
            state.mButtons = buttons;

            // The triggers are plain buttons on this pad.
            state.mLeftTrigger = (r[5] & 0x80) ? 1.0f : 0.0f;
            state.mRightTrigger = (r[3] & 0x80) ? 1.0f : 0.0f;

            const float raw[4] =
            {
                float(uint16_t(r[6]) | (uint16_t(r[7] & 0x0F) << 8)),
                float(uint16_t(r[7] >> 4) | (uint16_t(r[8]) << 4)),
                float(uint16_t(r[9]) | (uint16_t(r[10] & 0x0F) << 8)),
                float(uint16_t(r[10] >> 4) | (uint16_t(r[11]) << 4)),
            };

            Calibration fallback;
            Calibration& cal = (calibration != nullptr) ? *calibration : fallback;
            if (!cal.mHaveCentre)
            {
                cal.mHaveCentre = true;
                for (int32_t i = 0; i < 4; ++i)
                {
                    // A first reading far from the middle means the stick was being held: keep
                    // the nominal centre for that axis.
                    const float offset = raw[i] - 2048.0f;
                    cal.mCentre[i] = (offset > -450.0f && offset < 450.0f) ? raw[i] : 2048.0f;
                }
            }

            // The sticks travel about 1400 to 1600 counts either way.
            const float range = 1400.0f;
            state.mLeftX = Clamp((raw[0] - cal.mCentre[0]) / range, -1.0f, 1.0f);
            state.mLeftY = Clamp((raw[1] - cal.mCentre[1]) / range, -1.0f, 1.0f);
            state.mRightX = Clamp((raw[2] - cal.mCentre[2]) / range, -1.0f, 1.0f);
            state.mRightY = Clamp((raw[3] - cal.mCentre[3]) / range, -1.0f, 1.0f);
            return true;
        }

        if (length >= 12 && r[0] == 0x3F)
        {
            uint32_t buttons = HatButtons(r[3]);
            buttons |= Bit(r[1], 0x01, ButtonB);
            buttons |= Bit(r[1], 0x02, ButtonA);
            buttons |= Bit(r[1], 0x04, ButtonY);
            buttons |= Bit(r[1], 0x08, ButtonX);
            buttons |= Bit(r[1], 0x10, ButtonL1);
            buttons |= Bit(r[1], 0x20, ButtonR1);
            buttons |= Bit(r[2], 0x01, ButtonSelect);
            buttons |= Bit(r[2], 0x02, ButtonStart);
            buttons |= Bit(r[2], 0x04, ButtonThumbL);
            buttons |= Bit(r[2], 0x08, ButtonThumbR);
            buttons |= Bit(r[2], 0x10, ButtonHome);
            state.mButtons = buttons;
            state.mLeftTrigger = (r[1] & 0x40) ? 1.0f : 0.0f;
            state.mRightTrigger = (r[1] & 0x80) ? 1.0f : 0.0f;

            float axes[4];
            for (int32_t i = 0; i < 4; ++i)
            {
                const float raw = float(uint16_t(r[4 + i * 2]) | (uint16_t(r[5 + i * 2]) << 8));
                axes[i] = Clamp((raw - 32768.0f) / 32767.0f, -1.0f, 1.0f);
            }
            state.mLeftX = axes[0];
            state.mLeftY = -axes[1];
            state.mRightX = axes[2];
            state.mRightY = -axes[3];
            return true;
        }

        return false;
    }

    // Xbox 360 wired pad: 20 bytes, first byte 0x00 and second 0x14 (its length).
    //   2   Up 0x01, Down 0x02, Left 0x04, Right 0x08, Start 0x10, Back 0x20, L stick 0x40, R stick 0x80
    //   3   LB 0x01, RB 0x02, Guide 0x04, A 0x10, B 0x20, X 0x40, Y 0x80
    //   4-5 LT and RT, 0 to 255
    //   6-13 sticks as four signed 16-bit numbers (LX LY RX RY), Y grows upward
    static bool ParseXbox360(const uint8_t* r, int32_t length, State& state)
    {
        if (length < 14 || r[0] != 0x00 || r[1] < 0x0E)
            return false;

        uint32_t buttons = 0;
        buttons |= Bit(r[2], 0x01, ButtonUp);
        buttons |= Bit(r[2], 0x02, ButtonDown);
        buttons |= Bit(r[2], 0x04, ButtonLeft);
        buttons |= Bit(r[2], 0x08, ButtonRight);
        buttons |= Bit(r[2], 0x10, ButtonStart);
        buttons |= Bit(r[2], 0x20, ButtonSelect);
        buttons |= Bit(r[2], 0x40, ButtonThumbL);
        buttons |= Bit(r[2], 0x80, ButtonThumbR);
        buttons |= Bit(r[3], 0x01, ButtonL1);
        buttons |= Bit(r[3], 0x02, ButtonR1);
        buttons |= Bit(r[3], 0x04, ButtonHome);
        buttons |= Bit(r[3], 0x10, ButtonA);
        buttons |= Bit(r[3], 0x20, ButtonB);
        buttons |= Bit(r[3], 0x40, ButtonX);
        buttons |= Bit(r[3], 0x80, ButtonY);
        state.mButtons = buttons;

        state.mLeftTrigger = float(r[4]) / 255.0f;
        state.mRightTrigger = float(r[5]) / 255.0f;
        state.mLeftX = StickWord(r + 6);
        state.mLeftY = StickWord(r + 8);
        state.mRightX = StickWord(r + 10);
        state.mRightY = StickWord(r + 12);
        return true;
    }

    // Xbox One / Series pad: button reports start with 0x20.
    //   4   Menu 0x04, View 0x08, A 0x10, B 0x20, X 0x40, Y 0x80
    //   5   Up 0x01, Down 0x02, Left 0x04, Right 0x08, LB 0x10, RB 0x20, L stick 0x40, R stick 0x80
    //   6-9 LT and RT as 16-bit numbers, 0 to 1023
    //   10-17 sticks as four signed 16-bit numbers (LX LY RX RY), Y grows upward
    // (The Guide button comes in its own 0x07 report, which is not needed here.)
    static bool ParseXboxOne(const uint8_t* r, int32_t length, State& state)
    {
        if (length < 18 || r[0] != 0x20)
            return false;

        uint32_t buttons = 0;
        buttons |= Bit(r[4], 0x04, ButtonStart);
        buttons |= Bit(r[4], 0x08, ButtonSelect);
        buttons |= Bit(r[4], 0x10, ButtonA);
        buttons |= Bit(r[4], 0x20, ButtonB);
        buttons |= Bit(r[4], 0x40, ButtonX);
        buttons |= Bit(r[4], 0x80, ButtonY);
        buttons |= Bit(r[5], 0x01, ButtonUp);
        buttons |= Bit(r[5], 0x02, ButtonDown);
        buttons |= Bit(r[5], 0x04, ButtonLeft);
        buttons |= Bit(r[5], 0x08, ButtonRight);
        buttons |= Bit(r[5], 0x10, ButtonL1);
        buttons |= Bit(r[5], 0x20, ButtonR1);
        buttons |= Bit(r[5], 0x40, ButtonThumbL);
        buttons |= Bit(r[5], 0x80, ButtonThumbR);
        state.mButtons = buttons;

        state.mLeftTrigger = Clamp(float(uint16_t(r[6]) | (uint16_t(r[7]) << 8)) / 1023.0f, 0.0f, 1.0f);
        state.mRightTrigger = Clamp(float(uint16_t(r[8]) | (uint16_t(r[9]) << 8)) / 1023.0f, 0.0f, 1.0f);
        state.mLeftX = StickWord(r + 10);
        state.mLeftY = StickWord(r + 12);
        state.mRightX = StickWord(r + 14);
        state.mRightY = StickWord(r + 16);
        return true;
    }

    bool Parse(Kind kind, const uint8_t* report, int32_t length, State& state, Calibration* calibration)
    {
        if (report == nullptr || length <= 0)
            return false;

        State parsed;
        bool ok = false;
        switch (kind)
        {
        case KindDualShock4: ok = ParseDualShock4(report, length, parsed); break;
        case KindDualSense: ok = ParseDualSense(report, length, parsed); break;
        case KindDualShock3: ok = ParseDualShock3(report, length, parsed); break;
        case KindSwitchPro: ok = ParseSwitchPro(report, length, parsed, calibration); break;
        case KindXbox360: ok = ParseXbox360(report, length, parsed); break;
        case KindXboxOne: ok = ParseXboxOne(report, length, parsed); break;
        default: break;
        }

        if (ok)
            state = parsed;
        return ok;
    }
}
