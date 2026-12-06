// Minimal BMP reader for Chip's Challenge tile sheets (uncompressed 4/8/24/32-bit, no ESP-IDF or LVGL).
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace Cc {

struct Bmp {
    const uint8_t *data = nullptr;   // Whole file (not copied)
    size_t size = 0;
    int w = 0, h = 0, bpp = 0;
    bool topDown = false;
    uint32_t pixelOffset = 0, stride = 0, paletteOffset = 0, paletteCount = 0;

    bool open(const uint8_t *file, size_t n);
    // Pixel as BGRA; false if outside the image. Pure magenta (FF00FF) gets alpha 0.
    bool pixel(int x, int y, uint8_t out[4]) const;
    // Copies tile `index` of a sheet with `columns` columns and square tiles of `tileSize` pixels into a
    // 32x32 BGRA image (nearest-neighbour). False if the tile is outside the sheet.
    bool tile(int index, int columns, int tileSize, uint8_t out[32 * 32 * 4]) const;
};

}  // namespace Cc
