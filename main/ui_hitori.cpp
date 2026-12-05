#include "ui_hitori.h"

#include <atomic>
#include <stdio.h>
#include <string.h>
#include "board_backlight.h"
#include "esp_log.h"
#include "esp_random.h"
#include "game_players.h"
#include "hitori_game.h"
#include "lang.h"
#include "my_storage.h"
#include "my_sys.h"
#include "my_theme.h"
#include "ui_metrics.h"
#include "ui_yatzy.h"

LV_FONT_DECLARE(my_font_raw_24);

namespace UiHitori {
void show();

namespace {
Hitori::Game s_game;
std::atomic<bool> s_running{false};
bool s_ready = false, s_paused = false, s_checked = false, s_dirty = false, s_wonSaved = false;
bool s_showDuplicates = false;
int s_hintCell = -1;
uint32_t s_hintAt = 0;
uint32_t s_elapsed = 0, s_tick = 0, s_savedAt = 0;
GamePlayers::Session s_players{"/hitori_stats.bin", "hitori"};
uint16_t s_gamePlayer = 0;   // Player credited for the running game; 0 = guest or a game restored after a reboot
uint32_t s_clicks = 0;
bool s_helped = false;
lv_obj_t *s_board = nullptr, *s_info = nullptr, *s_gameScreen = nullptr, *s_winPrompt = nullptr;
lv_obj_t *s_pauseButton = nullptr, *s_dupButton = nullptr;
constexpr const char *UNDO_SYMBOL = "\xef\x83\xa2";

struct Save {
    uint32_t version = 1;
    uint32_t elapsed = 0;
    uint32_t seed = 0;
    uint8_t level = 0;
    uint8_t marks[Hitori::MAX_CELLS]{};
};

Str levelLabel(unsigned level)
{
    static constexpr Str labels[] = {Str::HITORI_LEVEL_1, Str::HITORI_LEVEL_2,
                                     Str::HITORI_LEVEL_3, Str::HITORI_LEVEL_4};
    return labels[level < 4 ? level : 0];
}

void save()
{
    if (!s_ready || !s_dirty) return;
    Save data{};
    data.elapsed = s_elapsed;
    data.seed = s_game.seed();
    data.level = static_cast<uint8_t>(s_game.level());
    memcpy(data.marks, s_game.marks(), s_game.cells());
    MyNvs::Handle h("hitori", false);
    if (!h || !h.setBlob("game", &data, sizeof(data)) || !h.commit()) {
        ESP_LOGE("hitori", "cannot save game");
        return;
    }
    s_dirty = false;
}

bool restore()
{
    MyNvs::Handle h("hitori", true);
    if (!h || h.blobSize("game") != sizeof(Save)) return true;
    Save data{};
    if (!h.getBlob("game", &data, sizeof(data)) || data.version != 1) return true;
    Hitori::Game restored;
    if (!restored.restore(data.level, data.seed, data.marks, Hitori::levelSize(data.level) *
                                                              Hitori::levelSize(data.level))) {
        ESP_LOGE("hitori", "cannot restore puzzle");
        return true;
    }
    s_game = restored;
    s_elapsed = data.elapsed;
    s_wonSaved = s_game.complete();
    s_ready = true;
    return true;
}

void fill(lv_layer_t *layer, int x, int y, int w, int h, uint32_t color)
{
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.bg_color = Theme::c(color);
    d.bg_opa = LV_OPA_COVER;
    lv_area_t a{x, y, x + w - 1, y + h - 1};
    lv_draw_rect(layer, &d, &a);
}

void draw(lv_event_t *event)
{
    lv_obj_t *board = lv_event_get_current_target_obj(event);
    lv_layer_t *layer = lv_event_get_layer(event);
    lv_area_t area;
    lv_obj_get_coords(board, &area);
    const int size = lv_obj_get_width(board);
    fill(layer, area.x1, area.y1, size, size, 0x243044);
    if (s_paused || !s_game.started()) return;
    const unsigned n = s_game.size();
    const int cell = size / n;
    for (unsigned i = 0; i < n * n; ++i) {
        const int x = area.x1 + (i % n) * cell, y = area.y1 + (i / n) * cell;
        const uint8_t mark = s_game.mark(i);
        const bool bad = s_checked && s_game.wrong(i);
        uint32_t bg = 0xFAFAF5, fg = 0x172339;
        if (mark == Hitori::BLACK) { bg = 0x4B5563; fg = 0x9AA5B5; }
        else if (mark == Hitori::CIRCLE) bg = 0xC6E6C8;
        if (bad) bg = 0xF2B8B5;
        fill(layer, x + 1, y + 1, cell - 1, cell - 1, bg);
        if (mark == Hitori::CIRCLE) {
            const int t = LV_MAX(2, cell / 14), pad = LV_MAX(3, cell / 8);
            fill(layer, x + pad, y + pad, cell - 2 * pad, t, 0x2E7D32);
            fill(layer, x + pad, y + cell - pad - t, cell - 2 * pad, t, 0x2E7D32);
            fill(layer, x + pad, y + pad, t, cell - 2 * pad, 0x2E7D32);
            fill(layer, x + cell - pad - t, y + pad, t, cell - 2 * pad, 0x2E7D32);
        }
        if (s_showDuplicates && s_game.conflict(i)) fg = 0xC62828;
        if (int(i) == s_hintCell) {
            const int t = LV_MAX(2, cell / 12);
            fill(layer, x + 1, y + 1, cell - 1, t, 0xF59E0B);
            fill(layer, x + 1, y + cell - t, cell - 1, t, 0xF59E0B);
            fill(layer, x + 1, y + 1, t, cell - 1, 0xF59E0B);
            fill(layer, x + cell - t, y + 1, t, cell - 1, 0xF59E0B);
        }
        char text[2] = {static_cast<char>('0' + s_game.number(i)), 0};
        lv_draw_label_dsc_t d;
        lv_draw_label_dsc_init(&d);
        d.text = text;
        d.text_local = true;
        d.font = MyFonts::fit(&my_font_24, cell - 4);
        d.color = Theme::c(fg);
        d.align = LV_TEXT_ALIGN_CENTER;
        lv_area_t a{x, y + (cell - d.font->line_height) / 2, x + cell - 1, y + cell - 1};
        lv_draw_label(layer, &d, &a);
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
    if (!s_gameScreen || lv_screen_active() != s_gameScreen || !s_game.complete() || s_winPrompt) return;
    s_winPrompt = lv_obj_create(s_gameScreen);
    lv_obj_set_size(s_winPrompt, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_opa(s_winPrompt, LV_OPA_80, 0);
    lv_obj_add_flag(s_winPrompt, LV_OBJ_FLAG_CLICKABLE);
    auto *box = Theme::card(s_winPrompt, UiMetrics::screenW() - 40, 174);
    lv_obj_center(box);
    auto *message = Theme::label(box, tr(Str::SUDOKU_NEXT_PROMPT), &my_font_14);
    lv_obj_set_width(message, LV_PCT(100));
    lv_label_set_long_mode(message, LV_LABEL_LONG_MODE_WRAP);
    auto *back = Theme::button(box, tr(Str::BTN_BACK), 110, 40, Theme::MUTED);
    lv_obj_align(back, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    lv_obj_add_event_cb(back, [](lv_event_t *) { closeWinPrompt(); show(); }, LV_EVENT_CLICKED, nullptr);
    auto *next = Theme::button(box, tr(Str::SUDOKU_NEXT), 126, 40, Theme::ACCENT);
    lv_obj_align(next, LV_ALIGN_BOTTOM_RIGHT, 0, 0);
    lv_obj_add_event_cb(next, [](lv_event_t *) {
        const unsigned level = s_game.level();
        closeWinPrompt();
        startNew(level);
    }, LV_EVENT_CLICKED, nullptr);
}

void refresh()
{
    const bool complete = s_game.complete();
    s_running = !s_paused && !complete;
    lv_label_set_text(lv_obj_get_child(s_pauseButton, 0), s_paused ? LV_SYMBOL_PLAY : LV_SYMBOL_PAUSE);
    if (complete && !s_wonSaved) {
        s_wonSaved = true;
        s_dirty = true;
        save();
        GameStats::Result r;
        r.level = s_game.level();
        r.hinted = s_helped;
        r.seconds = s_elapsed / 1000;
        r.moves = s_clicks;
        GamePlayers::win(s_players, s_gamePlayer, r);
        showWinPrompt();
    }
    char text[72];
    if ((MySys::millis() / 2500) % 2 == 0) {
        snprintf(text, sizeof(text), "%s", tr(Str::HITORI_TITLE));
    } else {
        snprintf(text, sizeof(text), "%s %lu:%02lu", tr(levelLabel(s_game.level())),
                 (unsigned long)(s_elapsed / 60000), (unsigned long)(s_elapsed / 1000 % 60));
    }
    lv_label_set_text(s_info, text);
    lv_obj_invalidate(s_board);
}

void play();

void leave()
{
    save();
    show();
}

void boardClick(lv_event_t *event)
{
    if (s_paused || s_game.complete()) return;
    lv_indev_t *input = lv_indev_active();
    if (!input) return;
    lv_point_t p;
    lv_indev_get_point(input, &p);
    lv_area_t a;
    lv_obj_get_coords(lv_event_get_current_target_obj(event), &a);
    const unsigned n = s_game.size();
    const int cell = lv_obj_get_width(s_board) / int(n);
    const int x = p.x - a.x1, y = p.y - a.y1;
    if (x < 0 || y < 0 || x >= cell * int(n) || y >= cell * int(n)) return;
    s_game.cycle(static_cast<unsigned>(y / cell) * n + static_cast<unsigned>(x / cell));
    s_hintCell = -1;
    s_checked = false;
    s_dirty = true;
    ++s_clicks;
    refresh();
}

void tool(lv_event_t *event)
{
    const auto action = static_cast<unsigned>(reinterpret_cast<uintptr_t>(lv_event_get_user_data(event)));
    if (action == 2) {
        const uint32_t now = MySys::millis();
        if (!s_paused && !s_game.complete() && !Backlight::sleeping()) s_elapsed += now - s_tick;
        s_paused = !s_paused;
        s_tick = now;
        s_dirty = true;
        save();
    } else if (!s_paused && !s_game.complete()) {
        if (action == 0) { if (s_game.undo()) s_dirty = true; s_checked = false; s_hintCell = -1; }
        if (action == 1) s_checked = true;
        if (action == 3) {
            s_showDuplicates = !s_showDuplicates;
            lv_obj_set_style_bg_color(s_dupButton, Theme::c(s_showDuplicates ? Theme::ACCENT : Theme::LINE), 0);
        }
        if (action == 4) {
            const uint32_t now = MySys::millis();
            if (s_hintCell >= 0 && now - s_hintAt <= 5000) {
                if (s_game.applyHint(static_cast<unsigned>(s_hintCell))) { s_dirty = true; s_checked = false; }
                s_hintCell = -1;
            } else {
                unsigned cell = 0;
                s_hintCell = s_game.hint(cell) ? int(cell) : -1;
                if (s_hintCell >= 0) s_helped = true;
                s_hintAt = now;
            }
        }
    }
    refresh();
}

void tick(lv_timer_t *timer)
{
    auto *screen = static_cast<lv_obj_t *>(lv_timer_get_user_data(timer));
    if (lv_screen_active() != screen) return;
    const uint32_t now = MySys::millis();
    if (!s_paused && !s_game.complete() && !Backlight::sleeping()) {
        s_elapsed += now - s_tick;
        s_dirty = true;
    }
    s_tick = now;
    if (s_hintCell >= 0 && now - s_hintAt > 5000) s_hintCell = -1;
    if (now - s_savedAt >= 30000) { s_savedAt = now; save(); }
    refresh();
}

void play()
{
    Theme::setStatusShareAvailable(false);
    lv_obj_t *screen = Theme::screen();
    s_gameScreen = screen;
    lv_obj_t *header = Theme::header(screen, tr(Str::HITORI_TITLE));
    s_info = lv_obj_get_child(header, 0);
    const int w = UiMetrics::screenW(), h = UiMetrics::screenH();
    const int margin = 4, gap = 3;
    const bool landscape = w > h;
    const unsigned n = s_game.size();
    const int top = LV_MAX(UiMetrics::titleH(), Theme::headerHeight()) + 4;
    const int buttonH = LV_MAX(landscape ? 48 : (h <= 500 ? 36 : 50), my_font_24.line_height + 4);
    int side = landscape ? h - top - 8 : h - top - buttonH - gap - margin;
    const int widthSide = (w - 2) / int(n) * int(n);
    if (!landscape && side >= widthSide) side = widthSide;
    else side = side / int(n) * int(n);
    const int controlsX = landscape ? margin + side + 10 : margin;
    const int controlsY = landscape ? top : top + side + gap;
    const int controlsW = landscape ? w - controlsX - margin : w - 2 * margin;
    const int buttonW = landscape ? controlsW : (controlsW - 4 * gap) / 5;

    auto *back = Theme::button(header, LV_SYMBOL_LEFT, 32, 32, Theme::MUTED);
    lv_obj_set_pos(back, 6, 6);
    lv_obj_add_event_cb(back, [](lv_event_t *) { leave(); }, LV_EVENT_CLICKED, nullptr);
    lv_obj_set_pos(s_info, 44, 6);
    lv_obj_set_size(s_info, LV_MAX(1, w - Theme::statusReservedWidth() - 50), my_font_14.line_height);
    lv_obj_set_style_text_font(s_info, &my_font_14, 0);
    lv_label_set_long_mode(s_info, LV_LABEL_LONG_MODE_DOTS);
    s_board = lv_obj_create(screen);
    lv_obj_remove_style_all(s_board);
    lv_obj_set_pos(s_board, landscape ? margin : (w - side) / 2, top);
    lv_obj_set_size(s_board, side, side);
    lv_obj_add_flag(s_board, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(s_board, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(s_board, draw, LV_EVENT_DRAW_MAIN, nullptr);
    lv_obj_add_event_cb(s_board, boardClick, LV_EVENT_CLICKED, nullptr);
    s_hintCell = -1;
    s_showDuplicates = false;
    // Ids select the action in tool(); order gives the on-screen sequence.
    const char *tools[] = {UNDO_SYMBOL, LV_SYMBOL_OK, LV_SYMBOL_PAUSE, "11", "?"};
    static constexpr unsigned order[] = {0, 1, 3, 4, 2};
    for (unsigned slot = 0; slot < 5; ++slot) {
        const unsigned id = order[slot];
        auto *b = Theme::button(screen, tools[id], buttonW, buttonH, Theme::LINE);
        lv_obj_set_style_text_font(lv_obj_get_child(b, 0), &my_font_24, 0);
        lv_obj_set_pos(b, landscape ? controlsX : controlsX + int(slot) * (buttonW + gap),
                       landscape ? controlsY + int(slot) * (buttonH + gap) : controlsY);
        lv_obj_add_event_cb(b, tool, LV_EVENT_CLICKED, reinterpret_cast<void *>(uintptr_t(id)));
        if (id == 2) s_pauseButton = b;
        if (id == 3) s_dupButton = b;
    }
    s_tick = s_savedAt = MySys::millis();
    s_paused = false;
    auto *timer = lv_timer_create(tick, 1000, screen);
    lv_obj_add_event_cb(screen, [](lv_event_t *event) {
        if (lv_event_get_target(event) != lv_event_get_current_target(event)) return;
        auto *timer = static_cast<lv_timer_t *>(lv_event_get_user_data(event));
        if (lv_event_get_code(event) == LV_EVENT_SCREEN_UNLOAD_START) {
            if (lv_event_get_current_target_obj(event) == s_gameScreen) {
                s_running = false;
                save();
                s_board = s_gameScreen = s_winPrompt = s_info = s_pauseButton = s_dupButton = nullptr;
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
    if (!s_game.start(level, esp_random())) {
        ESP_LOGE("hitori", "cannot generate puzzle");
        return;
    }
    s_ready = s_dirty = true;
    s_wonSaved = s_checked = false;
    s_elapsed = 0;
    s_clicks = 0;
    s_helped = false;
    s_gamePlayer = s_players.id;
    GamePlayers::begin(s_players, s_gamePlayer, level);
    save();
    play();
}

void chooseLevel(lv_event_t *event)
{
    const unsigned level = static_cast<unsigned>(reinterpret_cast<uintptr_t>(lv_event_get_user_data(event)));
    if (!s_ready || s_game.complete()) { startNew(level); return; }
    auto *shade = lv_obj_create(lv_screen_active());
    lv_obj_set_size(shade, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_opa(shade, LV_OPA_80, 0);
    auto *box = Theme::card(shade, UiMetrics::screenW() - 40, 190);
    lv_obj_center(box);
    auto *message = Theme::label(box, tr(Str::SUDOKU_REPLACE), &my_font_14);
    lv_obj_set_width(message, LV_PCT(100));
    auto *cancel = Theme::button(box, tr(Str::BTN_CANCEL), 110, 40, Theme::MUTED);
    lv_obj_align(cancel, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    lv_obj_add_event_cb(cancel, [](lv_event_t *e) {
        lv_obj_delete(static_cast<lv_obj_t *>(lv_event_get_user_data(e)));
    }, LV_EVENT_CLICKED, shade);
    auto *ok = Theme::button(box, tr(Str::SUDOKU_NEW), 110, 40, Theme::ACCENT);
    lv_obj_align(ok, LV_ALIGN_BOTTOM_RIGHT, 0, 0);
    lv_obj_add_event_cb(ok, [](lv_event_t *e) {
        startNew(static_cast<unsigned>(reinterpret_cast<uintptr_t>(lv_event_get_user_data(e))));
    }, LV_EVENT_CLICKED, reinterpret_cast<void *>(uintptr_t(level)));
}
}  // namespace

bool running() { return s_running.load(); }

void show()
{
    static bool restoreChecked = false;
    if (!restoreChecked) restoreChecked = restore();
    if (!s_players.chosen) { GamePlayers::pick(s_players, show); return; }
    Theme::setStatusShareAvailable(false);
    auto *screen = Theme::screen();
    Theme::header(screen, tr(Str::HITORI_TITLE));
    auto *list = lv_obj_create(screen);
    lv_obj_remove_style_all(list);
    lv_obj_set_pos(list, 8, UiMetrics::headerH());
    lv_obj_set_size(list, UiMetrics::screenW() - 16, UiMetrics::screenH() - UiMetrics::headerH() - 48);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(list, UiMetrics::cardSpacing(), 0);
    auto *who = Theme::button(list, s_players.name, LV_PCT(100), UiMetrics::buttonH(), Theme::TEAL);
    lv_obj_add_event_cb(who, [](lv_event_t *) { s_players.chosen = false; show(); }, LV_EVENT_CLICKED, nullptr);
    auto *stats = Theme::button(list, tr(Str::STATS_BUTTON), LV_PCT(100), UiMetrics::buttonH(), Theme::LINE);
    lv_obj_add_event_cb(stats, [](lv_event_t *) {
        GamePlayers::showStats(s_players, Hitori::LEVEL_COUNT,
                               [](unsigned i) { return tr(levelLabel(i)); }, show);
    }, LV_EVENT_CLICKED, nullptr);
    if (s_ready && !s_game.complete() && (!s_gamePlayer || s_gamePlayer == s_players.id)) {
        auto *resume = Theme::button(list, tr(Str::SUDOKU_RESUME), LV_PCT(100), UiMetrics::buttonH(), Theme::GREEN);
        lv_obj_add_event_cb(resume, [](lv_event_t *) { play(); }, LV_EVENT_CLICKED, nullptr);
    }
    auto *rules = Theme::label(list, tr(Str::HITORI_RULES), &my_font_14);
    lv_obj_set_width(rules, LV_PCT(100));
    lv_label_set_long_mode(rules, LV_LABEL_LONG_MODE_WRAP);
    for (unsigned i = 0; i < Hitori::LEVEL_COUNT; ++i) {
        auto *b = Theme::menuCard(list, LV_PCT(100), tr(levelLabel(i)), "", nullptr,
                                  LV_SYMBOL_LIST, Theme::GOLD);
        lv_obj_add_event_cb(b, chooseLevel, LV_EVENT_CLICKED, reinterpret_cast<void *>(uintptr_t(i)));
    }
    auto *back = Theme::button(screen, tr(Str::BTN_BACK), 100, 34, Theme::MUTED);
    lv_obj_align(back, LV_ALIGN_BOTTOM_MID, 0, -6);
    lv_obj_add_event_cb(back, [](lv_event_t *) { UiYatzy::showMenu(); }, LV_EVENT_CLICKED, nullptr);
    Theme::loadScreen(screen);
}
}  // namespace UiHitori
