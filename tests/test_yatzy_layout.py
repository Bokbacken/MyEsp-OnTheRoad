#!/usr/bin/env python3
"""Exercise Yatzy layouts, settings slider gestures and the real numpad with host LVGL.
Run: python3 tests/test_yatzy_layout.py [external build directory]
Requires the project's managed_components/lvgl__lvgl dependency, like test_mine_dialog.py.
"""
import pathlib
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[1]
WORK = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else pathlib.Path(tempfile.mkdtemp(prefix="yatzy-layout-"))
WORK.mkdir(parents=True, exist_ok=True)
source = (ROOT / "main/ui_yatzy.cpp").read_text()
menu_card = source[source.index("static lv_obj_t *menuCardIn("):source.index("static void showVariants();")]
assert "Theme::menuCard" in menu_card
assert "MenuArt::image(art)" in menu_card
assert "lv_obj_set_flex_grow" not in menu_card
home_menu = source[source.index("void showMenu()"):source.index("void showPlayerCenter()")]
assert home_menu.count("Theme::menuCard") == 8 and "menuListCard(" in home_menu
assert "Arcade" not in home_menu and "UiArcade" not in source and "UiZcode" not in source
adventures = source[source.index("static void showAdventures()\n{"):source.index("void showMenu()")]
assert "UiChips::show()" in adventures and "UiSky::show()" in adventures and "UiLoom::show()" in adventures
assert "showAdventures()" in home_menu and "Audio::music(Sound::Music::DICE)" not in source
assert "tr(Str::MENU_SUPERNOVA)" in home_menu and "UiSupernova::show()" in home_menu
assert "lv_obj_set_scroll_dir(list, LV_DIR_VER)" in home_menu
assert "lv_obj_set_flex_grow" not in home_menu
player_center_start = source.index("\nvoid showPlayerCenter()\n{")
player_center = source[player_center_start:source.index("\nstatic void showDiceGames()\n{", player_center_start)]
assert "MENU_SETTINGS_PLAYERS_DESC" in player_center
assert "if (s_playerCenterReturn)" in source
dice_menu = source[source.index("static void showDiceGames()"):source.index("// Selection screens keep")]
assert "menuListCard(" in dice_menu
assert "MenuArt::Icon::DICE" in home_menu
assert "MenuArt::Icon::KARAOKE" in home_menu
assert "CHOICES[6]" in source and "MenuArt::Icon::MIDI" in source
assert "MenuArt::Icon::SHIP_CAPTAIN_CREW" in dice_menu


def section(start, end):
    return source[source.index(start):source.index(end)]


code = r'''
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <string>
#include <tuple>
#include <unistd.h>
#include "lvgl.h"
#include "my_theme.h"
#include "menu_art.h"
#include "ui_metrics.h"
#include "hw_profile.h"
#include "app_config.h"
#include "app_players.h"
#include "game_base.h"
#include "game_pig.h"
#include "game_yatzy.h"
#include "lang_game.h"
#include "my_charwheel.h"
#include "ui_numpad.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "dice_cup.h"
namespace MemTrace { inline void mark(const char *) {} }
static std::string storageBase;
namespace MyFat {
bool mounted() { return true; }
void path(char *out, size_t n, const char *rel) { snprintf(out, n, "%s%s", storageBase.c_str(), rel); }
}
namespace Config { AppConfig &get() { static AppConfig cfg{}; return cfg; } }
namespace CharWheel {
lv_obj_t *create(lv_obj_t *, int32_t, int32_t, int32_t w, int32_t h,
                 const char *, const char *, size_t, bool, Callback, void *) {
    assert(w == UiMetrics::screenW() && h == UiMetrics::screenH());
    return nullptr;
}
void close(lv_obj_t *) {}
void setHint(lv_obj_t *, const char *) {}
}
namespace TextInput { void adopt(lv_obj_t *) {} }
static YatzyVariant s_variant = YatzyVariant::STANDARD;
static YatzyMode s_mode = YatzyMode::NORMAL;
static char s_names[YATZY_MAX_PLAYERS][YATZY_NAME_CAP];
static int s_nameCount;
static YatzyGame s_game;
static GameType s_gameType = GameType::YATZY;
static PigVariant s_pigVariant = PigVariant::ONE_DIE;
static bool s_midi;
static int starts, menus;
static bool s_playerCenterReturn;
static void showPlayers();
static void showMenu() { ++menus; }
static void showDiceGames() { ++menus; }
static void showPlayerCenter() { ++menus; }
static void startNewGame() { ++starts; }
@CHOICES@
@LAYOUTS@
namespace SettingsWidgets {
@SETTINGS_WIDGETS@
}
enum class RemoteCommand : uint8_t { HOLD, ROLL, CHOOSE, RESULT_SHOWN };
struct RemoteState {
    YatzyGame game;
    bool connected, joined, active, rolling, resultPhase;
    uint8_t rollMask;
    int you;
    uint32_t revision;
    uint32_t resultId;
    char status[96];
};
using RemoteCommandCallback = void (*)(RemoteCommand command, int arg);
static bool s_remoteMode = false;
static RemoteState s_remoteState = {};
static RemoteCommandCallback s_remoteCommand = nullptr;
static lv_timer_t *s_remoteAnimTimer = nullptr;
static uint32_t s_remoteResultAt = 0, s_remoteAckAt = 0;
@PLAYERS@
@PICKER@
static int quits, localClicks, clearCmds;
static void quitEvent(lv_event_t *e) {
    ++quits; lv_msgbox_close((lv_obj_t *)lv_event_get_user_data(e));
}
static void webLocalEvent(lv_event_t *) { ++localClicks; }
static void webTimer(lv_timer_t *t) { lv_timer_delete(t); }
static bool remoteTurn, connected;
static bool webTurn() { return remoteTurn; }
static int curPlayer() { return 0; }
static const char *curName() { return "Long player name with Swedish letters Åäö"; }
namespace MyWifi { const char *ipStr() { return "192.168.123.123"; } }
namespace GameLive {
int connections(int) { return connected; }
void clearCmds() { ++::clearCmds; }
void clearRollResult() {}
void publish(const YatzyGame &, bool, bool, bool, uint8_t = 0) {}
}
static constexpr int32_t FELT_Y = 48;
static constexpr uint32_t WEB_TICK_MS = 50;
static uint32_t s_gen;
@OVERLAY_STATE@
@RESPONSIVE_LAYOUTS@
@RESPONSIVE_RESULTS@
static void inside(lv_obj_t *obj, lv_obj_t *parent);
static void checkResponsiveLayouts(lv_display_t *display) {
    for (auto size : {lv_point_t{320, 480}, lv_point_t{480, 800}}) {
        lv_display_set_resolution(display, size.x, size.y);
        for (int zoom=0;zoom<3;++zoom)
        for (int text=0;text<=(int)MyFonts::maxFor(size.x);++text) {
        MyFonts::apply((MyFonts::TextSize)text,size.x,size.x>=480 ? 117 : 154,
                       (MyFonts::ScreenZoom)zoom);
        for (const char *language : {"sv", "en"}) {
            Lang::setLang(language);
            const auto mini = miniLayout();
            auto *settings = Theme::card(lv_screen_active(), size.x - 2 * UiMetrics::marginNormal(), LV_SIZE_CONTENT);
            lv_obj_set_flex_flow(settings, LV_FLEX_FLOW_COLUMN);
            auto *dropdown = SettingsWidgets::styledDropdown(settings, "Small\nNormal\nLarge", zoom);
            auto *toggle = SettingsWidgets::switchRow(settings,
                "A long translated setting must wrap without covering its switch", true, [](lv_event_t *) {});
            auto *toggleRow = lv_obj_get_parent(toggle);
            lv_obj_update_layout(lv_screen_active());
            inside(dropdown, settings); inside(toggleRow, settings);
            inside(toggle, toggleRow); inside(lv_obj_get_child(toggleRow, 0), toggleRow);
            auto *toggleLabel = lv_obj_get_child(toggleRow, 0);
            assert(lv_obj_get_x(toggleLabel) + lv_obj_get_width(toggleLabel) <= lv_obj_get_x(toggle));
            assert(lv_obj_get_height(toggleLabel) >= my_font_14.line_height);
            assert(lv_obj_get_height(dropdown) == UiMetrics::buttonH());
            assert(lv_dropdown_get_selected(dropdown) == (uint32_t)zoom);
            lv_obj_delete(settings);
            assert(mini.boardX + mini.boardW <= mini.w);
            assert(mini.boardY + mini.boardH + mini.gap <= mini.feltY);
            assert(mini.feltY + mini.feltH + mini.gap <= mini.infoY);
            assert(mini.buttonY + mini.buttonH <= mini.h - mini.inset);
            assert(mini.flashX >= mini.feltX && mini.flashY >= mini.feltY);
            assert(mini.flashX + mini.flashW <= mini.feltX + mini.feltW);
            assert(mini.flashY + mini.flashH <= mini.feltY + mini.feltH);

            const int32_t boardNameW = miniBoardNameW(mini, true);
            for (int player = 0; player < 8; ++player) {
                const int32_t nameX = miniBoardNameX(mini, true, player);
                const int32_t totalX = miniBoardTotalX(mini, true, player);
                assert(nameX >= 0 && nameX + boardNameW <= totalX);
                assert(totalX + 56 * mini.scale / 100 <= mini.boardW);
                assert(miniBoardRowY(mini, player) + mini.boardRowH <= mini.boardH);
            }
            for (int chip = 0; chip < 3; ++chip)
                assert(mini.chipX + chip * (mini.chipW + mini.chipGap) + mini.chipW <= mini.w - mini.chipX);
            assert(mini.hintX + mini.hintW <= mini.w);
            assert(mini.hintY + mini.hintH + mini.gap <= mini.buttonY);

            for (auto dice : {std::tuple<int, int, int, bool>{1, 52, 150, true},
                              {2, 52, 150, true}, {5, 52, 100, false}, {6, 46, 100, false}}) {
                const int count = std::get<0>(dice), dieSize = std::get<1>(dice);
                const int imageScale = std::get<2>(dice);
                const bool pig = std::get<3>(dice);
                const int hitInset = miniHitInset(mini, count, dieSize, imageScale);
                int previousRight = -1;
                for (int i = 0; i < count; ++i) {
                    const int x = miniSlotX(mini, count, dieSize, i);
                    assert(x - hitInset >= mini.feltX);
                    assert(x + dieSize + hitInset <= mini.feltX + mini.feltW);
                    if (i) assert(previousRight <= x - hitInset);
                    previousRight = x + dieSize + hitInset;
                    const int rowY = miniDieY(mini, pig, count, dieSize, false);
                    const int nestY = miniDieY(mini, pig, count, dieSize, true);
                    assert(rowY >= mini.feltY && rowY + dieSize <= mini.feltY + mini.feltH);
                    assert(nestY >= mini.feltY && nestY + dieSize <= mini.feltY + mini.feltH);
                    for (int jitter : {-16, 16}) {
                        const int rollX = miniRollX(mini, x + jitter, dieSize);
                        const int rollY = miniRollY(mini, pig, rowY - 8 + jitter, dieSize);
                        assert(rollX >= mini.feltX + mini.inset);
                        assert(rollX + dieSize <= mini.feltX + mini.feltW - mini.inset);
                        assert(rollY >= mini.feltY + mini.inset);
                        assert(rollY + dieSize <= mini.feltY + mini.feltH);
                    }
                }
            }

            const auto results = resultLayout();
            assert(results.cardY + results.cardH <= results.buttonY - UiMetrics::marginNormal());
            assert(results.buttonY + results.buttonH <= results.h - UiMetrics::marginNormal());
            assert(results.buttonX >= 0 && results.againX + results.buttonW <= results.w);
            assert(results.rowH + results.badgeSize <= results.cardH);
            assert(results.nameW > 0 && results.scoreW > 0 && results.variantW > 0);

            auto *card = lv_obj_create(lv_screen_active());
            lv_obj_remove_style_all(card);
            lv_obj_set_pos(card, results.cardX, results.cardY);
            lv_obj_set_size(card, results.cardW, results.cardH);
            lv_obj_set_scrollable(card, true);
            lv_obj_set_scroll_dir(card, LV_DIR_VER);
            lv_obj_set_scrollbar_mode(card, LV_SCROLLBAR_MODE_AUTO);
            for (int player = 0; player < 8; ++player) {
                const int y = player * results.rowH;
                auto *badge = lv_obj_create(card);
                lv_obj_set_size(badge, results.badgeSize, results.badgeSize);
                lv_obj_set_pos(badge, 0, y);
                auto *name = lv_label_create(card);
                lv_label_set_text(name, "A very long player name with Swedish letters ÅÄÖ");
                lv_label_set_long_mode(name, LV_LABEL_LONG_MODE_DOTS);
                lv_obj_set_width(name, results.nameW);
                lv_obj_set_pos(name, results.nameX, y + 5 * results.scale / 100);
                auto *score = lv_label_create(card);
                lv_label_set_text(score, "123456");
                lv_obj_set_width(score, results.scoreW);
                lv_obj_set_pos(score, results.cardW - results.scoreW, y + 2);
            }
            auto *menu = lv_button_create(lv_screen_active());
            lv_obj_set_pos(menu, results.buttonX, results.buttonY);
            lv_obj_set_size(menu, results.buttonW, results.buttonH);
            auto *again = lv_button_create(lv_screen_active());
            lv_obj_set_pos(again, results.againX, results.buttonY);
            lv_obj_set_size(again, results.buttonW, results.buttonH);
            lv_obj_update_layout(lv_screen_active());
            inside(card, lv_screen_active());
            for (unsigned child = 0; child < lv_obj_get_child_count(card); ++child) {
                lv_obj_scroll_to_view(lv_obj_get_child(card, child), LV_ANIM_OFF);
                lv_obj_update_layout(lv_screen_active());
                inside(lv_obj_get_child(card, child), card);
            }
            inside(menu, lv_screen_active()); inside(again, lv_screen_active());
            assert(lv_obj_get_y(card) + lv_obj_get_height(card) <= lv_obj_get_y(menu));

            auto *hintArea = lv_obj_create(lv_screen_active());
            lv_obj_set_pos(hintArea, mini.hintX, mini.hintY);
            lv_obj_set_size(hintArea, mini.hintW, mini.hintH);
            lv_obj_set_scrollable(hintArea, true);
            lv_obj_set_clickable(hintArea, true);
            lv_obj_set_scroll_dir(hintArea, LV_DIR_VER);
            lv_obj_set_scrollbar_mode(hintArea, LV_SCROLLBAR_MODE_AUTO);
            lv_obj_set_scroll_chain(hintArea, false);
            auto *hint = lv_label_create(hintArea);
            lv_label_set_text(hint, language[0] == 's'
                ? "Håll lasten och samla skepp, kapten och besättning innan du sparar. Den här långa svenska instruktionen ska gå att rulla utan att täcka knapparna."
                : "Hold the cargo and collect ship, captain, and crew before saving. This deliberately long English hint must scroll without covering the controls.");
            lv_obj_set_style_text_font(hint, &my_font_14, 0);
            lv_obj_set_width(hint, LV_PCT(100));
            lv_label_set_long_mode(hint, LV_LABEL_LONG_MODE_WRAP);
            lv_obj_update_layout(lv_screen_active());
            inside(hintArea, lv_screen_active());
            assert(lv_obj_get_scroll_bottom(hintArea) > 0);
            lv_obj_delete(hintArea);
            lv_obj_delete(menu); lv_obj_delete(again); lv_obj_delete(card);
        }
    }
        }
    lv_display_set_resolution(display, 320, 480);
    MyFonts::apply(MyFonts::TextSize::NORMAL,320,154);
}
@MODALS@
static lv_obj_t *child(lv_obj_t *o, int i) { return lv_obj_get_child(o, i); }
static void settle() {
    lv_tick_inc(200);
    lv_timer_handler();
    lv_obj_update_layout(lv_screen_active());
}
static void inside(lv_obj_t *obj, lv_obj_t *parent) {
    lv_area_t a, p; lv_obj_get_coords(obj, &a); lv_obj_get_coords(parent, &p);
    if (!(a.x1 >= p.x1 && a.y1 >= p.y1 && a.x2 <= p.x2 && a.y2 <= p.y2))
        fprintf(stderr, "outside: %d,%d..%d,%d parent %d,%d..%d,%d\n",
                int(a.x1), int(a.y1), int(a.x2), int(a.y2), int(p.x1), int(p.y1), int(p.x2), int(p.y2));
    assert(a.x1 >= p.x1 && a.y1 >= p.y1 && a.x2 <= p.x2 && a.y2 <= p.y2);
}
static void noOverlap(lv_obj_t *box, bool horizontal, bool contained = true) {
    for (unsigned i = 0; i < lv_obj_get_child_count(box); ++i) {
        auto *o = child(box, i);
        if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) continue;
        if (contained) inside(o, box);
        for (unsigned j = 0; j < i; ++j) {
            auto *prev = child(box, j);
            if (lv_obj_has_flag(prev, LV_OBJ_FLAG_HIDDEN)) continue;
            const bool separated = horizontal
                ? lv_obj_get_x(prev) + lv_obj_get_width(prev) <= lv_obj_get_x(o) ||
                  lv_obj_get_x(o) + lv_obj_get_width(o) <= lv_obj_get_x(prev)
                : lv_obj_get_y(prev) + lv_obj_get_height(prev) <= lv_obj_get_y(o) ||
                  lv_obj_get_y(o) + lv_obj_get_height(o) <= lv_obj_get_y(prev);
            if (!separated)
                fprintf(stderr, "overlap %u/%u in %dx%d: %d,%d %dx%d vs %d,%d %dx%d\n", j, i,
                        int(lv_obj_get_width(box)), int(lv_obj_get_height(box)),
                        int(lv_obj_get_x(prev)), int(lv_obj_get_y(prev)),
                        int(lv_obj_get_width(prev)), int(lv_obj_get_height(prev)),
                        int(lv_obj_get_x(o)), int(lv_obj_get_y(o)),
                        int(lv_obj_get_width(o)), int(lv_obj_get_height(o)));
            assert(separated);
        }
    }
}
static lv_obj_t *body() {
    auto *scr = lv_screen_active();
    auto *box = child(scr, -1);
    inside(box, scr); noOverlap(box, false); noOverlap(child(scr, 0), true);
    return box;
}
static void click(lv_obj_t *o) { lv_obj_send_event(o, LV_EVENT_CLICKED, nullptr); settle(); }
static lv_obj_t *messageBox() { return child(child(lv_layer_top(), -1), 0); }
static void checkDialog(lv_obj_t *m) {
    inside(m, lv_screen_active());
    inside(lv_msgbox_get_header(m), m);
    inside(lv_msgbox_get_title(m), lv_msgbox_get_header(m));
    inside(lv_msgbox_get_content(m), m);
    inside(lv_msgbox_get_footer(m), m);
    noOverlap(lv_msgbox_get_footer(m), true);
    assert(lv_obj_get_width(m) == LV_MIN(UiMetrics::screenW() - 4 * UiMetrics::marginNormal(),
                                       UiMetrics::buttonWMax() - 2 * UiMetrics::marginNormal()));
}
static void key(lv_obj_t *matrix, int id) {
    lv_buttonmatrix_set_selected_button(matrix, id);
    lv_obj_send_event(matrix, LV_EVENT_VALUE_CHANGED, nullptr); settle();
}
static void swipeText(lv_obj_t *area) {
    auto *input = lv_indev_create();
    lv_indev_set_type(input, LV_INDEV_TYPE_POINTER);
    lv_indev_data_t sample{};
    lv_indev_set_user_data(input, &sample);
    lv_indev_set_read_cb(input, [](lv_indev_t *i, lv_indev_data_t *data) {
        *data = *(lv_indev_data_t *)lv_indev_get_user_data(i);
    });
    lv_area_t bounds; lv_obj_get_coords(area, &bounds);
    sample.point = {bounds.x1 + 8, bounds.y2 - 8};
    sample.state = LV_INDEV_STATE_PRESSED;
    lv_indev_read(input);
    for (int step = 0; step < 5; ++step) {
        sample.point.y -= 8; lv_tick_inc(20); lv_indev_read(input);
    }
    assert(lv_indev_get_scroll_obj(input) == area);
    sample.state = LV_INDEV_STATE_RELEASED; lv_indev_read(input); settle();
    assert(lv_obj_get_scroll_y(area) > 0);
    lv_anim_delete(input, nullptr);
    lv_indev_delete(input);
}
static void checkModals() {
    // Opening from the picker/web-seat flow must also produce a contained modal.
    while (lv_obj_get_child_count(lv_layer_top())) lv_obj_delete(child(lv_layer_top(), 0));
    infoBox(tr(Str::PIN_WEB_TITLE), tr(Str::PIN_GUEST_NO_WEB)); settle();
    checkDialog(messageBox());
    click(child(lv_msgbox_get_footer(messageBox()), 0));
    assert(lv_obj_get_child_count(lv_layer_top()) == 0);
    std::string longText;
    for (int i = 0; i < 80; ++i) longText += "Long information Åäö. ";
    infoBox(longText.c_str(), longText.c_str()); settle();
    auto *m = messageBox(); checkDialog(m);
    assert(lv_obj_get_scroll_bottom(lv_msgbox_get_content(m)) > 0);
    lv_obj_scroll_to_y(lv_msgbox_get_content(m), LV_COORD_MAX, LV_ANIM_OFF); settle();
    checkDialog(m); click(child(lv_msgbox_get_footer(m), 0));
    onMenu(nullptr); settle(); checkDialog(messageBox());
    click(child(lv_msgbox_get_footer(messageBox()), 1)); assert(quits == 0);
    onMenu(nullptr); settle(); click(child(lv_msgbox_get_footer(messageBox()), 0));
    assert(quits == 1); quits = 0;

    auto *scr = lv_screen_active();
    int oldClears = clearCmds;
    buildWebOverlay(scr); settle();
    assert(clearCmds == oldClears + 1);
    assert(lv_obj_has_flag(s_webBlock, LV_OBJ_FLAG_HIDDEN));
    for (bool conn : {false, true}) {
        remoteTurn = true; connected = conn; updateWebOverlay(); settle();
        inside(s_webBlock, scr); inside(s_webPanel, scr);
        auto *textArea = lv_obj_get_parent(s_webText);
        inside(textArea, s_webPanel); inside(s_webLocal, s_webPanel);
        assert(lv_obj_get_y(textArea) + lv_obj_get_height(textArea) <= lv_obj_get_y(s_webLocal));
        assert(lv_obj_has_flag(s_webLocal, LV_OBJ_FLAG_HIDDEN) == conn);
        assert(lv_obj_has_flag(s_webBlock, LV_OBJ_FLAG_CLICKABLE));
        assert(lv_obj_get_width(s_webBlock) == UiMetrics::screenW());
    }
    connected = false; updateWebOverlay(); settle();
    int oldClicks = localClicks; click(s_webLocal); assert(localClicks == oldClicks + 1);
    lv_label_set_text(s_webText, longText.c_str()); settle();
    auto *area = lv_obj_get_parent(s_webText);
    assert(lv_obj_get_scroll_bottom(area) > 0);
    swipeText(area);
    lv_obj_scroll_to_y(area, LV_COORD_MAX, LV_ANIM_OFF); settle(); inside(area, s_webPanel);
    remoteTurn = false; updateWebOverlay(); settle();
    assert(lv_obj_has_flag(s_webBlock, LV_OBJ_FLAG_HIDDEN));
    assert(lv_obj_has_flag(s_webPanel, LV_OBJ_FLAG_HIDDEN));
    lv_obj_delete(s_webBlock); lv_obj_delete(s_webPanel);

    struct Result {
        int calls = 0;
        bool ok = false, accept = false;
        char pin[UiNumpad::MAX_PIN_LENGTH + 1] = {};
    } result;
    auto done = [](const char *pin, bool ok, void *u) {
        auto *r = (Result *)u; ++r->calls; r->ok = ok;
        snprintf(r->pin, sizeof(r->pin), "%s", pin);
        return !ok || r->accept; // Rejection keeps the pad open for retry.
    };
    for (const char *info : {tr(Str::PIN_INFO_NEW), tr(Str::PIN_INFO_WEB), "", longText.c_str()}) {
        auto *pad = UiNumpad::open(longText.c_str(), info, done, &result);
        settle(); inside(pad, scr);
        lv_obj_t *matrix = nullptr;
        for (unsigned i = 0; i < lv_obj_get_child_count(pad); ++i) {
            auto *o = child(pad, i); inside(o, pad);
            if (lv_obj_check_type(o, &lv_buttonmatrix_class)) matrix = o;
        }
        assert(matrix && lv_obj_get_height(matrix) >= 4 * 36 + 6 * UiMetrics::marginSmall());
        int firstCell = info[0] ? 2 : 1;
        auto *cell = child(pad, firstCell);
        assert(lv_obj_get_x(cell) ==
               (UiMetrics::screenW() - PLAYER_PIN_LEN * UiMetrics::buttonWMin() -
                (PLAYER_PIN_LEN - 1) * 2 * UiMetrics::marginSmall()) / 2);
        for (int i = 0; i < PLAYER_PIN_LEN; ++i) {
            auto *next = child(pad, firstCell + i);
            assert(lv_obj_get_y(next) == lv_obj_get_y(cell));
            if (i) assert(lv_obj_get_x(child(pad, firstCell + i - 1)) + UiMetrics::buttonWMin() <= lv_obj_get_x(next));
        }
        auto *cancel = child(pad, -2), *ok = child(pad, -1);
        assert(lv_obj_get_y(matrix) + lv_obj_get_height(matrix) <= lv_obj_get_y(ok));
        assert(lv_obj_has_state(ok, LV_STATE_DISABLED));
        int calls = result.calls;
        click(ok); assert(result.calls == calls);
        for (int id : {0, 1, 2, 3, 4}) key(matrix, id);
        key(matrix, 5); // Player PINs remain exactly four digits.
        click(ok); assert(result.ok && strcmp(result.pin, "1234") == 0);
        key(matrix, 9); assert(lv_obj_has_state(ok, LV_STATE_DISABLED)); // Backspace.
        key(matrix, 10); click(ok); assert(strcmp(result.pin, "1230") == 0);
        UiNumpad::setHint(pad, longText.c_str(), true); settle();
        assert(lv_obj_has_state(ok, LV_STATE_DISABLED));
        for (int id : {4, 5, 6, 7}) key(matrix, id);
        click(ok); assert(strcmp(result.pin, "5678") == 0);
        UiNumpad::setHint(pad, "Try again", false);
        assert(!lv_obj_has_state(ok, LV_STATE_DISABLED));
        click(cancel); assert(!result.ok && !result.pin[0]);
        assert(lv_obj_get_child_count(lv_layer_top()) == 0);
    }
    result.accept = true;
    auto *pad = UiNumpad::open(tr(Str::PIN_WEB_TITLE), nullptr, done, &result);
    settle();
    for (int id : {0, 1, 2, 3}) key(child(pad, -3), id);
    click(child(pad, -1));
    assert(result.ok && strcmp(result.pin, "1234") == 0);
    assert(lv_obj_get_child_count(lv_layer_top()) == 0);

    auto *adminPad = UiNumpad::open(tr(Str::SET_ADMIN), nullptr, done, &result, nullptr,
                                    UiNumpad::MIN_PIN_LENGTH, UiNumpad::MAX_PIN_LENGTH);
    settle();
    for (int i = 0; i < UiNumpad::MAX_PIN_LENGTH; ++i) {
        auto *cell = child(adminPad, i + 1);
        assert(lv_obj_get_x(cell) >= 0);
        assert(lv_obj_get_x(cell) + lv_obj_get_width(cell) <= UiMetrics::screenW());
    }
    auto *adminMatrix = child(adminPad, -3);
    auto *adminOk = child(adminPad, -1);
    assert(lv_obj_has_state(adminOk, LV_STATE_DISABLED));
    for (int id : {0, 1, 2}) key(adminMatrix, id);
    assert(lv_obj_has_state(adminOk, LV_STATE_DISABLED));
    key(adminMatrix, 3);
    assert(!lv_obj_has_state(adminOk, LV_STATE_DISABLED));
    result.accept = true;
    click(adminOk);
    assert(result.ok && strcmp(result.pin, "1234") == 0);

    adminPad = UiNumpad::open(tr(Str::SET_ADMIN), nullptr, done, &result, nullptr,
                              UiNumpad::MIN_PIN_LENGTH, UiNumpad::MAX_PIN_LENGTH);
    settle();
    adminMatrix = child(adminPad, -3);
    adminOk = child(adminPad, -1);
    for (int id : {0, 1, 2, 3, 4, 5, 6, 7, 8}) key(adminMatrix, id);
    click(adminOk);
    assert(result.ok && strcmp(result.pin, "12345678") == 0);
    assert(lv_obj_get_child_count(lv_layer_top()) == 0);
}
// Run the real game-screen construction, phase animations, table and action refresh.
// Hardware/roll execution is stubbed; game state comes from the unchanged engine.
namespace GameScreenTest {
static YatzyGame s_game;
struct CupVisual { lv_obj_t *rim, *lip, *bottom; };
static bool cupWanted() { return false; }
@GAME_STATE@
static bool webTurn() {
    if (s_remoteMode) {
        if (!s_remoteState.connected || !s_remoteState.joined || !s_remoteState.active) return true;
        if (s_remoteState.resultId) return true;
        return !s_game.finished() && s_remoteState.you != s_game.currentPlayer();
    }
    return ::webTurn();
}
@CUP_STATE@
@ANIMATIONS@
@PLACEMENT@
static void setPhase(Phase, bool);
static void refreshActions();
static void refreshTable();
static int rowOfCategory(YatzyCategory c) {
    for (int r = 0; r < s_rowCount; ++r) if (s_rows[r].kind == ROW_CAT && s_rows[r].cat == c) return r;
    return -1;
}
static void moveDie(int i, bool) {
    int32_t x, y; targetPos(i, x, y); lv_obj_set_pos(s_dice[i].obj, x, y);
}
static void createDie(lv_obj_t *scr, int i) {
    s_dice[i].obj = lv_image_create(scr);
    lv_obj_set_size(s_dice[i].obj, s_dieSize, s_dieSize);
}
static const void *s_faces;
static const void *facesFor(int) { return nullptr; }
static void setFace(DieUi &d, int face) { d.face = face; }
@PENDING_ROLL@
@CUP_PLACE@
static void cupKill() { s_cupActive = false; }
static void hideCup(bool, bool) { s_cupActive = false; lv_obj_set_hidden(s_cupArea, true); }
static void showCup(bool) { s_cupActive = true; lv_obj_set_hidden(s_cupArea, false); cupPlace(lv_tick_get()); }
static int throws, writes;
static uint32_t rollBaseMs() { return 600; }
static int rnd(int lo, int) { return lo; }
static void cupSetShaking(bool) {}
static void cupThrow(const DiceCup::ThrowParams &) { ++throws; }
static void onRoll(lv_event_t *) { assert(s_game.roll()); }
static void writeSelected() { ++writes; }
static void tableDrawEvent(lv_event_t *) {}
static void tableClickEvent(lv_event_t *) {}
@CUP_EVENT@
@CUP_VISUALS@
@SUGGESTIONS@
@PHASES@
@TABLE@
@ACTIONS@
@NEW_TURN@
@SHOW_GAME@
static void finishAnimations() { settle(); settle(); settle(); }
static void checkDie(int i, lv_obj_t *zone) {
    auto *die = s_dice[i].obj;
    inside(die, lv_screen_active());
    assert(lv_obj_get_y(die) >= lv_obj_get_y(zone));
    assert(lv_obj_get_y(die) + s_dieSize <= lv_obj_get_y(zone) + lv_obj_get_height(zone));
}
static int resultAcks;
static void remoteCommand(RemoteCommand command, int token) {
    assert(command == RemoteCommand::RESULT_SHOWN && token == 42);
    assert(!s_rolling);
    for (int i = 0; i < s_game.diceCount(); ++i) {
        assert(!s_dice[i].rolling && s_dice[i].face == s_game.die(i));
        assert(lv_image_get_rotation(s_dice[i].obj) == 0);
    }
    ++resultAcks;
}
static void check() {
    s_gameType = GameType::YATZY;
    for (auto variant : {YatzyVariant::STANDARD, YatzyVariant::MAXI}) {
        for (auto mode : {YatzyMode::NORMAL, YatzyMode::ORDERED}) {
          for (bool savedRolls : {false, true}) {
            for (int players : {1, YATZY_MAX_PLAYERS}) {
                s_game.reset(variant, mode, savedRolls);
                s_game.clearPlayers();
                for (int p = 0; p < players; ++p) assert(s_game.addPlayer("Long player name Åäö"));
                s_game.start();
                showGame(); finishAnimations();
                auto *scr = lv_screen_active();
                auto *header = lv_obj_get_parent(s_playerLabel);
                inside(header, scr); inside(s_playerLabel, header); inside(s_roundLabel, header);
                inside(child(header, -1), header);
                assert(lv_obj_get_x(s_playerLabel) + lv_obj_get_width(s_playerLabel) <= lv_obj_get_x(s_roundLabel));
                inside(s_felt, scr); inside(s_nest, scr); inside(s_cupArea, scr);
                inside(s_cupRim, s_cupArea);
                assert(lv_obj_get_x(s_cupRim) + CUP_R == cupCenterX());
                assert(lv_obj_get_y(s_cupArea) + lv_obj_get_y(s_cupRim) + CUP_R == cupCenterY());
                assert(lv_obj_get_y(s_felt) >= lv_obj_get_height(header));
                assert(lv_obj_get_y(s_cupArea) >= lv_obj_get_y(s_felt) + lv_obj_get_height(s_felt));
                assert(lv_obj_get_y(s_webBlock) == s_layout.feltY);
                assert(cupCenterX() == s_layout.w / 2);
                assert(s_layout.feltY == UiMetrics::titleH() + UiMetrics::marginSmall());
                assert(s_layout.buttonY + s_layout.buttonH == s_layout.h - UiMetrics::marginSmall());
                assert(s_layout.throwTop + s_layout.throwH + s_layout.gap == s_layout.nestY);
                assert(s_layout.chooseX + s_layout.chooseW == s_layout.w - s_layout.gap);
                assert(s_layout.writeX + s_layout.writeW == s_layout.w - s_layout.gap);
                // Cup hit testing must use the same screen-space centre as the visuals.
                auto *input = lv_indev_create();
                lv_indev_set_type(input, LV_INDEV_TYPE_POINTER);
                lv_indev_data_t sample{};
                sample.point = {cupCenterX(), cupCenterY()};
                sample.state = LV_INDEV_STATE_PRESSED;
                lv_indev_set_user_data(input, &sample);
                lv_indev_set_read_cb(input, [](lv_indev_t *i, lv_indev_data_t *d) {
                    *d = *(lv_indev_data_t *)lv_indev_get_user_data(i);
                });
                int oldThrows = throws;
                lv_indev_read(input); lv_tick_inc(20);
                sample.state = LV_INDEV_STATE_RELEASED; lv_indev_read(input);
                assert(throws == oldThrows + 1);
                lv_indev_delete(input);
                onRoll(nullptr);
                hideCup(true, false);
                s_sugCount = s_game.getSuggestedCategories(s_sug, SUG_MAX);
                s_best = s_sug[0].category;
                refreshSuggestions(true); refreshActions(); finishAnimations();
                inside(s_sugPanel, scr); inside(s_rollBtn, scr); inside(s_chooseBtn, scr);
                assert(lv_obj_get_y(s_sugPanel) + lv_obj_get_height(s_sugPanel) <= lv_obj_get_y(s_rollBtn));
                assert(lv_obj_get_x(s_rollBtn) + lv_obj_get_width(s_rollBtn) <= lv_obj_get_x(s_chooseBtn));
                for (int k = 0; k < s_sugCount; ++k) {
                    inside(s_sugChip[k], s_sugPanel);
                    if (k % 2) assert(lv_obj_get_x(s_sugChip[k-1]) + lv_obj_get_width(s_sugChip[k-1]) <= lv_obj_get_x(s_sugChip[k]));
                }
                for (int i = 0; i < s_game.diceCount(); ++i) {
                    assert(s_game.setHold(i, true)); moveDie(i, false); finishAnimations();
                    checkDie(i, s_nest);
                    assert(s_game.setHold(i, false)); moveDie(i, false); finishAnimations();
                    checkDie(i, s_felt);
                    s_dice[i].jx = i % 2 ? scatterX() : -scatterX();
                    s_dice[i].jy = i % 2 ? scatterY() : -scatterY();
                    moveDie(i, false); finishAnimations(); checkDie(i, s_felt);
                }
                click(s_chooseBtn); finishAnimations();
                assert(s_phase == Phase::RESULT);
                inside(s_table, scr); inside(s_writeBtn, scr); inside(s_backBtn, scr);
                assert(lv_obj_get_y(s_felt) + lv_obj_get_height(s_felt) <= lv_obj_get_y(s_writeBtn));
                assert(lv_obj_get_y(s_writeBtn) + lv_obj_get_height(s_writeBtn) <= lv_obj_get_y(s_table));
                assert(lv_obj_get_x(s_backBtn) + lv_obj_get_width(s_backBtn) <= lv_obj_get_x(s_writeBtn));
                assert(lv_obj_get_width(s_table) == s_layout.w);
                for (int i = 0; i < s_game.diceCount(); ++i) checkDie(i, s_nest);
                lv_obj_scroll_to(s_table, LV_COORD_MAX, LV_COORD_MAX, LV_ANIM_OFF); finishAnimations();
                inside(s_table, scr);
                click(s_backBtn); finishAnimations();
                assert(s_phase == Phase::ROLL && lv_obj_is_hidden(s_table));
                hideCup(true, false); refreshSuggestions(false);
                click(s_sugChip[0]); finishAnimations();
                assert(s_phase == Phase::RESULT && s_selected == s_sug[0].category);
                int oldWrites = writes; click(s_writeBtn); assert(writes == oldWrites + 1);
                assert(s_game.roll() && s_game.roll());
                refreshActions(); finishAnimations();
                assert(lv_obj_is_hidden(s_backBtn));
                assert(lv_obj_get_x(s_writeBtn) == s_layout.gap);
                assert(lv_obj_get_width(s_writeBtn) == s_layout.w - 2 * s_layout.gap);
                cupKill();
            }
          }
        }
    }
    RemoteState remote{};
    remote.game.reset(YatzyVariant::STANDARD, YatzyMode::NORMAL);
    remote.game.clearPlayers();
    assert(remote.game.addPlayer("Host"));
    assert(remote.game.addPlayer("ESP"));
    remote.game.start();
    remote.connected = remote.joined = remote.active = true;
    remote.you = 1;
    remote.revision = 1;
    resultAcks = 0;
    showRemoteGame(remote, remoteCommand);
    finishAnimations();
    assert(webTurn()); // Another player's turn blocks native controls.
    assert(s_game.rollsUsed() == 0);

    assert(remote.game.roll());
    assert(remote.game.score(YatzyCategory::ONES));
    remote.revision++;
    updateRemoteGame(remote);
    finishAnimations();
    assert(!webTurn() && s_game.currentPlayer() == 1);
    assert(s_phase == Phase::ROLL);
    assert(remote.game.roll());
    remote.revision++;
    updateRemoteGame(remote);
    finishAnimations();
    assert(s_game.hasRolled());
    remote.resultId = 42;
    remote.revision++;
    updateRemoteGame(remote);
    assert(webTurn()); // Private result is visible, but further actions wait for host release.
    remoteDiceTick(s_remoteAnimTimer);
    assert(resultAcks == 0);
    lv_tick_inc(99);
    remoteDiceTick(s_remoteAnimTimer);
    assert(resultAcks == 0); // Never acknowledge before a settled frame has been rendered.
    lv_tick_inc(1);
    remoteDiceTick(s_remoteAnimTimer);
    assert(resultAcks == 1);
    remoteDiceTick(s_remoteAnimTimer);
    assert(resultAcks == 1); // Retry is rate limited until public reveal arrives.
    remote.resultId = 0;
    remote.revision++;
    updateRemoteGame(remote);
    s_selected = YatzyCategory::CHANCE;
    setPhase(Phase::RESULT, false);
    remote.revision++;
    updateRemoteGame(remote);
    finishAnimations();
    assert(s_phase == Phase::RESULT && s_selected == YatzyCategory::CHANCE);
    assert(remote.game.setHold(0, true));
    remote.revision++;
    updateRemoteGame(remote);
    assert(s_phase == Phase::RESULT && s_selected == YatzyCategory::CHANCE);
    assert(s_game.held(0));
    remote.connected = false;
    remote.revision++;
    updateRemoteGame(remote);
    assert(webTurn());
    remote.connected = true;
    remote.revision++;
    updateRemoteGame(remote);
    assert(!webTurn());
    assert(remote.game.score(YatzyCategory::CHANCE));
    remote.revision++;
    updateRemoteGame(remote);
    finishAnimations();
    assert(webTurn() && s_game.currentPlayer() == 0);
    assert(s_game.player(1).scores[(int)YatzyCategory::CHANCE] >= 0);
    endRemoteGame();
    assert(!s_remoteMode && s_remoteAnimTimer == nullptr);
    // The host keeps changing faces and rotating every waiting tick, even long after landing.
    s_remoteRollFirst = true;
    s_rollRevealId = 42;
    s_rollRevealStarted = lv_tick_get();
    for (int i = 0; i < s_game.diceCount(); ++i) {
        s_dice[i].rolling = i != 0; // A held die must remain untouched.
        s_dice[i].spin = i % 2 ? -3600 : 3600;
        setFace(s_dice[i], 6);
        lv_image_set_rotation(s_dice[i].obj, 0);
    }
    int lastFace = 0;
    int32_t lastRotation = 0;
    for (int ms = 100; ms < 5000; ms += 100) {
        lv_tick_inc(100);
        animatePendingRoll();
        assert(s_dice[0].face == 6 && lv_image_get_rotation(s_dice[0].obj) == 0);
        assert(s_dice[1].face != lastFace);
        assert(lv_image_get_rotation(s_dice[1].obj) != lastRotation);
        lastFace = s_dice[1].face;
        lastRotation = lv_image_get_rotation(s_dice[1].obj);
        assert(s_dice[1].rolling);
    }
    s_rollRevealId = 0;
    lv_tick_inc(100);
    animatePendingRoll();
    assert(s_dice[1].face == lastFace &&
           lv_image_get_rotation(s_dice[1].obj) == lastRotation);
    s_remoteRollFirst = false;
    for (int i = 0; i < s_game.diceCount(); ++i) s_dice[i].rolling = false;
    printf("game layout/interactions OK: %dx%d\n", int(UiMetrics::screenW()), int(UiMetrics::screenH()));
}
}
static bool menuAnimationOn = true, menuScreenSleeping = false;
static void checkHomeAnimations() {
    const unsigned baseline = [] {
        unsigned count = 0;
        for (auto *timer = lv_timer_get_next(nullptr); timer; timer = lv_timer_get_next(timer)) ++count;
        return count;
    }();
    auto *previous = lv_screen_active();
    for (int cycle = 0; cycle < 4; ++cycle) {
        auto *screen = Theme::screen();
        lv_obj_t *pictures[4];
        for (int i = 0; i < 3; ++i) {
            const auto icon = static_cast<MenuArt::Icon>(i);
            pictures[i] = lv_image_create(screen);
            lv_image_set_src(pictures[i], MenuArt::image(icon));
            const auto *first = MenuArt::animationFrame(icon, 0);
            for (int frame = 0; frame < MenuArt::ANIMATION_FRAMES; ++frame) {
                const auto *current = MenuArt::animationFrame(icon, frame);
                const auto *next = MenuArt::animationFrame(icon, frame + 1);
                assert(current->header.w == 32 && current->header.h == 32);
                assert(current->data_size == 32 * 32 * 4);
                assert(memcmp(current->data, next->data, current->data_size) != 0);
            }
            assert(MenuArt::animationFrame(icon, MenuArt::ANIMATION_FRAMES) == first);
        }
        pictures[3] = lv_image_create(screen);
        lv_image_set_src(pictures[3], MenuArt::image(MenuArt::Icon::SUDOKU));
        const auto *sudokuFirst = MenuArt::animationFrame(MenuArt::Icon::SUDOKU, 0);
        const auto *sudokuLast = MenuArt::animationFrame(MenuArt::Icon::SUDOKU, 7);
        assert(memcmp(sudokuFirst->data, sudokuLast->data, sudokuFirst->data_size) != 0);
        for (int i = int(MenuArt::Icon::YATZY); i < int(MenuArt::Icon::SUDOKU); ++i) {
            const auto icon = static_cast<MenuArt::Icon>(i);
            assert(MenuArt::animationFrame(icon, 3) == MenuArt::image(icon));
        }
        assert(MenuArt::animateHome(screen, pictures[0], pictures[1], pictures[2],
            [] { return menuAnimationOn && !menuScreenSleeping; }, pictures[3]));
        lv_screen_load(screen);
        menuAnimationOn = true;
        settle();
        assert(lv_image_get_src(pictures[3]) == MenuArt::animationFrame(MenuArt::Icon::SUDOKU, 0));
        for (int i = 0; i < 3; ++i)
            assert(lv_image_get_src(pictures[i]) == MenuArt::animationFrame(static_cast<MenuArt::Icon>(i), 0));
        settle();
        assert(lv_image_get_src(pictures[0]) == MenuArt::animationFrame(MenuArt::Icon::DICE, 1));
        menuScreenSleeping = true;
        settle();
        assert(lv_image_get_src(pictures[3]) == MenuArt::image(MenuArt::Icon::SUDOKU));
        for (int i = 0; i < 3; ++i)
            assert(lv_image_get_src(pictures[i]) == MenuArt::image(static_cast<MenuArt::Icon>(i)));
        settle();
        assert(lv_image_get_src(pictures[0]) == MenuArt::image(MenuArt::Icon::DICE));
        menuScreenSleeping = false;
        settle();
        assert(lv_image_get_src(pictures[0]) == MenuArt::animationFrame(MenuArt::Icon::DICE, 0));
        menuAnimationOn = false;
        settle();
        assert(lv_image_get_src(pictures[0]) == MenuArt::image(MenuArt::Icon::DICE));
        menuAnimationOn = true;
        settle();
        const auto *lastFrame = lv_image_get_src(pictures[0]);
        lv_screen_load(previous);
        settle();
        assert(lv_image_get_src(pictures[0]) == lastFrame);
        lv_screen_load(screen);
        settle();
        assert(lv_image_get_src(pictures[0]) != lastFrame);
        lv_screen_load(previous);
        lv_obj_delete(screen);
        unsigned timers = 0;
        for (auto *timer = lv_timer_get_next(nullptr); timer; timer = lv_timer_get_next(timer)) ++timers;
        assert(timers == baseline);
    }
    puts("home artwork: frames, toggle, sleep/wake, screen navigation and timer cleanup passed");
}
static void checkSettingsSliders(lv_display_t *display) {
    for (auto size : {lv_point_t{320,480}, lv_point_t{480,320},
                      lv_point_t{480,800}, lv_point_t{800,480}})
    for (int zoom = 0; zoom < 3; ++zoom) {
        lv_display_set_resolution(display, size.x, size.y);
        MyFonts::apply(MyFonts::TextSize::NORMAL, LV_MIN(size.x, size.y),
                       LV_MIN(size.x, size.y) >= 480 ? 117 : 154, (MyFonts::ScreenZoom)zoom);
        auto *screen = lv_obj_create(nullptr);
        auto *previous = lv_screen_active();
        lv_screen_load(screen);
        auto *area = lv_obj_create(screen);
        lv_obj_remove_style_all(area);
        lv_obj_set_pos(area, 10, 10);
        lv_obj_set_size(area, size.x - 20, size.y - 20);
        lv_obj_set_scroll_dir(area, LV_DIR_VER);
        lv_obj_set_flex_flow(area, LV_FLEX_FLOW_COLUMN);
        int changes = 0, releases = 0;
        lv_obj_t *valueLabel = nullptr;
        auto *slider = SettingsWidgets::sliderRow(area, "Brightness", 0, 100, 25, &valueLabel,
                                                   [](lv_event_t *) {});
        lv_obj_add_event_cb(slider, [](lv_event_t *e) {
            ++*static_cast<int *>(lv_event_get_user_data(e));
        }, LV_EVENT_VALUE_CHANGED, &changes);
        lv_obj_add_event_cb(slider, [](lv_event_t *e) {
            ++*static_cast<int *>(lv_event_get_user_data(e));
        }, LV_EVENT_RELEASED, &releases);
        auto *spacer = lv_obj_create(area);
        lv_obj_set_size(spacer, 20, size.y + 100);
        settle();
        auto *input = lv_indev_create();
        lv_indev_set_type(input, LV_INDEV_TYPE_POINTER);
        lv_indev_data_t sample{};
        lv_indev_set_user_data(input, &sample);
        lv_indev_set_read_cb(input, [](lv_indev_t *i, lv_indev_data_t *data) {
            *data = *static_cast<lv_indev_data_t *>(lv_indev_get_user_data(i));
        });
        auto read = [&]() { lv_tick_inc(20); lv_indev_read(input); };
        auto start = [&](int percent) {
            lv_obj_scroll_to_y(area, 0, LV_ANIM_OFF);
            lv_slider_set_value(slider, 25, LV_ANIM_OFF);
            settle();
            changes = releases = 0;
            lv_area_t bounds;
            lv_obj_get_coords(slider, &bounds);
            sample.point = {bounds.x1 + lv_obj_get_width(slider) * percent / 100,
                            (bounds.y1 + bounds.y2) / 2};
            sample.state = LV_INDEV_STATE_PRESSED;
            read();
        };
        start(70);
        for (int step = 0; step < 5; ++step) {
            sample.point.x += 2;
            sample.point.y -= 12;
            read();
            assert(lv_slider_get_value(slider) == 25 && changes == 0);
        }
        assert(lv_indev_get_scroll_obj(input) == area && lv_obj_get_scroll_y(area) > 0);
        sample.state = LV_INDEV_STATE_RELEASED; read();
        assert(lv_slider_get_value(slider) == 25 && changes == 0 && releases == 0);
        assert(!lv_obj_has_state(slider, LV_STATE_PRESSED) && !lv_slider_is_dragged(slider));
        lv_anim_delete(input, nullptr);
        lv_obj_stop_scroll_anim(area);
        start(25);
        for (int step = 0; step < 5; ++step) {
            sample.point.x += 12;
            sample.point.y += step % 2 ? -1 : 1;
            read();
        }
        assert(lv_slider_get_value(slider) > 25 && changes > 0);
        assert(lv_indev_get_scroll_obj(input) == nullptr && lv_obj_get_scroll_y(area) == 0);
        sample.state = LV_INDEV_STATE_RELEASED; read();
        assert(releases == 1 && !lv_slider_is_dragged(slider));
        start(70);
        sample.point.x += 4; sample.point.y -= 50;
        sample.state = LV_INDEV_STATE_RELEASED; read();
        assert(lv_slider_get_value(slider) == 25 && changes == 0 && releases == 0);
        start(70);
        sample.state = LV_INDEV_STATE_RELEASED; read();
        assert(lv_slider_get_value(slider) > 60 && changes > 0 && releases == 1);
        int32_t beforeKey = lv_slider_get_value(slider);
        uint32_t keyCode = LV_KEY_LEFT;
        lv_obj_send_event(slider, LV_EVENT_KEY, &keyCode);
        assert(lv_slider_get_value(slider) == beforeKey - 1);
        lv_indev_delete(input);
        lv_screen_load(previous);
        lv_obj_delete(screen);
    }
    puts("settings sliders: vertical scroll, horizontal drag, quick swipe, tap and keyboard passed");
}
int main() {
    lv_init();
    auto *display = lv_display_create(320, 480);
    lv_display_set_dpi(display, 130);
    static uint8_t pixels[800 * 20 * 2];
    lv_display_set_buffers(display, pixels, nullptr, sizeof(pixels), LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(display, [](lv_display_t *d, const lv_area_t *, uint8_t *) { lv_display_flush_ready(d); });
    checkHomeAnimations();
    checkResponsiveLayouts(display);
    checkSettingsSliders(display);
    char dir[] = "/tmp/yatzy-players-XXXXXX"; storageBase = mkdtemp(dir);
    assert(Players::begin());
    // No registry: preserve the two default guests.
    showPlayers(); settle();
    assert(s_nameCount == 2 && !s_pids[0] && !s_pids[1]);
    showPicker(-1); settle();
    assert(lv_table_get_row_count(child(body(), 1)) == 1 && s_pickIds[0] == 0);
    assert(!lv_obj_has_state(child(child(body(), 0), 0), LV_STATE_DISABLED));
    click(child(child(body(), 0), 0)); // New saved player uses live display size.
    for (int i = 0; i < PLAYER_MAX; ++i) {
        char name[PLAYER_NAME_CAP]; snprintf(name, sizeof(name), "Player %03d long name", i);
        assert(Players::add(name) > 0);
    }
    for (int language = 0; language < 2; ++language) {
        Lang::setLang(language ? "en" : "sv");
        for (auto size : {lv_point_t{320,480}, lv_point_t{480,800}, lv_point_t{800,480}}) {
            lv_display_set_resolution(display, size.x, size.y);
            MyFonts::apply(MyFonts::TextSize::NORMAL,LV_MIN(size.x,size.y),size.x>=480 ? 117 : 154);
            for (auto game : {GameType::YATZY, GameType::PIG, GameType::FARKLE, GameType::SCC}) {
                s_gameType = game; showVariants(); settle();
                auto *box = body(); auto *list = child(box, 0);
                noOverlap(list, false, false);
                if (size.x == 320 && size.y == 480) {
                    assert(lv_obj_get_y(box) == UiMetrics::headerH());
                    assert((lv_obj_get_scroll_bottom(list) > 0) == (game == GameType::YATZY));
                }
                unsigned count = game == GameType::YATZY ? 6 : game == GameType::PIG ? 2 : 1;
                assert(lv_obj_get_child_count(list) == count);
                for (unsigned i = 0; i < count; ++i) {
                    lv_obj_scroll_to_view(child(list, i), LV_ANIM_OFF); settle();
                    inside(child(list, i), list);
                }
                click(child(list, count - 1));
                assert(s_gameType == game);
                if (game == GameType::YATZY) assert(s_variant == YatzyVariant::MAXI && s_mode == YatzyMode::ORDERED);
                if (game == GameType::PIG) assert(s_pigVariant == PigVariant::TWO_DICE);
                body();
            }
            for (int count : {0, 1, YATZY_MAX_PLAYERS}) {
                s_nameCount = count;
                for (int i = 0; i < count; ++i) {
                    snprintf(s_names[i], YATZY_NAME_CAP, "Long player name %d", i);
                    s_pids[i] = i % 2 ? i + 1 : 0; s_web[i] = false;
                }
                showPlayers(); settle(); auto *box = body();
                auto *header = lv_obj_get_child(lv_screen_active(), 0);
                assert(lv_obj_get_child_count(header) == 7); // Title, battery, status controls and back.
                lv_area_t titleArea, batteryArea;
                lv_obj_get_coords(lv_obj_get_child(header, 0), &titleArea);
                lv_obj_get_coords(lv_obj_get_child(header, 1), &batteryArea);
                assert(titleArea.x2 < batteryArea.x1 || titleArea.y2 < batteryArea.y1);
                noOverlap(child(box, -1), true);
                if (size.x == 320 && size.y == 480) {
                    assert(lv_obj_get_y(s_addBtn) + lv_obj_get_y(box) ==
                           UiMetrics::screenH() - UiMetrics::controlSpacing() -
                           2 * UiMetrics::buttonH() - UiMetrics::controlSpacing());
                    assert(lv_obj_get_y(child(box, -1)) + lv_obj_get_y(box) ==
                           UiMetrics::screenH() - UiMetrics::controlSpacing() - UiMetrics::buttonH());
                }
                assert(lv_obj_has_state(s_startBtn, LV_STATE_DISABLED) == (count == 0));
                assert(lv_obj_has_state(s_addBtn, LV_STATE_DISABLED) == (count == YATZY_MAX_PLAYERS));
                for (int i = 0; i < count; ++i) {
                    auto *line = child(s_playerList, i);
                    lv_obj_scroll_to_view(line, LV_ANIM_OFF); settle();
                    inside(line, s_playerList); noOverlap(line, true); noOverlap(child(line, 0), true);
                }
                if (count) {
                    int oldStarts = starts; click(s_startBtn); assert(starts == oldStarts + 1);
                    click(child(child(s_playerList, 0), 2)); assert(s_nameCount == count - 1);
                }
            }
            s_nameCount = 1; s_pids[0] = 1;
            showPlayers(); settle();
            click(child(child(s_playerList, 0), 1)); assert(s_web[0] == false); // No PIN: opens PIN prompt.
            assert(Players::setPin(1, "1234") == 0);
            click(child(child(s_playerList, 0), 1)); assert(s_web[0]);
            click(child(child(s_playerList, 0), 1)); assert(!s_web[0]);
            Players::setPin(1, "");
            click(child(child(s_playerList, 0), 0)); assert(s_pickSlot == 0);
            auto *box = body(); noOverlap(child(box, 0), true); noOverlap(child(box, -1), true);
            auto *table = child(box, 1);
            assert(lv_table_get_row_count(table) == PLAYER_MAX);
            assert(lv_table_get_column_width(table, 0) == lv_obj_get_content_width(table));
            assert(lv_obj_get_scroll_dir(table) == LV_DIR_VER);
            assert(!lv_obj_has_flag(table, LV_OBJ_FLAG_SCROLL_ELASTIC));
            assert(lv_obj_has_state(child(child(box, 0), 0), LV_STATE_DISABLED));
            lv_obj_scroll_to_y(table, LV_COORD_MAX, LV_ANIM_OFF); settle(); body();
            lv_table_set_selected_cell(table, 0, 0); settle();
            assert(s_pids[0] == 1 && s_nameCount == 1);
            showPicker(-1); settle(); assert(lv_table_get_row_count(child(body(), 1)) == PLAYER_MAX - 1);
            snprintf(s_pickFilter, sizeof(s_pickFilter), "no match");
            showPicker(-1); settle();
            assert(lv_table_get_row_count(child(body(), 1)) == 1 && s_pickIds[0] == 0);
            click(child(child(body(), 0), 1)); assert(!s_pickFilter[0]);
            click(child(child(body(), -1), 0)); // Guest name wheel uses live display size.
            {
                auto *hdr = child(lv_screen_active(), 0);
                lv_obj_t *back = nullptr;
                for (unsigned h = 0; h < lv_obj_get_child_count(hdr); ++h)
                    if (lv_obj_get_x(child(hdr, h)) == 4 && lv_obj_has_flag(child(hdr, h), LV_OBJ_FLAG_CLICKABLE)) back = child(hdr, h);
                assert(back);
                click(back); // Back to players.
            }
            assert(!s_pickFilter[0]);
            click(s_addBtn);
            table = child(body(), 1);
            lv_table_set_selected_cell(table, 0, 0); settle();
            assert(s_nameCount == 2 && s_pids[1] == 2);
            checkModals();
            GameScreenTest::check();
            printf("selection layout/interactions OK: %dx%d language=%d\n", int(size.x), int(size.y), language);
        }
    }
    for (auto path : {"/players.bin", "/players.bin.bak"}) remove((storageBase + path).c_str());
    rmdir(storageBase.c_str());
    free(s_pickDb);
    lv_display_delete(display); lv_deinit();
}
'''
code = code.replace("@CHOICES@", section("struct VariantChoice {", "static void showVariants();"))
settings_source = (ROOT / "main/ui_settings.cpp").read_text()
code = code.replace("@SETTINGS_WIDGETS@",
    settings_source[settings_source.index("struct SliderGesture"):settings_source.index("static void onBright(")] +
    settings_source[settings_source.index("static lv_obj_t *styledDropdown("):settings_source.index("\nvoid show()\n")])
code = code.replace("@LAYOUTS@", section("// Selection screens keep", "// ========================================================================================\n// Players"))
code = code.replace(
    "static lv_obj_t *selectionHeader(lv_obj_t *scr, const char *title, const char *detail, lv_event_cb_t backCb)\n{",
    "static lv_obj_t *selectionHeader(lv_obj_t *scr, const char *title, const char *detail = nullptr, lv_event_cb_t backCb = nullptr)\n{")
code = code.replace("@PLAYERS@", section("static uint16_t s_pids", "static void startYatzy()"))
code = code.replace("@PICKER@", section("static PlayerDb *s_pickDb", "// ========================================================================================\n// Game screen"))
code = code.replace("@OVERLAY_STATE@", section("static lv_obj_t *s_webBlock", "static void updateWebOverlay()\n{"))
code = code.replace("@RESPONSIVE_LAYOUTS@", section("static constexpr uint32_t M_ROLL_MS", "static lv_obj_t *s_mDie"))
code = code.replace("@RESPONSIVE_RESULTS@", section("struct ResultLayout {", "static void showResults(bool usePreferred)\n{"))
code = code.replace("@MODALS@", section("static void onMenu(lv_event_t *);\nstatic void addGameBack(", "static lv_obj_t *plainBox(lv_obj_t *parent, int32_t x, int32_t y, int32_t w, int32_t h);") +
                    section("static void onMenu(lv_event_t *)\n{", "// --- Web play") +
                    section("static void updateWebOverlay()\n{", "static void webWriteTimer") +
                    section("static void buildWebOverlay(lv_obj_t *scr)\n{", "static void showGame()\n{"))
code = code.replace("@GAME_STATE@", section("static constexpr int32_t SCR_W", "// Current seat is played"))
code = code.replace("@PENDING_ROLL@",
                    section("static void animateWaitingDie(", "static void rollExec(") +
                    section("static void animatePendingRoll()", "static void finishRollPresentation()"))
code = code.replace("@CUP_STATE@", section("static constexpr int32_t CUP_D =", "// Pip cells"))
code = code.replace("@ANIMATIONS@", section("static void zoomExec(", "// --- Dice placement"))
code = code.replace("@PLACEMENT@", section("static int32_t slotX(", "// Held dice get"))
code = code.replace("@CUP_EVENT@", section("static void cupEvent(", "static void cupHiddenDone("))
code = code.replace("@CUP_PLACE@", section("static void cupPlace(", "static void cupTick("))
code = code.replace("@CUP_VISUALS@", section("static lv_obj_t *cupCircle(", "static void onRoll("))
code = code.replace("@SUGGESTIONS@", section("static void sugChipEvent(", "// --- Phases"))
code = code.replace("@PHASES@", section("static void hideWhenDone(", "// --- Writing a score"))
code = code.replace("@TABLE@", section("static void buildRows()\n{", "static void tableDrawEvent("))
code = code.replace("@ACTIONS@", section("static void refreshActions()\n{", "static void quitEvent("))
code = code.replace("@NEW_TURN@", section("static void newTurnUi()", "static void writeSelected()\n{"))
code = code.replace("@SHOW_GAME@", section("static void showGame()\n{", "// ========================================================================================\n// Results"))
(WORK / "test.cpp").write_text(code)
(WORK / "sdkconfig.h").write_text("")
(WORK / "CMakeLists.txt").write_text(f'''cmake_minimum_required(VERSION 3.22)
project(yatzy_selection_layout LANGUAGES C CXX)
set(LV_CONF_SKIP ON CACHE BOOL "" FORCE)
set(CONFIG_LV_BUILD_DEMOS OFF CACHE BOOL "" FORCE)
set(CONFIG_LV_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(CONFIG_LV_USE_THORVG OFF CACHE BOOL "" FORCE)
set(CONFIG_LV_USE_THORVG_INTERNAL OFF CACHE BOOL "" FORCE)
add_compile_definitions(LV_CONF_SKIP LV_COLOR_FORMAT_DEFAULT=LV_COLOR_FORMAT_RGB565 LV_DPI_DEF=130 LV_MEM_SIZE=262144)
add_subdirectory("{ROOT}/managed_components/lvgl__lvgl" lvgl)
add_executable(layout test.cpp "{ROOT}/main/ui_metrics.cpp" "{ROOT}/main/ui_numpad.cpp" "{ROOT}/main/hw_profile.cpp"
 "{ROOT}/components/my_ui/fonts/my_font_raw_10.c" "{ROOT}/components/my_ui/fonts/my_font_raw_26.c" "{ROOT}/components/my_ui/fonts/my_font_raw_64.c"
 "{ROOT}/components/my_ui/my_fonts.cpp" "{ROOT}/components/my_ui/fonts/my_font_raw_12.c" "{ROOT}/components/my_ui/fonts/my_font_raw_14.c" "{ROOT}/components/my_ui/fonts/my_font_raw_16.c" "{ROOT}/components/my_ui/fonts/my_font_raw_18.c" "{ROOT}/components/my_ui/fonts/my_font_raw_20.c" "{ROOT}/components/my_ui/fonts/my_font_raw_22.c" "{ROOT}/components/my_ui/fonts/my_font_raw_24.c" "{ROOT}/components/my_ui/fonts/my_font_raw_28.c" "{ROOT}/components/my_ui/fonts/my_font_raw_32.c" "{ROOT}/components/my_ui/fonts/my_font_raw_36.c" "{ROOT}/components/my_ui/fonts/my_font_raw_40.c" "{ROOT}/components/my_ui/fonts/my_font_raw_44.c" "{ROOT}/components/my_ui/fonts/my_font_raw_48.c" "{ROOT}/components/my_ui/fonts/my_font_raw_52.c" "{ROOT}/components/my_ui/fonts/my_font_raw_56.c" "{ROOT}/components/my_ui/fonts/my_font_raw_60.c"
  "{ROOT}/components/my_ui/menu_art.cpp" "{ROOT}/main/app_players.cpp"
 "{ROOT}/main/lang/lang.cpp" "{ROOT}/main/lang/lang_sv.cpp" "{ROOT}/main/lang/lang_en.cpp"
 "{ROOT}/main/game_yatzy.cpp" "{ROOT}/main/dice_cup.cpp")
target_include_directories(layout PRIVATE "{WORK}" "{ROOT}/tests/player_stubs"
 "{ROOT}/components/my_ui/include" "{ROOT}/components/my_wifi/include" "{ROOT}/main/lang" "{ROOT}/main")
target_link_libraries(layout PRIVATE lvgl m)
''')
subprocess.run(["cmake", "-S", str(WORK), "-B", str(WORK / "build"), "-G", "Ninja", "-DCMAKE_CXX_FLAGS="], check=True)
subprocess.run(["cmake", "--build", str(WORK / "build"), "--target", "layout", "-j", "2"], check=True)
subprocess.run([str(WORK / "build/layout")], check=True)
