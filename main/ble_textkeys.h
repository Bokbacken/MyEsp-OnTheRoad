// ble_textkeys.h - paired BLE keyboard as a second input for every TextInput field (touch keyboard stays).
#pragma once

namespace BleTextKeys {

// Registers the TextInput hooks: a saved keyboard is reconnected while a text field is on screen. Call once after
// the display is up.
void init();

}  // namespace BleTextKeys
