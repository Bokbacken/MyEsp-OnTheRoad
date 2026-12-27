// ui_library.h - menu entries and game lists for the SD card game library (docs/GAME_LIBRARY.md).
#pragma once

#include "lvgl.h"

namespace UiLibrary {
// Adds one card per visible category to a vertical menu list. `back` reopens the menu a category list returns to.
void addCategoryCards(lv_obj_t *list, void (*back)());
}  // namespace UiLibrary
