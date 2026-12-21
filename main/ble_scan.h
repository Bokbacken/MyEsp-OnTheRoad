// ble_scan.h - BLE step B: NimBLE host over the ESP-Hosted C6 controller, used for a HID device scan.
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

}  // namespace BleScan
