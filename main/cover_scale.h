// cover_scale.h - area-average downscale of a straight-alpha BGRA image into a square box, keeping the aspect ratio
// (the unused border stays transparent). Header-only and LVGL-free so it can be tested on the host.
#pragma once
#include <stdint.h>
#include <string.h>

namespace CoverScale {

// src: w*h BGRA (stride bytes per row). dst: box*box BGRA, fully written. Upscaling is not done: a small image is
// centred at its own size.
inline void fitBox(const uint8_t *src, int w, int h, int stride, uint8_t *dst, int box)
{
    memset(dst, 0, size_t(box) * box * 4);
    if (!src || w < 1 || h < 1 || box < 1) return;
    int dw = w, dh = h;
    if (w > box || h > box) {
        if (w >= h) { dw = box; dh = (h * box + w / 2) / w; }
        else { dh = box; dw = (w * box + h / 2) / h; }
    }
    if (dw < 1) dw = 1;
    if (dh < 1) dh = 1;
    const int ox = (box - dw) / 2, oy = (box - dh) / 2;
    for (int y = 0; y < dh; ++y) {
        const int y0 = int(int64_t(y) * h / dh);
        int y1 = int(int64_t(y + 1) * h / dh);
        if (y1 <= y0) y1 = y0 + 1;
        for (int x = 0; x < dw; ++x) {
            const int x0 = int(int64_t(x) * w / dw);
            int x1 = int(int64_t(x + 1) * w / dw);
            if (x1 <= x0) x1 = x0 + 1;
            uint32_t b = 0, g = 0, r = 0, a = 0, n = 0;
            for (int sy = y0; sy < y1; ++sy) {
                const uint8_t *p = src + size_t(sy) * stride + size_t(x0) * 4;
                for (int sx = x0; sx < x1; ++sx, p += 4) {
                    b += p[0] * p[3]; g += p[1] * p[3]; r += p[2] * p[3]; a += p[3];
                    ++n;
                }
            }
            uint8_t *d = dst + (size_t(oy + y) * box + (ox + x)) * 4;
            if (a) { d[0] = uint8_t(b / a); d[1] = uint8_t(g / a); d[2] = uint8_t(r / a); d[3] = uint8_t(a / n); }
        }
    }
}

}  // namespace CoverScale
