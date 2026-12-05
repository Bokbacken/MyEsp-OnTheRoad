#include "game_players.h"

#include <new>
#include <stdio.h>
#include <string.h>
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "lang.h"
#include "lang_game.h"
#include "my_charwheel.h"
#include "my_storage.h"
#include "my_theme.h"
#include "ui_metrics.h"
#include "ui_yatzy.h"

namespace GamePlayers {
namespace {
using GameStats::Book;

Session *s_cur = nullptr;
void (*s_done)() = nullptr;
lv_obj_t *s_wheel = nullptr;

Book *loadBook(const Session &s)
{
    auto *mem = heap_caps_malloc(sizeof(Book), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!mem) return nullptr;
    auto *book = new (mem) Book();
    char path[96];
    MyFat::path(path, sizeof(path), s.file);
    if (FILE *f = fopen(path, "rb")) {
        if (fread(book, sizeof(*book), 1, f) != 1 || !book->valid()) *book = Book();
        fclose(f);
    }
    return book;
}

void saveBook(const Session &s, const Book *book)
{
    char path[96];
    MyFat::path(path, sizeof(path), s.file);
    if (!MyFat::writeAtomic(path, nullptr, 0, book, sizeof(*book))) ESP_LOGE(s.tag, "cannot save statistics");
}

void freeBook(Book *book)
{
    if (!book) return;
    book->~Book();
    heap_caps_free(book);
}

void choose(uint16_t id, const char *name)
{
    s_cur->chosen = true;
    s_cur->id = id;
    if (id) snprintf(s_cur->name, sizeof(s_cur->name), "%s", name);
    else snprintf(s_cur->name, sizeof(s_cur->name), "%s", tr(Str::PICK_GUEST));
    s_done();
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
    choose(uint16_t(r), name);
}

void fmtTime(char *out, size_t cap, uint32_t seconds)
{
    if (!seconds) snprintf(out, cap, "-");
    else if (seconds >= 3600) snprintf(out, cap, "%lu:%02lu:%02lu", (unsigned long)(seconds / 3600),
                                       (unsigned long)(seconds / 60 % 60), (unsigned long)(seconds % 60));
    else snprintf(out, cap, "%lu:%02lu", (unsigned long)(seconds / 60), (unsigned long)(seconds % 60));
}
}  // namespace

void pick(Session &s, void (*done)())
{
    s_cur = &s;
    s_done = done;
    Theme::setStatusShareAvailable(false);
    auto *screen = Theme::screen();
    Theme::header(screen, tr(Str::PICK_CHOOSE));
    auto *list = lv_obj_create(screen);
    lv_obj_remove_style_all(list);
    lv_obj_set_pos(list, 8, UiMetrics::headerH());
    lv_obj_set_size(list, UiMetrics::screenW() - 16, UiMetrics::screenH() - UiMetrics::headerH() - 48);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(list, UiMetrics::cardSpacing(), 0);
    auto add = [list](const char *text, uint16_t id, uint32_t color) {
        auto *b = Theme::button(list, text, LV_PCT(100), UiMetrics::buttonH(), color);
        lv_obj_add_event_cb(b, [](lv_event_t *e) {
            const uint16_t id = uint16_t(reinterpret_cast<uintptr_t>(lv_event_get_user_data(e)));
            char name[PLAYER_NAME_CAP] = "";
            if (id) Players::name(id, name, sizeof(name));
            choose(id, name);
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

void begin(Session &s, uint16_t playerId, unsigned level)
{
    if (!playerId) return;
    Book *book = loadBook(s);
    if (book && book->begin(playerId, level)) saveBook(s, book);
    freeBook(book);
}

void win(Session &s, uint16_t playerId, const GameStats::Result &r)
{
    if (!playerId) return;
    Book *book = loadBook(s);
    if (book && book->win(playerId, r)) saveBook(s, book);
    freeBook(book);
}

void showStats(Session &s, unsigned levels, const char *(*levelName)(unsigned), void (*back)())
{
    static void (*s_back)() = nullptr;
    s_back = back;
    Theme::setStatusShareAvailable(false);
    auto *screen = Theme::screen();
    Theme::header(screen, tr(Str::STATS_TITLE));
    auto *list = lv_obj_create(screen);
    lv_obj_remove_style_all(list);
    lv_obj_set_pos(list, 8, UiMetrics::headerH());
    lv_obj_set_size(list, UiMetrics::screenW() - 16, UiMetrics::screenH() - UiMetrics::headerH() - 48);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(list, UiMetrics::cardSpacing(), 0);
    auto text = [list](const char *t, uint32_t color) {
        auto *l = Theme::label(list, t, &my_font_14);
        lv_obj_set_width(l, LV_PCT(100));
        lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);
        lv_obj_set_style_text_color(l, Theme::c(color), 0);
    };
    char line[200];
    snprintf(line, sizeof(line), tr(Str::STATS_PLAYER), s.name);
    text(line, Theme::GOLD);
    Book *book = s.id ? loadBook(s) : nullptr;
    const GameStats::Player *p = book ? book->find(s.id) : nullptr;
    bool any = false;
    for (unsigned i = 0; p && i < levels; ++i) {
        const GameStats::Entry &e = p->level[i];
        if (!e.played) continue;
        any = true;
        char best[16], avg[16];
        fmtTime(best, sizeof(best), e.bestTime);
        fmtTime(avg, sizeof(avg), GameStats::averageTime(e));
        int n = snprintf(line, sizeof(line), tr(Str::STATS_ROW1), levelName(i), unsigned(e.wins), unsigned(e.played),
                         unsigned(e.cleanWins));
        if (e.cleanWins && n > 0 && size_t(n) < sizeof(line))
            snprintf(line + n, sizeof(line) - size_t(n), tr(Str::STATS_ROW2), best, avg, unsigned(e.bestMoves),
                     unsigned(GameStats::averageMoves(e)));
        text(line, Theme::TEXT);
    }
    freeBook(book);
    if (!any) text(tr(s.id ? Str::STATS_NONE : Str::STATS_GUEST), Theme::MUTED);
    auto *b = Theme::button(screen, tr(Str::BTN_BACK), 100, 34, Theme::MUTED);
    lv_obj_align(b, LV_ALIGN_BOTTOM_MID, 0, -6);
    lv_obj_add_event_cb(b, [](lv_event_t *) { s_back(); }, LV_EVENT_CLICKED, nullptr);
    Theme::loadScreen(screen);
}

}  // namespace GamePlayers
