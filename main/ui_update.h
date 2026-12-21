// ui_update.h - "update mode": a lean boot with only Wi-Fi, the web server and OTA upload running.
#pragma once
#include "lvgl.h"

namespace UiUpdate {

// Screen shown in update mode (status, address, memory, exit button).
void show();

// Small button that reboots into update mode; call from normal-mode screens.
lv_obj_t *addEntryButton(lv_obj_t *parent, lv_align_t align, int32_t x, int32_t y);

}  // namespace UiUpdate
