// ble_textkeys.cpp - see ble_textkeys.h.
#include "ble_textkeys.h"

#include "ble_hid_map.h"
#include "ble_scan.h"
#include "board_display.h"
#include "my_textinput.h"

namespace BleTextKeys {

namespace {

bool s_ours = false;   // This module started the link (Keen, Loom and Admin pairing manage their own)

// Runs on the NimBLE host task: take the LVGL lock for the widget update.
void onKey(uint8_t usage, uint8_t mods, bool down)
{
    if (!down) return;
    BleHidMap::XtKey k{};
    if (!BleHidMap::map(usage, mods & 0xEE, k) || !k.ascii) return;   // Ctrl combinations are not text
    if (!Display::lock(200)) return;
    if (k.ascii == 8) TextInput::feedKey(TextInput::HwKey::Backspace);
    else if (k.ascii == 13) TextInput::feedKey(TextInput::HwKey::Enter);
    else if (k.ascii == 27) TextInput::feedKey(TextInput::HwKey::Esc);
    else if (k.ascii >= 32 && k.ascii < 127) TextInput::feedKey(TextInput::HwKey::Char, k.ascii);
    Display::unlock();
}

void opened()
{
    if (s_ours || BleHid::state() != BleHid::State::Idle || !BleHid::hasSaved()) return;
    s_ours = BleHid::autoConnect(onKey) == ESP_OK;
}

void closed()
{
    if (!s_ours) return;
    s_ours = false;
    BleHid::stop();
}

}  // namespace

void init() { TextInput::setHardwareHooks(opened, closed); }

}  // namespace BleTextKeys