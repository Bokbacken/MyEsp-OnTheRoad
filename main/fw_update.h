// fw_update.h - checks GitHub Releases for a newer firmware for this board and offers to install it.
//
// On the configured schedule (manual only, daily, weekly or monthly; checked after Wi-Fi connects) update.json from the
// latest published release is fetched. After a scheduled check that finds nothing the device restarts while idle.
// A newer version for this board raises a prompt; installing streams the release OTA asset through
// MyOta (progress overlay = UiOta). Nothing is installed without the user's confirmation.
#pragma once

#include "lvgl.h"

namespace FwUpdate {

// True on boards with a published release asset.
bool supported();

// True while an update check or install is running.
bool busy();

// Starts a check now (also when the startup check is off); a newer version raises the install prompt.
// Returns false when unsupported or a check/install is already running.
bool checkNow();

// Shows the state of the latest check in "label" (kept up to date until the label is deleted).
void bindStatus(lv_obj_t *label);

// Starts the background check and the prompt timer. Call once from the UI task after the UI exists.
void begin();

}  // namespace FwUpdate
