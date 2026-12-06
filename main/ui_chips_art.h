// ui_chips_art.h - drawing of the Chip's Challenge board: own procedural sprites, optionally replaced by
// 32x32 PNG files from a tileset folder on the SD card (<folder>/XX.png, XX = two hex digits of the tile code).
#pragma once
#include <stdint.h>
#include "cc_game.h"
#include "lvgl.h"

namespace ChipsArt {

// Loads the artwork overrides found in `dir` (nullptr or a folder without PNGs = built-in sprites only).
void useTileset(const char *dir);
// Frees decoded override images.
void release();

// A map cell: terrain/item first, then call drawBlock/drawCreature/drawChip on top where needed.
void drawTile(lv_layer_t *layer, int x, int y, int s, uint8_t tile);
void drawBlock(lv_layer_t *layer, int x, int y, int s);
void drawCreature(lv_layer_t *layer, int x, int y, int s, uint8_t tile);
void drawChip(lv_layer_t *layer, int x, int y, int s, Cc::Dir facing, Cc::Death death);

}  // namespace ChipsArt
