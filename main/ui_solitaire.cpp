#include "ui_solitaire.h"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <stdio.h>
#include <string.h>
#include "board_backlight.h"
#include "esp_log.h"
#include "esp_random.h"
#include "game_players.h"
#include "lang.h"
#include "my_storage.h"
#include "my_sys.h"
#include "my_theme.h"
#include "player_prefs.h"
#include "psram_static.h"
#include "solitaire_game.h"
#include "ui_metrics.h"
#include "ui_settings.h"
#include "ui_yatzy.h"

namespace UiSolitaire {
void show();

namespace {
using Solitaire::COLUMNS;

constexpr uint32_t FELT = 0x1F5E3C, FELT_LINE = 0x3F8F65, CARD_BG = 0xFAFAF5, CARD_EDGE = 0x8A93A3;
constexpr uint32_t RED = 0xD9363E, BLACK = 0x222222, GOLD = 0xF2B632, AMBER = 0xF59E0B, SKIN = 0xF1C9A0, HAIR = 0x3B2A22;
constexpr const char *UNDO_SYMBOL = "\xef\x83\xa2";
const char *const RANK[13] = {"A", "2", "3", "4", "5", "6", "7", "8", "9", "10", "J", "Q", "K"};

Solitaire::Game &s_game = psramStatic<Solitaire::Game>();   // PSRAM: 6.7 KB less internal RAM
std::atomic<bool> s_running{false};
bool s_ready = false, s_dirty = false, s_wonSaved = false, s_loaded = false;
constexpr unsigned FOUND_SUIT[4] = {1, 0, 2, 3};   // foundation slot -> suit: hearts, spades, diamonds, clubs
unsigned foundSlot(unsigned suit)
{
    for (unsigned i = 0; i < 4; ++i) if (FOUND_SUIT[i] == suit) return i;
    return 0;
}
uint8_t s_style = 0;   // 0 classic (pips, court figures), 1 simple (big rank and suit)
uint8_t s_draw = 1;    // Cards turned per draw in the next deal
bool s_foundLeft = false;   // Mirror the top row: foundations left, stock and waste right (right-handed play)
// s_style, s_draw and s_foundLeft hold the values for the current player: their own override
// or, when inheriting, the guest default kept in s_def (style, draw, foundations left).
uint8_t s_def[3] = {0, 1, 0};
uint8_t s_own[3] = {PlayerPrefs::INHERIT, PlayerPrefs::INHERIT, PlayerPrefs::INHERIT};
uint16_t s_ownFor = 0xFFFF;
uint32_t s_savedAt = 0, s_hintAt = 0;
GamePlayers::Session s_players{"/solitaire_stats.bin", "solitaire"};
uint16_t s_gamePlayer = 0;   // Player credited for the running game; 0 = guest or a game restored after a reboot
uint32_t s_elapsed = 0, s_tick = 0;   // Play time in ms, only while the game screen is open
bool s_helped = false;
lv_obj_t *s_board = nullptr, *s_info = nullptr, *s_gameScreen = nullptr, *s_winPrompt = nullptr;
lv_obj_t *s_undoButton = nullptr;

struct Save {
    uint32_t version = 1;
    uint32_t seed = 0;
    Solitaire::State state;
};

struct Prefs {
    uint8_t version = 1, style = 0, draw = 1, foundLeft = 0;
};
constexpr size_t PREFS_V1_SIZE = 3;   // Before foundLeft was added

struct Pick {
    enum Kind : uint8_t { NONE, STOCK, WASTE, FOUND, COLUMN } kind = NONE;
    int a = 0;    // Foundation suit or column
    int b = -1;   // Card index within the column (-1: empty column)
};

struct Geo {
    int w = 0, boardH = 0, cw = 0, ch = 0, gap = 2, x0 = 0, tabY = 0, ih = 0, sd = 0, suMax = 0, fan = 0;
    const lv_font_t *font = &my_font_14;
} s_g;

struct Drag {
    bool down = false, active = false;
    Pick pick;
    int sx = 0, sy = 0, px = 0, py = 0, offx = 0, offy = 0;
} s_drag;

Pick s_sel;
Solitaire::Hint s_hint;
bool s_hintOn = false;

void save()
{
    if (!s_ready || !s_dirty) return;
    Save data;
    data.seed = s_game.seed();
    data.state = s_game.state();
    MyNvs::Handle h("solitaire", false);
    if (!h || !h.setBlob("game", &data, sizeof(data)) || !h.commit()) {
        ESP_LOGE("solitaire", "cannot save game");
        return;
    }
    s_dirty = false;
}

void savePrefs()
{
    Prefs p;
    p.style = s_def[0];
    p.draw = s_def[1];
    p.foundLeft = s_def[2];
    MyNvs::Handle h("solitaire", false);
    if (!h || !h.setBlob("prefs", &p, sizeof(p)) || !h.commit()) ESP_LOGE("solitaire", "cannot save settings");
}

void load()
{
    MyNvs::Handle h("solitaire", true);
    if (!h) return;
    Prefs p;
    const size_t prefsSize = h.blobSize("prefs");
    if ((prefsSize == sizeof(Prefs) || prefsSize == PREFS_V1_SIZE) && h.getBlob("prefs", &p, prefsSize) && p.version == 1) {
        s_def[0] = p.style == 1 ? 1 : 0;
        s_def[1] = p.draw == 3 ? 3 : 1;
        s_def[2] = prefsSize == sizeof(Prefs) && p.foundLeft == 1;
    }
    Save data;
    if (h.blobSize("game") != sizeof(Save) || !h.getBlob("game", &data, sizeof(data)) || data.version != 1) return;
    Solitaire::Game restored;
    if (!restored.restore(data.seed, data.state)) {
        ESP_LOGE("solitaire", "cannot restore game");
        return;
    }
    s_game = restored;
    s_wonSaved = s_game.won();
    s_ready = true;
}

// --- Drawing ---------------------------------------------------------------------------------

void rect(lv_layer_t *layer, int x, int y, int w, int h, uint32_t color, int radius = 0, int border = 0,
          uint32_t borderColor = 0, lv_opa_t bgOpa = LV_OPA_COVER)
{
    if (w <= 0 || h <= 0) return;
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.bg_color = Theme::c(color);
    d.bg_opa = bgOpa;
    d.radius = radius;
    if (border) {
        d.border_width = border;
        d.border_color = Theme::c(borderColor);
        d.border_opa = LV_OPA_COVER;
    }
    lv_area_t a{x, y, x + w - 1, y + h - 1};
    lv_draw_rect(layer, &d, &a);
}

void disc(lv_layer_t *layer, int cx, int cy, int r, uint32_t color)
{
    r = std::max(1, r);
    rect(layer, cx - r, cy - r, 2 * r, 2 * r, color, LV_RADIUS_CIRCLE);
}

void tri(lv_layer_t *layer, int x1, int y1, int x2, int y2, int x3, int y3, uint32_t color)
{
    lv_draw_triangle_dsc_t d;
    lv_draw_triangle_dsc_init(&d);
    d.p[0].x = x1; d.p[0].y = y1;
    d.p[1].x = x2; d.p[1].y = y2;
    d.p[2].x = x3; d.p[2].y = y3;
    d.color = Theme::c(color);
    d.opa = LV_OPA_COVER;
    lv_draw_triangle(layer, &d);
}

void text(lv_layer_t *layer, const char *s, int x, int y, int w, const lv_font_t *font, uint32_t color,
          lv_text_align_t align)
{
    lv_draw_label_dsc_t d;
    lv_draw_label_dsc_init(&d);
    d.text = s;
    d.text_local = true;
    d.font = font;
    d.color = Theme::c(color);
    d.align = align;
    lv_area_t a{x, y, x + w - 1, y + font->line_height};
    lv_draw_label(layer, &d, &a);
}

// Suit symbol drawn from shapes inside an s x s box at (x, y); `flip` turns it upside down.
void suitShape(lv_layer_t *layer, unsigned suit, int x, int y, int s, uint32_t color, bool flip = false)
{
    auto X = [&](int f) { return x + s * f / 100; };
    auto Y = [&](int f) { return flip ? y + s * (100 - f) / 100 : y + s * f / 100; };
    auto R = [&](int f) { return std::max(1, s * f / 100); };
    switch (suit) {
    case 0:
        tri(layer, X(50), Y(0), X(3), Y(62), X(97), Y(62), color);
        disc(layer, X(28), Y(64), R(25), color);
        disc(layer, X(72), Y(64), R(25), color);
        tri(layer, X(50), Y(55), X(30), Y(100), X(70), Y(100), color);
        break;
    case 1:
        disc(layer, X(27), Y(29), R(27), color);
        disc(layer, X(73), Y(29), R(27), color);
        tri(layer, X(1), Y(38), X(99), Y(38), X(50), Y(98), color);
        break;
    case 2:
        tri(layer, X(50), Y(0), X(10), Y(50), X(90), Y(50), color);
        tri(layer, X(10), Y(50), X(90), Y(50), X(50), Y(100), color);
        break;
    default:
        disc(layer, X(50), Y(26), R(24), color);
        disc(layer, X(26), Y(62), R(24), color);
        disc(layer, X(74), Y(62), R(24), color);
        tri(layer, X(50), Y(48), X(33), Y(100), X(67), Y(100), color);
        break;
    }
}

uint32_t cardColor(unsigned card) { return Solitaire::isRed(card) ? RED : BLACK; }

void outline(lv_layer_t *layer, int x, int y, int w, int h, uint32_t color)
{
    rect(layer, x - 1, y - 1, w + 2, h + 2, 0, std::max(2, s_g.cw / 12), 2, color, LV_OPA_TRANSP);
}

void slot(lv_layer_t *layer, int x, int y)
{
    rect(layer, x, y, s_g.cw, s_g.ch, 0, std::max(2, s_g.cw / 12), 1, FELT_LINE, LV_OPA_TRANSP);
}

void drawBack(lv_layer_t *layer, int x, int y)
{
    const int cw = s_g.cw, ch = s_g.ch;
    rect(layer, x, y, cw, ch, RED, std::max(2, cw / 12), 2, 0xFFFFFF);
    const int cx = x + cw / 2, cy = y + ch / 2, hw = cw * 30 / 100, hh = ch * 30 / 100;
    tri(layer, cx, cy - hh, cx - hw, cy, cx + hw, cy, 0xE8686E);
    tri(layer, cx - hw, cy, cx + hw, cy, cx, cy + hh, 0xE8686E);
}

void drawIndex(lv_layer_t *layer, int x, int y, unsigned card)
{
    const char *rank = RANK[Solitaire::rankOf(card)];
    lv_point_t size;
    lv_text_get_size(&size, rank, s_g.font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    const int pad = std::max(2, s_g.cw / 14);
    text(layer, rank, x + pad, y + 1, s_g.cw, s_g.font, cardColor(card), LV_TEXT_ALIGN_LEFT);
    const int s = std::max(6, s_g.ih * 8 / 10);
    suitShape(layer, Solitaire::suitOf(card), x + pad + size.x + 2, y + 2 + (s_g.ih - 2 - s) / 2, s, cardColor(card));
}

struct Pip { uint8_t col, y; };   // col 0/1/2 = left/centre/right, y = 0..100 between the first and last pip row
constexpr Pip P1[] = {{1, 50}};
constexpr Pip P2[] = {{1, 0}, {1, 100}};
constexpr Pip P3[] = {{1, 0}, {1, 50}, {1, 100}};
constexpr Pip P4[] = {{0, 0}, {2, 0}, {0, 100}, {2, 100}};
constexpr Pip P5[] = {{0, 0}, {2, 0}, {1, 50}, {0, 100}, {2, 100}};
constexpr Pip P6[] = {{0, 0}, {2, 0}, {0, 50}, {2, 50}, {0, 100}, {2, 100}};
constexpr Pip P7[] = {{0, 0}, {2, 0}, {1, 24}, {0, 50}, {2, 50}, {0, 100}, {2, 100}};
constexpr Pip P8[] = {{0, 0}, {2, 0}, {1, 24}, {0, 50}, {2, 50}, {1, 76}, {0, 100}, {2, 100}};
constexpr Pip P9[] = {{0, 0}, {2, 0}, {0, 33}, {2, 33}, {1, 50}, {0, 67}, {2, 67}, {0, 100}, {2, 100}};
constexpr Pip P10[] = {{0, 0}, {2, 0}, {1, 17}, {0, 33}, {2, 33}, {0, 67}, {2, 67}, {1, 83}, {0, 100}, {2, 100}};
struct PipSet { const Pip *pips; unsigned count; };
constexpr PipSet PIPS[10] = {{P1, 1}, {P2, 2}, {P3, 3}, {P4, 4}, {P5, 5}, {P6, 6}, {P7, 7}, {P8, 8}, {P9, 9}, {P10, 10}};

void drawCourt(lv_layer_t *layer, int x, int y, unsigned rank, unsigned suit, uint32_t color)
{
    const int cw = s_g.cw, ch = s_g.ch;
    const int rx = x + cw * 14 / 100, ry = y + s_g.ih + 1, rw = cw * 72 / 100, rh = ch - s_g.ih - 4;
    rect(layer, rx, ry, rw, rh, 0xFFF3D1, 2, 1, color);
    const int cx = rx + rw / 2, hr = std::max(3, rw * 20 / 100), hy = ry + rh * 36 / 100, top = hy - hr;
    const int by = ry + rh * 60 / 100;
    rect(layer, rx + rw * 14 / 100, by, rw * 72 / 100, ry + rh - 2 - by, color, std::max(1, hr / 2));
    const int sym = std::max(5, rw * 30 / 100);
    suitShape(layer, suit, cx - sym / 2, by + (ry + rh - 2 - by - sym) / 2, sym, 0xFFFFFF);
    if (rank == 12) rect(layer, cx - hr, hy, 2 * hr, hr + hr / 3, HAIR, std::max(1, hr / 2));
    if (rank == 11) {
        const int hair = std::max(2, hr * 45 / 100);
        rect(layer, cx - hr - hair + 1, top, hair, hr * 23 / 10, HAIR, 1);
        rect(layer, cx + hr - 1, top, hair, hr * 23 / 10, HAIR, 1);
    }
    disc(layer, cx, hy, hr, SKIN);
    if (hr >= 5) {
        rect(layer, cx - hr / 2 - 1, hy - 1, 2, 2, HAIR);
        rect(layer, cx + hr / 2, hy - 1, 2, 2, HAIR);
    }
    if (rank == 12) {
        const int band = std::max(2, hr * 45 / 100), bt = top - band / 2;
        rect(layer, cx - hr, bt, 2 * hr, band + 1, GOLD);
        for (int i = 0; i < 3; ++i) {
            const int x1 = cx - hr + i * (2 * hr) / 3, x2 = cx - hr + (i + 1) * (2 * hr) / 3;
            tri(layer, x1, bt, x2, bt, (x1 + x2) / 2, bt - hr * 6 / 10, GOLD);
        }
    } else if (rank == 11) {
        const int band = std::max(2, hr / 4);
        rect(layer, cx - hr, top - 1, 2 * hr, band, GOLD);
        tri(layer, cx - hr / 3, top - 1, cx + hr / 3, top - 1, cx, top - hr * 6 / 10, GOLD);
        disc(layer, cx, top - 1 + band / 2, std::max(1, hr / 6), RED);
    } else {
        rect(layer, cx - hr * 8 / 10, top - hr * 8 / 10, hr * 16 / 10, hr, color, std::max(1, hr / 3));
        rect(layer, cx - hr - 1, top, 2 * hr + 2, std::max(2, hr / 2), color);
        disc(layer, cx, top + std::max(2, hr / 2) / 2, std::max(1, hr / 6), GOLD);
    }
}

void drawFace(lv_layer_t *layer, int x, int y, unsigned card)
{
    const int cw = s_g.cw, ch = s_g.ch;
    const unsigned rank = Solitaire::rankOf(card), suit = Solitaire::suitOf(card);
    const uint32_t color = cardColor(card);
    if (s_style == 1) {
        const lv_font_t *big = cw >= 54 ? &my_font_36 : &my_font_24;
        text(layer, RANK[rank], x, y + 3, cw, big, color, LV_TEXT_ALIGN_CENTER);
        const int lineH = static_cast<int>(big->line_height);
        const int s = std::max(8, std::min(cw * 50 / 100, ch - lineH - 10));
        suitShape(layer, suit, x + (cw - s) / 2, y + 3 + lineH + 2, s, color);
        return;
    }
    drawIndex(layer, x, y, card);
    if (rank >= 10) {
        drawCourt(layer, x, y, rank, suit, color);
        return;
    }
    const PipSet &set = PIPS[rank];
    // Pips live below the index row so they never collide with it.
    const int top = y + s_g.ih + 2, h = ch - s_g.ih - 5;
    const int s = rank == 0 ? std::max(8, std::min(cw * 50 / 100, h * 8 / 10))
                            : std::max(6, std::min(cw * 28 / 100, h * 24 / 100));
    for (unsigned i = 0; i < set.count; ++i) {
        const int cx = x + cw * (set.pips[i].col == 0 ? 32 : set.pips[i].col == 1 ? 50 : 68) / 100;
        const int cy = top + s / 2 + (h - s) * set.pips[i].y / 100;
        suitShape(layer, suit, cx - s / 2, cy - s / 2, s, color, rank != 0 && set.pips[i].y > 55);
    }
}

void drawCard(lv_layer_t *layer, int x, int y, unsigned card, bool full)
{
    rect(layer, x, y, s_g.cw, s_g.ch, CARD_BG, std::max(2, s_g.cw / 12), 1, CARD_EDGE);
    if (full) drawFace(layer, x, y, card);
    else if (s_style == 1) drawIndex(layer, x, y, card);
    else drawIndex(layer, x, y, card);
}

// --- Geometry and picking --------------------------------------------------------------------

int slotX(int i) { return s_g.x0 + i * (s_g.cw + s_g.gap); }
// Top row slots: 0 stock, 1 waste, 2 gap, 3..6 foundations; mirrored when the foundations are on the left.
int topX(int i) { return slotX(s_foundLeft ? 6 - i : i); }
int wasteX(int k) { return topX(1) + (s_foundLeft ? -k : k) * s_g.fan; }

void columnYs(unsigned c, int *ys)
{
    const auto &st = s_game.state();
    const int n = st.columnCount[c], d = st.columnDown[c], u = n - d;
    int sd = s_g.sd, su = s_g.suMax;
    const int avail = s_g.boardH - s_g.tabY - s_g.ch;
    if (u > 1 && d * sd + (u - 1) * su > avail) {
        su = std::max(s_g.ih, (avail - d * sd) / (u - 1));
        if (d > 0 && d * sd + (u - 1) * su > avail) sd = std::max(2, (avail - (u - 1) * su) / d);
    }
    int y = s_g.tabY;
    for (int i = 0; i < n; ++i) {
        ys[i] = y;
        y += i < d ? sd : su;
    }
}

int wasteShown()
{
    const int n = s_game.state().wasteCount;
    return std::min(n, s_game.state().drawCount == 3 ? 3 : 1);
}

int wasteTopX() { return wasteX(std::max(wasteShown(), 1) - 1); }

bool selectable(const Pick &p)
{
    const auto &st = s_game.state();
    switch (p.kind) {
    case Pick::WASTE: return st.wasteCount > 0;
    case Pick::FOUND: return st.foundation[p.a] > 0;
    case Pick::COLUMN: return p.b >= st.columnDown[p.a] && p.b < st.columnCount[p.a];
    default: return false;
    }
}

bool samePick(const Pick &a, const Pick &b)
{
    return a.kind == b.kind && a.a == b.a && (a.kind != Pick::COLUMN || a.b == b.b);
}

int columnAtX(int px)
{
    const int step = s_g.cw + s_g.gap;
    return std::clamp((px - s_g.x0) / step, 0, int(COLUMNS) - 1) - (px < s_g.x0 ? 0 : 0);
}

Pick pickAt(int px, int py)
{
    Pick p;
    const int step = s_g.cw + s_g.gap;
    if (py < s_g.ch + 3) {
        if (px < s_g.x0) return p;
        const int visual = std::min((px - s_g.x0) / step, 6);
        const int slotIndex = s_foundLeft ? 6 - visual : visual;
        if (slotIndex == 0) { p.kind = Pick::STOCK; return p; }
        const int wl = std::min(wasteX(0), wasteTopX());
        if (px >= wl && px < std::max(wasteX(0), wasteTopX()) + s_g.cw) { p.kind = Pick::WASTE; return p; }
        if (slotIndex >= 3 && slotIndex <= 6) { p.kind = Pick::FOUND; p.a = int(FOUND_SUIT[slotIndex - 3]); }
        return p;
    }
    const int c = columnAtX(px);
    int ys[Solitaire::COLUMN_CAPACITY];
    columnYs(static_cast<unsigned>(c), ys);
    const int n = s_game.state().columnCount[c];
    p.kind = Pick::COLUMN;
    p.a = c;
    for (int i = n - 1; i >= 0; --i) {
        const int bottom = i == n - 1 ? ys[i] + s_g.ch : ys[i + 1];
        if (py >= ys[i] && py < bottom) { p.b = i; break; }
    }
    return p;
}

void pickOrigin(const Pick &p, int &x, int &y)
{
    x = y = 0;
    if (p.kind == Pick::WASTE) { x = wasteTopX(); }
    else if (p.kind == Pick::FOUND) { x = topX(3 + int(foundSlot(unsigned(p.a)))); }
    else if (p.kind == Pick::COLUMN) {
        int ys[Solitaire::COLUMN_CAPACITY];
        columnYs(static_cast<unsigned>(p.a), ys);
        x = slotX(p.a);
        y = p.b >= 0 ? ys[p.b] : s_g.tabY;
    }
}

void outlinePick(lv_layer_t *layer, int ox, int oy, const Pick &p, uint32_t color)
{
    if (p.kind == Pick::STOCK) { outline(layer, ox + topX(0), oy, s_g.cw, s_g.ch, color); return; }
    if (p.kind == Pick::WASTE) { outline(layer, ox + wasteTopX(), oy, s_g.cw, s_g.ch, color); return; }
    if (p.kind == Pick::FOUND) { outline(layer, ox + topX(3 + int(foundSlot(unsigned(p.a)))), oy, s_g.cw, s_g.ch, color); return; }
    if (p.kind != Pick::COLUMN) return;
    const int n = s_game.state().columnCount[p.a];
    int ys[Solitaire::COLUMN_CAPACITY];
    columnYs(static_cast<unsigned>(p.a), ys);
    if (n == 0 || p.b < 0) { outline(layer, ox + slotX(p.a), oy + s_g.tabY, s_g.cw, s_g.ch, color); return; }
    outline(layer, ox + slotX(p.a), oy + ys[p.b], s_g.cw, ys[n - 1] + s_g.ch - ys[p.b], color);
}

void drawBoard(lv_event_t *event)
{
    lv_obj_t *board = lv_event_get_current_target_obj(event);
    lv_layer_t *layer = lv_event_get_layer(event);
    lv_area_t area;
    lv_obj_get_coords(board, &area);
    const int ox = area.x1, oy = area.y1;
    rect(layer, ox, oy, lv_obj_get_width(board), lv_obj_get_height(board), FELT);
    if (!s_game.started()) return;
    const auto &st = s_game.state();
    const bool dragging = s_drag.active;
    const Pick &dp = s_drag.pick;

    if (st.stockCount) drawBack(layer, ox + topX(0), oy);
    else {
        slot(layer, ox + topX(0), oy);
        if (st.wasteCount) {
            const int r = s_g.cw / 4;
            rect(layer, ox + topX(0) + s_g.cw / 2 - r, oy + s_g.ch / 2 - r, 2 * r, 2 * r, 0, LV_RADIUS_CIRCLE, 2,
                 FELT_LINE, LV_OPA_TRANSP);
        }
    }

    const int wasteCount = st.wasteCount - (dragging && dp.kind == Pick::WASTE ? 1 : 0);
    const int shown = std::min(wasteCount, st.drawCount == 3 ? 3 : 1);
    if (shown == 0) slot(layer, ox + topX(1), oy);
    for (int k = 0; k < shown; ++k)
        drawCard(layer, ox + wasteX(k), oy, st.waste[wasteCount - shown + k], k == shown - 1);

    for (unsigned slotNo = 0; slotNo < 4; ++slotNo) {
        const unsigned suit = FOUND_SUIT[slotNo];
        const int count = st.foundation[suit] - (dragging && dp.kind == Pick::FOUND && dp.a == int(suit) ? 1 : 0);
        const int x = ox + topX(3 + int(slotNo));
        if (count > 0) { drawCard(layer, x, oy, suit * 13 + unsigned(count) - 1, true); continue; }
        slot(layer, x, oy);
        const int s = s_g.cw * 40 / 100;
        suitShape(layer, suit, x + (s_g.cw - s) / 2, oy + (s_g.ch - s) / 2, s, FELT_LINE);
    }

    for (unsigned c = 0; c < COLUMNS; ++c) {
        int ys[Solitaire::COLUMN_CAPACITY];
        columnYs(c, ys);
        int n = st.columnCount[c];
        if (dragging && dp.kind == Pick::COLUMN && dp.a == int(c)) n = dp.b;
        if (n == 0) slot(layer, ox + slotX(int(c)), oy + s_g.tabY);
        for (int i = 0; i < n; ++i) {
            if (i < st.columnDown[c]) drawBack(layer, ox + slotX(int(c)), oy + ys[i]);
            else drawCard(layer, ox + slotX(int(c)), oy + ys[i], st.column[c][i], i == n - 1);
        }
    }

    if (s_sel.kind != Pick::NONE && !dragging) outlinePick(layer, ox, oy, s_sel, AMBER);
    if (s_hintOn) {
        Pick from, to;
        switch (s_hint.kind) {
        case Solitaire::Hint::DRAW: from.kind = Pick::STOCK; break;
        case Solitaire::Hint::WASTE_FOUNDATION: from.kind = Pick::WASTE; to.kind = Pick::FOUND;
            to.a = int(Solitaire::suitOf(st.waste[st.wasteCount - 1])); break;
        case Solitaire::Hint::WASTE_COLUMN: from.kind = Pick::WASTE; to.kind = Pick::COLUMN; to.a = s_hint.to; break;
        case Solitaire::Hint::COLUMN_FOUNDATION: from.kind = Pick::COLUMN; from.a = s_hint.from;
            from.b = s_hint.index; to.kind = Pick::FOUND;
            to.a = int(Solitaire::suitOf(st.column[s_hint.from][s_hint.index])); break;
        case Solitaire::Hint::COLUMN_COLUMN: from.kind = Pick::COLUMN; from.a = s_hint.from; from.b = s_hint.index;
            to.kind = Pick::COLUMN; to.a = s_hint.to; to.b = st.columnCount[s_hint.to] - 1; break;
        default: break;
        }
        outlinePick(layer, ox, oy, from, AMBER);
        if (to.kind == Pick::COLUMN && st.columnCount[to.a] > 0) {
            int ys[Solitaire::COLUMN_CAPACITY];
            columnYs(static_cast<unsigned>(to.a), ys);
            outline(layer, ox + slotX(to.a), oy + ys[st.columnCount[to.a] - 1], s_g.cw, s_g.ch, Theme::GREEN);
        } else outlinePick(layer, ox, oy, to, Theme::GREEN);
    }

    if (dragging) {
        int cards[Solitaire::COLUMN_CAPACITY];
        int step = s_g.ih, count = 0;
        if (dp.kind == Pick::WASTE) cards[count++] = st.waste[st.wasteCount - 1];
        else if (dp.kind == Pick::FOUND) cards[count++] = dp.a * 13 + st.foundation[dp.a] - 1;
        else if (dp.kind == Pick::COLUMN) {
            for (int i = dp.b; i < st.columnCount[dp.a]; ++i) cards[count++] = st.column[dp.a][i];
        }
        const int x = ox + s_drag.px - s_drag.offx, y = oy + s_drag.py - s_drag.offy;
        for (int i = 0; i < count; ++i) drawCard(layer, x, y + i * step, unsigned(cards[i]), i == count - 1);
    }
}

// --- Play ------------------------------------------------------------------------------------

void closeWinPrompt()
{
    if (!s_winPrompt) return;
    lv_obj_delete(s_winPrompt);
    s_winPrompt = nullptr;
}

void startNew();
void refresh();
void moved();

lv_obj_t *s_autoPrompt = nullptr;
lv_timer_t *s_autoTimer = nullptr;
bool s_autoOffered = false;
unsigned s_autoIdle = 0;

void closeAutoPrompt()
{
    if (!s_autoPrompt) return;
    lv_obj_delete(s_autoPrompt);
    s_autoPrompt = nullptr;
}

void stopAuto()
{
    if (s_autoTimer) { lv_timer_delete(s_autoTimer); s_autoTimer = nullptr; }
}

void autoStepCb(lv_timer_t *)
{
    if (!s_gameScreen || lv_screen_active() != s_gameScreen) { stopAuto(); return; }
    const bool more = s_game.autoFinishStep(s_autoIdle);
    if (more) moved();
    refresh();
    if (more) return;
    stopAuto();
    if (!s_game.won() && s_board) {
        closeAutoPrompt();
        s_autoPrompt = lv_obj_create(s_gameScreen);
        lv_obj_set_size(s_autoPrompt, LV_PCT(100), LV_PCT(100));
        lv_obj_set_style_bg_opa(s_autoPrompt, LV_OPA_80, 0);
        lv_obj_add_flag(s_autoPrompt, LV_OBJ_FLAG_CLICKABLE);
        auto *box = Theme::card(s_autoPrompt, UiMetrics::screenW() - 40, 120);
        lv_obj_center(box);
        auto *message = Theme::label(box, tr(Str::SOLITAIRE_AUTO_FAIL), &my_font_14);
        lv_obj_set_width(message, LV_PCT(100));
        lv_label_set_long_mode(message, LV_LABEL_LONG_MODE_WRAP);
        auto *ok = Theme::button(box, tr(Str::BTN_BACK), 110, 40, Theme::MUTED);
        lv_obj_align(ok, LV_ALIGN_BOTTOM_MID, 0, 0);
        lv_obj_add_event_cb(ok, [](lv_event_t *) { closeAutoPrompt(); }, LV_EVENT_CLICKED, nullptr);
    }
}

void startAuto()
{
    closeAutoPrompt();
    if (s_autoTimer || !s_game.canAutoFinish()) return;
    s_autoIdle = 0;
    s_autoTimer = lv_timer_create(autoStepCb, 120, nullptr);
}

void offerAuto()
{
    if (s_autoOffered || s_autoPrompt || s_autoTimer || !s_gameScreen || lv_screen_active() != s_gameScreen || !s_game.canAutoFinish()) return;
    s_autoOffered = true;
    s_autoPrompt = lv_obj_create(s_gameScreen);
    lv_obj_set_size(s_autoPrompt, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_opa(s_autoPrompt, LV_OPA_80, 0);
    lv_obj_add_flag(s_autoPrompt, LV_OBJ_FLAG_CLICKABLE);
    auto *box = Theme::card(s_autoPrompt, UiMetrics::screenW() - 40, 140);
    lv_obj_center(box);
    auto *message = Theme::label(box, tr(Str::SOLITAIRE_AUTO_ASK), &my_font_14);
    lv_obj_set_width(message, LV_PCT(100));
    lv_label_set_long_mode(message, LV_LABEL_LONG_MODE_WRAP);
    auto *no = Theme::button(box, tr(Str::SOLITAIRE_AUTO_NO), 110, 40, Theme::MUTED);
    lv_obj_align(no, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    lv_obj_add_event_cb(no, [](lv_event_t *) { closeAutoPrompt(); }, LV_EVENT_CLICKED, nullptr);
    auto *yes = Theme::button(box, tr(Str::SOLITAIRE_AUTO_YES), 110, 40, Theme::ACCENT);
    lv_obj_align(yes, LV_ALIGN_BOTTOM_RIGHT, 0, 0);
    lv_obj_add_event_cb(yes, [](lv_event_t *) { startAuto(); }, LV_EVENT_CLICKED, nullptr);
}

void showWinPrompt()
{
    if (!s_gameScreen || lv_screen_active() != s_gameScreen || !s_game.won() || s_winPrompt) return;
    s_winPrompt = lv_obj_create(s_gameScreen);
    lv_obj_set_size(s_winPrompt, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_opa(s_winPrompt, LV_OPA_80, 0);
    lv_obj_add_flag(s_winPrompt, LV_OBJ_FLAG_CLICKABLE);
    auto *box = Theme::card(s_winPrompt, UiMetrics::screenW() - 40, 174);
    lv_obj_center(box);
    auto *message = Theme::label(box, tr(Str::SOLITAIRE_WON), &my_font_14);
    lv_obj_set_width(message, LV_PCT(100));
    lv_label_set_long_mode(message, LV_LABEL_LONG_MODE_WRAP);
    auto *back = Theme::button(box, tr(Str::BTN_BACK), 110, 40, Theme::MUTED);
    lv_obj_align(back, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    lv_obj_add_event_cb(back, [](lv_event_t *) { closeWinPrompt(); show(); }, LV_EVENT_CLICKED, nullptr);
    auto *next = Theme::button(box, tr(Str::SOLITAIRE_NEW), 126, 40, Theme::ACCENT);
    lv_obj_align(next, LV_ALIGN_BOTTOM_RIGHT, 0, 0);
    lv_obj_add_event_cb(next, [](lv_event_t *) { closeWinPrompt(); startNew(); }, LV_EVENT_CLICKED, nullptr);
}

void refresh()
{
    s_running = !s_game.won();
    if (s_game.won() && !s_wonSaved) {
        s_wonSaved = true;
        s_dirty = true;
        save();
        GameStats::Result r;
        r.level = s_game.state().drawCount == 3 ? 1 : 0;
        r.hinted = s_helped;
        r.seconds = s_elapsed / 1000;
        r.moves = s_game.state().moves;
        GamePlayers::win(s_players, s_gamePlayer, r);
        showWinPrompt();
    }
    if (s_undoButton) {
        if (s_game.canUndo()) lv_obj_remove_state(s_undoButton, LV_STATE_DISABLED);
        else lv_obj_add_state(s_undoButton, LV_STATE_DISABLED);
    }
    if (s_info) {
        char line[48];
        snprintf(line, sizeof(line), "%s  %u", tr(Str::SOLITAIRE_TITLE), unsigned(s_game.state().moves));
        lv_label_set_text(s_info, line);
    }
    if (s_board) lv_obj_invalidate(s_board);
    offerAuto();
}

void moved()
{
    s_sel = Pick();
    s_hintOn = false;
    s_dirty = true;
}

bool tryMove(const Pick &src, const Pick &target)
{
    const auto &st = s_game.state();
    if (target.kind == Pick::FOUND) {
        if (src.kind == Pick::WASTE) return s_game.wasteToFoundation();
        if (src.kind == Pick::COLUMN && src.b == st.columnCount[src.a] - 1) return s_game.columnToFoundation(unsigned(src.a));
        return false;
    }
    if (target.kind == Pick::COLUMN) {
        if (src.kind == Pick::WASTE) return s_game.wasteToColumn(unsigned(target.a));
        if (src.kind == Pick::COLUMN) {
            return src.a != target.a && s_game.columnToColumn(unsigned(src.a), unsigned(src.b), unsigned(target.a));
        }
        if (src.kind == Pick::FOUND) return s_game.foundationToColumn(unsigned(src.a), unsigned(target.a));
    }
    return false;
}

void tap(const Pick &p)
{
    if (p.kind == Pick::STOCK) {
        if (s_game.draw()) moved();
        else s_sel = Pick();
        return;
    }
    if (s_sel.kind != Pick::NONE) {
        Pick found;
        found.kind = Pick::FOUND;
        if (samePick(p, s_sel)) {
            const bool ok = tryMove(s_sel, found);
            if (ok) moved();
            else s_sel = Pick();
            return;
        }
        if (tryMove(s_sel, p)) { moved(); return; }
    }
    s_sel = selectable(p) ? p : Pick();
}

void drop()
{
    Pick target;
    if (s_drag.py < s_g.ch + 3) target = pickAt(s_drag.px, s_drag.py);
    else {
        target.kind = Pick::COLUMN;
        target.a = columnAtX(s_drag.px - s_drag.offx + s_g.cw / 2);
    }
    s_sel = Pick();
    if (tryMove(s_drag.pick, target)) moved();
}

bool boardPoint(lv_event_t *event, int &x, int &y)
{
    lv_indev_t *input = lv_indev_active();
    if (!input) return false;
    lv_point_t p;
    lv_indev_get_point(input, &p);
    lv_area_t a;
    lv_obj_get_coords(lv_event_get_current_target_obj(event), &a);
    x = p.x - a.x1;
    y = p.y - a.y1;
    return true;
}

void boardPress(lv_event_t *event)
{
    int x, y;
    s_drag = Drag();
    if (s_game.won() || !boardPoint(event, x, y)) return;
    s_drag.down = true;
    s_drag.sx = s_drag.px = x;
    s_drag.sy = s_drag.py = y;
    s_drag.pick = pickAt(x, y);
    int ox, oy;
    pickOrigin(s_drag.pick, ox, oy);
    s_drag.offx = x - ox;
    s_drag.offy = y - oy;
}

void boardPressing(lv_event_t *event)
{
    int x, y;
    if (!s_drag.down || !boardPoint(event, x, y)) return;
    s_drag.px = x;
    s_drag.py = y;
    const int threshold = std::max(6, s_g.cw / 4);
    if (!s_drag.active && selectable(s_drag.pick) &&
        (std::abs(x - s_drag.sx) > threshold || std::abs(y - s_drag.sy) > threshold)) {
        s_drag.active = true;
        s_sel = Pick();
    }
    if (s_drag.active) lv_obj_invalidate(s_board);
}

void boardRelease(lv_event_t *)
{
    if (!s_drag.down) return;
    const bool wasDrag = s_drag.active;
    s_drag.down = s_drag.active = false;
    if (wasDrag) drop();
    else tap(s_drag.pick);
    refresh();
}

void boardLost(lv_event_t *)
{
    s_drag.down = s_drag.active = false;
    if (s_board) lv_obj_invalidate(s_board);
}

void tool(lv_event_t *event)
{
    const auto action = static_cast<unsigned>(reinterpret_cast<uintptr_t>(lv_event_get_user_data(event)));
    if (s_game.won()) return;
    if (action == 0) {
        if (s_game.undo()) moved();
    } else if (action == 1) {
        const uint32_t now = MySys::millis();
        if (s_hintOn && now - s_hintAt <= 5000) {
            bool ok = false;
            switch (s_hint.kind) {
            case Solitaire::Hint::DRAW: ok = s_game.draw(); break;
            case Solitaire::Hint::WASTE_FOUNDATION: ok = s_game.wasteToFoundation(); break;
            case Solitaire::Hint::WASTE_COLUMN: ok = s_game.wasteToColumn(s_hint.to); break;
            case Solitaire::Hint::COLUMN_FOUNDATION: ok = s_game.columnToFoundation(s_hint.from); break;
            case Solitaire::Hint::COLUMN_COLUMN: ok = s_game.columnToColumn(s_hint.from, s_hint.index, s_hint.to); break;
            default: break;
            }
            if (ok) moved();
            s_hintOn = false;
        } else {
            s_hintOn = s_game.hint(s_hint);
            if (s_hintOn) s_helped = true;
            s_hintAt = now;
            s_sel = Pick();
        }
    } else {
        if (s_game.canAutoFinish()) { startAuto(); return; }
        bool any = false;
        while (s_game.autoStep()) any = true;
        if (any) moved();
    }
    refresh();
}

void tick(lv_timer_t *timer)
{
    auto *screen = static_cast<lv_obj_t *>(lv_timer_get_user_data(timer));
    if (lv_screen_active() != screen) return;
    const uint32_t now = MySys::millis();
    if (!s_game.won() && !Backlight::sleeping()) s_elapsed += now - s_tick;
    s_tick = now;
    if (s_hintOn && now - s_hintAt > 5000) {
        s_hintOn = false;
        if (s_board) lv_obj_invalidate(s_board);
    }
    if (now - s_savedAt >= 30000) { s_savedAt = now; save(); }
}

void computeGeo(int w, int boardH)
{
    s_g.w = w;
    s_g.boardH = boardH;
    s_g.gap = w <= 360 ? 2 : 4;
    const int margin = 2;
    s_g.cw = (w - 2 * margin - 6 * s_g.gap) / 7;
    s_g.ch = s_g.cw * 7 / 5;
    const int maxH = boardH * 34 / 100;
    if (s_g.ch > maxH) {
        s_g.ch = maxH;
        s_g.cw = s_g.ch * 5 / 7;
    }
    s_g.x0 = (w - (7 * s_g.cw + 6 * s_g.gap)) / 2;
    s_g.tabY = s_g.ch + std::max(4, s_g.gap * 2);
    s_g.font = s_g.cw >= 54 ? &my_font_24 : &my_font_14;
    s_g.ih = s_g.font->line_height + 2;
    s_g.sd = std::max(4, s_g.ch / 10);
    s_g.suMax = std::max(s_g.ih, s_g.ch * 36 / 100);
    s_g.fan = s_g.cw * 30 / 100;
}

void play()
{
    Theme::setStatusShareAvailable(false);
    lv_obj_t *screen = Theme::screen();
    s_gameScreen = screen;
    lv_obj_t *header = Theme::header(screen, tr(Str::SOLITAIRE_TITLE));
    s_info = lv_obj_get_child(header, 0);
    const int w = UiMetrics::screenW(), h = UiMetrics::screenH();
    const int margin = 4, gap = 3;
    const int top = LV_MAX(UiMetrics::titleH(), Theme::headerHeight()) + 4;
    const int buttonH = LV_MAX(h <= 500 ? 36 : 50, my_font_24.line_height + 4);
    const int boardH = h - top - buttonH - margin * 2;
    computeGeo(w, boardH);

    auto *back = Theme::backButton(header);
    lv_obj_add_event_cb(back, [](lv_event_t *) { save(); show(); }, LV_EVENT_CLICKED, nullptr);
    lv_obj_align(s_info, LV_ALIGN_LEFT_MID, Theme::backContentX(), 0);
    lv_obj_set_size(s_info, LV_MAX(1, w - Theme::statusReservedWidth() - Theme::backContentX() - 6), my_font_14.line_height);
    lv_obj_set_style_text_font(s_info, &my_font_14, 0);
    lv_label_set_long_mode(s_info, LV_LABEL_LONG_MODE_DOTS);

    s_board = lv_obj_create(screen);
    lv_obj_remove_style_all(s_board);
    lv_obj_set_pos(s_board, 0, top);
    lv_obj_set_size(s_board, w, boardH);
    lv_obj_add_flag(s_board, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(s_board, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(s_board, drawBoard, LV_EVENT_DRAW_MAIN, nullptr);
    lv_obj_add_event_cb(s_board, boardPress, LV_EVENT_PRESSED, nullptr);
    lv_obj_add_event_cb(s_board, boardPressing, LV_EVENT_PRESSING, nullptr);
    lv_obj_add_event_cb(s_board, boardRelease, LV_EVENT_RELEASED, nullptr);
    lv_obj_add_event_cb(s_board, boardLost, LV_EVENT_PRESS_LOST, nullptr);

    s_sel = Pick();
    s_hintOn = false;
    s_drag = Drag();
    const char *tools[] = {UNDO_SYMBOL, "?", LV_SYMBOL_UPLOAD};
    const int buttonW = (w - 2 * margin - 2 * gap) / 3;
    for (unsigned id = 0; id < 3; ++id) {
        auto *b = Theme::button(screen, tools[id], buttonW, buttonH, Theme::LINE);
        lv_obj_set_style_text_font(lv_obj_get_child(b, 0), &my_font_24, 0);
        lv_obj_set_pos(b, margin + int(id) * (buttonW + gap), h - buttonH - margin);
        lv_obj_add_event_cb(b, tool, LV_EVENT_CLICKED, reinterpret_cast<void *>(uintptr_t(id)));
        if (id == 0) s_undoButton = b;
    }
    s_savedAt = s_tick = MySys::millis();
    auto *timer = lv_timer_create(tick, 1000, screen);
    lv_obj_add_event_cb(screen, [](lv_event_t *event) {
        if (lv_event_get_target(event) != lv_event_get_current_target(event)) return;
        auto *timer = static_cast<lv_timer_t *>(lv_event_get_user_data(event));
        if (lv_event_get_code(event) == LV_EVENT_SCREEN_UNLOAD_START) {
            if (lv_event_get_current_target_obj(event) == s_gameScreen) {
                s_running = false;
                save();
                stopAuto();
                s_autoPrompt = nullptr;
                s_board = s_gameScreen = s_winPrompt = s_info = s_undoButton = nullptr;
            }
            lv_timer_pause(timer);
        } else if (lv_event_get_code(event) == LV_EVENT_DELETE) {
            lv_timer_delete(timer);
        }
    }, LV_EVENT_ALL, timer);
    refresh();
    Theme::loadScreen(screen);
}

void startNew()
{
    s_game.start(esp_random(), s_draw);
    s_ready = s_dirty = true;
    s_wonSaved = false;
    s_autoOffered = false;
    stopAuto();
    s_elapsed = 0;
    s_helped = false;
    s_gamePlayer = s_players.id;
    GamePlayers::begin(s_players, s_gamePlayer, s_draw == 3 ? 1 : 0);
    save();
    play();
}

void newDeal(lv_event_t *)
{
    if (!s_ready || s_game.won()) { startNew(); return; }
    auto *shade = lv_obj_create(lv_screen_active());
    lv_obj_set_size(shade, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_opa(shade, LV_OPA_80, 0);
    auto *box = Theme::card(shade, UiMetrics::screenW() - 40, 190);
    lv_obj_center(box);
    auto *message = Theme::label(box, tr(Str::SOLITAIRE_REPLACE), &my_font_14);
    lv_obj_set_width(message, LV_PCT(100));
    auto *cancel = Theme::button(box, tr(Str::BTN_CANCEL), 110, 40, Theme::MUTED);
    lv_obj_align(cancel, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    lv_obj_add_event_cb(cancel, [](lv_event_t *e) {
        lv_obj_delete(static_cast<lv_obj_t *>(lv_event_get_user_data(e)));
    }, LV_EVENT_CLICKED, shade);
    auto *ok = Theme::button(box, tr(Str::SOLITAIRE_NEW), 110, 40, Theme::ACCENT);
    lv_obj_align(ok, LV_ALIGN_BOTTOM_RIGHT, 0, 0);
    lv_obj_add_event_cb(ok, [](lv_event_t *) { startNew(); }, LV_EVENT_CLICKED, nullptr);
}

uint16_t currentPlayer() { return s_players.chosen ? s_players.id : 0; }

void syncPrefs()
{
    const uint16_t id = currentPlayer();
    if (id != s_ownFor) {
        s_ownFor = id;
        PlayerPrefs::load(char(115), id, s_own);
    }
    auto eff = [](unsigned f) { return s_own[f] != PlayerPrefs::INHERIT ? s_own[f] : s_def[f]; };
    s_style = eff(0) == 1 ? 1 : 0;
    s_draw = eff(1) == 3 ? 3 : 1;
    s_foundLeft = eff(2) == 1;
}

const char *drawLabel() { return tr(s_draw == 3 ? Str::SOLITAIRE_DRAW_3 : Str::SOLITAIRE_DRAW_1); }
const char *styleLabel() { return tr(s_style == 1 ? Str::SOLITAIRE_STYLE_SIMPLE : Str::SOLITAIRE_STYLE_CLASSIC); }
}  // namespace

bool running() { return s_running.load(); }

namespace {
void ensureLoaded()
{
    if (s_loaded) return;
    s_loaded = true;
    load();
}
}  // namespace

void appliesTo(char *out, size_t cap)
{
    PlayerPrefs::appliesTo(out, cap, s_players.chosen ? s_players.id : 0, s_players.name);
}

const char *prefLabel(Pref pref)
{
    ensureLoaded();
    syncPrefs();
    if (pref == Pref::DRAW) return drawLabel();
    if (pref == Pref::STYLE) return styleLabel();
    return tr(s_foundLeft ? Str::SOLITAIRE_SIDE_LEFT : Str::SOLITAIRE_SIDE_RIGHT);
}

void togglePref(Pref pref)
{
    ensureLoaded();
    syncPrefs();
    const unsigned f = pref == Pref::STYLE ? 0 : pref == Pref::DRAW ? 1 : 2;
    const uint8_t now = f == 0 ? s_style : f == 1 ? s_draw : (s_foundLeft ? 1 : 0);
    const uint8_t next = f == 1 ? (now == 3 ? 1 : 3) : (now == 1 ? 0 : 1);
    if (currentPlayer()) {
        s_own[f] = next;
        PlayerPrefs::save(char(115), currentPlayer(), s_own);
    } else {
        s_def[f] = next;
        savePrefs();
    }
    syncPrefs();
}

void show()
{
    ensureLoaded();
    syncPrefs();
    if (!s_players.chosen) { GamePlayers::pick(s_players, show); return; }
    Theme::setStatusShareAvailable(false);
    auto *screen = Theme::screen();
    Theme::header(screen, tr(Str::SOLITAIRE_TITLE));
    auto *list = lv_obj_create(screen);
    lv_obj_remove_style_all(list);
    lv_obj_set_pos(list, 8, UiMetrics::headerH());
    lv_obj_set_size(list, UiMetrics::screenW() - 16, UiMetrics::screenH() - UiMetrics::headerH() - 8);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(list, UiMetrics::cardSpacing(), 0);
    auto *who = Theme::button(list, s_players.name, LV_PCT(100), UiMetrics::buttonH(), Theme::TEAL);
    lv_obj_add_event_cb(who, [](lv_event_t *) { s_players.chosen = false; show(); }, LV_EVENT_CLICKED, nullptr);
    auto *stats = Theme::button(list, tr(Str::STATS_BUTTON), LV_PCT(100), UiMetrics::buttonH(), Theme::LINE);
    lv_obj_add_event_cb(stats, [](lv_event_t *) {
        GamePlayers::showStats(s_players, 2, [](unsigned i) { return tr(i ? Str::SOLITAIRE_DRAW_3 : Str::SOLITAIRE_DRAW_1); }, show);
    }, LV_EVENT_CLICKED, nullptr);
    if (s_ready && !s_game.won() && (!s_gamePlayer || s_gamePlayer == s_players.id)) {
        auto *resume = Theme::button(list, tr(Str::SOLITAIRE_RESUME), LV_PCT(100), UiMetrics::buttonH(), Theme::GREEN);
        lv_obj_add_event_cb(resume, [](lv_event_t *) { play(); }, LV_EVENT_CLICKED, nullptr);
    }
    auto *neu = Theme::button(list, tr(Str::SOLITAIRE_NEW), LV_PCT(100), UiMetrics::buttonH(), Theme::ACCENT);
    lv_obj_add_event_cb(neu, newDeal, LV_EVENT_CLICKED, nullptr);
    auto *rules = Theme::label(list, tr(Str::SOLITAIRE_RULES), &my_font_14);
    lv_obj_set_width(rules, LV_PCT(100));
    lv_label_set_long_mode(rules, LV_LABEL_LONG_MODE_WRAP);
    auto *settings = Theme::button(list, tr(Str::MENU_SETTINGS_GAME), LV_PCT(100), UiMetrics::buttonH(), Theme::TEAL);
    lv_obj_add_event_cb(settings, [](lv_event_t *) { UiSettings::showForGame(UiSettings::Game::SOLITAIRE, show); }, LV_EVENT_CLICKED, nullptr);
    auto *back = Theme::screenBack(screen);
    lv_obj_add_event_cb(back, [](lv_event_t *) { UiYatzy::showPastimes(); }, LV_EVENT_CLICKED, nullptr);
    Theme::loadScreen(screen);
}
}  // namespace UiSolitaire
