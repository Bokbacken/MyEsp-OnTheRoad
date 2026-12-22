// ui_update.h - "update mode": a lean boot with only Wi-Fi, the web server and OTA upload running.
#pragma once
#include "lvgl.h"

namespace UiUpdate {

// Screen shown in update mode (status, address, memory, exit button).
void show();

// Full-width button that reboots into update mode; used on the Administration page.
lv_obj_t *addEntryButton(lv_obj_t *parent);

}  // namespace UiUpdate
