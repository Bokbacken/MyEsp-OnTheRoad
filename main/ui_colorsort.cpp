#include "ui_colorsort.h"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <stdio.h>
#include <string.h>
#include "colorsort_game.h"
#include "esp_log.h"
#include "esp_random.h"
#include "lang.h"
#include "my_storage.h"
#include "my_sys.h"
#include "my_theme.h"
#include "ui_metrics.h"
#include "ui_yatzy.h"

namespace UiColorSort {
void show();

namespace {
using ColorSort::CAPACITY;

constexpr uint32_t BG = 0x10202C, TUBE_FILL = 0x1C3142, TUBE_LINE = 0x6B7C8F, AMBER = 0xF59E0B, OK_GREEN = 0x3DBE6A;
constexpr uint32_t COLORS[ColorSort::MAX_COLORS + 1] = {
    0, 0xD9363E, 0xF28C28, 0xF2D030, 0x8BC34A, 0x1E8E4A, 0x37C6E8, 0x2F5FD0, 0x8E44AD, 0xF48FB1, 0x8D5B3A};
constexpr const char *UNDO_SYMBOL = "\xef\x83\xa2";

ColorSort::Game s_game;
std::atomic<bool> s_running{false};
bool s_ready = false, s_dirty = false, s_wonSaved = false, s_loaded = false, s_hintOn = false;
unsigned s_pendingLevel = 0;
int s_sel = -1, s_hintFrom = -1, s_hintTo = -1;
uint32_t s_savedAt = 0, s_hintAt = 0;
lv_obj_t *s_board = nullptr, *s_info = nullptr, *s_gameScreen = nullptr, *s_winPrompt = nullptr, *s_undoButton = nullptr;

struct Save {
    uint32_t version = 2;
    uint32_t seed = 0;
    uint32_t level = 0;
    ColorSort::State state;
};

struct Geo {
    int w = 0, h = 0, perRow = 0, rows = 0, cellW = 0, cellH = 0, tubeW = 0, seg = 0, tubeH = 0, padX = 0, top = 0;
} s_g;

void save()
{
    if (!s_ready || !s_dirty) return;
    Save data;
    data.seed = s_game.seed();
    data.level = s_game.level();
    data.state = s_game.state();
    MyNvs::Handle h("colorsort", false);
    if (!h || !h.setBlob("game", &data, sizeof(data)) || !h.commit()) {
        ESP_LOGE("colorsort", "cannot save game");
        return;
    }
    s_dirty = false;
}

void load()
{
    MyNvs::Handle h("colorsort", true);
    if (!h) return;
    Save data;
    if (h.blobSize("game") != sizeof(Save) || !h.getBlob("game", &data, sizeof(data)) || data.version != 2) return;
    ColorSort::Game restored;
    if (!restored.restore(data.level, data.seed, data.state)) {
        ESP_LOGE("colorsort", "cannot restore game");
        return;
    }
    s_game = restored;
    s_wonSaved = s_game.won();
    s_ready = true;
}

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

void computeGeo(int w, int h, unsigned tubes)
{
    s_g.w = w;
    s_g.h = h;
    s_g.rows = tubes <= 7 ? 1 : 2;
    s_g.perRow = int((tubes + unsigned(s_g.rows) - 1) / unsigned(s_g.rows));
    s_g.cellW = w / s_g.perRow;
    s_g.cellH = h / s_g.rows;
    s_g.tubeW = std::min(s_g.cellW - 8, 64);
    const int lift = 0;
    s_g.seg = std::min(s_g.tubeW - 10, (s_g.cellH - 22 - lift) / int(CAPACITY));
    s_g.tubeH = int(CAPACITY) * s_g.seg + 8;
    s_g.padX = (w - s_g.perRow * s_g.cellW) / 2;
    s_g.top = (s_g.cellH - s_g.tubeH) / 2;
}

int tubeX(unsigned t) { return s_g.padX + int(t % unsigned(s_g.perRow)) * s_g.cellW + (s_g.cellW - s_g.tubeW) / 2; }
int tubeY(unsigned t) { return int(t / unsigned(s_g.perRow)) * s_g.cellH + s_g.top; }

int tubeAt(int px, int py)
{
    const int col = (px - s_g.padX) / s_g.cellW, row = py / s_g.cellH;
    if (px < s_g.padX || col < 0 || col >= s_g.perRow || row < 0 || row >= s_g.rows) return -1;
    const int t = row * s_g.perRow + col;
    return t < int(s_game.state().tubeCount) ? t : -1;
}

void drawBoard(lv_event_t *event)
{
    lv_obj_t *board = lv_event_get_current_target_obj(event);
    lv_layer_t *layer = lv_event_get_layer(event);
    lv_area_t area;
    lv_obj_get_coords(board, &area);
    const int ox = area.x1, oy = area.y1;
    rect(layer, ox, oy, lv_obj_get_width(board), lv_obj_get_height(board), BG);
    if (!s_game.started()) return;
    const auto &st = s_game.state();
    for (unsigned t = 0; t < st.tubeCount; ++t) {
        const int x = ox + tubeX(t);
        int y = oy + tubeY(t);
        uint32_t line = TUBE_LINE;
        if (s_game.tubeDone(t)) line = OK_GREEN;
        if (int(t) == s_sel) { line = AMBER; y -= s_g.seg / 2; }
        if (s_hintOn && int(t) == s_hintFrom) line = AMBER;
        if (s_hintOn && int(t) == s_hintTo) line = OK_GREEN;
        const bool closed = s_game.locked(t);
        // Tube locks are paired by number: dots on the locked tube and on its key tube.
        unsigned dots = 0;
        for (unsigned u = 0, n = 0; u < st.tubeCount; ++u) {
            if (st.lockKind[u] != ColorSort::LOCK_TUBE) continue;
            ++n;
            if (u == t || st.lockArg[u] == t) dots = n;
        }
        if (closed) line = st.lockKind[t] == ColorSort::LOCK_COLOR ? COLORS[st.lockArg[t]] : 0xFFFFFF;
        rect(layer, x, y, s_g.tubeW, s_g.tubeH, closed ? 0x0B141C : TUBE_FILL, s_g.tubeW / 3, closed ? 4 : 2, line);
        if (st.lockKind[t] == ColorSort::ONLY_COLOR) {   // Receiver: colour cap marks the only colour it accepts
            const int capH = std::max(6, s_g.seg / 3);
            rect(layer, x - 2, y - capH - 2, s_g.tubeW + 4, capH, COLORS[st.lockArg[t]], capH / 2, 2, 0xFFFFFF);
        }
        if (dots) {
            const int d = std::max(4, s_g.tubeW / 8);
            for (unsigned i = 0; i < dots; ++i)
                rect(layer, x + s_g.tubeW / 2 - int(dots) * d + int(i) * 2 * d + d / 2, y + s_g.tubeH - 2 * d, d, d, 0xFFFFFF, d / 2);
        }
        if (closed) {
            const int bw = s_g.tubeW / 2, bh = bw * 3 / 4;
            const int bx = x + (s_g.tubeW - bw) / 2, by = y + s_g.tubeH / 2;
            rect(layer, bx + bw / 6, by - bh, bw * 2 / 3, bh + 2, 0, bw / 3, std::max(2, bw / 8), line, LV_OPA_TRANSP);
            rect(layer, bx, by, bw, bh, line, 3);
            continue;
        }
        for (unsigned i = 0; i < st.size[t]; ++i) {
            const int ly = y + s_g.tubeH - 4 - int(i + 1) * s_g.seg;
            rect(layer, x + 5, ly + 1, s_g.tubeW - 10, s_g.seg - 2, COLORS[st.layers[t][i]], std::max(3, s_g.seg / 5));
        }
    }
}

void closeWinPrompt()
{
    if (!s_winPrompt) return;
    lv_obj_delete(s_winPrompt);
    s_winPrompt = nullptr;
}

void startNew(unsigned level);

void showWinPrompt()
{
    if (!s_gameScreen || lv_screen_active() != s_gameScreen || !s_game.won() || s_winPrompt) return;
    s_winPrompt = lv_obj_create(s_gameScreen);
    lv_obj_set_size(s_winPrompt, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_opa(s_winPrompt, LV_OPA_80, 0);
    lv_obj_add_flag(s_winPrompt, LV_OBJ_FLAG_CLICKABLE);
    auto *box = Theme::card(s_winPrompt, UiMetrics::screenW() - 40, 174);
    lv_obj_center(box);
    auto *message = Theme::label(box, tr(Str::COLORSORT_WON), &my_font_14);
    lv_obj_set_width(message, LV_PCT(100));
    lv_label_set_long_mode(message, LV_LABEL_LONG_MODE_WRAP);
    auto *back = Theme::button(box, tr(Str::BTN_BACK), 110, 40, Theme::MUTED);
    lv_obj_align(back, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    lv_obj_add_event_cb(back, [](lv_event_t *) { closeWinPrompt(); show(); }, LV_EVENT_CLICKED, nullptr);
    auto *next = Theme::button(box, tr(Str::COLORSORT_NEXT), 126, 40, Theme::ACCENT);
    lv_obj_align(next, LV_ALIGN_BOTTOM_RIGHT, 0, 0);
    lv_obj_add_event_cb(next, [](lv_event_t *) { const unsigned level = s_game.level(); closeWinPrompt(); startNew(level); },
                        LV_EVENT_CLICKED, nullptr);
}

void refresh()
{
    s_running = !s_game.won();
    if (s_game.won() && !s_wonSaved) {
        s_wonSaved = true;
        s_dirty = true;
        save();
        showWinPrompt();
    }
    if (s_undoButton) {
        if (s_game.canUndo()) lv_obj_remove_state(s_undoButton, LV_STATE_DISABLED);
        else lv_obj_add_state(s_undoButton, LV_STATE_DISABLED);
    }
    if (s_info) {
        char line[64];
        if (s_game.stuck()) snprintf(line, sizeof(line), "%s", tr(Str::COLORSORT_STUCK));
        else snprintf(line, sizeof(line), "%s  %u", tr(Str::COLORSORT_TITLE), unsigned(s_game.state().moves));
        lv_label_set_text(s_info, line);
    }
    if (s_board) lv_obj_invalidate(s_board);
}

void boardRelease(lv_event_t *event)
{
    if (s_game.won()) return;
    lv_indev_t *input = lv_indev_active();
    if (!input) return;
    lv_point_t p;
    lv_indev_get_point(input, &p);
    lv_area_t a;
    lv_obj_get_coords(lv_event_get_current_target_obj(event), &a);
    const int t = tubeAt(p.x - a.x1, p.y - a.y1);
    s_hintOn = false;
    if (t < 0) {
        s_sel = -1;
    } else if (s_sel < 0) {
        s_sel = s_game.selectable(unsigned(t)) ? t : -1;
    } else if (s_sel == t) {
        s_sel = -1;
    } else if (s_game.pour(unsigned(s_sel), unsigned(t))) {
        s_sel = -1;
        s_dirty = true;
    } else {
        s_sel = s_game.selectable(unsigned(t)) ? t : -1;
    }
    refresh();
}

void tool(lv_event_t *event)
{
    const auto action = static_cast<unsigned>(reinterpret_cast<uintptr_t>(lv_event_get_user_data(event)));
    if (s_game.won()) return;
    if (action == 0) {
        if (s_game.undo()) { s_sel = -1; s_hintOn = false; s_dirty = true; }
    } else {
        const uint32_t now = MySys::millis();
        if (s_hintOn && now - s_hintAt <= 5000) {
            if (s_game.pour(unsigned(s_hintFrom), unsigned(s_hintTo))) s_dirty = true;
            s_hintOn = false;
        } else {
            ColorSort::Move m;
            s_hintOn = s_game.hint(m);
            if (s_hintOn) { s_hintFrom = m.from; s_hintTo = m.to; }
            s_hintAt = now;
        }
        s_sel = -1;
    }
    refresh();
}

void tick(lv_timer_t *timer)
{
    auto *screen = static_cast<lv_obj_t *>(lv_timer_get_user_data(timer));
    if (lv_screen_active() != screen) return;
    const uint32_t now = MySys::millis();
    if (s_hintOn && now - s_hintAt > 5000) {
        s_hintOn = false;
        if (s_board) lv_obj_invalidate(s_board);
    }
    if (now - s_savedAt >= 30000) { s_savedAt = now; save(); }
}

void play()
{
    Theme::setStatusShareAvailable(false);
    lv_obj_t *screen = Theme::screen();
    s_gameScreen = screen;
    lv_obj_t *header = Theme::header(screen, tr(Str::COLORSORT_TITLE));
    s_info = lv_obj_get_child(header, 0);
    const int w = UiMetrics::screenW(), h = UiMetrics::screenH();
    const int margin = 4, gap = 3;
    const int top = LV_MAX(UiMetrics::titleH(), Theme::headerHeight()) + 4;
    const int buttonH = LV_MAX(h <= 500 ? 36 : 50, my_font_24.line_height + 4);
    const int boardH = h - top - buttonH - margin * 2;
    computeGeo(w, boardH, s_game.state().tubeCount);

    auto *back = Theme::button(header, LV_SYMBOL_LEFT, 32, 32, Theme::MUTED);
    lv_obj_set_pos(back, 6, 6);
    lv_obj_add_event_cb(back, [](lv_event_t *) { save(); show(); }, LV_EVENT_CLICKED, nullptr);
    lv_obj_set_pos(s_info, 44, 6);
    lv_obj_set_size(s_info, LV_MAX(1, w - Theme::statusReservedWidth() - 50), my_font_14.line_height);
    lv_obj_set_style_text_font(s_info, &my_font_14, 0);
    lv_label_set_long_mode(s_info, LV_LABEL_LONG_MODE_DOTS);

    s_board = lv_obj_create(screen);
    lv_obj_remove_style_all(s_board);
    lv_obj_set_pos(s_board, 0, top);
    lv_obj_set_size(s_board, w, boardH);
    lv_obj_add_flag(s_board, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(s_board, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(s_board, drawBoard, LV_EVENT_DRAW_MAIN, nullptr);
    lv_obj_add_event_cb(s_board, boardRelease, LV_EVENT_CLICKED, nullptr);

    s_sel = -1;
    s_hintOn = false;
    const char *tools[] = {UNDO_SYMBOL, "?"};
    const int buttonW = (w - 2 * margin - gap) / 2;
    for (unsigned id = 0; id < 2; ++id) {
        auto *b = Theme::button(screen, tools[id], buttonW, buttonH, Theme::LINE);
        lv_obj_set_style_text_font(lv_obj_get_child(b, 0), &my_font_24, 0);
        lv_obj_set_pos(b, margin + int(id) * (buttonW + gap), h - buttonH - margin);
        lv_obj_add_event_cb(b, tool, LV_EVENT_CLICKED, reinterpret_cast<void *>(uintptr_t(id)));
        if (id == 0) s_undoButton = b;
    }
    s_savedAt = MySys::millis();
    auto *timer = lv_timer_create(tick, 1000, screen);
    lv_obj_add_event_cb(screen, [](lv_event_t *event) {
        if (lv_event_get_target(event) != lv_event_get_current_target(event)) return;
        auto *timer = static_cast<lv_timer_t *>(lv_event_get_user_data(event));
        if (lv_event_get_code(event) == LV_EVENT_SCREEN_UNLOAD_START) {
            if (lv_event_get_current_target_obj(event) == s_gameScreen) {
                s_running = false;
                save();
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

void startNew(unsigned level)
{
    if (!s_game.start(level, esp_random())) return;
    s_ready = s_dirty = true;
    s_wonSaved = false;
    save();
    play();
}

void levelPicked(lv_event_t *event)
{
    const unsigned level = static_cast<unsigned>(reinterpret_cast<uintptr_t>(lv_event_get_user_data(event)));
    if (!s_ready || s_game.won()) { startNew(level); return; }
    s_pendingLevel = level;
    auto *shade = lv_obj_create(lv_screen_active());
    lv_obj_set_size(shade, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_opa(shade, LV_OPA_80, 0);
    auto *box = Theme::card(shade, UiMetrics::screenW() - 40, 190);
    lv_obj_center(box);
    auto *message = Theme::label(box, tr(Str::COLORSORT_REPLACE), &my_font_14);
    lv_obj_set_width(message, LV_PCT(100));
    auto *cancel = Theme::button(box, tr(Str::BTN_CANCEL), 110, 40, Theme::MUTED);
    lv_obj_align(cancel, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    lv_obj_add_event_cb(cancel, [](lv_event_t *e) {
        lv_obj_delete(static_cast<lv_obj_t *>(lv_event_get_user_data(e)));
    }, LV_EVENT_CLICKED, shade);
    auto *ok = Theme::button(box, tr(Str::COLORSORT_NEW), 110, 40, Theme::ACCENT);
    lv_obj_align(ok, LV_ALIGN_BOTTOM_RIGHT, 0, 0);
    lv_obj_add_event_cb(ok, [](lv_event_t *) { startNew(s_pendingLevel); }, LV_EVENT_CLICKED, nullptr);
}

const Str LEVEL_TEXT[ColorSort::LEVEL_COUNT] = {Str::COLORSORT_LEVEL_1, Str::COLORSORT_LEVEL_2, Str::COLORSORT_LEVEL_3,
                                                Str::COLORSORT_LEVEL_4,
                                                Str::COLORSORT_LEVEL_5, Str::COLORSORT_LEVEL_6, Str::COLORSORT_LEVEL_7,
                                                Str::COLORSORT_LEVEL_8};
}  // namespace

bool running() { return s_running.load(); }

void show()
{
    if (!s_loaded) {
        s_loaded = true;
        load();
    }
    Theme::setStatusShareAvailable(false);
    auto *screen = Theme::screen();
    Theme::header(screen, tr(Str::COLORSORT_TITLE));
    auto *list = lv_obj_create(screen);
    lv_obj_remove_style_all(list);
    lv_obj_set_pos(list, 8, UiMetrics::headerH());
    lv_obj_set_size(list, UiMetrics::screenW() - 16, UiMetrics::screenH() - UiMetrics::headerH() - 48);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(list, UiMetrics::cardSpacing(), 0);
    if (s_ready && !s_game.won()) {
        auto *resume = Theme::button(list, tr(Str::COLORSORT_RESUME), LV_PCT(100), UiMetrics::buttonH(), Theme::GREEN);
        lv_obj_add_event_cb(resume, [](lv_event_t *) { play(); }, LV_EVENT_CLICKED, nullptr);
        auto *again = Theme::button(list, tr(Str::COLORSORT_RESTART), LV_PCT(100), UiMetrics::buttonH(), Theme::TEAL);
        lv_obj_add_event_cb(again, [](lv_event_t *) {
            if (!s_game.restart()) return;
            s_dirty = true;
            save();
            play();
        }, LV_EVENT_CLICKED, nullptr);
    }
    for (unsigned level = 0; level < ColorSort::LEVEL_COUNT; ++level) {
        auto *b = Theme::button(list, tr(LEVEL_TEXT[level]), LV_PCT(100), UiMetrics::buttonH(), Theme::ACCENT);
        lv_obj_add_event_cb(b, levelPicked, LV_EVENT_CLICKED, reinterpret_cast<void *>(uintptr_t(level)));
    }
    auto *rules = Theme::label(list, tr(Str::COLORSORT_RULES), &my_font_14);
    lv_obj_set_width(rules, LV_PCT(100));
    lv_label_set_long_mode(rules, LV_LABEL_LONG_MODE_WRAP);
    auto *back = Theme::button(screen, tr(Str::BTN_BACK), 100, 34, Theme::MUTED);
    lv_obj_align(back, LV_ALIGN_BOTTOM_MID, 0, -6);
    lv_obj_add_event_cb(back, [](lv_event_t *) { UiYatzy::showMenu(); }, LV_EVENT_CLICKED, nullptr);
    Theme::loadScreen(screen);
}
}  // namespace UiColorSort
