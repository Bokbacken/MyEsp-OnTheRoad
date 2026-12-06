#include "ui_chips.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cc_game.h"
#include "esp_heap_caps.h"
#include "lang.h"
#include "my_theme.h"
#include "ui_metrics.h"
#include "ui_yatzy.h"

namespace UiChips {
namespace {

constexpr const char *LEVEL_FILE = "/sdcard/otr/games/chips/level.dat";
constexpr int VIEW = 9;                  // Tiles visible in each direction
constexpr size_t MAX_FILE = 1024 * 1024;

uint8_t *s_file = nullptr;
Cc::Dat s_dat;
Cc::Game s_game;
unsigned s_index = 0;

lv_obj_t *s_board = nullptr, *s_info = nullptr, *s_message = nullptr, *s_prompt = nullptr;
bool s_held = false;
lv_point_t s_point{};
int s_ts = 32, s_px = 0, s_py = 0;     // Tile size and pixel origin of the viewport inside the board

bool loadFile()
{
    if (s_file) return s_dat.count() > 0;
    FILE *f = fopen(LEVEL_FILE, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n < 6 || size_t(n) > MAX_FILE) { fclose(f); return false; }
    auto *buf = static_cast<uint8_t *>(heap_caps_malloc(size_t(n), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!buf) buf = static_cast<uint8_t *>(malloc(size_t(n)));
    if (!buf) { fclose(f); return false; }
    const bool ok = fread(buf, 1, size_t(n), f) == size_t(n);
    fclose(f);
    if (!ok || !s_dat.open(buf, size_t(n))) { free(buf); return false; }
    s_file = buf;
    return true;
}

bool loadLevel(unsigned index)
{
    static Cc::Level level;
    if (!s_dat.level(index, level)) return false;
    s_index = index;
    s_game.load(level);
    return true;
}

void rect(lv_layer_t *layer, int x, int y, int w, int h, uint32_t color, int radius = 0, int border = 0, uint32_t borderColor = 0)
{
    if (w <= 0 || h <= 0) return;
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.bg_color = Theme::c(color);
    d.bg_opa = LV_OPA_COVER;
    d.radius = radius;
    if (border) {
        d.border_width = border;
        d.border_color = Theme::c(borderColor);
        d.border_opa = LV_OPA_COVER;
    }
    lv_area_t a{x, y, x + w - 1, y + h - 1};
    lv_draw_rect(layer, &d, &a);
}

void text(lv_layer_t *layer, int x, int y, int w, int h, const char *s, uint32_t color)
{
    lv_draw_label_dsc_t t;
    lv_draw_label_dsc_init(&t);
    t.font = &my_font_14;
    t.color = Theme::c(color);
    t.align = LV_TEXT_ALIGN_CENTER;
    t.text = s;
    lv_area_t a{x, y + (h - my_font_14.line_height) / 2, x + w - 1, y + h};
    lv_draw_label(layer, &t, &a);
}

const uint32_t KEY_COLOR[4] = {0x2F6FE4, 0xE03A3A, 0x2EB85C, 0xE6C229};   // Blue, red, green, yellow

// Own simple drawing for each tile kind; the original artwork is not used.
void drawTile(lv_layer_t *layer, int x, int y, int s, uint8_t t)
{
    const int m = s / 6;
    rect(layer, x, y, s, s, 0x1E2A36);   // Floor
    if (t >= 0x16 && t <= 0x19) {
        rect(layer, x + 1, y + 1, s - 2, s - 2, KEY_COLOR[t - 0x16], 3, 2, 0xFFFFFF);
        return;
    }
    if (t >= 0x64 && t <= 0x67) {
        rect(layer, x + m * 2, y + m, s - m * 4, s - m * 2, KEY_COLOR[t - 0x64], s / 4);
        return;
    }
    switch (t) {
    case 0x00: break;
    case 0x01: case 0x05: case 0x36: case 0x37: case 0x38: case 0x1F: case 0x2C:
        rect(layer, x, y, s, s, 0x7A8794, 2, 1, 0x4A5560);
        if (t == 0x1F || t == 0x1E) rect(layer, x + m, y + m, s - 2 * m, s - 2 * m, 0x2F6FE4, 2);
        break;
    case 0x1E: rect(layer, x, y, s, s, 0x7A8794, 2, 1, 0x4A5560); rect(layer, x + m, y + m, s - 2 * m, s - 2 * m, 0x2F6FE4, 2); break;
    case 0x02: rect(layer, x + m, y + m, s - 2 * m, s - 2 * m, 0xE6C229, s / 3, 2, 0x9A7F10); break;
    case 0x03: rect(layer, x, y, s, s, 0x1A5FB4); rect(layer, x + m, y + s / 2 - 1, s - 2 * m, 2, 0x8FBFEF); break;
    case 0x04: rect(layer, x, y, s, s, 0xD8531A); rect(layer, x + m * 2, y + m, s - m * 4, s - m * 2, 0xFFC247, s / 4); break;
    case 0x06: rect(layer, x, y, s, m, 0xC9D1D9); break;
    case 0x07: rect(layer, x, y, m, s, 0xC9D1D9); break;
    case 0x08: rect(layer, x, y + s - m, s, m, 0xC9D1D9); break;
    case 0x09: rect(layer, x + s - m, y, m, s, 0xC9D1D9); break;
    case 0x30: rect(layer, x, y + s - m, s, m, 0xC9D1D9); rect(layer, x + s - m, y, m, s, 0xC9D1D9); break;
    case 0x0B: rect(layer, x + 1, y + 1, s - 2, s - 2, 0x7A5A36, 4); break;
    case 0x0C: case 0x1A: case 0x1B: case 0x1C: case 0x1D: rect(layer, x, y, s, s, 0x9CD7F0); break;
    case 0x0D: case 0x12: case 0x13: case 0x14: case 0x32: rect(layer, x, y, s, s, 0x2D6A4F); text(layer, x, y, s, s, "+", 0xFFFFFF); break;
    case 0x15: case 0x3A: case 0x3B: rect(layer, x + m, y + m, s - 2 * m, s - 2 * m, 0x2EE06A, s / 2, 2, 0xFFFFFF); break;
    case 0x22: rect(layer, x, y, s, s, 0x4A5560, 2, 2, 0xE6C229); text(layer, x, y, s, s, "#", 0xE6C229); break;
    case 0x2A: rect(layer, x + m, y + m, s - 2 * m, s - 2 * m, 0x111111, s / 2, 2, 0xE03A3A); break;
    case 0x2F: rect(layer, x + m, y + m, s - 2 * m, s - 2 * m, 0x2F6FE4, s / 3); text(layer, x, y, s, s, "?", 0xFFFFFF); break;
    case 0x68: rect(layer, x + m, y + m, s - 2 * m, s - 2 * m, 0x1A5FB4, s / 3, 2, 0xFFFFFF); break;
    case 0x69: rect(layer, x + m, y + m, s - 2 * m, s - 2 * m, 0xD8531A, s / 3, 2, 0xFFFFFF); break;
    case 0x6A: rect(layer, x + m, y + m, s - 2 * m, s - 2 * m, 0x9CD7F0, s / 3, 2, 0xFFFFFF); break;
    case 0x6B: rect(layer, x + m, y + m, s - 2 * m, s - 2 * m, 0x7A8794, s / 3, 2, 0xFFFFFF); break;
    default:   // Tiles that are not implemented yet show as plain floor with a faint mark
        rect(layer, x + s / 2 - 1, y + s / 2 - 1, 3, 3, 0x40505F);
        break;
    }
}

void drawBoard(lv_event_t *event)
{
    lv_obj_t *board = lv_event_get_current_target_obj(event);
    lv_layer_t *layer = lv_event_get_layer(event);
    lv_area_t area;
    lv_obj_get_coords(board, &area);
    const int bw = lv_obj_get_width(board), bh = lv_obj_get_height(board);
    rect(layer, area.x1, area.y1, bw, bh, 0x0B1118);
    s_ts = LV_MAX(8, LV_MIN(bw, bh) / VIEW);
    const int span = s_ts * VIEW;
    const int px = area.x1 + (bw - span) / 2, py = area.y1 + (bh - span) / 2;
    const int vx = LV_CLAMP(0, s_game.chipX() - VIEW / 2, Cc::W - VIEW);
    const int vy = LV_CLAMP(0, s_game.chipY() - VIEW / 2, Cc::H - VIEW);
    for (int j = 0; j < VIEW; ++j) {
        for (int i = 0; i < VIEW; ++i) {
            const int mx = vx + i, my = vy + j;
            const int x = px + i * s_ts, y = py + j * s_ts;
            drawTile(layer, x, y, s_ts, s_game.under(mx, my));
            if (s_game.block(mx, my)) rect(layer, x + 2, y + 2, s_ts - 4, s_ts - 4, 0x9A7B4F, 3, 2, 0x5B4526);
        }
    }
    for (unsigned c = 0; c < s_game.creatureCount(); ++c) {
        const auto &m = s_game.creature(c);
        const int i = m.x - vx, j = m.y - vy;
        if (i < 0 || j < 0 || i >= VIEW || j >= VIEW) continue;
        rect(layer, px + i * s_ts + 3, py + j * s_ts + 3, s_ts - 6, s_ts - 6, 0xC03A8F, s_ts / 4, 2, 0xFFFFFF);
    }
    const int ci = s_game.chipX() - vx, cj = s_game.chipY() - vy;
    rect(layer, px + ci * s_ts + 3, py + cj * s_ts + 3, s_ts - 6, s_ts - 6, 0x4FC3F7, s_ts / 3, 2, 0xFFFFFF);
    s_px = px - area.x1;
    s_py = py - area.y1;
}

void refresh()
{
    if (!s_board) return;
    char line[96];
    snprintf(line, sizeof(line), tr(Str::CHIPS_STATUS), unsigned(s_dat.number(s_index)), unsigned(s_game.chipsLeft()),
             s_game.key(0), s_game.key(1), s_game.key(2), s_game.key(3));
    lv_label_set_text(s_info, line);
    if (s_game.showingHint()) lv_label_set_text(s_message, s_game.hint());
    else lv_label_set_text(s_message, s_game.level().title);
    if (s_prompt) {
        lv_obj_delete_async(s_prompt);
        s_prompt = nullptr;
    }
    if (s_game.status() != Cc::Status::PLAYING) {
        const bool won = s_game.status() == Cc::Status::WON;
        s_prompt = Theme::button(lv_obj_get_parent(s_board), tr(won ? Str::CHIPS_NEXT : Str::CHIPS_RETRY),
                                 LV_PCT(70), UiMetrics::buttonH(), won ? Theme::GREEN : Theme::RED);
        lv_obj_align(s_prompt, LV_ALIGN_CENTER, 0, 0);
        lv_obj_add_event_cb(s_prompt, [](lv_event_t *) {
            const bool won = s_game.status() == Cc::Status::WON;
            const unsigned next = won ? s_index + 1 : s_index;
            if (!loadLevel(next < s_dat.count() ? next : 0)) return;
            refresh();
        }, LV_EVENT_CLICKED, nullptr);
    }
    lv_obj_invalidate(s_board);
}

void step()
{
    if (!s_board || s_game.status() != Cc::Status::PLAYING) return;
    lv_area_t a;
    lv_obj_get_coords(s_board, &a);
    const int cx = a.x1 + s_px + (s_game.chipX() - LV_CLAMP(0, s_game.chipX() - VIEW / 2, Cc::W - VIEW)) * s_ts + s_ts / 2;
    const int cy = a.y1 + s_py + (s_game.chipY() - LV_CLAMP(0, s_game.chipY() - VIEW / 2, Cc::H - VIEW)) * s_ts + s_ts / 2;
    const int dx = s_point.x - cx, dy = s_point.y - cy;
    if (abs(dx) < s_ts / 2 && abs(dy) < s_ts / 2) return;   // Tapping Chip himself does nothing
    Cc::Dir d = abs(dx) >= abs(dy) ? (dx > 0 ? Cc::E : Cc::WEST) : (dy > 0 ? Cc::S : Cc::N);
    s_game.move(d);
    refresh();
}

void onTouch(lv_event_t *event)
{
    lv_indev_t *input = lv_indev_active();
    const lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) { s_held = false; return; }
    if (!input) return;
    lv_indev_get_point(input, &s_point);
    if (code == LV_EVENT_PRESSED) {
        s_held = true;
        step();
    }
}

void play()
{
    Theme::setStatusShareAvailable(false);
    lv_obj_t *screen = Theme::screen();
    lv_obj_t *header = Theme::header(screen, tr(Str::CHIPS_TITLE));
    s_info = lv_obj_get_child(header, 0);
    const int w = UiMetrics::screenW(), h = UiMetrics::screenH();
    const int top = LV_MAX(UiMetrics::titleH(), Theme::headerHeight()) + 4;
    const int bottomH = 40;
    auto *back = Theme::button(header, LV_SYMBOL_LEFT, 32, 32, Theme::MUTED);
    lv_obj_set_pos(back, 6, 6);
    lv_obj_add_event_cb(back, [](lv_event_t *) { show(); }, LV_EVENT_CLICKED, nullptr);
    lv_obj_set_pos(s_info, 44, 6);
    lv_obj_set_size(s_info, LV_MAX(1, w - Theme::statusReservedWidth() - 50), my_font_14.line_height);
    lv_obj_set_style_text_font(s_info, &my_font_14, 0);
    lv_label_set_long_mode(s_info, LV_LABEL_LONG_MODE_DOTS);

    s_board = lv_obj_create(screen);
    lv_obj_remove_style_all(s_board);
    lv_obj_set_pos(s_board, 0, top);
    lv_obj_set_size(s_board, w, h - top - bottomH);
    lv_obj_add_flag(s_board, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(s_board, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(s_board, drawBoard, LV_EVENT_DRAW_MAIN, nullptr);
    lv_obj_add_event_cb(s_board, onTouch, LV_EVENT_ALL, nullptr);

    s_message = Theme::label(screen, "", &my_font_14);
    lv_obj_set_size(s_message, w - 8, bottomH);
    lv_label_set_long_mode(s_message, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_pos(s_message, 4, h - bottomH + 2);
    s_prompt = nullptr;
    s_held = false;

    auto *timer = lv_timer_create([](lv_timer_t *) { if (s_held) step(); }, 160, nullptr);
    lv_obj_add_event_cb(screen, [](lv_event_t *event) {
        auto *t = static_cast<lv_timer_t *>(lv_event_get_user_data(event));
        if (lv_event_get_code(event) == LV_EVENT_DELETE) lv_timer_delete(t);
        else if (lv_event_get_code(event) == LV_EVENT_SCREEN_UNLOAD_START &&
                 lv_event_get_target(event) == lv_event_get_current_target(event)) {
            s_board = s_info = s_message = s_prompt = nullptr;
            s_held = false;
        }
    }, LV_EVENT_ALL, timer);
    refresh();
    Theme::loadScreen(screen);
}

}  // namespace

void show()
{
    Theme::setStatusShareAvailable(false);
    s_board = nullptr;
    auto *screen = Theme::screen();
    Theme::header(screen, tr(Str::CHIPS_TITLE));
    auto *list = lv_obj_create(screen);
    lv_obj_remove_style_all(list);
    lv_obj_set_pos(list, 8, UiMetrics::headerH());
    lv_obj_set_size(list, UiMetrics::screenW() - 16, UiMetrics::screenH() - UiMetrics::headerH() - 48);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(list, UiMetrics::cardSpacing(), 0);
    if (!loadFile()) {
        auto *msg = Theme::label(list, tr(Str::CHIPS_NO_FILE), &my_font_14);
        lv_obj_set_width(msg, LV_PCT(100));
        lv_label_set_long_mode(msg, LV_LABEL_LONG_MODE_WRAP);
    } else {
        auto *start = Theme::button(list, tr(Str::CHIPS_START), LV_PCT(100), UiMetrics::buttonH(), Theme::GREEN);
        lv_obj_add_event_cb(start, [](lv_event_t *) {
            if (loadLevel(0)) play();
        }, LV_EVENT_CLICKED, nullptr);
        auto *resume = Theme::button(list, tr(Str::CHIPS_RESUME), LV_PCT(100), UiMetrics::buttonH(), Theme::ACCENT);
        lv_obj_add_event_cb(resume, [](lv_event_t *) { play(); }, LV_EVENT_CLICKED, nullptr);
        if (s_game.level().number == 0) lv_obj_add_flag(resume, LV_OBJ_FLAG_HIDDEN);
    }
    auto *back = Theme::button(screen, tr(Str::BTN_BACK), 100, 34, Theme::MUTED);
    lv_obj_align(back, LV_ALIGN_BOTTOM_MID, 0, -6);
    lv_obj_add_event_cb(back, [](lv_event_t *) { UiYatzy::showMenu(); }, LV_EVENT_CLICKED, nullptr);
    Theme::loadScreen(screen);
}

}  // namespace UiChips
