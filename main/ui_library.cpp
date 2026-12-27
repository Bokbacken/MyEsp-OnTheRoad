#include "ui_library.h"

#include <stdio.h>
#include <string.h>

#include <vector>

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

void showCategory(const char *folder, const char *title)
{
    strlcpy(s_category, folder, sizeof(s_category));
    Theme::setStatusShareAvailable(false);
    lv_obj_t *page = Theme::screen();
    Theme::header(page, title);
    lv_obj_add_event_cb(Theme::screenBack(page), [](lv_event_t *) { if (s_back) s_back(); }, LV_EVENT_CLICKED, nullptr);

    s_note = Theme::label(page, "", &my_font_14, Theme::RED);
    lv_obj_align(s_note, LV_ALIGN_BOTTOM_MID, 0, -6);
    lv_obj_add_event_cb(page, [](lv_event_t *) { s_note = nullptr; }, LV_EVENT_DELETE, nullptr);
    // The games live in a static list because the card callbacks outlive this function.
    static std::vector<GameLibrary::Game> games;
    games = GameLibrary::games(folder);
    lv_obj_t *prev = nullptr;
    for (size_t i = 0; i < games.size(); ++i) {
        const GameLibrary::Game &g = games[i];
        const bool ok = GameLibrary::supported(g);
        lv_obj_t *card = Theme::menuCard(page, UiMetrics::screenW() - 20, g.ini.title, g.ini.description,
                                         nullptr, LV_SYMBOL_PLAY, ok ? Theme::GOLD : Theme::MUTED);
        lv_obj_update_layout(prev ? prev : page);
        lv_obj_set_pos(card, 10, prev ? lv_obj_get_y(prev) + lv_obj_get_height(prev) + 8 : UiMetrics::headerH());
        lv_obj_add_event_cb(card, [](lv_event_t *ev) {
            const size_t idx = reinterpret_cast<size_t>(lv_event_get_user_data(ev));
            if (idx >= games.size()) return;
            const GameLibrary::Game &game = games[idx];
            if (!GameLibrary::supported(game)) { if (s_note) lv_label_set_text(s_note, tr(Str::LIB_UNSUPPORTED)); }
            else GameLibrary::start(game);   // Reboots into the lean game mode
        }, LV_EVENT_CLICKED, reinterpret_cast<void *>(i));
        lv_obj_update_layout(card);
        prev = card;
    }
    if (games.empty()) {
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
        lv_obj_add_event_cb(card, [](lv_event_t *ev) {
            const size_t idx = reinterpret_cast<size_t>(lv_event_get_user_data(ev));
            if (idx < cats.size()) showCategory(cats[idx].folder, cats[idx].info.title);
        }, LV_EVENT_CLICKED, reinterpret_cast<void *>(i));
    }
}

}  // namespace UiLibrary
