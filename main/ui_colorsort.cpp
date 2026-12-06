#include "ui_colorsort.h"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <new>
#include <stdio.h>
#include <string.h>
#include "colorsort_game.h"
#include "esp_log.h"
#include "esp_random.h"
#include "app_players.h"
#include "lang.h"
#include "lang_game.h"
#include "esp_heap_caps.h"
#include "my_charwheel.h"
#include "my_storage.h"
#include "my_sys.h"
#include "my_theme.h"
#include "player_prefs.h"
#include "ui_metrics.h"
#include "ui_settings.h"
#include "ui_yatzy.h"

namespace UiColorSort {
void show();

namespace {
using ColorSort::CAPACITY;

constexpr uint32_t BG = 0x10202C, TUBE_FILL = 0x1C3142, TUBE_LINE = 0x6B7C8F, AMBER = 0xF59E0B, OK_GREEN = 0x3DBE6A;
constexpr uint32_t COLORS[ColorSort::MAX_COLORS + 1] = {
    // Okabe-Ito colour-blind-safe set (brightened blue for the dark background) plus purple, brown and
    // light grey; patterns (see pattern()) separate the pairs that stay close.
    0, 0xD55E00, 0xE69F00, 0xF0E442, 0xE3E8EC, 0x009E73, 0x56B4E9, 0x3B6FE0, 0x9B59B6, 0xCC79A7, 0x8D5B3A};
constexpr const char *UNDO_SYMBOL = "\xef\x83\xa2";

ColorSort::Game s_game;
std::atomic<bool> s_running{false};
bool s_ready = false, s_dirty = false, s_wonSaved = false, s_loaded = false, s_hintOn = false;
unsigned s_defPatterns = 1;   // Guest default; s_patterns below is the current player's effective value
uint8_t s_own[1] = {PlayerPrefs::INHERIT};
uint16_t s_ownFor = 0xFFFF;
unsigned s_patterns = 1;   // Marks so colours never rely on hue alone: 0 off, 1 symbols, 2 thin stripes
unsigned s_pendingLevel = 0;
int s_sel = -1, s_hintFrom = -1, s_hintTo = -1;
uint32_t s_savedAt = 0, s_hintAt = 0;
lv_obj_t *s_board = nullptr, *s_info = nullptr, *s_gameScreen = nullptr, *s_winPrompt = nullptr, *s_undoButton = nullptr;

struct SaveV3 {
    uint32_t version = 3;
    uint32_t seed = 0;
    uint32_t level = 0;
    uint32_t playerId = 0;
    uint32_t hints = 0;
    uint32_t undos = 0;
    ColorSort::State state;
};

struct Save {
    uint32_t version = 4;
    uint32_t training = 0;
    uint32_t seed = 0;
    uint32_t level = 0;
    uint32_t playerId = 0;
    uint32_t hints = 0;
    uint32_t undos = 0;
    ColorSort::State state;
};

// The player of the current session (picked on entry) and the player the running puzzle belongs to.
bool s_playerChosen = false, s_checkDead = false;
uint16_t s_playerId = 0, s_gamePlayer = 0;
char s_playerName[PLAYER_NAME_CAP] = "";
uint32_t s_hints = 0, s_undos = 0, s_lastPoints = 0, s_lastTotal = 0;
bool s_training = false, s_gameTraining = false;   // Menu choice for new puzzles / the running puzzle
ColorSort::ScoreBook s_book;
bool s_bookLoaded = false;
lv_obj_t *s_buyPrompt = nullptr, *s_deadPrompt = nullptr, *s_wheel = nullptr, *s_playerList = nullptr;

void bookPath(char *out, size_t cap) { MyFat::path(out, cap, "/colorsort_scores.bin"); }

void loadBook()
{
    if (s_bookLoaded) return;
    s_bookLoaded = true;
    s_book = ColorSort::ScoreBook();
    char path[96];
    bookPath(path, sizeof(path));
    FILE *f = fopen(path, "rb");
    if (!f) return;
    fseek(f, 0, SEEK_END);
    const long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size == long(sizeof(ColorSort::ScoreBookV1))) {   // Older file: no spending yet
        auto *old = new (std::nothrow) ColorSort::ScoreBookV1();
        if (old && fread(old, sizeof(*old), 1, f) == 1 && old->valid()) s_book.fromV1(*old);
        delete old;
    } else if (size == long(sizeof(ColorSort::ScoreBook))) {
        auto *tmp = new (std::nothrow) ColorSort::ScoreBook();
        if (tmp && fread(tmp, sizeof(*tmp), 1, f) == 1 && tmp->valid()) s_book = *tmp;
        delete tmp;
    }
    fclose(f);
}

void saveBook()
{
    char path[96];
    bookPath(path, sizeof(path));
    if (!MyFat::writeAtomic(path, nullptr, 0, &s_book, sizeof(s_book))) ESP_LOGE("colorsort", "cannot save scores");
}

uint32_t playerPoints()
{
    loadBook();
    const auto *p = s_playerId ? s_book.find(s_playerId) : nullptr;
    return p ? p->points : 0;
}

uint32_t playerBalance()
{
    loadBook();
    return s_playerId ? s_book.balance(s_playerId) : 0;
}

bool levelOpen(unsigned level) { return !s_playerId || playerPoints() >= ColorSort::unlockPoints(level); }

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
    data.playerId = s_gamePlayer;
    data.hints = s_hints;
    data.undos = s_undos;
    data.training = s_gameTraining ? 1 : 0;
    MyNvs::Handle h("colorsort", false);
    if (!h || !h.setBlob("game", &data, sizeof(data)) || !h.commit()) {
        ESP_LOGE("colorsort", "cannot save game");
        return;
    }
    s_dirty = false;
}

void savePrefs()
{
    const uint8_t prefs[2] = {1, uint8_t(s_defPatterns)};
    MyNvs::Handle h("colorsort", false);
    if (!h || !h.setBlob("prefs", prefs, sizeof(prefs)) || !h.commit()) ESP_LOGE("colorsort", "cannot save settings");
}

void load()
{
    MyNvs::Handle h("colorsort", true);
    if (!h) return;
    uint8_t prefs[2];
    if (h.blobSize("prefs") == sizeof(prefs) && h.getBlob("prefs", prefs, sizeof(prefs)) && prefs[0] == 1) s_defPatterns = prefs[1] <= 2 ? prefs[1] : 1;
    Save data;
    if (h.blobSize("game") == sizeof(SaveV3)) {
        SaveV3 old;
        if (!h.getBlob("game", &old, sizeof(old)) || old.version != 3) return;
        data.seed = old.seed;
        data.level = old.level;
        data.playerId = old.playerId;
        data.hints = old.hints;
        data.undos = old.undos;
        data.state = old.state;
    } else if (h.blobSize("game") != sizeof(Save) || !h.getBlob("game", &data, sizeof(data)) || data.version != 4) {
        return;
    }
    ColorSort::Game restored;
    if (!restored.restore(data.level, data.seed, data.state)) {
        ESP_LOGE("colorsort", "cannot restore game");
        return;
    }
    s_game = restored;
    s_gamePlayer = uint16_t(data.playerId);
    s_hints = data.hints;
    s_undos = data.undos;
    s_gameTraining = data.training != 0;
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

// Colours 1-5 stay plain; 6-10 get 1 px black lines every 4 px. Neighbouring hues differ in direction.
void stripes(lv_layer_t *layer, int x, int y, int w, int h, unsigned c)
{
    if (c < 6) return;
    static const uint8_t dir[11] = {0, 0, 0, 0, 0, 0, 0, 1, 2, 0, 1};   // 0 horizontal, 1 vertical, 2 diagonal
    lv_draw_line_dsc_t d;
    lv_draw_line_dsc_init(&d);
    d.color = lv_color_hex(0x000000);
    d.width = 1;
    auto line = [&](int x1, int y1, int x2, int y2) {
        d.p1.x = x1; d.p1.y = y1; d.p2.x = x2; d.p2.y = y2;
        lv_draw_line(layer, &d);
    };
    switch (dir[c]) {
    case 0: for (int j = 1; j < h; j += 4) line(x, y + j, x + w - 1, y + j); break;
    case 1: for (int i = 1; i < w; i += 4) line(x + i, y, x + i, y + h - 1); break;
    default:
        for (int o = 1 - h; o < w; o += 4) {   // Lines x - y = o, clipped to the box
            const int t0 = std::max(0, -o), t1 = std::min(h - 1, w - 1 - o);
            if (t0 <= t1) line(x + o + t0, y + t0, x + o + t1, y + t1);
        }
        break;
    }
}

// Draws the mark of colour c inside a w*h area. Every colour has its own mark; colour 1 stays plain.
void pattern(lv_layer_t *layer, int x, int y, int w, int h, unsigned c)
{
    if (!s_patterns || c < 1 || c > ColorSort::MAX_COLORS) return;
    if (s_patterns == 2) { stripes(layer, x, y, w, h, c); return; }
    if (c < 2) return;
    const uint32_t col = COLORS[c];
    const unsigned lum = (((col >> 16) & 0xFF) * 299 + ((col >> 8) & 0xFF) * 587 + (col & 0xFF) * 114) / 1000;
    const uint32_t ink = lum > 150 ? 0x10202C : 0xFFFFFF;
    const int u = std::max(2, h / 7), cx = x + w / 2, cy = y + h / 2;
    auto dot = [&](int px, int d) { rect(layer, px - d / 2, cy - d / 2, d, d, ink, LV_RADIUS_CIRCLE); };
    switch (c) {
    case 2: dot(cx, std::max(4, h / 3)); break;
    case 3: { const int d = std::max(6, h / 2); rect(layer, cx - d / 2, cy - d / 2, d, d, 0, LV_RADIUS_CIRCLE, u, ink, LV_OPA_TRANSP); break; }
    case 4: rect(layer, cx - w / 3, cy - u / 2, w * 2 / 3, u, ink, 0); break;
    case 5: dot(x + w / 3, std::max(3, h / 4)); dot(x + w * 2 / 3, std::max(3, h / 4)); break;
    case 6: rect(layer, cx - w / 4, cy - u / 2, w / 2, u, ink, 0); rect(layer, cx - u / 2, cy - h / 3, u, h * 2 / 3, ink, 0); break;
    case 7: for (int i = -1; i <= 1; ++i) rect(layer, cx + i * (w / 4) - u / 2, cy - h / 3, u, h * 2 / 3, ink, 0); break;
    case 8: { const int d = std::max(6, h / 2); rect(layer, cx - d / 2, cy - d / 2, d, d, 0, 0, u, ink, LV_OPA_TRANSP); break; }
    case 9: dot(x + w / 4, std::max(3, h / 5)); dot(cx, std::max(3, h / 5)); dot(x + w * 3 / 4, std::max(3, h / 5)); break;
    default: { const int d = std::max(4, h / 3); rect(layer, x + w / 3 - d / 2, cy - d / 2, d, d, ink, 0); rect(layer, x + w * 2 / 3 - d / 2, cy - d / 2, d, d, ink, 0); break; }
    }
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
            pattern(layer, x + s_g.tubeW / 4, y - capH - 2, s_g.tubeW / 2, capH, st.lockArg[t]);
        }
        if (dots) {   // Above the tube so the layers never cover them
            const int d = std::max(4, s_g.tubeW / 8);
            for (unsigned i = 0; i < dots; ++i)
                rect(layer, x + s_g.tubeW / 2 - int(dots) * d + int(i) * 2 * d + d / 2, y - d - 3, d, d, 0xFFFFFF, d / 2);
        }
        if (closed) {
            const int bw = s_g.tubeW / 2, bh = bw * 3 / 4;
            const int bx = x + (s_g.tubeW - bw) / 2, by = y + s_g.tubeH / 2;
            rect(layer, bx + bw / 6, by - bh, bw * 2 / 3, bh + 2, 0, bw / 3, std::max(2, bw / 8), line, LV_OPA_TRANSP);
            rect(layer, bx, by, bw, bh, line, 3);
            if (st.lockKind[t] == ColorSort::LOCK_COLOR) pattern(layer, bx, by, bw, bh, st.lockArg[t]);
            continue;
        }
        const unsigned hidden = s_game.hiddenLayers(t);
        for (unsigned i = 0; i < st.size[t]; ++i) {
            const int ly = y + s_g.tubeH - 4 - int(i + 1) * s_g.seg;
            if (i < hidden) {
                rect(layer, x + 5, ly + 1, s_g.tubeW - 10, s_g.seg - 2, 0x3A4B5E, std::max(3, s_g.seg / 5));
                lv_draw_label_dsc_t text;
                lv_draw_label_dsc_init(&text);
                text.font = &my_font_14;
                text.color = Theme::c(0xC8D2DC);
                text.align = LV_TEXT_ALIGN_CENTER;
                text.text = "?";
                lv_area_t ta{x + 5, ly + 1 + (s_g.seg - 2 - my_font_14.line_height) / 2, x + s_g.tubeW - 6, ly + s_g.seg};
                lv_draw_label(layer, &text, &ta);
                continue;
            }
            rect(layer, x + 5, ly + 1, s_g.tubeW - 10, s_g.seg - 2, COLORS[st.layers[t][i]], std::max(3, s_g.seg / 5));
            pattern(layer, x + 5, ly + 1, s_g.tubeW - 10, s_g.seg - 2, st.layers[t][i]);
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
    char text[96];
    if (s_lastPoints) snprintf(text, sizeof(text), "%s\n", tr(Str::COLORSORT_WON)), snprintf(text + strlen(text), sizeof(text) - strlen(text), tr(Str::COLORSORT_WON_POINTS), unsigned(s_lastPoints), unsigned(s_lastTotal));
    else snprintf(text, sizeof(text), "%s", tr(Str::COLORSORT_WON));
    auto *message = Theme::label(box, text, &my_font_14);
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

void closeDeadPrompt()
{
    if (!s_deadPrompt) return;
    lv_obj_delete(s_deadPrompt);
    s_deadPrompt = nullptr;
}

void refresh();

void showDeadPrompt()
{
    if (!s_gameScreen || lv_screen_active() != s_gameScreen || s_deadPrompt || s_winPrompt) return;
    s_deadPrompt = lv_obj_create(s_gameScreen);
    lv_obj_set_size(s_deadPrompt, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_opa(s_deadPrompt, LV_OPA_80, 0);
    lv_obj_add_flag(s_deadPrompt, LV_OBJ_FLAG_CLICKABLE);
    auto *box = Theme::card(s_deadPrompt, UiMetrics::screenW() - 40, 174);
    lv_obj_center(box);
    auto *message = Theme::label(box, tr(Str::COLORSORT_DEAD), &my_font_14);
    lv_obj_set_width(message, LV_PCT(100));
    lv_label_set_long_mode(message, LV_LABEL_LONG_MODE_WRAP);
    auto *undo = Theme::button(box, tr(Str::COLORSORT_UNDO), 110, 40, Theme::MUTED);
    lv_obj_align(undo, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    lv_obj_add_event_cb(undo, [](lv_event_t *) {
        closeDeadPrompt();
        if (s_game.undo()) { ++s_undos; s_sel = -1; s_hintOn = false; s_dirty = true; }
        refresh();
    }, LV_EVENT_CLICKED, nullptr);
    auto *fresh = Theme::button(box, tr(Str::COLORSORT_DEAD_NEW), 126, 40, Theme::ACCENT);
    lv_obj_align(fresh, LV_ALIGN_BOTTOM_RIGHT, 0, 0);
    lv_obj_add_event_cb(fresh, [](lv_event_t *) { const unsigned level = s_game.level(); closeDeadPrompt(); startNew(level); },
                        LV_EVENT_CLICKED, nullptr);
}

void refresh()
{
    s_running = !s_game.won();
    if (s_game.won() && !s_wonSaved) {
        s_wonSaved = true;
        s_lastPoints = s_lastTotal = 0;
        if (s_gamePlayer && !s_gameTraining) {
            loadBook();
            s_lastPoints = ColorSort::pointsFor(s_game.level(), s_hints, s_undos);
            if (s_book.award(s_gamePlayer, s_game.level(), s_lastPoints)) saveBook();
            else s_lastPoints = 0;
            const auto *p = s_book.find(s_gamePlayer);
            s_lastTotal = p ? p->points : 0;
        }
        s_dirty = true;
        save();
        showWinPrompt();
    }
    if (s_checkDead) {
        s_checkDead = false;
        if (!s_game.won() && s_game.dead()) showDeadPrompt();
    }
    if (s_undoButton) {
        if (s_game.canUndo()) lv_obj_remove_state(s_undoButton, LV_STATE_DISABLED);
        else lv_obj_add_state(s_undoButton, LV_STATE_DISABLED);
    }
    if (s_info) {
        char line[64];
        if (s_game.stuck()) snprintf(line, sizeof(line), "%s", tr(Str::COLORSORT_STUCK));
        else if (s_gameTraining) snprintf(line, sizeof(line), "%s  %u (%s)", tr(Str::COLORSORT_TRAINING_SHORT), unsigned(s_game.state().moves), tr(Str::COLORSORT_TITLE));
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
        s_checkDead = true;
    } else {
        s_sel = s_game.selectable(unsigned(t)) ? t : -1;
    }
    refresh();
}

void closeBuyPrompt()
{
    if (!s_buyPrompt) return;
    lv_obj_delete(s_buyPrompt);
    s_buyPrompt = nullptr;
}

void rebuildBoard()
{
    if (!s_board) return;
    const int w = UiMetrics::screenW();
    computeGeo(w, lv_obj_get_height(s_board), s_game.state().tubeCount);
}

void applyTube(unsigned cost)
{
    closeBuyPrompt();
    if (cost && !s_book.spend(s_gamePlayer, cost)) return;
    if (!s_game.addTube()) return;
    if (cost) saveBook();
    s_dirty = true;
    save();
    rebuildBoard();
    refresh();
}

void buyTube()
{
    if (s_buyPrompt || !s_game.started() || s_game.won()) return;
    // Training and guests (who earn no points) get the help for free
    if ((s_gameTraining || !s_gamePlayer) && s_game.canAddTube()) { applyTube(0); return; }
    s_buyPrompt = lv_obj_create(s_gameScreen);
    lv_obj_set_size(s_buyPrompt, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_opa(s_buyPrompt, LV_OPA_80, 0);
    lv_obj_add_flag(s_buyPrompt, LV_OBJ_FLAG_CLICKABLE);
    auto *box = Theme::card(s_buyPrompt, UiMetrics::screenW() - 40, 170);
    lv_obj_center(box);
    const unsigned cost = ColorSort::extraTubeCost(s_game.level(), s_game.extraTubes());
    loadBook();
    const unsigned have = s_book.balance(s_gamePlayer);
    char text[160];
    bool canBuy = true;
    if (!s_game.canAddTube()) { snprintf(text, sizeof(text), "%s", tr(Str::COLORSORT_BUY_MAX)); canBuy = false; }
    else if (have < cost) { snprintf(text, sizeof(text), tr(Str::COLORSORT_BUY_NEED), cost, have); canBuy = false; }
    else snprintf(text, sizeof(text), tr(Str::COLORSORT_BUY_ASK), cost, have);
    auto *message = Theme::label(box, text, &my_font_14);
    lv_obj_set_width(message, LV_PCT(100));
    lv_label_set_long_mode(message, LV_LABEL_LONG_MODE_WRAP);
    auto *cancel = Theme::button(box, tr(Str::BTN_BACK), 110, 40, Theme::MUTED);
    lv_obj_align(cancel, canBuy ? LV_ALIGN_BOTTOM_LEFT : LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_add_event_cb(cancel, [](lv_event_t *) { closeBuyPrompt(); }, LV_EVENT_CLICKED, nullptr);
    if (!canBuy) return;
    auto *ok = Theme::button(box, tr(Str::COLORSORT_BUY), 110, 40, Theme::ACCENT);
    lv_obj_align(ok, LV_ALIGN_BOTTOM_RIGHT, 0, 0);
    lv_obj_add_event_cb(ok, [](lv_event_t *e) {
        applyTube(static_cast<unsigned>(reinterpret_cast<uintptr_t>(lv_event_get_user_data(e))));
    }, LV_EVENT_CLICKED, reinterpret_cast<void *>(uintptr_t(cost)));
}

void tool(lv_event_t *event)
{
    const auto action = static_cast<unsigned>(reinterpret_cast<uintptr_t>(lv_event_get_user_data(event)));
    if (s_game.won()) return;
    if (action == 0) {
        if (s_game.undo()) { ++s_undos; s_sel = -1; s_hintOn = false; s_dirty = true; }
    } else if (action == 2) {
        buyTube();
        return;
    } else {
        const uint32_t now = MySys::millis();
        if (s_hintOn && now - s_hintAt <= 5000) {
            if (s_game.pour(unsigned(s_hintFrom), unsigned(s_hintTo))) { s_dirty = true; s_checkDead = true; }
            s_hintOn = false;
        } else {
            ColorSort::Move m;
            s_hintOn = s_game.hint(m);
            if (s_hintOn) { s_hintFrom = m.from; s_hintTo = m.to; ++s_hints; }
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
    const char *tools[] = {UNDO_SYMBOL, "?", "+"};
    const int buttonW = (w - 2 * margin - 2 * gap) / 3;
    for (unsigned id = 0; id < 3; ++id) {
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
                s_board = s_gameScreen = s_winPrompt = s_deadPrompt = s_buyPrompt = s_info = s_undoButton = nullptr;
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
    s_gamePlayer = s_playerId;
    s_gameTraining = s_training;
    s_hints = s_undos = 0;
    save();
    play();
}

void levelPicked(lv_event_t *event)
{
    const unsigned level = static_cast<unsigned>(reinterpret_cast<uintptr_t>(lv_event_get_user_data(event)));
    if (!levelOpen(level)) return;
    if (!s_ready || s_game.won() || s_gamePlayer != s_playerId) { startNew(level); return; }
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
                                                Str::COLORSORT_LEVEL_8, Str::COLORSORT_LEVEL_9, Str::COLORSORT_LEVEL_10};

void showPlayers();

void choosePlayer(uint16_t id, const char *name)
{
    s_playerChosen = true;
    s_playerId = id;
    if (id) snprintf(s_playerName, sizeof(s_playerName), "%s", name);
    else snprintf(s_playerName, sizeof(s_playerName), "%s", tr(Str::PICK_GUEST));
    show();
}

void newPlayerEntered(const char *text, bool confirmed, void *)
{
    if (!confirmed) return;   // The wheel closes itself on BACK
    const int r = Players::add(text);
    if (r < 0) {
        CharWheel::setHint(s_wheel, trPlayerErr(r));
        return;
    }
    char name[PLAYER_NAME_CAP];
    if (!Players::name(uint16_t(r), name, sizeof(name))) snprintf(name, sizeof(name), "%s", text);
    CharWheel::close(s_wheel);
    s_wheel = nullptr;
    choosePlayer(uint16_t(r), name);
}

void showPlayers()
{
    Theme::setStatusShareAvailable(false);
    auto *screen = Theme::screen();
    Theme::header(screen, tr(Str::PICK_CHOOSE));
    auto *list = lv_obj_create(screen);
    lv_obj_remove_style_all(list);
    lv_obj_set_pos(list, 8, UiMetrics::headerH());
    lv_obj_set_size(list, UiMetrics::screenW() - 16, UiMetrics::screenH() - UiMetrics::headerH() - 48);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(list, UiMetrics::cardSpacing(), 0);
    s_playerList = list;
    auto add = [list](const char *text, uint16_t id, uint32_t color) {
        auto *b = Theme::button(list, text, LV_PCT(100), UiMetrics::buttonH(), color);
        lv_obj_add_event_cb(b, [](lv_event_t *e) {
            const uint16_t id = uint16_t(reinterpret_cast<uintptr_t>(lv_event_get_user_data(e)));
            char name[PLAYER_NAME_CAP] = "";
            if (id) Players::name(id, name, sizeof(name));
            choosePlayer(id, name);
        }, LV_EVENT_CLICKED, reinterpret_cast<void *>(uintptr_t(id)));
    };
    add(tr(Str::PICK_GUEST), 0, Theme::LINE);
    auto *fresh = Theme::button(list, tr(Str::PICK_NEW_SAVED), LV_PCT(100), UiMetrics::buttonH(), Theme::GREEN);
    lv_obj_add_event_cb(fresh, [](lv_event_t *) {
        if (s_wheel) return;
        s_wheel = CharWheel::create(lv_screen_active(), 0, 0, UiMetrics::screenW(), UiMetrics::screenH(), tr(Str::PICK_NEW),
                                    "", PLAYER_NAME_CAP - 1, false, newPlayerEntered, nullptr);
        lv_obj_add_event_cb(s_wheel, [](lv_event_t *) { s_wheel = nullptr; }, LV_EVENT_DELETE, nullptr);
    }, LV_EVENT_CLICKED, nullptr);
    auto *db = static_cast<PlayerDb *>(heap_caps_malloc(sizeof(PlayerDb), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    auto *idx = db ? static_cast<uint8_t *>(heap_caps_malloc(PLAYER_MAX, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)) : nullptr;
    if (db && idx) {
        Players::snapshot(*db);
        const int n = db->sortedIndices(idx);
        for (int i = 0; i < n; ++i) add(db->items[idx[i]].name, db->items[idx[i]].id, Theme::TEAL);
    }
    heap_caps_free(idx);
    heap_caps_free(db);
    auto *back = Theme::button(screen, tr(Str::BTN_BACK), 100, 34, Theme::MUTED);
    lv_obj_align(back, LV_ALIGN_BOTTOM_MID, 0, -6);
    lv_obj_add_event_cb(back, [](lv_event_t *) { UiYatzy::showMenu(); }, LV_EVENT_CLICKED, nullptr);
    Theme::loadScreen(screen);
}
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

static void syncPrefs()
{
    const uint16_t id = s_playerChosen ? s_playerId : 0;
    if (id != s_ownFor) {
        s_ownFor = id;
        PlayerPrefs::load(char(99), id, s_own);
    }
    const unsigned v = s_own[0] != PlayerPrefs::INHERIT ? s_own[0] : s_defPatterns;
    s_patterns = v <= 2 ? v : 1;
}

void appliesTo(char *out, size_t cap)
{
    PlayerPrefs::appliesTo(out, cap, s_playerChosen ? s_playerId : 0, s_playerName);
}

const char *patternsLabel()
{
    ensureLoaded();
    syncPrefs();
    return tr(s_patterns == 2 ? Str::COLORSORT_PATTERNS_STRIPES : s_patterns ? Str::COLORSORT_PATTERNS_ON : Str::COLORSORT_PATTERNS_OFF);
}

void togglePatterns()
{
    ensureLoaded();
    syncPrefs();
    const uint8_t next = uint8_t((s_patterns + 1) % 3);
    if (s_playerChosen && s_playerId) {
        s_own[0] = next;
        PlayerPrefs::save(char(99), s_playerId, s_own);
    } else {
        s_defPatterns = next;
        savePrefs();
    }
    syncPrefs();
}

void show()
{
    ensureLoaded();
    syncPrefs();
    if (!s_playerChosen) { showPlayers(); return; }
    Theme::setStatusShareAvailable(false);
    auto *screen = Theme::screen();
    Theme::header(screen, tr(Str::COLORSORT_TITLE));
    auto *list = lv_obj_create(screen);
    lv_obj_remove_style_all(list);
    lv_obj_set_pos(list, 8, UiMetrics::headerH());
    lv_obj_set_size(list, UiMetrics::screenW() - 16, UiMetrics::screenH() - UiMetrics::headerH() - 48);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(list, UiMetrics::cardSpacing(), 0);
    char who[96];
    snprintf(who, sizeof(who), tr(Str::COLORSORT_PLAYER_INFO), s_playerName, unsigned(playerBalance()), unsigned(playerPoints()));
    auto *player = Theme::button(list, who, LV_PCT(100), UiMetrics::buttonH(), Theme::LINE);
    lv_obj_add_event_cb(player, [](lv_event_t *) { s_playerChosen = false; show(); }, LV_EVENT_CLICKED, nullptr);
    if (s_playerId) {
        auto *train = Theme::button(list, tr(s_training ? Str::COLORSORT_TRAINING_ON : Str::COLORSORT_TRAINING_OFF), LV_PCT(100), UiMetrics::buttonH(), s_training ? Theme::GREEN : Theme::LINE);
        lv_obj_add_event_cb(train, [](lv_event_t *) { s_training = !s_training; show(); }, LV_EVENT_CLICKED, nullptr);
    }
    if (s_ready && !s_game.won() && s_gamePlayer == s_playerId) {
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
        const bool open = levelOpen(level);
        char text[96];
        if (open) snprintf(text, sizeof(text), "%s", tr(LEVEL_TEXT[level]));
        else snprintf(text, sizeof(text), "%s\n", tr(LEVEL_TEXT[level])), snprintf(text + strlen(text), sizeof(text) - strlen(text), tr(Str::COLORSORT_LEVEL_LOCKED), unsigned(ColorSort::unlockPoints(level)));
        auto *b = Theme::button(list, text, LV_PCT(100), UiMetrics::buttonH(), open ? Theme::ACCENT : Theme::MUTED);
        if (!open) lv_obj_add_state(b, LV_STATE_DISABLED);
        lv_obj_add_event_cb(b, levelPicked, LV_EVENT_CLICKED, reinterpret_cast<void *>(uintptr_t(level)));
    }
    auto *rules = Theme::label(list, tr(Str::COLORSORT_RULES), &my_font_14);
    lv_obj_set_width(rules, LV_PCT(100));
    lv_label_set_long_mode(rules, LV_LABEL_LONG_MODE_WRAP);
    auto *settings = Theme::button(list, tr(Str::MENU_SETTINGS_GAME), LV_PCT(100), UiMetrics::buttonH(), Theme::TEAL);
    lv_obj_add_event_cb(settings, [](lv_event_t *) { UiSettings::showForGame(UiSettings::Game::COLORSORT, show); }, LV_EVENT_CLICKED, nullptr);
    auto *back = Theme::button(screen, tr(Str::BTN_BACK), 100, 34, Theme::MUTED);
    lv_obj_align(back, LV_ALIGN_BOTTOM_MID, 0, -6);
    lv_obj_add_event_cb(back, [](lv_event_t *) { UiYatzy::showMenu(); }, LV_EVENT_CLICKED, nullptr);
    Theme::loadScreen(screen);
}
}  // namespace UiColorSort
