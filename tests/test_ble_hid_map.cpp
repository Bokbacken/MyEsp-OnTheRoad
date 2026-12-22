// Host test for the BLE HID -> XT scancode mapper. Build: g++ -std=c++17 -I main tests/test_ble_hid_map.cpp
#include <stdio.h>
#include "ble_hid_map.h"

static int fails = 0;
static void expect(bool ok, const char *what)
{
    if (!ok) {
        printf("FAIL %s\n", what);
        fails++;
    }
}

int main()
{
    BleHidMap::XtKey k{};
    expect(BleHidMap::map(0x04, 0, k) && k.scancode == 0x1E && k.ascii == 'a', "a");
    expect(BleHidMap::map(0x04, 0x02, k) && k.scancode == 0x1E && k.ascii == 'A', "shift a");
    expect(BleHidMap::map(0x04, 0x01, k) && k.ascii == 1, "ctrl a");
    expect(BleHidMap::map(0x1D, 0, k) && k.scancode == 0x2C && k.ascii == 'z', "z");
    expect(BleHidMap::map(0x1E, 0, k) && k.scancode == 0x02 && k.ascii == '1', "1");
    expect(BleHidMap::map(0x27, 0, k) && k.scancode == 0x0B && k.ascii == '0', "0");
    expect(BleHidMap::map(0x1F, 0x20, k) && k.ascii == '@', "shift 2");
    expect(BleHidMap::map(0x28, 0, k) && k.scancode == 0x1C && k.ascii == 13, "enter");
    expect(BleHidMap::map(0x29, 0, k) && k.scancode == 0x01 && k.ascii == 27, "esc");
    expect(BleHidMap::map(0x2C, 0, k) && k.scancode == 0x39 && k.ascii == ' ', "space");
    expect(BleHidMap::map(0x52, 0, k) && k.scancode == 0x48 && k.ascii == 0, "up");
    expect(BleHidMap::map(0x3A, 0, k) && k.scancode == 0x3B, "f1");
    expect(BleHidMap::map(0x43, 0, k) && k.scancode == 0x44, "f10");
    expect(BleHidMap::map(0x38, 0x02, k) && k.ascii == '?', "shift /");
    expect(!BleHidMap::map(0x70, 0, k), "unknown usage");
    uint8_t sc = 0;
    expect(BleHidMap::modifierScancode(0xE1, sc) && sc == 0x2A, "lshift");
    expect(BleHidMap::modifierScancode(0xE4, sc) && sc == 0x1D, "rctrl");
    expect(!BleHidMap::modifierScancode(0xE3, sc), "gui");
    expect(BleHidMap::sdlSym(0x04) == 'a' && BleHidMap::sdlSym(0x52) == 273 && BleHidMap::sdlSym(0xE0) == 306 &&
               BleHidMap::sdlSym(0x3A) == 282 && BleHidMap::sdlSym(0x70) == 0,
           "sdl sym");
    printf(fails ? "%d failure(s)\n" : "all ok\n", fails);
    return fails != 0;
}
