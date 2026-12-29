// screenshot.h - double-click on the BOOT button saves the current screen as /sdcard/screenshots/shot_NNNN.bmp.
#pragma once

namespace Screenshot {

// Starts the button poll as an LVGL timer. Call with the display lock held; safe to call once per boot.
void begin();

}  // namespace Screenshot
