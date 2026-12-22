// ble_hid_map.h - USB/BLE HID keyboard usage -> XT (set 1) scancode and ASCII, US layout. Host-testable.
#pragma once
#include <stdint.h>

namespace BleHidMap {

struct XtKey {
    uint8_t scancode;
    uint8_t ascii;
};

// Letters a..z (usage 0x04..0x1D) in XT scancodes.
constexpr uint8_t kLetterSc[26] = {0x1E, 0x30, 0x2E, 0x20, 0x12, 0x21, 0x22, 0x23, 0x17, 0x24, 0x25, 0x26, 0x32,
                                   0x31, 0x18, 0x19, 0x10, 0x13, 0x1F, 0x14, 0x16, 0x2F, 0x11, 0x2D, 0x15, 0x2C};
// Keys 0x2D..0x38: - = [ ] \ (non-US #) ; ' ` , . /
constexpr uint8_t kPunctSc[12] = {0x0C, 0x0D, 0x1A, 0x1B, 0x2B, 0x2B, 0x27, 0x28, 0x29, 0x33, 0x34, 0x35};
constexpr char kPunct[12] = {'-', '=', '[', ']', '\\', '\\', ';', '\'', '`', ',', '.', '/'};
constexpr char kPunctShift[12] = {'_', '+', '{', '}', '|', '|', ':', '"', '~', '<', '>', '?'};
constexpr char kDigitShift[10] = {'!', '@', '#', '$', '%', '^', '&', '*', '(', ')'};

// Modifier usages 0xE0..0xE7 (LCtrl, LShift, LAlt, LGui, RCtrl, RShift, RAlt, RGui); Gui keys map to nothing.
inline bool modifierScancode(uint8_t usage, uint8_t &sc)
{
    static const uint8_t kMod[8] = {0x1D, 0x2A, 0x38, 0, 0x1D, 0x36, 0x38, 0};
    if (usage < 0xE0 || usage > 0xE7 || !kMod[usage - 0xE0]) return false;
    sc = kMod[usage - 0xE0];
    return true;
}

// `mods` is the HID modifier byte at the time of the key event.
inline bool map(uint8_t usage, uint8_t mods, XtKey &out)
{
    const bool shift = (mods & 0x22) != 0;
    const bool ctrl = (mods & 0x11) != 0;
    out = {0, 0};
    if (usage >= 0x04 && usage <= 0x1D) {
        const uint8_t i = usage - 0x04;
        out.scancode = kLetterSc[i];
        out.ascii = ctrl ? uint8_t(i + 1) : uint8_t((shift ? 'A' : 'a') + i);
        return true;
    }
    if (usage >= 0x1E && usage <= 0x27) {
        const uint8_t i = usage - 0x1E;   // 1..9, 0
        out.scancode = uint8_t(0x02 + i);
        out.ascii = shift ? uint8_t(kDigitShift[i]) : uint8_t(i == 9 ? '0' : '1' + i);
        return true;
    }
    if (usage >= 0x2D && usage <= 0x38) {
        const uint8_t i = usage - 0x2D;
        out.scancode = kPunctSc[i];
        out.ascii = uint8_t(shift ? kPunctShift[i] : kPunct[i]);
        return true;
    }
    if (usage >= 0x3A && usage <= 0x43) {   // F1..F10
        out.scancode = uint8_t(0x3B + (usage - 0x3A));
        return true;
    }
    if (usage >= 0x59 && usage <= 0x61) {   // keypad 1..9 as navigation keys
        static const uint8_t kPad[9] = {0x4F, 0x50, 0x51, 0x4B, 0x4C, 0x4D, 0x47, 0x48, 0x49};
        out.scancode = kPad[usage - 0x59];
        return true;
    }
    switch (usage) {
    case 0x28: case 0x58: out = {0x1C, 13}; return true;
    case 0x29: out = {0x01, 27}; return true;
    case 0x2A: out = {0x0E, 8}; return true;
    case 0x2B: out = {0x0F, 9}; return true;
    case 0x2C: out = {0x39, ' '}; return true;
    case 0x44: out = {0x57, 0}; return true;
    case 0x45: out = {0x58, 0}; return true;
    case 0x49: out = {0x52, 0}; return true;
    case 0x4A: out = {0x47, 0}; return true;
    case 0x4B: out = {0x49, 0}; return true;
    case 0x4C: out = {0x53, 0}; return true;
    case 0x4D: out = {0x4F, 0}; return true;
    case 0x4E: out = {0x51, 0}; return true;
    case 0x4F: out = {0x4D, 0}; return true;
    case 0x50: out = {0x4B, 0}; return true;
    case 0x51: out = {0x50, 0}; return true;
    case 0x52: out = {0x48, 0}; return true;
    case 0x54: out = {0x35, '/'}; return true;
    case 0x55: out = {0x37, '*'}; return true;
    case 0x56: out = {0x4A, '-'}; return true;
    case 0x57: out = {0x4E, '+'}; return true;
    case 0x62: out = {0x52, 0}; return true;
    case 0x63: out = {0x53, 0}; return true;
    default: return false;
    }
}

// SDL 1.2 key symbol for a HID usage (0 = unmapped). Letters/digits/punctuation are the lower-case ASCII code.
inline int sdlSym(uint8_t usage)
{
    if (usage >= 0x04 && usage <= 0x1D) return 'a' + (usage - 0x04);
    if (usage >= 0x1E && usage <= 0x26) return '1' + (usage - 0x1E);
    if (usage == 0x27) return '0';
    if (usage >= 0x2D && usage <= 0x38) return kPunct[usage - 0x2D];
    if (usage >= 0x3A && usage <= 0x45) return 282 + (usage - 0x3A);   // F1..F12
    if (usage >= 0xE0 && usage <= 0xE7) {
        static const int kMod[8] = {306, 304, 308, 0, 305, 303, 307, 0};
        return kMod[usage - 0xE0];
    }
    switch (usage) {
    case 0x28: case 0x58: return 13;
    case 0x29: return 27;
    case 0x2A: return 8;
    case 0x2B: return 9;
    case 0x2C: return 32;
    case 0x49: return 277;
    case 0x4A: return 278;
    case 0x4B: return 280;
    case 0x4C: return 127;
    case 0x4D: return 279;
    case 0x4E: return 281;
    case 0x4F: return 275;
    case 0x50: return 276;
    case 0x51: return 274;
    case 0x52: return 273;
    default: return 0;
    }
}

}  // namespace BleHidMap
