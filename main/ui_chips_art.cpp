#include "ui_chips_art.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "adv_resource_art.h"
#include "board_sd.h"
#include "cc_bmp.h"
#include "esp_heap_caps.h"
#include "my_theme.h"
#if __has_include("esp_attr.h")
#include "esp_attr.h"
#endif
#ifndef EXT_RAM_BSS_ATTR
#define EXT_RAM_BSS_ATTR
#endif

namespace ChipsArt {
namespace {

constexpr int TILE_CODES = 0x70;

struct Override {
    Adv::ResourceArt *art = nullptr;
    uint8_t *scaled = nullptr;
    int size = 0;
    lv_image_dsc_t dsc{};
};
EXT_RAM_BSS_ATTR Override s_ov[TILE_CODES];
bool s_anyOverride = false;

void freeOverrides()
{
    for (auto &o : s_ov) {
        heap_caps_free(o.art);
        heap_caps_free(o.scaled);
        o = Override{};
    }
    s_anyOverride = false;
}

void *psram(size_t n)
{
    return heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
}

bool loadOverride(const char *dir, int code)
{
    char path[200];
    if (snprintf(path, sizeof(path), "%s/%02X.png", dir, code) >= int(sizeof(path))) return false;
    auto *data = static_cast<uint8_t *>(psram(16385));
    if (!data) return false;
    size_t size = 0;
    FILE *f = fopen(path, "rb");
    if (f) {
        size = fread(data, 1, 16385, f);
        fclose(f);
    }
    auto *art = static_cast<Adv::ResourceArt *>(psram(sizeof(Adv::ResourceArt)));
    bool ok = false;
    if (art && size && size <= 16384) {
        art->ready = false;
        ok = Adv::decodeResourcePng(data, size, *art) && art->ready;
    }
    heap_caps_free(data);
    if (!ok) {
        heap_caps_free(art);
        return false;
    }
    s_ov[code].art = art;
    return true;
}

// Fills the codes that have no PNG from <dir>/tiles.bmp (one sheet, tile index = DAT code, row-major).
// Optional <dir>/tileset.txt lines: size=<tile px>, columns=<n> (default 16 columns, size = width / columns).
void loadSheet(const char *dir)
{
    char path[200];
    if (snprintf(path, sizeof(path), "%s/tiles.bmp", dir) >= int(sizeof(path))) return;
    FILE *f = fopen(path, "rb");
    if (!f) return;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    constexpr long MAX_BMP = 2 * 1024 * 1024;
    auto *data = n > 54 && n <= MAX_BMP ? static_cast<uint8_t *>(psram(size_t(n))) : nullptr;
    const bool read = data && fread(data, 1, size_t(n), f) == size_t(n);
    fclose(f);
    Cc::Bmp bmp;
    if (read && bmp.open(data, size_t(n))) {
        int columns = 16, size = 0;
        if (snprintf(path, sizeof(path), "%s/tileset.txt", dir) < int(sizeof(path))) {
            if (FILE *t = fopen(path, "r")) {
                char line[64];
                while (fgets(line, sizeof(line), t)) {
                    int v;
                    if (sscanf(line, " size = %d", &v) == 1) size = v;
                    else if (sscanf(line, " columns = %d", &v) == 1) columns = v;
                }
                fclose(t);
            }
        }
        if (columns < 1 || columns > 64) columns = 16;
        if (size < 1) size = bmp.w / columns;
        for (int code = 0; code < TILE_CODES; ++code) {
            if (s_ov[code].art) continue;
            auto *art = static_cast<Adv::ResourceArt *>(psram(sizeof(Adv::ResourceArt)));
            if (!art) break;
            if (!bmp.tile(code, columns, size, art->bgra)) { heap_caps_free(art); continue; }
            art->ready = true;
            s_ov[code].art = art;
            s_anyOverride = true;
        }
    }
    heap_caps_free(data);
}

// Nearest-neighbour copy of the decoded 32x32 image at the current tile size.
bool prepareScaled(Override &o, int s)
{
    if (o.scaled && o.size == s) return true;
    heap_caps_free(o.scaled);
    o.scaled = static_cast<uint8_t *>(psram(size_t(s) * s * 4));
    o.size = 0;
    if (!o.scaled) return false;
    for (int y = 0; y < s; ++y)
        for (int x = 0; x < s; ++x)
            memcpy(o.scaled + (size_t(y) * s + x) * 4, o.art->bgra + ((y * 32 / s) * 32 + (x * 32 / s)) * 4, 4);
    o.size = s;
    memset(&o.dsc, 0, sizeof(o.dsc));
    o.dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
    o.dsc.header.cf = LV_COLOR_FORMAT_ARGB8888;
    o.dsc.header.w = uint32_t(s);
    o.dsc.header.h = uint32_t(s);
    o.dsc.header.stride = uint32_t(s) * 4;
    o.dsc.data = o.scaled;
    o.dsc.data_size = uint32_t(s) * s * 4;
    return true;
}

bool drawOverride(lv_layer_t *layer, int x, int y, int s, int code)
{
    if (code < 0 || code >= TILE_CODES || !s_ov[code].art || !prepareScaled(s_ov[code], s)) return false;
    lv_draw_image_dsc_t d;
    lv_draw_image_dsc_init(&d);
    d.src = &s_ov[code].dsc;
    lv_area_t a{x, y, x + s - 1, y + s - 1};
    lv_draw_image(layer, &d, &a);
    return true;
}

// Drawing on a 32x32 grid scaled to the tile size.
struct Pen {
    lv_layer_t *layer;
    int x0, y0, s;

    int X(int u) const { return x0 + u * s / 32; }
    int Y(int v) const { return y0 + v * s / 32; }

    void R(int u, int v, int w, int h, uint32_t color, int radius = 0, int border = 0, uint32_t borderColor = 0) const
    {
        const int px = X(u), py = Y(v), pw = X(u + w) - px, ph = Y(v + h) - py;
        if (pw <= 0 || ph <= 0) return;
        lv_draw_rect_dsc_t d;
        lv_draw_rect_dsc_init(&d);
        d.bg_color = Theme::c(color);
        d.bg_opa = LV_OPA_COVER;
        d.radius = radius * s / 32;
        if (border) {
            d.border_width = border;
            d.border_color = Theme::c(borderColor);
            d.border_opa = LV_OPA_COVER;
        }
        lv_area_t a{px, py, px + pw - 1, py + ph - 1};
        lv_draw_rect(layer, &d, &a);
    }
    void C(int cu, int cv, int r, uint32_t color, int border = 0, uint32_t borderColor = 0) const
    {
        R(cu - r, cv - r, 2 * r, 2 * r, color, r + 1, border, borderColor);
    }
    void T(int u1, int v1, int u2, int v2, int u3, int v3, uint32_t color) const
    {
        lv_draw_triangle_dsc_t d;
        lv_draw_triangle_dsc_init(&d);
        d.color = Theme::c(color);
        d.opa = LV_OPA_COVER;
        d.p[0].x = X(u1); d.p[0].y = Y(v1);
        d.p[1].x = X(u2); d.p[1].y = Y(v2);
        d.p[2].x = X(u3); d.p[2].y = Y(v3);
        lv_draw_triangle(layer, &d);
    }
    void L(int u1, int v1, int u2, int v2, int width, uint32_t color) const
    {
        lv_draw_line_dsc_t d;
        lv_draw_line_dsc_init(&d);
        d.color = Theme::c(color);
        d.width = LV_MAX(1, width * s / 32);
        d.opa = LV_OPA_COVER;
        d.round_start = d.round_end = 1;
        d.p1.x = X(u1); d.p1.y = Y(v1);
        d.p2.x = X(u2); d.p2.y = Y(v2);
        lv_draw_line(layer, &d);
    }
    void Txt(const char *str, uint32_t color) const
    {
        lv_draw_label_dsc_t t;
        lv_draw_label_dsc_init(&t);
        t.font = &my_font_14;
        t.color = Theme::c(color);
        t.align = LV_TEXT_ALIGN_CENTER;
        t.text = str;
        lv_area_t a{x0, y0 + (s - my_font_14.line_height) / 2, x0 + s - 1, y0 + s};
        lv_draw_label(layer, &t, &a);
    }
};

constexpr uint32_t FLOOR = 0xC7C2B6, FLOOR_EDGE = 0xA9A498;
const uint32_t KEY_COLOR[4] = {0x2F6FE4, 0xE03A3A, 0x2EB85C, 0xE6C229};   // Blue, red, green, yellow

// Unit step for N, W, S, E.
const int DX[4] = {0, -1, 0, 1}, DY[4] = {-1, 0, 1, 0};

void floorTile(const Pen &p)
{
    p.R(0, 0, 32, 32, FLOOR_EDGE);
    p.R(1, 1, 31, 31, FLOOR);
}

void arrow(const Pen &p, int dir, int cx, int cy, int len, uint32_t color)
{
    const int dx = DX[dir], dy = DY[dir];
    const int tipU = cx + dx * len, tipV = cy + dy * len;
    const int baseU = cx - dx * len / 2, baseV = cy - dy * len / 2;
    const int px = -dy * len, py = dx * len;   // Perpendicular
    p.L(cx - dx * len, cy - dy * len, baseU, baseV, 4, color);
    p.T(tipU, tipV, baseU + px, baseV + py, baseU - px, baseV - py, color);
}

void speckles(const Pen &p, uint32_t dark, uint32_t light)
{
    static const int8_t pts[][2] = {{4, 5}, {12, 3}, {22, 6}, {28, 12}, {8, 14}, {18, 16}, {26, 22},
                                    {5, 24}, {14, 27}, {21, 28}, {10, 21}, {29, 4}};
    for (unsigned i = 0; i < sizeof(pts) / sizeof(pts[0]); ++i) p.R(pts[i][0], pts[i][1], 3, 3, i & 1 ? light : dark, 1);
}

void wall(const Pen &p)
{
    p.R(0, 0, 32, 32, 0x5F6773);
    for (int row = 0; row < 4; ++row) {
        const int v = row * 8;
        p.R(0, v + 1, 32, 6, 0x8E96A3, 1);
        p.R(0, v + 1, 32, 1, 0xB4BBC6);
        if (row & 1) { p.R(8, v, 1, 8, 0x5F6773); p.R(24, v, 1, 8, 0x5F6773); }
        else p.R(16, v, 1, 8, 0x5F6773);
    }
}

void drawFlames(const Pen &p)
{
    p.R(0, 0, 32, 32, 0x4A1D0F);
    p.T(16, 1, 29, 31, 3, 31, 0xE8561A);
    p.T(6, 10, 14, 31, 1, 31, 0xE8561A);
    p.T(26, 10, 31, 31, 18, 31, 0xE8561A);
    p.T(16, 9, 25, 31, 7, 31, 0xFFA630);
    p.T(16, 17, 22, 31, 10, 31, 0xFFE066);
    p.C(16, 28, 3, 0xFFF4B0);
}

void drawIce(const Pen &p, int corner)
{
    p.R(0, 0, 32, 32, 0xA9DDF2);
    p.R(1, 1, 30, 30, 0xC9EEFA);
    p.L(5, 12, 13, 4, 2, 0xFFFFFF);
    p.L(14, 27, 27, 14, 2, 0xFFFFFF);
    p.L(20, 8, 26, 4, 2, 0xE8F8FF);
    if (corner >= 0) {   // Slope: the corner opposite the slide is a wall
        switch (corner) {
        case 0: p.T(0, 0, 18, 0, 0, 18, 0x5F6773); break;      // NW
        case 1: p.T(31, 0, 13, 0, 31, 18, 0x5F6773); break;    // NE
        case 2: p.T(31, 31, 13, 31, 31, 13, 0x5F6773); break;  // SE
        default: p.T(0, 31, 18, 31, 0, 13, 0x5F6773); break;   // SW
        }
    }
}

void drawBoots(const Pen &p, uint32_t color)
{
    p.R(11, 3, 11, 17, color, 2);
    p.R(11, 3, 11, 4, 0xFFFFFF, 1);
    p.R(11, 15, 19, 12, color, 4);
    p.R(11, 25, 19, 3, 0x2A2A2A, 1);
    p.R(13, 9, 3, 8, 0xFFFFFF, 1);
}

void drawKey(const Pen &p, uint32_t color)
{
    p.C(10, 16, 7, color, 1, 0x222222);
    p.C(10, 16, 3, FLOOR);
    p.R(16, 14, 14, 5, color, 1, 1, 0x222222);
    p.R(22, 19, 3, 6, color, 1);
    p.R(27, 19, 3, 5, color, 1);
}

void drawDoor(const Pen &p, uint32_t color)
{
    p.R(0, 0, 32, 32, 0x3A3F47);
    p.R(2, 2, 28, 28, color, 3, 1, 0x222222);
    p.R(6, 6, 20, 20, color, 2, 1, 0x222222);
    p.C(16, 14, 4, 0x151515);
    p.R(15, 15, 3, 9, 0x151515);
}

void drawSocket(const Pen &p)
{
    p.R(0, 0, 32, 32, 0x3A3F47);
    p.C(16, 16, 14, 0xE6C229);
    p.C(16, 16, 11, 0x3A3F47);
    p.R(10, 10, 12, 12, 0x20252B, 2);
    for (int i = 0; i < 3; ++i) {
        p.R(7, 11 + i * 4, 3, 2, 0xE6C229);
        p.R(22, 11 + i * 4, 3, 2, 0xE6C229);
    }
}

void drawBomb(const Pen &p)
{
    p.C(15, 19, 11, 0x1B1B1F);
    p.C(11, 15, 3, 0x70707A);
    p.R(18, 5, 4, 6, 0x777777, 1);
    p.L(21, 5, 26, 2, 2, 0xB08040);
    p.T(26, 0, 29, 5, 23, 4, 0xFFC247);
    p.T(26, 2, 28, 4, 25, 4, 0xE8561A);
}

void drawTeleport(const Pen &p)
{
    p.R(0, 0, 32, 32, 0x241A55);
    p.C(16, 16, 14, 0x6A3FD0);
    p.C(16, 16, 11, 0xA58BFF);
    p.C(16, 16, 8, 0x2B1B66);
    p.C(16, 16, 4, 0xE8E0FF);
}

void drawExit(const Pen &p)
{
    p.R(0, 0, 32, 32, 0x08150C);
    p.C(16, 16, 15, 0x2EE06A);
    p.C(16, 16, 12, 0x0B3D1F);
    p.C(16, 16, 9, 0x2EE06A);
    p.C(16, 16, 6, 0x0B3D1F);
    p.C(16, 16, 3, 0xE8FFF0);
}

void drawButton(const Pen &p, uint32_t color)
{
    p.R(2, 2, 28, 28, 0x6B7480, 4);
    p.C(16, 16, 11, 0x20252B);
    p.C(16, 15, 9, color);
    p.C(13, 12, 3, 0xFFFFFF);
}

void drawThief(const Pen &p)
{
    p.R(0, 0, 32, 32, 0x2A2A33);
    p.C(16, 10, 6, 0x1A1A1F, 1, 0x555566);
    p.R(11, 8, 10, 4, 0xE8D8B0, 1);
    p.R(8, 16, 16, 14, 0x1A1A1F, 5, 1, 0x555566);
    p.R(21, 20, 7, 8, 0xE6C229, 2);
}

void drawHint(const Pen &p)
{
    p.C(16, 16, 13, 0x2F6FE4, 2, 0xFFFFFF);
    p.Txt("?", 0xFFFFFF);
}

void drawForce(const Pen &p, int dir)
{
    p.R(0, 0, 32, 32, 0x1E6E5A);
    p.R(1, 1, 30, 30, 0x2B8A72);
    if (dir < 0) {
        for (int d = 0; d < 4; ++d) arrow(p, d, 16 + DX[d] * 8, 16 + DY[d] * 8, 5, 0xD8FFE8);
        return;
    }
    arrow(p, dir, 16 - DX[dir] * 6, 16 - DY[dir] * 6, 7, 0xD8FFE8);
    arrow(p, dir, 16 + DX[dir] * 7, 16 + DY[dir] * 7, 7, 0xD8FFE8);
}

void drawThinWall(const Pen &p, int side)   // 0 N, 1 W, 2 S, 3 E
{
    const int t = 5;
    switch (side) {
    case 0: p.R(0, 0, 32, t, 0x6A7480); p.R(0, 0, 32, 2, 0xB4BBC6); break;
    case 1: p.R(0, 0, t, 32, 0x6A7480); p.R(0, 0, 2, 32, 0xB4BBC6); break;
    case 2: p.R(0, 32 - t, 32, t, 0x6A7480); p.R(0, 32 - 2, 32, 2, 0x4A525C); break;
    default: p.R(32 - t, 0, t, 32, 0x6A7480); p.R(32 - 2, 0, 2, 32, 0x4A525C); break;
    }
}

void drawSpecial(const Pen &p, uint8_t t)
{
    switch (t) {
    case 0x01: case 0x36: case 0x37: case 0x38: wall(p); break;
    case 0x02:
        p.R(7, 7, 18, 18, 0x20252B, 3, 1, 0x555B66);
        for (int i = 0; i < 4; ++i) { p.R(3, 9 + i * 4, 4, 2, 0xE6C229); p.R(25, 9 + i * 4, 4, 2, 0xE6C229); }
        p.C(12, 12, 2, 0x555B66);
        break;
    case 0x03:
        p.R(0, 0, 32, 32, 0x1F5FBF);
        for (int row = 0; row < 3; ++row) {
            const int off = row & 1 ? 6 : 0;
            p.R(2 + off, 6 + row * 9, 10, 3, 0x7FBFF8, 1);
            p.R(18 + off - 6 * (row & 1), 6 + row * 9, 10, 3, 0x7FBFF8, 1);
        }
        break;
    case 0x04: drawFlames(p); break;
    case 0x06: floorTile(p); drawThinWall(p, 0); break;
    case 0x07: floorTile(p); drawThinWall(p, 1); break;
    case 0x08: floorTile(p); drawThinWall(p, 2); break;
    case 0x09: floorTile(p); drawThinWall(p, 3); break;
    case 0x30: floorTile(p); drawThinWall(p, 2); drawThinWall(p, 3); break;
    case 0x0B: p.R(0, 0, 32, 32, 0x8B5A2B); speckles(p, 0x5E3A18, 0xB88650); break;
    case 0x0C: drawIce(p, -1); break;
    case 0x1A: drawIce(p, 0); break;
    case 0x1B: drawIce(p, 1); break;
    case 0x1C: drawIce(p, 2); break;
    case 0x1D: drawIce(p, 3); break;
    case 0x0D: drawForce(p, 2); break;
    case 0x12: drawForce(p, 0); break;
    case 0x13: drawForce(p, 3); break;
    case 0x14: drawForce(p, 1); break;
    case 0x32: drawForce(p, -1); break;
    case 0x15: case 0x3A: case 0x3B: drawExit(p); break;
    case 0x16: case 0x17: case 0x18: case 0x19: drawDoor(p, KEY_COLOR[t - 0x16]); break;
    case 0x1E: case 0x1F:
        p.R(0, 0, 32, 32, 0x1F4FB0);
        p.R(2, 2, 28, 28, 0x3F7FE8, 2, 1, 0x7FB0FF);
        break;
    case 0x21: drawThief(p); break;
    case 0x22: drawSocket(p); break;
    case 0x23: drawButton(p, 0x2EB85C); break;
    case 0x24: drawButton(p, 0xE03A3A); break;
    case 0x27: drawButton(p, 0x8B5A2B); break;
    case 0x28: drawButton(p, 0x2F6FE4); break;
    case 0x25:
        p.R(0, 0, 32, 32, 0x1F6B3A);
        p.R(2, 2, 28, 28, 0x2D9A55, 2, 1, 0x7FE0A0);
        break;
    case 0x26:
        p.R(2, 2, 28, 28, 0x2D9A55, 3);
        p.R(5, 5, 22, 22, FLOOR, 2);
        break;
    case 0x29: drawTeleport(p); break;
    case 0x2A: drawBomb(p); break;
    case 0x2B:
        p.R(0, 0, 32, 32, 0x6B4A2A);
        for (int i = 0; i < 3; ++i) p.R(6 + i * 9, 3, 4, 26, 0x2A1A0C, 1);
        break;
    case 0x2D: p.R(0, 0, 32, 32, 0x8E8A80); speckles(p, 0x5E5A50, 0xBEB9AC); break;
    case 0x2E:
        p.R(2, 2, 28, 28, 0xE6C229, 3);
        p.R(5, 5, 22, 22, FLOOR, 2);
        break;
    case 0x2F: drawHint(p); break;
    case 0x31:
        p.R(0, 0, 32, 32, 0x4A515C);
        p.R(3, 3, 26, 26, 0x6B7480, 3, 1, 0x2A2F36);
        p.R(9, 9, 14, 14, 0x20120A, 2);
        p.L(11, 11, 21, 21, 3, 0xE03A3A);
        p.L(21, 11, 11, 21, 3, 0xE03A3A);
        break;
    case 0x64: case 0x65: case 0x66: case 0x67: drawKey(p, KEY_COLOR[t - 0x64]); break;
    case 0x68: drawBoots(p, 0x2F6FE4); break;
    case 0x69: drawBoots(p, 0xE8561A); break;
    case 0x6A: drawBoots(p, 0xBDE6F7); break;
    case 0x6B: drawBoots(p, 0x9A9AA5); break;
    default: break;   // Floor, hidden walls and anything unknown
    }
}

void eyes(const Pen &p, int dir, int cu, int cv, int spread, int r, uint32_t white = 0xFFFFFF)
{
    const int fu = cu + DX[dir] * 5, fv = cv + DY[dir] * 5;
    const int su = -DY[dir] * spread, sv = DX[dir] * spread;
    p.C(fu + su, fv + sv, r, white);
    p.C(fu - su, fv - sv, r, white);
    p.C(fu + su + DX[dir], fv + sv + DY[dir], 1, 0x111111);
    p.C(fu - su + DX[dir], fv - sv + DY[dir], 1, 0x111111);
}

}  // namespace

void useTileset(const char *dir)
{
    freeOverrides();
    if (!dir || !dir[0]) return;
    BoardSd::Guard guard;
    for (int code = 0; code < TILE_CODES; ++code)
        if (loadOverride(dir, code)) s_anyOverride = true;
    loadSheet(dir);
}

void release()
{
    freeOverrides();
}

void drawTile(lv_layer_t *layer, int x, int y, int s, uint8_t t)
{
    const Pen p{layer, x, y, s};
    floorTile(p);
    if (s_anyOverride && drawOverride(layer, x, y, s, t)) return;
    drawSpecial(p, t);
}

void drawBlock(lv_layer_t *layer, int x, int y, int s)
{
    if (s_anyOverride && drawOverride(layer, x, y, s, 0x0A)) return;
    const Pen p{layer, x, y, s};
    p.R(1, 1, 30, 30, 0x5B4526, 3);
    p.R(2, 2, 28, 28, 0xA88556, 3);
    p.R(2, 2, 28, 3, 0xC9A674, 2);
    p.R(5, 6, 22, 21, 0x94723F, 2);
    p.C(6, 7, 1, 0x5B4526);
    p.C(26, 7, 1, 0x5B4526);
    p.C(6, 26, 1, 0x5B4526);
    p.C(26, 26, 1, 0x5B4526);
}

void drawCreature(lv_layer_t *layer, int x, int y, int s, uint8_t tile)
{
    if (s_anyOverride && drawOverride(layer, x, y, s, tile)) return;
    const Pen p{layer, x, y, s};
    const int dir = tile & 3;
    switch (tile & ~3) {
    case 0x40:   // Bug
        p.R(4, 9, 8, 14, 0xE88080, 3);
        p.R(20, 9, 8, 14, 0xE88080, 3);
        p.R(9, 5, 14, 22, 0xD03030, 7, 1, 0x7A1010);
        eyes(p, dir, 16, 14, 3, 2);
        break;
    case 0x44:   // Fireball
        p.T(16, 1, 27, 20, 5, 20, 0xE8561A);
        p.C(16, 19, 10, 0xFFA630);
        p.C(16, 20, 6, 0xFFE066);
        break;
    case 0x48:   // Ball
        p.C(16, 16, 12, 0xC03A8F, 1, 0x6A1A4C);
        p.C(12, 12, 4, 0xF0A0D8);
        break;
    case 0x4C: {   // Tank
        p.R(3, 4, 6, 24, 0x2A2A33, 2);
        p.R(23, 4, 6, 24, 0x2A2A33, 2);
        p.R(8, 6, 16, 20, 0x2F6FE4, 3, 1, 0x153A80);
        p.C(16, 16, 5, 0x1F4FB0);
        p.L(16, 16, 16 + DX[dir] * 14, 16 + DY[dir] * 14, 5, 0x20252B);
        break;
    }
    case 0x50: {   // Glider
        const int px = -DY[dir], py = DX[dir];
        p.T(16 + DX[dir] * 13, 16 + DY[dir] * 13, 16 - DX[dir] * 10 + px * 12, 16 - DY[dir] * 10 + py * 12,
            16 - DX[dir] * 10 - px * 12, 16 - DY[dir] * 10 - py * 12, 0x3FC8E8);
        p.C(16, 16, 4, 0xE8FBFF);
        break;
    }
    case 0x54:   // Teeth
        p.C(16, 16, 12, 0xE06A8A, 1, 0x7A1A3A);
        p.R(8, 17, 16, 6, 0xFFFFFF, 2);
        for (int i = 0; i < 3; ++i) p.R(11 + i * 5, 17, 1, 6, 0xB0B0B0);
        eyes(p, dir, 16, 12, 4, 2);
        break;
    case 0x58:   // Walker
        for (int i = 0; i < 3; ++i) {
            p.L(4, 8 + i * 8, 14, 14 + i * 3, 2, 0x4A5560);
            p.L(28, 8 + i * 8, 18, 14 + i * 3, 2, 0x4A5560);
        }
        p.C(16, 16, 8, 0x7A8A5A, 1, 0x3A4A2A);
        eyes(p, dir, 16, 15, 3, 2);
        break;
    case 0x5C:   // Blob
        p.R(3, 7, 26, 22, 0x3FB85C, 10, 1, 0x1A6A30);
        p.C(11, 12, 3, 0x7FE09A);
        eyes(p, dir, 16, 17, 4, 2);
        break;
    case 0x60:   // Paramecium
        for (int i = 0; i < 4; ++i) {
            p.L(3 + i * 8, 5, 5 + i * 8, 9, 1, 0xC9A0E8);
            p.L(3 + i * 8, 27, 5 + i * 8, 23, 1, 0xC9A0E8);
        }
        p.R(2, 8, 28, 16, 0x9A5AD0, 8, 1, 0x4A2A70);
        p.C(12, 16, 3, 0x5A2A90);
        p.C(21, 16, 2, 0xD8B8F4);
        break;
    default:
        p.C(16, 16, 9, 0xC03A3A);
        break;
    }
}

void drawChip(lv_layer_t *layer, int x, int y, int s, Cc::Dir facing, Cc::Death death)
{
    const int code = 0x6C + int(facing);
    if (s_anyOverride && drawOverride(layer, x, y, s, code)) return;
    const Pen p{layer, x, y, s};
    const uint32_t shirt = death == Cc::Death::NONE ? 0x3A7BD5 : 0x7A4A4A;
    p.R(6, 15, 20, 14, shirt, 5, 1, 0x1F3F7A);
    p.R(4, 17, 5, 9, 0x2F63B0, 2);
    p.R(23, 17, 5, 9, 0x2F63B0, 2);
    p.R(11, 26, 4, 5, 0x3A3A55, 1);
    p.R(17, 26, 4, 5, 0x3A3A55, 1);
    p.C(16, 11, 8, 0xF2C9A0, 1, 0xB08A60);
    switch (facing) {
    case Cc::N:
        p.C(16, 11, 8, 0x6A3B1E);
        break;
    case Cc::S:
        p.R(8, 2, 16, 7, 0x6A3B1E, 6);
        p.C(13, 12, 1, 0x111111);
        p.C(19, 12, 1, 0x111111);
        p.R(14, 15, 4, 1, 0xB06050);
        break;
    case Cc::WEST:
        p.R(10, 2, 14, 8, 0x6A3B1E, 6);
        p.R(16, 5, 8, 8, 0x6A3B1E, 3);
        p.C(11, 12, 1, 0x111111);
        p.C(8, 13, 1, 0xD8A880);
        break;
    default:
        p.R(8, 2, 14, 8, 0x6A3B1E, 6);
        p.R(8, 5, 8, 8, 0x6A3B1E, 3);
        p.C(21, 12, 1, 0x111111);
        p.C(24, 13, 1, 0xD8A880);
        break;
    }
}

}  // namespace ChipsArt
