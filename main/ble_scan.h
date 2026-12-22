// ble_scan.h - NimBLE host over the ESP-Hosted C6 controller: HID device scan, keyboard pairing and key input.
#pragma once
#include <stddef.h>
#include "esp_err.h"

namespace BleScan {

// Starts the BT stack on first use, then scans for `durationMs`. Returns quickly; poll done().
esp_err_t start(unsigned durationMs);

// True once the scan has finished (or failed to start).
bool done();

// Text summary of the finished scan: one line per device, HID devices first. Returns the line count.
int summary(char *out, size_t cap);

// The n-th HID device of the finished scan (0-based). Returns its scan index, or -1; copies its name to `name`.
int hidDevice(int n, char *name, size_t cap);

}  // namespace BleScan

namespace BleHid {

// Called from the NimBLE host task. `usage` is the HID usage (modifiers arrive as 0xE0..0xE7), `mods` the modifier
// byte after the change.
using KeyFn = void (*)(uint8_t usage, uint8_t mods, bool down);

enum class State : uint8_t { Idle, Searching, Connecting, Pairing, Discovering, Ready, Failed };

// Connects to the scanned device `scanIndex`, pairs (bonding is kept in NVS) and remembers it as the keyboard.
esp_err_t pair(int scanIndex, KeyFn fn);

// Reconnects to the remembered keyboard and keeps doing so until stop(). Needs no UI.
esp_err_t autoConnect(KeyFn fn);

void stop();
State state();

// Non-zero while the keyboard must be told this 6-digit passkey (type it on the keyboard, then Enter).
uint32_t passkey();
bool hasSaved();

}  // namespace BleHid
