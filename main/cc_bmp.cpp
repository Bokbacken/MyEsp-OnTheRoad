#include "cc_bmp.h"

namespace Cc {
namespace {

uint32_t le32(const uint8_t *p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }
uint16_t le16(const uint8_t *p) { return uint16_t(p[0] | p[1] << 8); }

}  // namespace

bool Bmp::open(const uint8_t *file, size_t n)
{
    *this = Bmp();
    if (!file || n < 54 || file[0] != 'B' || file[1] != 'M') return false;
    const uint32_t dib = le32(file + 14);
    if (dib < 40 || 14 + size_t(dib) > n) return false;
    const int32_t width = int32_t(le32(file + 18));
    int32_t height = int32_t(le32(file + 22));
    const int planes = le16(file + 26);
    const int bits = le16(file + 28);
    const uint32_t comp = le32(file + 30);
    if (planes != 1 || comp != 0) return false;
    if (bits != 4 && bits != 8 && bits != 24 && bits != 32) return false;
    topDown = height < 0;
    if (topDown) height = -height;
    if (width <= 0 || height <= 0 || width > 4096 || height > 4096) return false;
    w = width;
    h = height;
    bpp = bits;
    pixelOffset = le32(file + 10);
    stride = ((uint32_t(w) * uint32_t(bits) + 31) / 32) * 4;
    if (size_t(pixelOffset) + size_t(stride) * size_t(h) > n) return false;
    if (bits <= 8) {
        paletteOffset = 14 + dib;
        paletteCount = le32(file + 46);
        if (!paletteCount || paletteCount > (1u << bits)) paletteCount = 1u << bits;
        if (size_t(paletteOffset) + size_t(paletteCount) * 4 > n) return false;
    }
    data = file;
    size = n;
    return true;
}

bool Bmp::pixel(int x, int y, uint8_t out[4]) const
{
    if (!data || x < 0 || y < 0 || x >= w || y >= h) return false;
    const uint8_t *row = data + pixelOffset + size_t(stride) * size_t(topDown ? y : h - 1 - y);
    if (bpp == 24 || bpp == 32) {
        const uint8_t *p = row + size_t(x) * (bpp / 8);
        out[0] = p[0]; out[1] = p[1]; out[2] = p[2];
        out[3] = 255;
    } else {
        unsigned idx = bpp == 8 ? row[x] : ((x & 1) ? (row[x / 2] & 15) : (row[x / 2] >> 4));
        if (idx >= paletteCount) idx = 0;
        const uint8_t *p = data + paletteOffset + size_t(idx) * 4;
        out[0] = p[0]; out[1] = p[1]; out[2] = p[2];
        out[3] = 255;
    }
    if (out[0] == 255 && out[1] == 0 && out[2] == 255) out[3] = 0;
    return true;
}

bool Bmp::tile(int index, int columns, int tileSize, uint8_t out[32 * 32 * 4]) const
{
    if (!data || index < 0 || columns <= 0 || tileSize <= 0) return false;
    const int tx = (index % columns) * tileSize;
    const int ty = (index / columns) * tileSize;
    if (tx + tileSize > w || ty + tileSize > h) return false;
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x)
            if (!pixel(tx + x * tileSize / 32, ty + y * tileSize / 32, out + (y * 32 + x) * 4)) return false;
    return true;
}

}  // namespace Cc
