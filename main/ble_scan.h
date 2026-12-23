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

// True when the scanned device looks like a mouse (appearance or name).
bool isMouse(int scanIndex);

}  // namespace BleScan

namespace BleHid {

// Called from the NimBLE host task. `usage` is the HID usage (modifiers arrive as 0xE0..0xE7), `mods` the modifier
// byte after the change.
using KeyFn = void (*)(uint8_t usage, uint8_t mods, bool down);
// Relative motion, wheel and button bits (bit 0 left, 1 right, 2 middle) per report.
using PointerFn = void (*)(int dx, int dy, int wheel, uint8_t buttons);

enum class State : uint8_t { Idle, Searching, Connecting, Pairing, Discovering, Ready, Failed };
enum class Kind : uint8_t { Keyboard, Mouse };

// Connects to the scanned device `scanIndex`, pairs (bonding is kept in NVS) and remembers it as the keyboard / mouse.
esp_err_t pair(int scanIndex, KeyFn fn);
esp_err_t pairMouse(int scanIndex, PointerFn fn);

// Reconnects to the remembered device and keeps doing so until stop(). Needs no UI. Keyboard and mouse run side by side.
esp_err_t autoConnect(KeyFn fn);
esp_err_t autoConnectMouse(PointerFn fn);

void stop(Kind k = Kind::Keyboard);
State state(Kind k = Kind::Keyboard);

// Non-zero while the device must be told this 6-digit passkey (type it on the keyboard, then Enter).
uint32_t passkey(Kind k = Kind::Keyboard);
bool hasSaved(Kind k = Kind::Keyboard);

// Name and address (AA:BB:..) of the remembered device, for the device manager. False when none is saved.
bool savedInfo(Kind k, char *name, size_t nameCap, char *addr, size_t addrCap);

// Mouse sensitivity in percent (10..400, default 100), kept in NVS.
int sensitivity();
void setSensitivity(int pct);

// Forgets the remembered device: disconnects, deletes its bond and its NVS entry.
void forget(Kind k);

}  // namespace BleHid