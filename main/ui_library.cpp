#include "ui_library.h"

#include <stdio.h>
#include <string.h>

#include <vector>

#include "cover_art.h"
#include "game_library.h"
#include "lang.h"
#include "my_theme.h"
#include "ui_metrics.h"

namespace UiLibrary {
namespace {

void (*s_back)() = nullptr;
char s_category[48];

void showCategory(const char *folder, const char *title);

lv_obj_t *s_note = nullptr;   // line below the header for "cannot start" messages

// One line of the category list: a game, or the header of a group (games sharing `group=`), which expands in place.
struct Row {
    int game = -1;           // index into s_games; for a header the first member
    bool header = false;
    bool member = false;     // a game shown inside an expanded group
    char group[32] = "";
};
std::vector<GameLibrary::Game> s_games;
std::vector<Row> s_rows;
std::vector<lv_obj_t *> s_cards;
char s_open[32] = "";        // the expanded group (one at a time), empty = all collapsed
lv_obj_t *s_page = nullptr;

void buildRows()
{
    s_rows.clear();
    for (size_t i = 0; i < s_games.size(); ++i) {
        const char *grp = s_games[i].ini.group;
        if (!grp[0]) { Row r; r.game = int(i); s_rows.push_back(r); continue; }
        bool seen = false;
        int count = 0;
        for (size_t j = 0; j < s_games.size(); ++j) {
            if (strcmp(s_games[j].ini.group, grp)) continue;
            if (j < i) seen = true;
            ++count;
        }
        if (seen) continue;
        if (count < 2) { Row r; r.game = int(i); s_rows.push_back(r); continue; }   // a group of one is just a game
        Row h;
        h.game = int(i);
        h.header = true;
        strlcpy(h.group, grp, sizeof(h.group));
        s_rows.push_back(h);
        if (strcmp(s_open, grp)) continue;
        for (size_t j = 0; j < s_games.size(); ++j) {
            if (strcmp(s_games[j].ini.group, grp)) continue;
            Row m;
            m.game = int(j);
            m.member = true;
            s_rows.push_back(m);
        }
    }
}

void buildList()
{
    for (lv_obj_t *c : s_cards) lv_obj_delete(c);
    s_cards.clear();
    buildRows();
    const int32_t indent = 28;
    lv_obj_t *prev = nullptr;
    for (size_t i = 0; i < s_rows.size(); ++i) {
        const Row &row = s_rows[i];
        const GameLibrary::Game &g = s_games[row.game];
        lv_obj_t *card;
        if (row.header) {
            const char *desc = "";
            for (const GameLibrary::Game &m : s_games)
                if (!strcmp(m.ini.group, row.group) && m.ini.groupDescription[0]) { desc = m.ini.groupDescription; break; }
            const bool open = !strcmp(s_open, row.group);
            card = Theme::menuCard(s_page, UiMetrics::screenW() - 20, row.group, desc, nullptr,
                                   open ? LV_SYMBOL_DOWN : LV_SYMBOL_RIGHT, Theme::GREEN);
            // The group cycles the cover.png of its members.
            static char paths[CoverArt::kMaxFrames][200];
            const char *list[CoverArt::kMaxFrames];
            int n = 0;
            for (const GameLibrary::Game &m : s_games) {
                if (n >= CoverArt::kMaxFrames) break;
                if (strcmp(m.ini.group, row.group)) continue;
                char dir[160];
                GameLibrary::gameDir(m, dir, sizeof(dir));
                snprintf(paths[n], sizeof(paths[n]), "%s/cover.png", dir);
                list[n] = paths[n];
                ++n;
            }
            CoverArt::applyFiles(card, list, n);
        } else {
            const bool ok = GameLibrary::supported(g);
            card = Theme::menuCard(s_page, UiMetrics::screenW() - 20 - (row.member ? indent : 0), g.ini.title, g.ini.description,
                                   nullptr, LV_SYMBOL_PLAY, ok ? Theme::GOLD : Theme::MUTED);
            char dir[160];
            GameLibrary::gameDir(g, dir, sizeof(dir));
            CoverArt::apply(card, dir);
        }
        lv_obj_update_layout(prev ? prev : s_page);
        lv_obj_set_pos(card, 10 + (row.member ? indent : 0), prev ? lv_obj_get_y(prev) + lv_obj_get_height(prev) + 8 : UiMetrics::headerH());
        lv_obj_add_event_cb(card, [](lv_event_t *ev) {
            const size_t idx = reinterpret_cast<size_t>(lv_event_get_user_data(ev));
            if (idx >= s_rows.size()) return;
            const Row row = s_rows[idx];
            if (row.header) {
                // Toggle; the list is rebuilt after this handler returns, so the tapped card is not deleted while it runs.
                if (!strcmp(s_open, row.group)) s_open[0] = 0;
                else strlcpy(s_open, row.group, sizeof(s_open));
                lv_async_call([](void *) { if (s_page) buildList(); }, nullptr);
                return;
            }
            const GameLibrary::Game &game = s_games[row.game];
            if (!GameLibrary::supported(game)) { if (s_note) lv_label_set_text(s_note, tr(Str::LIB_UNSUPPORTED)); }
            else GameLibrary::start(game);   // Reboots into the lean game mode
        }, LV_EVENT_CLICKED, reinterpret_cast<void *>(i));
        lv_obj_update_layout(card);
        s_cards.push_back(card);
        prev = card;
    }
}

void showCategory(const char *folder, const char *title)
{
    strlcpy(s_category, folder, sizeof(s_category));
    Theme::setStatusShareAvailable(false);
    lv_obj_t *page = Theme::screen();
    Theme::header(page, title);
    lv_obj_add_event_cb(Theme::screenBack(page), [](lv_event_t *) { if (s_back) s_back(); }, LV_EVENT_CLICKED, nullptr);

    s_note = Theme::label(page, "", &my_font_14, Theme::RED);
    lv_obj_align(s_note, LV_ALIGN_BOTTOM_MID, 0, -6);
    s_page = page;
    s_cards.clear();
    s_open[0] = 0;
    lv_obj_add_event_cb(page, [](lv_event_t *) { s_note = nullptr; s_page = nullptr; s_cards.clear(); }, LV_EVENT_DELETE, nullptr);
    // The games live in static storage because the card callbacks outlive this function.
    s_games = GameLibrary::games(folder);
    buildList();
    if (s_games.empty()) {
        lv_obj_t *none = Theme::label(page, tr(Str::LIB_EMPTY), &my_font_14, Theme::MUTED);
        lv_obj_set_pos(none, 16, UiMetrics::headerH() + 8);
    }
    lv_obj_set_scroll_dir(page, LV_DIR_VER);
    lv_obj_add_flag(page, LV_OBJ_FLAG_SCROLLABLE);
    Theme::loadScreen(page);
}
}  // namespace

void addCategoryCards(lv_obj_t *list, void (*back)())
{
    s_back = back;
    static std::vector<GameLibrary::Category> cats;
    cats = GameLibrary::categories();
    for (size_t i = 0; i < cats.size(); ++i) {
        lv_obj_t *card = Theme::menuCard(list, LV_PCT(100), cats[i].info.title, cats[i].info.description,
                                         nullptr, LV_SYMBOL_DIRECTORY, Theme::GREEN);
        char dir[160];
        snprintf(dir, sizeof(dir), "%s/%s", GameLibrary::kRoot, cats[i].folder);
        CoverArt::apply(card, dir);
        lv_obj_add_event_cb(card, [](lv_event_t *ev) {
            const size_t idx = reinterpret_cast<size_t>(lv_event_get_user_data(ev));
            if (idx < cats.size()) showCategory(cats[idx].folder, cats[idx].info.title);
        }, LV_EVENT_CLICKED, reinterpret_cast<void *>(i));
    }
}

}  // namespace UiLibrary
