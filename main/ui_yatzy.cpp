// ui_yatzy.cpp - Yatzy / Maxi-Yatzy screens (see header).
#include "ui_yatzy.h"
#include "board_sd.h"
#include "game_mode.h"
#include "fw_update.h"

#include "my_sys.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_random.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include "app_config.h"
#include "app_players.h"
#include "board_rgb.h"
#include "dice_cup.h"
#include "game_farkle.h"
#include "board_audio.h"
#include "board_touch.h"
#include "game_live.h"
#include "game_pig.h"
#include "game_scc.h"
#include "game_yatzy.h"
#include "my_charwheel.h"
#include "my_textinput.h"
#include "my_wifi.h"
#include "ui_karaoke.h"
#include "ui_supernova.h"
#include "ui_hitori.h"
#include "ui_colorsort.h"
#include "ui_chips.h"
#include "ui_keen.h"
#include "ui_tim.h"
#include "ui_sky.h"
#include "ui_loom.h"
#include "ui_solitaire.h"
#include "ui_sudoku.h"
#include "ui_multiplayer.h"
#include "ui_clock.h"
#include "ui_numpad.h"
#include "ui_settings.h"
#include "my_theme.h"
#include "menu_art.h"
#include "board_backlight.h"
#include "ui_metrics.h"
#include "ui_wifi.h"
#include "lang_game.h"
#include "mem_trace.h"

namespace UiYatzy {

// ----------------------------------------------------------------------------------------
// State shared by all screens
// ----------------------------------------------------------------------------------------
static YatzyGame s_game;
static YatzyVariant s_variant = YatzyVariant::STANDARD;
static YatzyMode s_mode = YatzyMode::NORMAL;
static char s_names[YATZY_MAX_PLAYERS][YATZY_NAME_CAP];
static int s_nameCount = 0;
// v0.6.0 multi-game
static GameType s_gameType = GameType::YATZY;
static PigVariant s_pigVariant = PigVariant::ONE_DIE;
static bool s_midi = false;   // Midi-Yatzy: standard Yatzy with saved rolls
static bool s_resultsProtocol = false;
static bool s_playerCenterReturn = false;
static bool s_remoteMode = false;
static RemoteState s_remoteState = {};
static RemoteCommandCallback s_remoteCommand = nullptr;
static lv_timer_t *s_remoteAnimTimer = nullptr;
static uint32_t s_remoteResultAt = 0, s_remoteAckAt = 0;
static PigGame s_pig;
static FarkleGame s_farkle;
static SccGame s_scc;

static uint8_t rngDie(void *) { return (uint8_t)(esp_random() % 6) + 1; }
static int rnd(int lo, int hi) { return lo + (int)(esp_random() % (uint32_t)(hi - lo + 1)); }

static void showPlayers();
static void showGame();
static void showResults(bool usePreferred = true);
static void showMiniResults();
static void startNewGame();
static void showMini();   // Pig / Farkle / SCC game screen

// ========================================================================================
// Menu (v0.6.0): two levels. Level 1 = game (Yatzy, Pig, Farkle, Skepp & kapten),
// level 2 = variant of that game, then the shared player screen.
// ========================================================================================
struct VariantChoice {
    YatzyVariant v;
    YatzyMode m;
    bool midi;   // Standard Yatzy with saved rolls
    Str sub;
    uint32_t color;
    MenuArt::Icon art;
};

static const VariantChoice CHOICES[6] = {
    {YatzyVariant::STANDARD, YatzyMode::NORMAL, false, Str::MENU_SUB_YATZY, Theme::ACCENT, MenuArt::Icon::YATZY},
    {YatzyVariant::STANDARD, YatzyMode::ORDERED, false, Str::MENU_SUB_YATZY_ORDER, Theme::ACCENT, MenuArt::Icon::YATZY},
    {YatzyVariant::STANDARD, YatzyMode::NORMAL, true, Str::MENU_SUB_MIDI, Theme::GOLD, MenuArt::Icon::MIDI},
    {YatzyVariant::STANDARD, YatzyMode::ORDERED, true, Str::MENU_SUB_MIDI_ORDER, Theme::GOLD, MenuArt::Icon::MIDI},
    {YatzyVariant::MAXI, YatzyMode::NORMAL, false, Str::MENU_SUB_MAXI, Theme::TEAL, MenuArt::Icon::MAXI},
    {YatzyVariant::MAXI, YatzyMode::ORDERED, false, Str::MENU_SUB_MAXI_ORDER, Theme::TEAL, MenuArt::Icon::MAXI},
};
// Config::defaultVariant (0 Yatzy, 1 Maxi, 2 Yatzy ordered, 3 Maxi ordered, 4 Midi, 5 Midi ordered) -> CHOICES index
static const int DEFAULT_TO_CHOICE[6] = {0, 4, 1, 5, 2, 3};

struct GameChoice {
    GameType type;
    Str name, sub;
    uint32_t color;
};
static const GameChoice GAMES[4] = {
    {GameType::YATZY, Str::VAR_YATZY, Str::MENU_SUB_GAME_YATZY, Theme::ACCENT},
    {GameType::PIG, Str::GAME_NAME_PIG, Str::MENU_SUB_GAME_PIG, 0xF08A24},
    {GameType::FARKLE, Str::GAME_NAME_FARKLE, Str::MENU_SUB_GAME_FARKLE, 0xA06CF0},
    {GameType::SCC, Str::GAME_NAME_SCC, Str::MENU_SUB_GAME_SCC, Theme::BLUE},
};

// Name of the selected game + variant (results).
static const char *gameTitle()
{
    switch (s_gameType) {
    case GameType::PIG: return tr(s_pigVariant == PigVariant::TWO_DICE ? Str::VAR_PIG_2 : Str::VAR_PIG_1);
    case GameType::FARKLE: return tr(Str::VAR_FARKLE);
    case GameType::SCC: return tr(Str::VAR_SCC_3);
    default: return trVariant(s_variant, s_mode, s_midi);
    }
}

// Shared compact menu card with static variant artwork.
static lv_obj_t *menuCardIn(lv_obj_t *parent, int32_t w, int32_t h, const char *title, const char *sub,
                            uint32_t color, bool selected, MenuArt::Icon art,
                            bool twoLineSubtitle = false)
{
    (void)h;
    (void)twoLineSubtitle;
    return Theme::menuCard(parent, w, title, sub, MenuArt::image(art),
                           LV_SYMBOL_IMAGE, color, selected);
}

// Full-width menu card sized from its active font roles, never from free list space.
static lv_obj_t *menuListCard(lv_obj_t *list, const char *title, const char *sub, uint32_t color,
                              bool selected, MenuArt::Icon art)
{
    return Theme::menuCard(list, LV_PCT(100), title, sub, MenuArt::image(art),
                           LV_SYMBOL_IMAGE, color, selected);
}

static void showVariants();
static void showAdventures();
static void showDiceGames();
static lv_obj_t *selectionColumn(lv_obj_t *parent, int32_t height);
static lv_obj_t *selectionHeader(lv_obj_t *scr, const char *title, const char *detail = nullptr,
                                  lv_event_cb_t backCb = nullptr);
static lv_obj_t *selectionBody(lv_obj_t *scr, int32_t top);
static lv_obj_t *selectionButtonRow(lv_obj_t *parent);

// UI click sound for every LVGL button (incl. message box buttons), hooked once on the indev.
static void hookClickSound()
{
    static bool done = false;
    lv_indev_t *in = Touch::indev();
    if (done || !in) return;
    done = true;
    lv_indev_add_event_cb(in, [](lv_event_t *e) {
        lv_obj_t *o = (lv_obj_t *)lv_event_get_param(e);
        if (o && lv_obj_check_type(o, &lv_button_class)) Audio::play(Sound::Sfx::CLICK);
    }, LV_EVENT_CLICKED, nullptr);
}

static void showAdventures()
{
    Theme::setStatusShareAvailable(false);
    auto *page = Theme::screen();
    Theme::header(page, tr(Str::MENU_ADVENTURES));
    lv_obj_add_event_cb(Theme::screenBack(page), [](lv_event_t *) { showMenu(); }, LV_EVENT_CLICKED, nullptr);
    // Each game reboots into the lean game mode (no network) before it starts.
    auto *chips = Theme::menuCard(page, UiMetrics::screenW() - 20, tr(Str::CHIPS_TITLE),
                                  tr(Str::CHIPS_SUBTITLE), nullptr, LV_SYMBOL_LIST, Theme::TEAL);
    lv_obj_set_pos(chips, 10, UiMetrics::headerH());
    lv_obj_add_event_cb(chips, [](lv_event_t *) { UiChips::show(); }, LV_EVENT_CLICKED, nullptr);
    // Only games whose data folder exists on the SD card are listed.
    struct Entry { const char *dir; Str title; Str sub; void (*open)(); };
    static const Entry entries[] = {
        {"/sdcard/otr/bass", Str::SKY_TITLE, Str::SKY_SUBTITLE, [] { UiSky::show(); }},
        {"/sdcard/otr/tim", Str::TIM_TITLE, Str::TIM_SUBTITLE, [] { UiTim::show(); }},
        {"/sdcard/otr/cc1", Str::COSMO1_TITLE, Str::COSMO_SUBTITLE, [] { UiTim::showGame("cc1", "/sdcard/otr/cc1", "COSMO1.EXE"); }},
        {"/sdcard/otr/cc2", Str::COSMO2_TITLE, Str::COSMO_SUBTITLE, [] { UiTim::showGame("cc2", "/sdcard/otr/cc2", "COSMO2.EXE"); }},
        {"/sdcard/otr/cc3", Str::COSMO3_TITLE, Str::COSMO_SUBTITLE, [] { UiTim::showGame("cc3", "/sdcard/otr/cc3", "COSMO3.EXE"); }},
        {"/sdcard/otr/keen1", Str::KEEN1_TITLE, Str::KEEN_SUBTITLE, [] { UiKeen::show(1); }},
        {"/sdcard/otr/keen2", Str::KEEN2_TITLE, Str::KEEN_SUBTITLE, [] { UiKeen::show(2); }},
        {"/sdcard/otr/keen3", Str::KEEN3_TITLE, Str::KEEN_SUBTITLE, [] { UiKeen::show(3); }},
        {"/sdcard/otr/loom", Str::LOOM_TITLE, Str::LOOM_SUBTITLE, [] { UiLoom::show(); }},
        {"/sdcard/otr/tentacle", Str::DOTT_TITLE, Str::DOTT_SUBTITLE, [] { UiLoom::showTentacle(); }},
        {"/sdcard/otr/monkey", Str::MI1_TITLE, Str::MI1_SUBTITLE, [] { UiLoom::showMonkey(1); }},
        {"/sdcard/otr/monkey2", Str::MI2_TITLE, Str::MI2_SUBTITLE, [] { UiLoom::showMonkey(2); }},
        {"/sdcard/otr/indy3", Str::INDY3_TITLE, Str::INDY3_SUBTITLE, [] { UiLoom::showIndy(3); }},
        {"/sdcard/otr/indy4", Str::INDY4_TITLE, Str::INDY4_SUBTITLE, [] { UiLoom::showIndy(4); }},
        {"/sdcard/otr/zak", Str::ZAK_TITLE, Str::ZAK_SUBTITLE, [] { UiLoom::showZak(); }},
        {"/sdcard/otr/sq1", Str::SQ1_TITLE, Str::SQ1_SUBTITLE, [] { UiLoom::showSq1(); }},
        {"/sdcard/otr/sq2", Str::SQ2_TITLE, Str::SQ1_SUBTITLE, [] { UiLoom::showSq2(); }},
        {"/sdcard/otr/pq1", Str::PQ1_TITLE, Str::SQ1_SUBTITLE, [] { UiLoom::showPq1(); }},
        {"/sdcard/otr/pq2", Str::PQ2_TITLE, Str::SQ1_SUBTITLE, [] { UiLoom::showPq2(); }},
        {"/sdcard/otr/sq4", Str::SQ4_TITLE, Str::SQ1_SUBTITLE, [] { UiLoom::showSq4(); }},
        {"/sdcard/otr/sq5", Str::SQ5_TITLE, Str::SQ1_SUBTITLE, [] { UiLoom::showSq5(); }},
        {"/sdcard/otr/lb1", Str::LB1_TITLE, Str::SQ1_SUBTITLE, [] { UiLoom::showLb1(); }},
        {"/sdcard/otr/lb2", Str::LB2_TITLE, Str::SQ1_SUBTITLE, [] { UiLoom::showLb2(); }},
        {"/sdcard/otr/drbrain", Str::DRB_TITLE, Str::SQ1_SUBTITLE, [] { UiLoom::showDrb(); }},
        {"/sdcard/otr/mh1", Str::MH1_TITLE, Str::SQ1_SUBTITLE, [] { UiLoom::showMh1(); }},
        {"/sdcard/otr/mh2", Str::MH2_TITLE, Str::SQ1_SUBTITLE, [] { UiLoom::showMh2(); }},
        {"/sdcard/otr/pq3", Str::PQ3_TITLE, Str::SQ1_SUBTITLE, [] { UiLoom::showPq3(); }},
        {"/sdcard/otr/goldrush", Str::GR_TITLE, Str::SQ1_SUBTITLE, [] { UiLoom::showGoldRush(); }},
        {"/sdcard/otr/sq3", Str::SQ3_TITLE, Str::SQ1_SUBTITLE, [] { UiLoom::showSq3(); }},
        {"/sdcard/otr/sq1vga", Str::SQ1VGA_TITLE, Str::SQ1_SUBTITLE, [] { UiLoom::showSq1Vga(); }},
    };
    lv_obj_t *in4 = chips;
    for (const Entry &e : entries) {
        struct stat st;
        if (stat(e.dir, &st) != 0 || !S_ISDIR(st.st_mode)) continue;
        lv_obj_t *card = Theme::menuCard(page, UiMetrics::screenW() - 20, tr(e.title), tr(e.sub),
                                         nullptr, LV_SYMBOL_PLAY, Theme::GOLD);
        lv_obj_update_layout(in4);
        lv_obj_set_pos(card, 10, lv_obj_get_y(in4) + lv_obj_get_height(in4) + 8);
        lv_obj_add_event_cb(card, [](lv_event_t *ev) {
            reinterpret_cast<void (*)()>(lv_event_get_user_data(ev))();
        }, LV_EVENT_CLICKED, reinterpret_cast<void *>(e.open));
        lv_obj_update_layout(card);
        in4 = card;
    }
    lv_obj_set_scroll_dir(page, LV_DIR_VER);
    lv_obj_add_flag(page, LV_OBJ_FLAG_SCROLLABLE);
    Theme::loadScreen(page);
}

void showMenu()
{
    if (GameMode::active()) {   // Leaving a game: reboot back into normal mode
        GameMode::leaveToNormal();
        return;
    }
    Theme::setStatusShareAvailable(false);
    UiSettings::applyTextSize();   // Picks up a text size saved on the device or from the web
    hookClickSound();
    Audio::music(Sound::Music::NONE);   // No background music in the menus
    lv_obj_t *scr = Theme::screen();
    lv_obj_t *header = Theme::header(scr, Config::hostname());
    lv_label_set_long_mode(lv_obj_get_child(header, 0), LV_LABEL_LONG_MODE_DOTS);
    lv_timer_t *nameTimer = lv_timer_create([](lv_timer_t *timer) {
        lv_obj_t *label = static_cast<lv_obj_t *>(lv_timer_get_user_data(timer));
        if (strcmp(lv_label_get_text(label), Config::hostname()) != 0)
            lv_label_set_text(label, Config::hostname());
    }, 1000, lv_obj_get_child(header, 0));
    lv_obj_add_event_cb(header, [](lv_event_t *e) {
        lv_timer_delete(static_cast<lv_timer_t *>(lv_event_get_user_data(e)));
    }, LV_EVENT_DELETE, nameTimer);

    const int32_t mN = UiMetrics::marginNormal();
    lv_obj_t *hint = Theme::label(scr, tr(Str::MENU_CHOOSE_GAME), &my_font_14, Theme::MUTED);
    lv_obj_set_pos(hint, mN, Theme::headerHeight() + UiMetrics::marginSmall());
    lv_obj_t *clk = Theme::label(scr, "", &my_font_14, Theme::MUTED);
    lv_obj_align(clk, LV_ALIGN_TOP_RIGHT, -mN, Theme::headerHeight() + UiMetrics::marginSmall());
    UiClock::attachLabel(clk, true);

    // Keep the landing page focused on the available game families.
    const int32_t top = UiMetrics::headerH();
    lv_obj_t *list = lv_obj_create(scr);
    lv_obj_remove_style_all(list);
    lv_obj_set_pos(list, mN, top);
    lv_obj_set_size(list, UiMetrics::screenW() - 2 * mN, UiMetrics::screenH() - top - UiMetrics::footerH());
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(list, UiMetrics::cardSpacing(), 0);
    lv_obj_set_flex_align(list, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START);
    lv_obj_set_scrollable(list, true);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);
    lv_obj_set_scroll_elastic(list, false);

    lv_obj_t *dice = menuListCard(list, tr(Str::MENU_DICE_GAMES), tr(Str::MENU_SUB_GAME_YATZY),
                                  Theme::ACCENT, false, MenuArt::Icon::DICE);
    lv_obj_add_event_cb(dice, [](lv_event_t *) { showDiceGames(); }, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *adv = Theme::menuCard(list, LV_PCT(100), tr(Str::MENU_ADVENTURES), tr(Str::MENU_SUB_GAME_ADV),
                                    MenuArt::image(MenuArt::Icon::ADVENTURE), LV_SYMBOL_IMAGE, Theme::GREEN);
    lv_obj_add_event_cb(adv, [](lv_event_t *) { showAdventures(); }, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *kara = Theme::menuCard(list, LV_PCT(100), tr(Str::MENU_KARAOKE), tr(Str::MENU_SUB_KARAOKE),
                                     MenuArt::image(MenuArt::Icon::KARAOKE), LV_SYMBOL_AUDIO, Theme::GOLD);
    lv_obj_add_event_cb(kara, [](lv_event_t *) {
        static uint32_t last = 0;
        if (Theme::debounce(last, 600)) UiKaraoke::show();
    }, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *supernova = Theme::menuCard(list, LV_PCT(100), tr(Str::MENU_SUPERNOVA),
                                          tr(Str::MENU_SUB_SUPERNOVA), nullptr,
                                          LV_SYMBOL_AUDIO, Theme::BLUE);
    lv_obj_add_event_cb(supernova, [](lv_event_t *) { UiSupernova::show(); }, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *pastimes = Theme::menuCard(list, LV_PCT(100), tr(Str::MENU_PASTIMES),
                                        tr(Str::SUDOKU_SUBTITLE), MenuArt::image(MenuArt::Icon::SUDOKU),
                                        LV_SYMBOL_LIST, Theme::TEAL);
    lv_obj_add_event_cb(pastimes, [](lv_event_t *) { showPastimes(); }, LV_EVENT_CLICKED, nullptr);
    if (!MenuArt::animateHome(scr,
            lv_obj_get_child(lv_obj_get_child(dice, 0), 0),
            lv_obj_get_child(lv_obj_get_child(adv, 0), 0),
            lv_obj_get_child(lv_obj_get_child(kara, 0), 0),
            [] { return Config::get().menuAnimations && !Backlight::sleeping(); },
            lv_obj_get_child(lv_obj_get_child(pastimes, 0), 0)))
        ESP_LOGE("menu", "could not allocate home animation timer");
    lv_obj_t *foot = Theme::label(scr, FW_NAME " v" FW_VERSION, &my_font_14, Theme::LINE);
    lv_obj_align(foot, LV_ALIGN_BOTTOM_MID, 0, -6);
    Theme::loadScreen(scr);
}

void showPastimes()
{
    // Building the page can stall the UI task; draw a notice first so the tap visibly registers.
    const Str why = BoardSd::recounting() ? Str::WAIT_SD : FwUpdate::busy() ? Str::WAIT_UPDATE : Str::WAIT_CHECKING;
    lv_obj_t *wait = Theme::label(lv_layer_top(), tr(why), &my_font_14, Theme::GOLD);
    lv_obj_set_width(wait, UiMetrics::screenW() - 40);
    lv_label_set_long_mode(wait, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_center(wait);
    lv_refr_now(nullptr);
    auto *page = Theme::screen();
    Theme::header(page, tr(Str::MENU_PASTIMES));
    lv_obj_add_event_cb(Theme::screenBack(page), [](lv_event_t *) { showMenu(); }, LV_EVENT_CLICKED, nullptr);
    const int32_t top = UiMetrics::headerH();
    lv_obj_t *list = lv_obj_create(page);
    lv_obj_remove_style_all(list);
    lv_obj_set_pos(list, 10, top);
    lv_obj_set_size(list, UiMetrics::screenW() - 20, UiMetrics::screenH() - top);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(list, UiMetrics::cardSpacing(), 0);
    lv_obj_set_style_pad_bottom(list, UiMetrics::cardSpacing(), 0);
    lv_obj_set_flex_align(list, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START);
    lv_obj_set_scrollable(list, true);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);
    lv_obj_set_scroll_elastic(list, false);
    auto *sudoku = Theme::menuCard(list, LV_PCT(100), tr(Str::SUDOKU_TITLE),
                                  tr(Str::SUDOKU_SUBTITLE), MenuArt::image(MenuArt::Icon::SUDOKU),
                                  LV_SYMBOL_LIST, Theme::TEAL);
    lv_obj_add_event_cb(sudoku, [](lv_event_t *) { UiSudoku::show(); }, LV_EVENT_CLICKED, nullptr);
    auto *hitori = Theme::menuCard(list, LV_PCT(100), tr(Str::HITORI_TITLE),
                                  tr(Str::HITORI_SUBTITLE), nullptr, LV_SYMBOL_LIST, Theme::GOLD);
    lv_obj_add_event_cb(hitori, [](lv_event_t *) { UiHitori::show(); }, LV_EVENT_CLICKED, nullptr);
    auto *solitaire = Theme::menuCard(list, LV_PCT(100), tr(Str::SOLITAIRE_TITLE),
                                      tr(Str::SOLITAIRE_SUBTITLE), nullptr, LV_SYMBOL_LIST, Theme::ACCENT);
    lv_obj_add_event_cb(solitaire, [](lv_event_t *) { UiSolitaire::show(); }, LV_EVENT_CLICKED, nullptr);
    auto *colorsort = Theme::menuCard(list, LV_PCT(100), tr(Str::COLORSORT_TITLE),
                                      tr(Str::COLORSORT_SUBTITLE), nullptr, LV_SYMBOL_LIST, Theme::ACCENT);
    lv_obj_add_event_cb(colorsort, [](lv_event_t *) { UiColorSort::show(); }, LV_EVENT_CLICKED, nullptr);
    Theme::loadScreen(page);
    lv_obj_delete(wait);
}

void showPlayerCenter()
{
    Theme::setStatusShareAvailable(false);
    lv_obj_t *scr = Theme::screen();
    lv_obj_t *header = Theme::header(scr, tr(Str::MENU_SETTINGS_PLAYERS), false);
    lv_obj_t *back = Theme::backButton(header);
    lv_obj_align(lv_obj_get_child(header, 0), LV_ALIGN_LEFT_MID, Theme::backContentX(), 0);
    lv_obj_add_event_cb(back, [](lv_event_t *) { UiSettings::show(); }, LV_EVENT_CLICKED, nullptr);

    lv_obj_t *body = selectionColumn(scr, 0);
    lv_obj_set_pos(body, UiMetrics::marginNormal(), UiMetrics::headerH());
    lv_obj_set_size(body, UiMetrics::screenW() - 2 * UiMetrics::marginNormal(),
                    UiMetrics::screenH() - UiMetrics::headerH() - UiMetrics::footerH());
    lv_obj_set_style_pad_row(body, UiMetrics::cardSpacing(), 0);
    lv_obj_t *profiles = Theme::menuCard(body, LV_PCT(100), tr(Str::PL_TITLE),
                                         tr(Str::MENU_SETTINGS_PLAYERS_DESC), nullptr,
                                         LV_SYMBOL_LIST, Theme::TEAL);
    lv_obj_add_event_cb(profiles, [](lv_event_t *) {
        s_playerCenterReturn = true;
        s_gameType = GameType::YATZY;
        const uint8_t variant = Config::get().defaultVariant;
        s_variant = variant == 1 || variant == 3 ? YatzyVariant::MAXI : YatzyVariant::STANDARD;
        s_mode = variant == 2 || variant == 3 || variant == 5 ? YatzyMode::ORDERED : YatzyMode::NORMAL;
        s_midi = variant >= 4;
        showPlayers();
    }, LV_EVENT_CLICKED, nullptr);

    lv_obj_t *results = Theme::menuCard(body, LV_PCT(100), tr(Str::RES_TITLE),
                                        tr(Str::RES_PROTOCOL_VIEW), nullptr,
                                        LV_SYMBOL_LIST, Theme::GOLD);
    lv_obj_add_event_cb(results, [](lv_event_t *) {
        if (s_gameType == GameType::YATZY && s_game.finished()) showResults(false);
        else if (s_gameType == GameType::PIG && s_pig.finished()) showMiniResults();
        else if (s_gameType == GameType::FARKLE && s_farkle.finished()) showMiniResults();
        else if (s_gameType == GameType::SCC && s_scc.finished()) showMiniResults();
        else {
            lv_obj_t *box = lv_msgbox_create(nullptr);
            lv_msgbox_add_text(box, tr(Str::MENU_NO_RESULTS));
            lv_msgbox_add_close_button(box);
            Theme::msgboxFonts(box);
        }
    }, LV_EVENT_CLICKED, nullptr);
    Theme::loadScreen(scr);
}

static void showDiceGames()
{
    Theme::setStatusShareAvailable(true);
    lv_obj_t *scr = Theme::screen();
    selectionHeader(scr, tr(Str::MENU_DICE_GAMES), nullptr, [](lv_event_t *) { showMenu(); });
    lv_obj_t *body = selectionBody(scr, UiMetrics::headerH());
    lv_obj_t *list = selectionColumn(body, 0);
    lv_obj_set_flex_grow(list, 1);
    lv_obj_set_scrollable(list, true);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);
    lv_obj_set_scroll_elastic(list, false);
    lv_obj_set_style_pad_row(list, UiMetrics::cardSpacing(), 0);

    struct DiceMenuItem {
        Str title, subtitle;
        uint32_t color;
        GameType type;
        MenuArt::Icon art;
    };
    static const DiceMenuItem items[] = {
        {Str::VAR_YATZY, Str::MENU_SUB_GAME_YATZY, Theme::ACCENT, GameType::YATZY, MenuArt::Icon::YATZY},
        {Str::GAME_NAME_PIG, Str::MENU_SUB_GAME_PIG, 0xF08A24, GameType::PIG, MenuArt::Icon::PIG},
        {Str::GAME_NAME_FARKLE, Str::MENU_SUB_GAME_FARKLE, 0xA06CF0, GameType::FARKLE, MenuArt::Icon::FARKLE},
        {Str::GAME_NAME_SCC, Str::MENU_SUB_GAME_SCC, Theme::BLUE, GameType::SCC, MenuArt::Icon::SHIP_CAPTAIN_CREW},
    };
    for (size_t i = 0; i < sizeof(items) / sizeof(items[0]); ++i) {
        lv_obj_t *button = menuListCard(list, tr(items[i].title), tr(items[i].subtitle),
                                        items[i].color, false, items[i].art);
        lv_obj_add_event_cb(button, [](lv_event_t *e) {
            const size_t selected = (size_t)(intptr_t)lv_event_get_user_data(e);
            s_gameType = items[selected].type;
            showVariants();
        }, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    }
    Theme::loadScreen(scr);
}

// Selection screens keep controls outside the scrolling content.
static lv_obj_t *selectionColumn(lv_obj_t *parent, int32_t height)
{
    lv_obj_t *box = lv_obj_create(parent);
    lv_obj_remove_style_all(box);
    lv_obj_set_size(box, LV_PCT(100), height);
    lv_obj_set_flex_flow(box, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(box, UiMetrics::controlSpacing(), 0);
    lv_obj_set_scrollable(box, false);
    return box;
}

static lv_obj_t *selectionHeader(lv_obj_t *scr, const char *title, const char *detail, lv_event_cb_t backCb)
{
    lv_obj_t *header = Theme::header(scr, title);
    lv_obj_set_height(header, UiMetrics::titleH());
    const int32_t statusReserved = Theme::statusReservedWidth(Theme::statusShareAvailable());
    lv_obj_set_style_pad_right(header, statusReserved + UiMetrics::marginNormal(), 0);
    lv_obj_set_style_pad_column(header, UiMetrics::marginSmall(), 0);
    lv_obj_set_flex_flow(header, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(header, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_t *label = lv_obj_get_child(header, 0);
    lv_obj_set_width(label, 0);
    lv_obj_set_height(label, lv_font_get_line_height(&my_font_24));
    const int32_t labelMargin = backCb ? Theme::backContentX() : UiMetrics::marginNormal();
    lv_obj_set_style_margin_left(label, labelMargin, 0);
    // A flex-grown label ignores its own left margin; reserve it on the right so meta stays clear of the status controls.
    lv_obj_set_style_pad_right(header, statusReserved + UiMetrics::marginNormal() + labelMargin, 0);
    lv_obj_set_flex_grow(label, 1);
    if (backCb) {
        lv_obj_t *back = Theme::backButton(header);
        lv_obj_add_flag(back, LV_OBJ_FLAG_FLOATING);
        lv_obj_set_pos(back, 4, (UiMetrics::titleH() - Theme::backSize()) / 2);
        lv_obj_add_event_cb(back, backCb, LV_EVENT_CLICKED, nullptr);
    }
    lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_DOTS);
    if (detail) {
        lv_obj_t *meta = Theme::label(header, detail, &my_font_14, Theme::TEAL);
        lv_obj_set_style_max_width(meta, LV_PCT(60), 0);
        lv_obj_set_height(meta, lv_font_get_line_height(&my_font_14));
        lv_label_set_long_mode(meta, LV_LABEL_LONG_MODE_DOTS);
    }
    return header;
}

static lv_obj_t *selectionBody(lv_obj_t *scr, int32_t top)
{
    lv_obj_t *body = selectionColumn(scr, UiMetrics::screenH() - top - UiMetrics::controlSpacing());
    lv_obj_set_pos(body, UiMetrics::marginNormal(), top);
    lv_obj_set_width(body, UiMetrics::screenW() - 2 * UiMetrics::marginNormal());
    return body;
}

static lv_obj_t *selectionButtonRow(lv_obj_t *parent)
{
    lv_obj_t *row = selectionColumn(parent, UiMetrics::buttonH());
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(row, UiMetrics::marginNormal(), 0);
    return row;
}

static void showVariants()
{
    Theme::setStatusShareAvailable(false);
    lv_obj_t *scr = Theme::screen();
    int gi = 0;
    while (gi < 3 && GAMES[gi].type != s_gameType) gi++;
    selectionHeader(scr, tr(GAMES[gi].name), nullptr, [](lv_event_t *) { showDiceGames(); });
    lv_obj_t *hint = Theme::label(scr, tr(Str::MENU_CHOOSE_VARIANT), &my_font_14, Theme::MUTED);
    lv_obj_set_pos(hint, UiMetrics::marginLarge(), UiMetrics::titleH() + 2 * UiMetrics::marginSmall());
    lv_obj_t *body = selectionBody(scr, UiMetrics::headerH());
    lv_obj_t *list = selectionColumn(body, 0);
    lv_obj_set_flex_grow(list, 1);
    lv_obj_set_scrollable(list, true);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);
    lv_obj_set_scroll_elastic(list, false);
    lv_obj_set_style_pad_row(list, s_gameType == GameType::YATZY ? UiMetrics::controlSpacing() : UiMetrics::marginNormal(), 0);
    const int32_t cardH = UiMetrics::cardMinH() +
                         (s_gameType == GameType::YATZY ? UiMetrics::marginSmall() : 2 * UiMetrics::marginNormal());

    switch (s_gameType) {
    case GameType::YATZY: {
        int def = Config::get().defaultVariant;
        def = (def >= 0 && def < 6) ? DEFAULT_TO_CHOICE[def] : 0;
        for (int i = 0; i < 6; i++) {
            const VariantChoice &c = CHOICES[i];
            lv_obj_t *b = menuCardIn(list, LV_PCT(100), cardH, trVariant(c.v, c.m, c.midi), tr(c.sub),
                                     c.color, i == def, c.art);
            lv_obj_add_event_cb(b, [](lv_event_t *e) {
                const VariantChoice &v = CHOICES[(int)(intptr_t)lv_event_get_user_data(e)];
                s_variant = v.v;
                s_mode = v.m;
                s_midi = v.midi;
                showPlayers();
            }, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        }
        break;
    }
    case GameType::PIG:
        for (int i = 0; i < 2; i++) {
            lv_obj_t *b = menuCardIn(list, LV_PCT(100), cardH, tr(i ? Str::VAR_PIG_2 : Str::VAR_PIG_1),
                                   tr(i ? Str::MENU_SUB_PIG_2 : Str::MENU_SUB_PIG_1), GAMES[1].color, false,
                                   i ? MenuArt::Icon::PIG_TWO : MenuArt::Icon::PIG);
            lv_obj_add_event_cb(b, [](lv_event_t *e) {
                s_pigVariant = lv_event_get_user_data(e) ? PigVariant::TWO_DICE : PigVariant::ONE_DIE;
                showPlayers();
            }, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        }
        break;
    case GameType::FARKLE: {
        lv_obj_t *b = menuCardIn(list, LV_PCT(100), cardH, tr(Str::VAR_FARKLE),
                                 tr(Str::MENU_SUB_FARKLE), GAMES[2].color, false, MenuArt::Icon::FARKLE);
        lv_obj_add_event_cb(b, [](lv_event_t *) { showPlayers(); }, LV_EVENT_CLICKED, nullptr);
        break;
    }
    case GameType::SCC: {
        lv_obj_t *b = menuCardIn(list, LV_PCT(100), cardH, tr(Str::VAR_SCC_3),
                                 tr(Str::MENU_SUB_SCC_3), GAMES[3].color, false, MenuArt::Icon::SHIP_CAPTAIN_CREW);
        lv_obj_add_event_cb(b, [](lv_event_t *) { showPlayers(); }, LV_EVENT_CLICKED, nullptr);
        break;
    }
    }
    Theme::loadScreen(scr);
}

// ========================================================================================
// Players
//
// The roster (up to YATZY_MAX_PLAYERS) is picked from the player registry (board_players,
// up to 200 unique names). "Ny spelare" adds to the registry; "Gäst" plays without saving.
// s_pids keeps the registry id per seat (0 = guest) for the game history (Del B).
// ========================================================================================
static uint16_t s_pids[YATZY_MAX_PLAYERS];
static bool s_web[YATZY_MAX_PLAYERS];   // Seat is played from a phone via /play (v0.5.2)
static lv_obj_t *s_playerList = nullptr;
static lv_obj_t *s_addBtn = nullptr;
static lv_obj_t *s_startBtn = nullptr;
static int s_pickSlot = -1;   // Seat the picker fills; -1 = append
static char s_pickFilter[PLAYER_NAME_CAP];   // Picker search text

static void rebuildPlayerList();
static void showPicker(int slot);

static void trimInPlace(char *s)
{
    size_t n = strlen(s);
    while (n && s[n - 1] == ' ') s[--n] = '\0';
    size_t lead = strspn(s, " ");
    if (lead) memmove(s, s + lead, n - lead + 1);
}

// Puts a player into the picker's seat (or appends). Returns false if the roster is full.
static bool setSeat(const char *name, uint16_t id)
{
    int i = s_pickSlot;
    if (i < 0 || i >= s_nameCount) {
        if (s_nameCount >= YATZY_MAX_PLAYERS) return false;
        i = s_nameCount++;
        s_web[i] = false;
    }
    snprintf(s_names[i], YATZY_NAME_CAP, "%s", name);
    s_pids[i] = id;
    return true;
}

// Registry names may have changed on the web page meanwhile: refresh them by id.
static void refreshSeatNames()
{
    for (int i = 0; i < s_nameCount; i++) {
        if (!s_pids[i]) continue;
        char n[PLAYER_NAME_CAP];
        if (Players::name(s_pids[i], n, sizeof(n))) snprintf(s_names[i], YATZY_NAME_CAP, "%s", n);
        else s_pids[i] = 0;   // Removed from the registry: keep playing as a guest
    }
}

static void playerRowEvent(lv_event_t *e)
{
    showPicker((int)(intptr_t)lv_event_get_user_data(e));
}

static void playerDeleteEvent(lv_event_t *e)
{
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    if (i < 0 || i >= s_nameCount) return;
    for (int k = i; k < s_nameCount - 1; k++) {
        memcpy(s_names[k], s_names[k + 1], YATZY_NAME_CAP);
        s_pids[k] = s_pids[k + 1];
        s_web[k] = s_web[k + 1];
    }
    s_nameCount--;
    rebuildPlayerList();
}

static void layoutDialog(lv_obj_t *m)
{
    lv_obj_set_width(m, LV_MIN(UiMetrics::screenW() - 4 * UiMetrics::marginNormal(),
                              UiMetrics::buttonWMax() - 2 * UiMetrics::marginNormal()));
    lv_obj_set_height(lv_msgbox_get_header(m), UiMetrics::buttonH());
    lv_obj_set_height(lv_msgbox_get_title(m), lv_font_get_line_height(&my_font_18));
    lv_label_set_long_mode(lv_msgbox_get_title(m), LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_height(lv_msgbox_get_footer(m), UiMetrics::buttonH());
    lv_obj_update_layout(m);
    const int32_t maxH = UiMetrics::screenH() - 2 * UiMetrics::marginLarge();
    if (lv_obj_get_height(m) > maxH) lv_obj_set_height(m, maxH);
    lv_obj_center(m);
}

// Small info box with one OK button.
static void infoBox(const char *title, const char *text)
{
    lv_obj_t *m = lv_msgbox_create(nullptr);
    lv_obj_set_style_text_font(m, &my_font_18, 0);
    lv_msgbox_add_title(m, title);
    lv_msgbox_add_text(m, text);
    lv_obj_set_style_bg_color(m, Theme::c(Theme::PANEL_RAISED), 0);
    lv_obj_set_style_text_color(m, Theme::c(Theme::TEXT), 0);
    lv_obj_set_style_border_color(m, Theme::c(Theme::ACCENT), 0);
    lv_obj_set_style_border_width(m, 2, 0);
    lv_obj_center(m);
    lv_obj_t *ok = lv_msgbox_add_footer_button(m, "OK");
    Theme::msgboxFonts(m);
    layoutDialog(m);
    lv_obj_add_event_cb(ok, [](lv_event_t *e) { lv_msgbox_close((lv_obj_t *)lv_event_get_user_data(e)); },
                        LV_EVENT_CLICKED, m);
}

// PIN entered for a web seat whose player had none (v0.5.6).
static bool webPinDone(const char *pin, bool ok, void *user)
{
    if (!ok) return true;
    const int k = (int)(intptr_t)user;
    if (k < 0 || k >= s_nameCount || !s_pids[k]) return true;
    if (Players::setPin(s_pids[k], pin) != 0) return true;
    s_web[k] = true;
    rebuildPlayerList();
    return true;
}

static void webToggleEvent(lv_event_t *e)
{
    const int k = (int)(intptr_t)lv_event_get_user_data(e);
    if (k < 0 || k >= s_nameCount) return;
    if (s_web[k]) {
        s_web[k] = false;
        rebuildPlayerList();
        return;
    }
    if (!s_pids[k]) {   // Guests have no PIN and cannot be claimed on /play
        infoBox(tr(Str::PIN_WEB_TITLE), tr(Str::PIN_GUEST_NO_WEB));
        return;
    }
    if (!Players::hasPin(s_pids[k])) {
        char title[64];
        snprintf(title, sizeof(title), tr(Str::PIN_TITLE_FOR), s_names[k]);
        UiNumpad::open(title, tr(Str::PIN_INFO_WEB), webPinDone, (void *)(intptr_t)k);
        return;
    }
    s_web[k] = true;
    rebuildPlayerList();
}

static void rebuildPlayerList()
{
    lv_obj_clean(s_playerList);
    const int32_t rowH = UiMetrics::buttonH() - 2 * UiMetrics::marginSmall();
    const int32_t iconW = UiMetrics::buttonWMin() - 2 * UiMetrics::marginSmall();
    for (int i = 0; i < s_nameCount; i++) {
        lv_obj_t *line = selectionButtonRow(s_playerList);
        lv_obj_set_height(line, rowH);
        lv_obj_set_style_pad_column(line, UiMetrics::controlSpacing(), 0);
        lv_obj_t *row = lv_button_create(line);
        lv_obj_remove_style_all(row);
        lv_obj_set_size(row, 0, rowH);
        lv_obj_set_flex_grow(row, 1);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_hor(row, UiMetrics::marginSmall(), 0);
        lv_obj_set_style_pad_column(row, UiMetrics::marginSmall(), 0);
        lv_obj_set_style_radius(row, 8, 0);
        lv_obj_set_style_bg_color(row, Theme::c(Theme::PANEL_RAISED), 0);
        lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(row, Theme::c(Theme::ACCENT_DARK), LV_STATE_PRESSED);
        char num[8];
        snprintf(num, sizeof(num), "%d", i + 1);
        lv_obj_t *n = Theme::label(row, num, &my_font_18, Theme::ACCENT);
        lv_obj_set_width(n, 2 * UiMetrics::marginNormal());
        lv_obj_set_style_text_align(n, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_t *name = Theme::label(row, s_names[i], &my_font_18);
        lv_label_set_long_mode(name, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_width(name, 0);
        lv_obj_set_height(name, lv_font_get_line_height(&my_font_18));
        lv_obj_set_flex_grow(name, 1);
        if (!s_pids[i]) {   // Guests are not saved in the registry
            Theme::label(row, tr(Str::PL_GUEST_TAG), &my_font_14, Theme::GOLD);
        }
        lv_obj_add_event_cb(row, playerRowEvent, LV_EVENT_CLICKED, (void *)(intptr_t)i);

        // Web toggle: this seat is played from a phone (/play, joined with the player's PIN)
        lv_obj_t *web = Theme::button(line, LV_SYMBOL_WIFI, iconW, rowH, s_web[i] ? Theme::TEAL : Theme::LINE);
        lv_obj_add_event_cb(web, webToggleEvent, LV_EVENT_CLICKED, (void *)(intptr_t)i);

        lv_obj_t *del = Theme::button(line, LV_SYMBOL_CLOSE, iconW, rowH, Theme::RED);
        lv_obj_add_event_cb(del, playerDeleteEvent, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    }
    if (s_nameCount > 0 && s_nameCount < YATZY_MAX_PLAYERS) {
        lv_obj_t *hint = Theme::label(s_playerList, trp(LV_SYMBOL_WIFI " ", Str::PL_WEB_HINT), &my_font_14, Theme::MUTED);
        lv_obj_set_width(hint, 2 * iconW + UiMetrics::controlSpacing());
        lv_obj_set_style_margin_top(hint, UiMetrics::controlSpacing(), 0);
        lv_label_set_long_mode(hint, LV_LABEL_LONG_MODE_WRAP);
    }
    if (s_nameCount == 0) {
        lv_obj_t *empty = Theme::label(s_playerList, tr(Str::PL_ADD_AT_LEAST_ONE), &my_font_14, Theme::MUTED);
        lv_obj_set_width(empty, LV_PCT(100));
        lv_obj_set_style_text_align(empty, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_margin_top(empty, 2 * UiMetrics::marginNormal(), 0);
    }
    if (s_nameCount >= YATZY_MAX_PLAYERS) lv_obj_add_state(s_addBtn, LV_STATE_DISABLED);
    else lv_obj_remove_state(s_addBtn, LV_STATE_DISABLED);
    if (s_nameCount > 0) lv_obj_remove_state(s_startBtn, LV_STATE_DISABLED);
    else lv_obj_add_state(s_startBtn, LV_STATE_DISABLED);
}

static void showPlayers()
{
    MemTrace::mark("yatzy players");
    Theme::setStatusShareAvailable(false);
    s_pickFilter[0] = 0;
    refreshSeatNames();
    if (s_nameCount == 0 && Players::count() == 0) {   // Empty registry: two guests to get going
        snprintf(s_names[0], YATZY_NAME_CAP, tr(Str::PL_DEFAULT_NAME), 1);
        snprintf(s_names[1], YATZY_NAME_CAP, tr(Str::PL_DEFAULT_NAME), 2);
        s_pids[0] = s_pids[1] = 0;
        s_web[0] = s_web[1] = false;
        s_nameCount = 2;
    }
    lv_obj_t *scr = Theme::screen();
    selectionHeader(scr, tr(Str::PL_TITLE), nullptr, [](lv_event_t *) {
        if (s_playerCenterReturn) {
            s_playerCenterReturn = false;
            showPlayerCenter();
        } else {
            showVariants();
        }
    });
    lv_obj_t *body = selectionBody(scr, UiMetrics::titleH() + 2 * UiMetrics::marginSmall());

    lv_obj_t *card = Theme::card(body, LV_PCT(100), 0);
    lv_obj_set_flex_grow(card, 1);
    lv_obj_set_style_pad_all(card, 2 * UiMetrics::marginSmall(), 0);
    lv_obj_set_scrollable(card, false);
    s_playerList = selectionColumn(card, LV_PCT(100));
    lv_obj_set_style_pad_row(s_playerList, UiMetrics::cardSpacing(), 0);
    lv_obj_set_flex_align(s_playerList, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_START);
    lv_obj_set_scrollable(s_playerList, true);
    lv_obj_set_scroll_dir(s_playerList, LV_DIR_VER);
    lv_obj_set_scroll_elastic(s_playerList, false);

    s_addBtn = Theme::button(body, trp(LV_SYMBOL_PLUS " ", Str::PL_ADD), LV_PCT(100), UiMetrics::buttonH(), Theme::TEAL);
    lv_obj_add_event_cb(s_addBtn, [](lv_event_t *) { showPicker(-1); }, LV_EVENT_CLICKED, nullptr);

    lv_obj_t *footer = selectionButtonRow(body);

    s_startBtn = Theme::button(footer, trp("", Str::PL_START, " " LV_SYMBOL_RIGHT), 0, UiMetrics::buttonH(), Theme::ACCENT, true);
    lv_obj_set_flex_grow(s_startBtn, 1);
    lv_obj_add_event_cb(s_startBtn, [](lv_event_t *) { startNewGame(); }, LV_EVENT_CLICKED, nullptr);

    rebuildPlayerList();
    Theme::loadScreen(scr);
}

static void startYatzy()
{
    const AppConfig &cfg = Config::get();
    // Saved rolls: Maxi follows the setting, Midi always, standard Yatzy never.
    const bool saved = s_variant == YatzyVariant::MAXI ? cfg.maxiSavedRolls : s_midi;
    s_game.reset(s_variant, s_mode, saved);
    s_game.clearPlayers();   // reset() keeps the roster; rebuild it from the player list
    s_game.setRng(rngDie, nullptr);
    for (int i = 0; i < s_nameCount; i++) s_game.addPlayer(s_names[i]);
    s_game.start();
    GameLive::setSeats(s_web, s_pids, s_nameCount);   // New session; kept for "Spela igen"
    showGame();
}

// Same roster handling for every engine: reset keeps the roster, so rebuild it.
template <typename G>
static void fillRoster(G &g)
{
    g.clearPlayers();
    g.setRng(rngDie, nullptr);
    for (int i = 0; i < s_nameCount; i++) g.addPlayer(s_names[i]);
    g.start();
}

static void startNewGame()
{
    if (s_nameCount <= 0) return;
    s_playerCenterReturn = false;
    switch (s_gameType) {
    case GameType::PIG:
        s_pig.reset(s_pigVariant);
        fillRoster(s_pig);
        break;
    case GameType::FARKLE:
        s_farkle.reset();
        fillRoster(s_farkle);
        break;
    case GameType::SCC:
        s_scc.reset(SCC_DEFAULT_ROUNDS);
        fillRoster(s_scc);
        break;
    default:
        startYatzy();
        return;
    }
    GameLive::setSeats(s_web, s_pids, s_nameCount);
    showMini();
}

// ----------------------------------------------------------------------------------------
// Player picker: sorted registry list (one lv_table, light on RAM even with 200 names),
// optional search filter, "Ny spelare" (saved) and "Gäst" (not saved).
// ----------------------------------------------------------------------------------------
static PlayerDb *s_pickDb = nullptr;        // Snapshot, PSRAM
static uint16_t s_pickIds[PLAYER_MAX];      // Table row -> player id
static lv_obj_t *s_wheel = nullptr;

// Case-insensitive substring match (ASCII + Latin-1 via PlayerDb::foldChar).
static bool nameMatches(const char *name, const char *filter)
{
    if (!filter[0]) return true;
    for (const char *s = name; *s;) {
        const char *a = s, *b = filter;
        while (*a && *b) {
            uint32_t ca, cb;
            int la = PlayerDb::foldChar(a, ca), lb = PlayerDb::foldChar(b, cb);
            if (ca != cb) break;
            a += la;
            b += lb;
        }
        if (!*b) return true;
        uint32_t dummy;
        s += PlayerDb::foldChar(s, dummy);
    }
    return false;
}

static bool seated(uint16_t id, int exceptSlot)
{
    for (int i = 0; i < s_nameCount; i++)
        if (i != exceptSlot && s_pids[i] == id) return true;
    return false;
}

static void pickTableEvent(lv_event_t *e)
{
    lv_obj_t *t = lv_event_get_target_obj(e);
    uint32_t row, col;
    lv_table_get_selected_cell(t, &row, &col);
    if (row == LV_TABLE_CELL_NONE || row >= lv_table_get_row_count(t) || !s_pickIds[row]) return;
    char n[PLAYER_NAME_CAP];
    if (!Players::name(s_pickIds[row], n, sizeof(n))) return;
    setSeat(n, s_pickIds[row]);
    showPlayers();
}

static void newPlayerEntered(const char *text, bool confirmed, void *)
{
    if (!confirmed) return;   // Wheel closes itself on BACK
    int r = Players::add(text);
    if (r < 0) {
        CharWheel::setHint(s_wheel, trPlayerErr(r));
        return;
    }
    char n[PLAYER_NAME_CAP];
    if (!Players::name((uint16_t)r, n, sizeof(n))) snprintf(n, sizeof(n), "%s", text);
    setSeat(n, (uint16_t)r);
    CharWheel::close(s_wheel);
    showPlayers();
    // Optional personal PIN (needed to play from a phone via /play)
    char title[64];
    snprintf(title, sizeof(title), tr(Str::PIN_TITLE_FOR), n);
    UiNumpad::open(title, tr(Str::PIN_INFO_NEW), [](const char *pin, bool ok, void *user) {
        if (ok) Players::setPin((uint16_t)(uintptr_t)user, pin);
        return true;
    }, (void *)(uintptr_t)r, tr(Str::PIN_SKIP));
}

static void guestEntered(const char *text, bool confirmed, void *)
{
    if (!confirmed) return;
    char name[YATZY_NAME_CAP];
    snprintf(name, sizeof(name), "%s", text);
    trimInPlace(name);
    if (!name[0]) {
        CharWheel::setHint(s_wheel, tr(Str::PL_NAME_EMPTY));
        return;
    }
    setSeat(name, 0);
    CharWheel::close(s_wheel);
    showPlayers();
}

static void filterEntered(const char *text, bool confirmed, void *)
{
    if (!confirmed) return;
    snprintf(s_pickFilter, sizeof(s_pickFilter), "%s", text);
    trimInPlace(s_pickFilter);
    CharWheel::close(s_wheel);
    showPicker(s_pickSlot);
}

static void openWheel(const char *label, const char *initial, CharWheel::Callback cb)
{
    s_wheel = CharWheel::create(lv_screen_active(), 0, 0, UiMetrics::screenW(), UiMetrics::screenH(),
                                label, initial, PLAYER_NAME_CAP - 1, false, cb, nullptr);
    TextInput::adopt(s_wheel);
}

static void showPicker(int slot)
{
    s_pickSlot = slot;
    if (!s_pickDb) {
        s_pickDb = (PlayerDb *)heap_caps_malloc(sizeof(PlayerDb), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!s_pickDb) s_pickDb = (PlayerDb *)malloc(sizeof(PlayerDb));
        if (!s_pickDb) return;
    }
    Players::snapshot(*s_pickDb);
    static uint8_t idx[PLAYER_MAX];
    int total = s_pickDb->sortedIndices(idx);

    lv_obj_t *scr = Theme::screen();
    char buf[48];
    snprintf(buf, sizeof(buf), tr(Str::PICK_COUNT), total, PLAYER_MAX);
    lv_obj_t *header = selectionHeader(scr, tr(slot < 0 ? Str::PICK_CHOOSE : Str::PICK_CHANGE), buf,
                                           [](lv_event_t *) { s_pickFilter[0] = 0; showPlayers(); });
    lv_obj_set_style_text_color(lv_obj_get_child(header, 1), Theme::c(Theme::MUTED), 0);
    lv_obj_t *body = selectionBody(scr, UiMetrics::titleH() + 2 * UiMetrics::marginSmall());
    lv_obj_set_style_pad_row(body, 2 * UiMetrics::marginSmall(), 0);
    lv_obj_t *actions = selectionButtonRow(body);

    lv_obj_t *add = Theme::button(actions, trp(LV_SYMBOL_PLUS " ", Str::PICK_NEW), 0, UiMetrics::buttonH(), Theme::TEAL, true);
    lv_obj_set_flex_grow(add, 17);
    lv_obj_add_event_cb(add, [](lv_event_t *) { openWheel(tr(Str::PICK_NEW_SAVED), "", newPlayerEntered); },
                        LV_EVENT_CLICKED, nullptr);
    if (total >= PLAYER_MAX) lv_obj_add_state(add, LV_STATE_DISABLED);
    lv_obj_t *search = Theme::button(actions, s_pickFilter[0] ? trp(LV_SYMBOL_CLOSE " ", Str::PICK_SEARCH) : tr(Str::PICK_SEARCH_DOTS), 0, UiMetrics::buttonH(),
                                     s_pickFilter[0] ? Theme::GOLD : Theme::LINE);
    lv_obj_set_flex_grow(search, 12);
    lv_obj_add_event_cb(search, [](lv_event_t *) {
        if (s_pickFilter[0]) {   // Clear the active filter
            s_pickFilter[0] = 0;
            showPicker(s_pickSlot);
        } else {
            openWheel(tr(Str::PICK_SEARCH_PLAYER), "", filterEntered);
        }
    }, LV_EVENT_CLICKED, nullptr);

    // Rows: registry players not already seated (the seat being replaced is allowed)
    int rows = 0;
    for (int k = 0; k < total; k++) {
        const PlayerRec &r = s_pickDb->items[idx[k]];
        if (seated(r.id, slot) || !nameMatches(r.name, s_pickFilter)) continue;
        s_pickIds[rows++] = r.id;
    }

    lv_obj_t *t = lv_table_create(body);
    lv_obj_set_size(t, LV_PCT(100), 0);
    lv_obj_set_flex_grow(t, 1);
    lv_obj_set_scroll_dir(t, LV_DIR_VER);
    lv_obj_set_scroll_elastic(t, false);
    lv_table_set_column_count(t, 1);
    lv_obj_add_event_cb(t, [](lv_event_t *e) {
        lv_obj_t *table = lv_event_get_target_obj(e);
        lv_table_set_column_width(table, 0, lv_obj_get_content_width(table));
    }, LV_EVENT_SIZE_CHANGED, nullptr);
    lv_obj_set_style_bg_color(t, Theme::c(Theme::PANEL), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(t, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_color(t, Theme::c(Theme::LINE), LV_PART_MAIN);
    lv_obj_set_style_border_width(t, 1, LV_PART_MAIN);
    lv_obj_set_style_radius(t, 12, LV_PART_MAIN);
    lv_obj_set_style_pad_all(t, UiMetrics::marginSmall(), LV_PART_MAIN);
    lv_obj_set_style_bg_color(t, Theme::c(Theme::PANEL), LV_PART_ITEMS);
    lv_obj_set_style_bg_opa(t, LV_OPA_COVER, LV_PART_ITEMS);
    lv_obj_set_style_bg_color(t, Theme::c(Theme::ACCENT_DARK), (lv_style_selector_t)LV_PART_ITEMS | LV_STATE_PRESSED);
    lv_obj_set_style_text_color(t, Theme::c(Theme::TEXT), LV_PART_ITEMS);
    lv_obj_set_style_text_font(t, &my_font_18, LV_PART_ITEMS);
    lv_obj_set_style_border_side(t, LV_BORDER_SIDE_BOTTOM, LV_PART_ITEMS);
    lv_obj_set_style_border_color(t, Theme::c(Theme::LINE), LV_PART_ITEMS);
    lv_obj_set_style_border_width(t, 1, LV_PART_ITEMS);
    lv_obj_set_style_pad_ver(t, UiMetrics::marginNormal() - 1, LV_PART_ITEMS);
    lv_obj_set_style_pad_hor(t, UiMetrics::marginNormal(), LV_PART_ITEMS);
    if (rows == 0) {
        lv_table_set_row_count(t, 1);
        s_pickIds[0] = 0;
        lv_table_set_cell_value(t, 0, 0,
                                tr(total == 0          ? Str::PICK_EMPTY
                                   : s_pickFilter[0] ? Str::PICK_NO_MATCH
                                                     : Str::PICK_ALL_SEATED));
        lv_obj_set_style_text_color(t, Theme::c(Theme::MUTED), LV_PART_ITEMS);
    } else {
        lv_table_set_row_count(t, rows);
        for (int r = 0; r < rows; r++) {
            const PlayerRec *p = s_pickDb->get(s_pickIds[r]);
            lv_table_set_cell_value(t, r, 0, p ? p->name : "?");
        }
        lv_obj_add_event_cb(t, pickTableEvent, LV_EVENT_VALUE_CHANGED, nullptr);
    }

    lv_obj_t *footer = selectionButtonRow(body);
    lv_obj_t *guest = Theme::button(footer, tr(Str::PICK_GUEST), 0, UiMetrics::buttonH(), Theme::GOLD);
    lv_obj_set_flex_grow(guest, 1);
    lv_obj_add_event_cb(guest, [](lv_event_t *) {
        char initial[YATZY_NAME_CAP];
        snprintf(initial, sizeof(initial), tr(Str::PICK_GUEST_NAME_FMT), s_nameCount + 1);
        openWheel(tr(Str::PICK_GUEST_NAME), initial, guestEntered);
    }, LV_EVENT_CLICKED, nullptr);

    Theme::loadScreen(scr);
}

// ========================================================================================
// Game screen
//
// One screen, two phases. The objects are kept and the layout animates between them:
//   ROLL    (rolls 1-3) big felt dice area (~68 % of the height incl. header) with a subtle,
//           darker framed nest strip at its bottom edge (no label), a translucent floating
//           card with the top-5 suggestions for the current dice, [Kasta] [Välj] at the bottom.
//           The score table is hidden.
//   RESULT  (after the last roll, "Välj" or a tapped suggestion) all dice sit in one row in
//           the upper half (the whole felt becomes the nest), action bar, and the full
//           scrollable score table in the lower half.
// ========================================================================================
static constexpr int32_t SCR_W = 320, SCR_H = 480;
static constexpr int32_t FELT_Y = 48;
static constexpr int32_t NEST_H_ROLL = 74;
static constexpr int32_t SUG_H = 96;
static constexpr lv_opa_t SUG_OPA = 180;
static constexpr int32_t CAT_COL_W = 112;
static constexpr uint32_t MOVE_MS = 260, PHASE_MS = 320, BOUNCE_MS = 160, AUTO_RESULT_MS = 650;
static constexpr uint32_t ROLL_STAGGER_MS = 45;
static constexpr int32_t ZOOM_100 = 256, ZOOM_LAND = 272;          // LVGL scale: 256 = 100 %
static constexpr int SUG_MAX = 5;

// Screen-space geometry shared by widgets, phase animations and dice placement.
// Dice/cup sizes, physics and gesture thresholds stay at their original values.
struct GameLayout {
    int32_t w, h, inset, gap, titleH, feltY, feltW, feltRollH;
    int32_t nestY, throwTop, throwH, feltResultH, sugX, sugY, sugW;
    int32_t buttonY, buttonH, rollW, chooseX, chooseW;
    int32_t barY, barH, backW, writeX, writeW, tableY, cupY;
};
static GameLayout s_layout;

static GameLayout gameLayout()
{
    GameLayout l{};
    l.w = UiMetrics::screenW();
    l.h = UiMetrics::screenH();
    l.inset = UiMetrics::marginSmall();
    l.gap = UiMetrics::controlSpacing();
    l.titleH = UiMetrics::titleH();
    l.feltY = l.titleH + l.inset;
    l.feltW = l.w - 2 * l.inset;
    l.buttonH = UiMetrics::buttonH() + 2;
    l.buttonY = l.h - l.inset - l.buttonH;
    l.sugX = 2 * l.inset;
    l.sugW = l.w - 2 * l.sugX;
    l.sugY = l.buttonY - l.gap - SUG_H;
    l.feltRollH = l.sugY - l.gap - l.feltY;
    l.nestY = l.feltY + l.feltRollH - NEST_H_ROLL - l.gap;
    l.throwTop = l.feltY + 2 * l.inset;
    l.throwH = l.nestY - l.gap - l.throwTop;
    l.feltResultH = 142 + LV_MAX(0, l.h - SCR_H) / 3;
    l.barY = l.feltY + l.feltResultH + l.inset;
    l.barH = UiMetrics::buttonH();
    l.tableY = l.barY + l.barH + l.inset;
    l.rollW = (l.w - 3 * l.gap) / 2 - 1;
    l.chooseX = 2 * l.gap + l.rollW;
    l.chooseW = l.w - l.gap - l.chooseX;
    l.backW = 110;
    l.writeX = 2 * l.gap + l.backW;
    l.writeW = l.w - l.gap - l.writeX;
    l.cupY = l.feltY + l.feltRollH + l.inset / 2;
    return l;
}

enum class Phase : uint8_t { ROLL, RESULT };

enum RowKind : uint8_t { ROW_HEADER, ROW_CAT, ROW_SUM, ROW_BONUS, ROW_TOTAL };
struct RowInfo {
    RowKind kind;
    YatzyCategory cat;
};

struct DieUi {
    lv_obj_t *obj;           // lv_image showing one of the pre-rendered face sprites
    int face;                // Face currently shown (0 = blank)
    int32_t jx, jy;          // Random scatter in the throw zone (changes every roll)
    int32_t totX, totY;      // Accumulated drag vector
    bool dragging;
    bool rolling;
    // Roll animation (ms since roll start)
    uint32_t startMs, finishMs;
    int32_t sx, sy, tx, ty;  // Start / landing position
    int32_t spin;            // Total rotation in 0.1 degree units (signed), unwinds to 0 at landing
    int32_t lastSeg;         // Quarter turn index of the last face change
    int32_t cx, cy;          // Quadratic Bezier control point of the flight path
    int hops;                // Bounces on the felt
    float hopPx;             // Bounce height
    int32_t scale0;          // Scale at the start of the flight (dice leave the cup at ~70 %)
    // Dice cup
    bool inCup;              // Rattling in the cup (position driven by the cup physics)
    int32_t gx, gy, gScale;  // "Gather" start (glides from here into the cup)
    uint32_t gStartMs;
};

static DieUi s_dice[YATZY_MAX_DICE];
static int32_t s_dieSize = 52;
static Phase s_phase = Phase::ROLL;
static uint32_t s_gen = 0;   // Bumped when the game screen is left (guards timers)
static lv_obj_t *s_playerLabel, *s_roundLabel, *s_table;
static lv_obj_t *s_felt, *s_nest;
static lv_obj_t *s_rollBtn, *s_rollLabel, *s_chooseBtn;
static lv_obj_t *s_backBtn, *s_backLabel, *s_writeBtn, *s_writeLabel;
static lv_obj_t *s_sugPanel, *s_sugHint, *s_sugChip[SUG_MAX], *s_sugName[SUG_MAX], *s_sugScore[SUG_MAX];
static YatzySuggestion s_sug[SUG_MAX];
static int s_sugCount = 0;
static RowInfo s_rows[1 + YATZY_CATEGORY_COUNT + 3];
static int s_rowCount = 0;
static int s_rolling = 0;
static bool s_remoteRollFirst = false;
static uint32_t s_rollRevealId = 0, s_rollRevealStarted = 0;
// v0.7.1: the game as it was before the current roll. While the dice are in the air the web gets
// this copy (plus the mask of dice in the air), so the new values are not revealed before they stop.
static YatzyGame s_preRoll;
static uint8_t s_preRollMask = 0;
static YatzyCategory s_selected = YatzyCategory::COUNT;
static YatzyCategory s_best = YatzyCategory::COUNT;

// Current seat is played from the web: local dice / cup / table input is blocked.
// v0.5.7: any seat counts as web-played while a browser holds it (joined with PIN); after
// "leave" (continue on device) the connection count drops and local input works again.
// v0.7.2: a seat pre-selected as web-played (s_web) is released by "leave" or by the device's
// "Spela på enheten" button (webRelease); a plain disconnect keeps it waiting for the web.
static bool webTurn()
{
    if (s_remoteMode) {
        if (!s_remoteState.connected || !s_remoteState.joined || !s_remoteState.active) return true;
        if (s_remoteState.resultId) return true;
        return !s_game.finished() && s_remoteState.you != s_game.currentPlayer();
    }
    int p;
    bool live;
    switch (s_gameType) {
    case GameType::PIG: p = s_pig.currentPlayer(); live = s_pig.started() && !s_pig.finished(); break;
    case GameType::FARKLE: p = s_farkle.currentPlayer(); live = s_farkle.started() && !s_farkle.finished(); break;
    case GameType::SCC: p = s_scc.currentPlayer(); live = s_scc.started() && !s_scc.finished(); break;
    default: p = s_game.currentPlayer(); live = s_game.started() && !s_game.finished(); break;
    }
    return p >= 0 && p < YATZY_MAX_PLAYERS && (s_web[p] || GameLive::connections(p) > 0) && live;
}

static int curPlayer()
{
    switch (s_gameType) {
    case GameType::PIG: return s_pig.currentPlayer();
    case GameType::FARKLE: return s_farkle.currentPlayer();
    case GameType::SCC: return s_scc.currentPlayer();
    default: return s_game.currentPlayer();
    }
}

static const char *curName()
{
    const int p = curPlayer();
    switch (s_gameType) {
    case GameType::PIG: return s_pig.player(p).name;
    case GameType::FARKLE: return s_farkle.player(p).name;
    case GameType::SCC: return s_scc.player(p).name;
    default: return s_game.player(p).name;
    }
}

static void refreshTable();
static void refreshActions();
static void updateWebOverlay();
static void refreshSuggestions(bool animateIn);
static void setPhase(Phase p, bool animate);
static void showCup(bool animate);
static void hideCup(bool moveBack, bool animate);
static void cupAdopt(int i, uint32_t gatherStartMs);
static void cupKill();
static void setVisible(lv_obj_t *o, bool on);
// In-game back button (top left): same confirmation as the menu button, then back to the dice-game list.
static void onMenu(lv_event_t *);
static void addGameBack(lv_obj_t *header, int32_t headerH)
{
    lv_obj_t *back = Theme::backButton(header);
    lv_obj_add_flag(back, LV_OBJ_FLAG_FLOATING);
    lv_obj_set_pos(back, 4, (headerH - Theme::backSize()) / 2);
    lv_obj_add_event_cb(back, onMenu, LV_EVENT_CLICKED, nullptr);
}

static lv_obj_t *plainBox(lv_obj_t *parent, int32_t x, int32_t y, int32_t w, int32_t h);

// --- Dice cup ("bägaren") state ----------------------------------------------------------
// Roll phase with rolls left: the lower part of the screen (where the suggestion card and the
// buttons sit) becomes a leather dice cup seen from above. The free dice rattle inside it;
// shake with the finger and swipe up (or tap) to throw. Gesture/physics maths: dice_cup.h.
static constexpr int32_t CUP_D = 146, CUP_R = CUP_D / 2;
static int32_t cupCenterX() { return s_layout.w / 2; }
static int32_t cupCenterY() { return s_layout.cupY + 4 + CUP_R; }
static constexpr int32_t CUP_LIP_D = 124, CUP_BOTTOM_D = 102;
static constexpr float CUP_FOLLOW = 0.35f;        // Cup offset = 35 % of the finger offset ...
static constexpr float CUP_FOLLOW_MAX = 18.0f;    // ... clamped to +-18 px
static constexpr float CUP_INERTIA = 1.6f;        // Dice velocity kick per cup velocity change
static constexpr int32_t CUP_DIE_SCALE = 180;     // Dice in the cup: ~70 %
static constexpr int32_t CUP_PRESS_SLACK = 14;    // Press must start within the cup (+14 px)
static constexpr uint32_t CUP_TICK_MS = 16, CUP_SHOW_MS = 260, CUP_GATHER_MS = 300;
static constexpr uint32_t CUP_GATHER_STAGGER_MS = 35, CUP_FLASH_GAP_MS = 70;

static lv_obj_t *s_cupArea, *s_cupRim, *s_cupLip, *s_cupBottom;
static lv_obj_t *s_cupCount, *s_cupHint, *s_cupChoose, *s_cupHide;
static lv_timer_t *s_cupTimer = nullptr;
static bool s_cupActive = false, s_cupPressed = false, s_cupShaking = false, s_cupHintDone = false;
static DiceCup::ShakeTracker s_shake;
static DiceCup::CupParams s_cupParams;
static DiceCup::Body s_body[YATZY_MAX_DICE];
static int s_bodyDie[YATZY_MAX_DICE];
static int s_bodyCount = 0;
static float s_cupOffX = 0, s_cupOffY = 0, s_cupVx = 0, s_cupVy = 0;
static uint32_t s_cupLastMs = 0, s_cupFlashMs = 0;

// Pip cells on a 3x3 grid (index = row * 3 + col) for faces 1..6.
static const uint16_t FACE_PIPS[7] = {
    0,
    1 << 4,
    (1 << 2) | (1 << 6),
    (1 << 2) | (1 << 4) | (1 << 6),
    (1 << 0) | (1 << 2) | (1 << 6) | (1 << 8),
    (1 << 0) | (1 << 2) | (1 << 4) | (1 << 6) | (1 << 8),
    (1 << 0) | (1 << 2) | (1 << 3) | (1 << 5) | (1 << 6) | (1 << 8),
};

// --- Face sprites -----------------------------------------------------------------------
// The seven faces (blank + 1..6) are rendered once per die size into ARGB8888 draw buffers in
// PSRAM (anti-aliased rounded body, soft top gloss, inset pips). A die is a single lv_image;
// rotation and scale are done by the image transform, which is far cheaper than transforming
// an object tree (LVGL 9 renders transformed objects through an intermediate layer).
struct FaceSet {
    int32_t size;
    uint8_t *mem;
    lv_draw_buf_t buf[7];
};
static FaceSet s_faceSets[2];
static const FaceSet *s_faces = nullptr;   // Set of the current die size

static void drawFace(lv_layer_t *layer, int32_t S, int face)
{
    const int32_t r = S / 5;
    lv_area_t a = {0, 0, S - 1, S - 1};
    // Body: warm ivory with a vertical gradient and a thin darker rim
    lv_draw_rect_dsc_t body;
    lv_draw_rect_dsc_init(&body);
    body.radius = r;
    body.bg_opa = LV_OPA_COVER;
    const lv_color_t bodyCols[2] = {Theme::c(0xFFFDF6), Theme::c(0xD3CCBC)};
    lv_grad_init_stops(&body.bg_grad, bodyCols, nullptr, nullptr, 2);
    lv_grad_vertical_init(&body.bg_grad);
    body.bg_color = bodyCols[0];
    body.border_width = 1;
    body.border_color = Theme::c(0xA89F8C);
    body.border_opa = LV_OPA_80;
    lv_draw_rect(layer, &body, &a);
    // Gloss: white fading out over the upper part
    lv_draw_rect_dsc_t gloss;
    lv_draw_rect_dsc_init(&gloss);
    gloss.radius = r - 2;
    gloss.bg_opa = LV_OPA_COVER;
    const lv_color_t glossCols[2] = {lv_color_white(), lv_color_white()};
    const lv_opa_t glossOpa[2] = {120, 0};
    lv_grad_init_stops(&gloss.bg_grad, glossCols, glossOpa, nullptr, 2);
    lv_grad_vertical_init(&gloss.bg_grad);
    gloss.bg_color = glossCols[0];
    lv_area_t g = {3, 2, S - 4, S * 45 / 100};
    lv_draw_rect(layer, &gloss, &g);
    // Pips: light lower rim (inset look) + dark pip with a slightly lighter centre
    uint16_t mask = FACE_PIPS[face >= 1 && face <= 6 ? face : 0];
    const int32_t pip = S / 5 - 1, off = S * 27 / 100, c = S / 2;
    for (int k = 0; k < 9; k++) {
        if (!(mask & (1 << k))) continue;
        int32_t px = c + (k % 3 - 1) * off - pip / 2, py = c + (k / 3 - 1) * off - pip / 2;
        lv_draw_rect_dsc_t d;
        lv_draw_rect_dsc_init(&d);
        d.radius = LV_RADIUS_CIRCLE;
        d.bg_opa = LV_OPA_70;
        d.bg_color = lv_color_white();
        lv_area_t rim = {px, py + 1, px + pip - 1, py + pip};
        lv_draw_rect(layer, &d, &rim);
        d.bg_opa = LV_OPA_COVER;
        const lv_color_t pipCols[2] = {Theme::c(0x0B1220), Theme::c(Theme::DIE_PIP)};
        lv_grad_init_stops(&d.bg_grad, pipCols, nullptr, nullptr, 2);
        lv_grad_vertical_init(&d.bg_grad);
        d.bg_color = pipCols[0];
        lv_area_t p = {px, py, px + pip - 1, py + pip - 1};
        lv_draw_rect(layer, &d, &p);
    }
}

// Returns the sprite set for die size S, rendering it on first use (LVGL context).
static const FaceSet *facesFor(int32_t S)
{
    FaceSet *freeSet = nullptr;
    for (FaceSet &fs : s_faceSets) {
        if (fs.mem && fs.size == S) return &fs;
        if (!fs.mem && !freeSet) freeSet = &fs;
    }
    if (!freeSet) return nullptr;
    const uint32_t stride = lv_draw_buf_width_to_stride((uint32_t)S, LV_COLOR_FORMAT_ARGB8888);
    const size_t one = (size_t)stride * (size_t)S;
    uint8_t *mem = (uint8_t *)heap_caps_aligned_alloc(64, one * 7, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!mem) return nullptr;
    lv_obj_t *canvas = lv_canvas_create(lv_layer_top());
    for (int f = 0; f < 7; f++) {
        lv_draw_buf_init(&freeSet->buf[f], (uint32_t)S, (uint32_t)S, LV_COLOR_FORMAT_ARGB8888, stride, mem + one * f,
                         (uint32_t)one);
        lv_canvas_set_draw_buf(canvas, &freeSet->buf[f]);
        lv_canvas_fill_bg(canvas, lv_color_black(), LV_OPA_TRANSP);
        lv_layer_t layer;
        lv_canvas_init_layer(canvas, &layer);
        drawFace(&layer, S, f);
        lv_canvas_finish_layer(canvas, &layer);
    }
    lv_obj_delete(canvas);
    freeSet->mem = mem;
    freeSet->size = S;
    return freeSet;
}

const void *faceSprite(int32_t size, int face)
{
    if (face < 0 || face > 6) face = 0;
    const FaceSet *faces = facesFor(size);
    return faces ? &faces->buf[face] : nullptr;
}

static void setFace(DieUi &d, int face)
{
    if (face < 0 || face > 6) face = 0;
    if (d.face == face) return;
    d.face = face;
    if (s_faces) lv_image_set_src(d.obj, &s_faces->buf[face]);
}

// --- Animation helpers ------------------------------------------------------------------
static void zoomExec(void *obj, int32_t v) { lv_image_set_scale((lv_obj_t *)obj, (uint32_t)v); }
static void opaExec(void *obj, int32_t v) { lv_obj_set_style_opa((lv_obj_t *)obj, (lv_opa_t)v, 0); }
static void xExec(void *obj, int32_t v) { lv_obj_set_x((lv_obj_t *)obj, (int32_t)v); }
static void yExec(void *obj, int32_t v) { lv_obj_set_y((lv_obj_t *)obj, (int32_t)v); }
static void hExec(void *obj, int32_t v) { lv_obj_set_height((lv_obj_t *)obj, (int32_t)v); }

static void animInt(lv_obj_t *obj, lv_anim_exec_xcb_t exec, int32_t from, int32_t to, uint32_t ms,
                    lv_anim_path_cb_t path = lv_anim_path_ease_out, lv_anim_ready_cb_t ready = nullptr)
{
    lv_anim_delete(obj, exec);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, obj);
    lv_anim_set_exec_cb(&a, exec);
    lv_anim_set_values(&a, from, to);
    lv_anim_set_duration(&a, ms);
    lv_anim_set_path_cb(&a, path);
    if (ready) lv_anim_set_completed_cb(&a, ready);
    lv_anim_start(&a);
}

static void animXY(lv_obj_t *obj, int32_t x, int32_t y, uint32_t ms)
{
    animInt(obj, xExec, lv_obj_get_x(obj), x, ms, lv_anim_path_ease_in_out);
    animInt(obj, yExec, lv_obj_get_y(obj), y, ms, lv_anim_path_ease_in_out);
}

static void stopDieAnims(DieUi &d)
{
    lv_anim_delete(d.obj, xExec);
    lv_anim_delete(d.obj, yExec);
    lv_anim_delete(d.obj, zoomExec);
    lv_image_set_scale(d.obj, ZOOM_100);
    lv_image_set_rotation(d.obj, 0);
}

// --- Dice placement ---------------------------------------------------------------------
static int32_t slotX(int i)
{
    int n = s_game.diceCount();
    return (int32_t)((2 * i + 1) * s_layout.w / (2 * n)) - s_dieSize / 2;
}

static int32_t scatterX() { return (int32_t)LV_MAX(0, (s_layout.w / s_game.diceCount() - s_dieSize) / 2 - 1); }
static int32_t scatterY() { return (int32_t)LV_MAX(0, (s_layout.throwH - s_dieSize) / 2 - 2); }

static void targetPos(int i, int32_t &x, int32_t &y)
{
    x = slotX(i);
    if (s_phase == Phase::RESULT) {
        y = s_layout.feltY + (s_layout.feltResultH - s_dieSize) / 2;   // Everything in the nest, one row
    } else if (s_game.held(i)) {
        y = s_layout.nestY + (NEST_H_ROLL - s_dieSize) / 2;
    } else {
        x += s_dice[i].jx;
        y = s_layout.throwTop + (s_layout.throwH - s_dieSize) / 2 + s_dice[i].jy;
    }
}

// Held dice get a gold rim and look "parked"; free dice glow. In RESULT all dice are final.
static void styleDie(int i)
{
    lv_obj_t *o = s_dice[i].obj;
    bool rolled = s_game.hasRolled();
    bool result = s_phase == Phase::RESULT;
    bool held = !result && s_game.held(i);
    bool rolling = s_dice[i].rolling;   // Spinning sprite: no box border/shadow (they would not rotate)
    lv_obj_set_style_border_width(o, rolling ? 0 : (held ? 3 : 0), 0);
    lv_obj_set_style_border_color(o, Theme::c(Theme::GOLD), 0);
    lv_obj_set_style_shadow_width(o, held ? 6 : (result ? 10 : 16), 0);
    lv_obj_set_style_shadow_offset_y(o, held ? 1 : 3, 0);
    lv_obj_set_style_shadow_color(o, Theme::c(held || result ? 0x000000 : 0x05343A), 0);
    lv_obj_set_style_shadow_opa(o, rolled && !rolling ? (held ? LV_OPA_60 : LV_OPA_70) : LV_OPA_0, 0);
    lv_obj_set_style_image_opa(o, rolled ? (held ? 225 : LV_OPA_COVER) : LV_OPA_30, 0);
}

static void moveDie(int i, bool animate)
{
    int32_t x, y;
    targetPos(i, x, y);
    styleDie(i);
    if (animate) animXY(s_dice[i].obj, x, y, MOVE_MS);
    else lv_obj_set_pos(s_dice[i].obj, x, y);
}

static int rowOfCategory(YatzyCategory c)
{
    for (int r = 0; r < s_rowCount; r++) if (s_rows[r].kind == ROW_CAT && s_rows[r].cat == c) return r;
    return -1;
}

// --- Drag / tap: throw zone <-> nest (roll phase only) -----------------------------------
static void dieEvent(lv_event_t *e)
{
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    DieUi &d = s_dice[i];
    lv_event_code_t code = lv_event_get_code(e);
    lv_indev_t *indev = lv_indev_active();
    if (code == LV_EVENT_PRESSED) {
        d.dragging = s_phase == Phase::ROLL && !s_rolling && s_game.hasRolled() && !s_game.finished() && !webTurn();
        d.totX = d.totY = 0;
        if (d.dragging) {
            lv_anim_delete(d.obj, xExec);
            lv_anim_delete(d.obj, yExec);
            lv_obj_move_foreground(d.obj);
        }
    } else if (code == LV_EVENT_PRESSING && d.dragging && indev) {
        lv_point_t v;
        lv_indev_get_vect(indev, &v);
        d.totX += v.x;
        d.totY += v.y;
        // The die follows the finger inside the felt.
        int32_t x = LV_CLAMP(0, lv_obj_get_x(d.obj) + v.x, s_layout.w - s_dieSize);
        int32_t y = LV_CLAMP(s_layout.throwTop, lv_obj_get_y(d.obj) + v.y, s_layout.nestY + NEST_H_ROLL - s_dieSize);
        lv_obj_set_pos(d.obj, x, y);
    } else if ((code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) && d.dragging) {
        d.dragging = false;
        bool held = s_game.held(i);
        bool tap = LV_ABS(d.totX) < 10 && LV_ABS(d.totY) < 10;
        int32_t centerY = lv_obj_get_y(d.obj) + s_dieSize / 2;
        bool wantHold = held;
        if (tap) wantHold = !held;                                               // Tap toggles
        else if (!held && (d.totY > 25 || centerY >= s_layout.nestY)) wantHold = true;   // Swipe down
        else if (held && (d.totY < -25 || centerY < s_layout.nestY)) wantHold = false;   // Swipe up
        if (wantHold != held) {
            if (s_remoteMode) {
                if (s_remoteCommand) s_remoteCommand(RemoteCommand::HOLD, i);
                moveDie(i, true);
                return;
            }
            s_game.setHold(i, wantHold);
            if (!wantHold) {   // Back to the throw zone: new random spot, rolled on next Kasta
                s_dice[i].jx = (int32_t)rnd(-scatterX(), scatterX());
                s_dice[i].jy = (int32_t)rnd(-scatterY(), scatterY());
                if (s_cupActive) {   // The cup is out: the die drops into it instead
                    cupAdopt(i, lv_tick_get());
                    refreshActions();
                    return;
                }
            }
        }
        moveDie(i, true);   // Glides to the nest / back up
        refreshActions();
    }
}

static void createDie(lv_obj_t *parent, int i)
{
    DieUi &d = s_dice[i];
    d.obj = lv_image_create(parent);
    lv_obj_t *o = d.obj;
    lv_obj_remove_style_all(o);
    lv_obj_set_size(o, s_dieSize, s_dieSize);
    lv_obj_set_style_radius(o, s_dieSize / 5, 0);   // For the held rim and the shadow
    lv_obj_set_style_shadow_spread(o, 0, 0);
    lv_image_set_pivot(o, s_dieSize / 2, s_dieSize / 2);
    lv_image_set_antialias(o, true);
    lv_obj_set_clickable(o, true);
    lv_obj_set_scrollable(o, false);
    lv_obj_set_scroll_chain(o, false);
    lv_obj_set_gesture_bubble(o, false);
    lv_obj_set_ext_click_area(o, 4);
    d.jx = d.jy = 0;
    d.dragging = d.rolling = d.inCup = false;
    d.cx = d.cy = 0;
    d.hops = 3;
    d.hopPx = 10.0f;
    d.scale0 = ZOOM_100;
    d.face = -1;
    setFace(d, 0);
    lv_obj_add_event_cb(o, dieEvent, LV_EVENT_PRESSED, (void *)(intptr_t)i);
    lv_obj_add_event_cb(o, dieEvent, LV_EVENT_PRESSING, (void *)(intptr_t)i);
    lv_obj_add_event_cb(o, dieEvent, LV_EVENT_RELEASED, (void *)(intptr_t)i);
    lv_obj_add_event_cb(o, dieEvent, LV_EVENT_PRESS_LOST, (void *)(intptr_t)i);
}

// --- Banner ("YATZY!") ----------------------------------------------------------------
static void showBanner(const char *text, uint32_t color)
{
    lv_obj_t *l = Theme::label(s_felt, text, &my_font_36, color);
    lv_obj_align(l, LV_ALIGN_TOP_MID, 0, 4);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, l);
    lv_anim_set_exec_cb(&a, opaExec);
    lv_anim_set_values(&a, LV_OPA_COVER, LV_OPA_TRANSP);
    lv_anim_set_delay(&a, 1200);
    lv_anim_set_duration(&a, 600);
    lv_anim_set_completed_cb(&a, [](lv_anim_t *an) { lv_obj_delete_async((lv_obj_t *)an->var); });
    lv_anim_start(&a);
}

// --- Rolling ----------------------------------------------------------------------------
// One controller animation (var = felt, value = elapsed ms, linear) drives all rolling dice and
// updates them on every LVGL frame (refresh period 16 ms):
//  * the dice are thrown in from one side and travel to their landing spot (ease-out cubic)
//  * three decaying hops (scale up + lift) make them bounce on the felt
//  * the sprite spins 1.25-2.25 turns and unwinds to 0; each quarter turn shows a new face,
//    the last quarter shows the real result, so the die "rolls onto" its value
//  * landing: short 106 % -> 100 % settle
// Starts are staggered by 45 ms; the last die lands at the configured time (default 800 ms).
// Held dice (in the nest) are never touched.
static void autoResultTimer(lv_timer_t *t)
{
    uint32_t gen = (uint32_t)(uintptr_t)lv_timer_get_user_data(t);
    if (gen != s_gen || s_phase != Phase::ROLL || s_rolling || !s_game.hasRolled() || s_game.canRoll()) return;
    setPhase(Phase::RESULT, true);
}

static void afterRoll()
{
    s_sugCount = s_game.getSuggestedCategories(s_sug, SUG_MAX);
    s_best = s_sugCount > 0 ? s_sug[0].category : YatzyCategory::COUNT;
    s_selected = s_best;
    if (s_game.potentialScore(YatzyCategory::YATZY) > 0) {
        showBanner(s_game.variant() == YatzyVariant::MAXI ? "MAXI YATZY!" : "YATZY!", Theme::GOLD);
        Audio::play(Sound::Sfx::YATZY);
        Rgb::effectFlash(255, 190, 40, 1500);
    }
    refreshSuggestions(true);
    refreshTable();
    refreshActions();
    if (!s_game.canRoll()) {   // Last roll: move on to the result phase automatically
        lv_timer_t *t = lv_timer_create(autoResultTimer, AUTO_RESULT_MS, (void *)(uintptr_t)s_gen);
        lv_timer_set_repeat_count(t, 1);
    }
}

static void landDie(int i)
{
    DieUi &d = s_dice[i];
    if (!d.rolling || s_remoteRollFirst) return;
    d.rolling = false;
    setFace(d, s_game.die(i));
    lv_image_set_rotation(d.obj, 0);
    moveDie(i, false);
    // Small "thud": the die settles from 106 % to 100 %
    animInt(d.obj, zoomExec, ZOOM_LAND, ZOOM_100, BOUNCE_MS, lv_anim_path_ease_out);
}

// Per-frame update of one rolling die. p = 0..1 progress of this die.
static void rollFrame(int i, float p)
{
    DieUi &d = s_dice[i];
    const float q = 1.0f - p;
    const float e = 1.0f - q * q * q;                          // Ease-out cubic: fast throw, soft stop
    // Hops: decaying bounces (|sin| arcs) -> scale up (towards the viewer) and lift
    float hop = sinf((float)d.hops * (float)M_PI * p);
    if (hop < 0) hop = -hop;
    hop *= q * sqrtf(q);
    // Quadratic Bezier start -> control -> landing spot (control = midpoint for a straight path)
    const float u = 1.0f - e;
    const float bx = u * u * (float)d.sx + 2.0f * u * e * (float)d.cx + e * e * (float)d.tx;
    const float by = u * u * (float)d.sy + 2.0f * u * e * (float)d.cy + e * e * (float)d.ty - hop * d.hopPx;
    lv_obj_set_pos(d.obj, LV_CLAMP(0, (int32_t)bx, s_layout.w - s_dieSize), LV_CLAMP(0, (int32_t)by, s_layout.h - s_dieSize));
    const float grow = p * 3.0f > 1.0f ? 1.0f : p * 3.0f;      // Leaves the cup small, full size quickly
    const int32_t base = d.scale0 + (int32_t)((float)(ZOOM_100 - d.scale0) * grow);
    lv_image_set_scale(d.obj, (uint32_t)(base + (int32_t)(hop * 64.0f)));
    // Spin unwinds to 0; a new random face shows every quarter turn, the final face on the last one
    int32_t angle = (int32_t)((float)d.spin * (1.0f - e));
    lv_image_set_rotation(d.obj, angle % 3600);
    int32_t seg = LV_ABS(angle) / 900;
    if (seg != d.lastSeg) {
        d.lastSeg = seg;
        if (seg == 0 && !s_remoteRollFirst) {
            setFace(d, s_game.die(i));
        } else {
            int f = rnd(1, 5);
            if (f >= d.face) f++;                                  // Always a different face
            setFace(d, f);
        }
    }
}

static void animateWaitingDie(DieUi &die, int index)
{
    const uint32_t tick = lv_tick_get();
    const int32_t angle = (int32_t)((tick * 7u) % 3600u);
    lv_image_set_rotation(die.obj, die.spin < 0 ? -angle : angle);
    setFace(die, (int)((tick / 90u + (uint32_t)index) % 6u) + 1);
}

static void rollExec(void *, int32_t v)
{
    uint32_t t = (uint32_t)v;
    for (int i = 0; i < s_game.diceCount(); i++) {
        DieUi &d = s_dice[i];
        if (!d.rolling || t < d.startMs) continue;
        if (t >= d.finishMs) {
            if (s_remoteRollFirst) animateWaitingDie(d, i);
            else landDie(i);
            continue;
        }
        rollFrame(i, (float)(t - d.startMs) / (float)(d.finishMs - d.startMs));
    }
}

static void animatePendingRoll()
{
    if (!s_remoteRollFirst || !s_rollRevealId) return;
    for (int i = 0; i < s_game.diceCount(); i++) {
        DieUi &die = s_dice[i];
        if (!die.obj || !die.rolling) continue;
        animateWaitingDie(die, i);
    }
}

static void finishRollPresentation()
{
    Audio::play(Sound::Sfx::DIE_LAND);
    for (int i = 0; i < s_game.diceCount(); i++) landDie(i);
    s_rolling = 0;
    afterRoll();
}

static void rollDone(lv_anim_t *)
{
    if (s_remoteRollFirst) {
        s_rollRevealId = GameLive::offerRollResult(s_game, s_game.currentPlayer());
        s_rollRevealStarted = lv_tick_get();
        if (s_rollRevealId) return;
        ESP_LOGW("yatzy", "could not offer private roll result; releasing host display");
        s_remoteRollFirst = false;
    }
    finishRollPresentation();
}

static uint32_t rollBaseMs()
{
    uint32_t ms = Config::get().rollAnimMs;   // Default 800 ms
    return ms < 300 ? 300 : ms;
}

// Rolls the free dice. tp == nullptr: classic throw from the side of the felt ([Kasta] button
// mode). With tp the dice fly out of the cup along a path shaped by the gesture.
static void startRoll(const DiceCup::ThrowParams *tp)
{
    if (s_rolling || s_phase != Phase::ROLL || !s_game.canRoll()) return;
    bool first = !s_game.hasRolled();
    bool rollingMask[YATZY_MAX_DICE];
    int count = 0;
    for (int i = 0; i < s_game.diceCount(); i++) {
        rollingMask[i] = first || !s_game.held(i);
        if (rollingMask[i]) count++;
    }
    s_preRoll = s_game;
    s_preRollMask = 0;
    for (int i = 0; i < s_game.diceCount(); i++)
        if (rollingMask[i]) s_preRollMask |= (uint8_t)(1u << i);
    if (!s_game.roll()) return;
    s_selected = s_best = YatzyCategory::COUNT;
    s_sugCount = 0;
    const uint32_t ms = tp ? tp->durationMs : rollBaseMs();
    if (count == 0) {                          // Everything held: nothing moves
        s_remoteRollFirst = false;
        if (s_cupActive) hideCup(false, true);
        afterRoll();
        return;
    }
    Rgb::effectDiceRoll(ms + 100);
    Audio::play(Sound::Sfx::DICE_ROLL);
    // Classic: all dice are thrown in from the same side (random left/right). Cup: the spin
    // direction of the gesture decides the roll direction.
    const int32_t dir = tp ? (tp->spinDir < 0 ? -1 : 1) : (rnd(0, 1) == 0 ? 1 : -1);
    const bool fromLeft = dir > 0;
    int k = 0;
    for (int i = 0; i < s_game.diceCount(); i++) {
        if (!rollingMask[i]) continue;
        DieUi &d = s_dice[i];
        const bool cup = tp && d.inCup;
        const int32_t curX = lv_obj_get_x(d.obj), curY = lv_obj_get_y(d.obj);
        const int32_t curRot = lv_image_get_rotation(d.obj);
        const int32_t curScale = lv_image_get_scale(d.obj);
        stopDieAnims(d);
        d.jx = (int32_t)rnd(-scatterX(), scatterX());
        d.jy = (int32_t)rnd(-scatterY(), scatterY());
        d.rolling = true;
        targetPos(i, d.tx, d.ty);
        d.lastSeg = -1;
        uint32_t stagger;
        if (tp) {
            d.sx = cup ? curX : cupCenterX() - s_dieSize / 2 + rnd(-30, 30);
            d.sy = cup ? curY : cupCenterY() - s_dieSize / 2;
            d.scale0 = cup ? curScale : CUP_DIE_SCALE;
            // Launch direction +-0.25 rad * spread, reach and curve vary a little per die
            const float a = tp->angle + tp->spread * (float)rnd(-100, 100) / 400.0f;
            const float reach = tp->reachPx * (0.85f + 0.3f * (float)rnd(0, 100) / 100.0f);
            const float curve = tp->curve * (0.7f + 0.6f * (float)rnd(0, 100) / 100.0f);
            d.cx = d.sx + (int32_t)(sinf(a) * reach + cosf(a) * curve);
            d.cy = d.sy + (int32_t)(-cosf(a) * reach + sinf(a) * curve);
            d.hops = tp->hops;
            d.hopPx = tp->hopPx;
            // Total spin follows the gesture; it ends at 0 deg and starts at the current angle
            const int32_t spinBase = dir * (int32_t)(tp->turns * 3600.0f + tp->spread * (float)rnd(0, 900));
            const int32_t a0 = curRot % 3600;
            d.spin = spinBase - ((spinBase - a0) % 3600 + 3600) % 3600;
            stagger = (uint32_t)((float)(k * ROLL_STAGGER_MS) * (0.5f + tp->spread));
        } else {
            d.sx = fromLeft ? rnd(0, 24) : s_layout.w - s_dieSize - rnd(0, 24);
            d.sy = s_layout.throwTop + rnd(0, LV_MAX(0, s_layout.throwH - s_dieSize));
            d.cx = (d.sx + d.tx) / 2;
            d.cy = (d.sy + d.ty) / 2;
            d.hops = 3;
            d.hopPx = 10.0f;
            d.scale0 = ZOOM_100;
            d.spin = dir * (4500 + rnd(0, 3600));   // Roll direction follows the travel; 1.25 .. 2.25 turns
            stagger = (uint32_t)k * ROLL_STAGGER_MS;
        }
        d.startMs = stagger;
        d.finishMs = ms - (uint32_t)(count - 1 - k) * ROLL_STAGGER_MS / 2;
        if (d.finishMs < d.startMs + 200) d.finishMs = d.startMs + 200;
        k++;
        lv_obj_move_foreground(d.obj);
        styleDie(i);
        rollFrame(i, 0.0f);
    }
    s_rolling = 1;
    if (s_cupActive) hideCup(false, true);   // The cup slides away while the dice fly
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, s_felt);   // Deleted with the screen -> animation dies with it
    lv_anim_set_exec_cb(&a, rollExec);
    lv_anim_set_values(&a, 0, (int32_t)ms);
    lv_anim_set_duration(&a, ms);
    lv_anim_set_path_cb(&a, lv_anim_path_linear);
    lv_anim_set_completed_cb(&a, rollDone);
    lv_anim_start(&a);
    refreshSuggestions(false);
    refreshTable();
    refreshActions();
}

// --- Dice cup -----------------------------------------------------------------------------
static bool cupMode() { return Config::get().throwMode == 0; }

static bool cupWanted()
{
    return cupMode() && s_phase == Phase::ROLL && !s_rolling && s_game.canRoll() && !s_game.finished() && !webTurn();
}

static void cupSetShaking(bool on)
{
    if (s_cupShaking == on) return;
    s_cupShaking = on;
    if (on) Audio::play(Sound::Sfx::DICE_SHAKE);
    if (!s_remoteMode) GameLive::setShaking(on);   // Web live view: "skakar bägaren..."
}

static void styleCupDie(int i)
{
    lv_obj_t *o = s_dice[i].obj;
    lv_obj_set_style_border_width(o, 0, 0);
    lv_obj_set_style_shadow_opa(o, LV_OPA_0, 0);   // The box shadow would not rotate with the sprite
    lv_obj_set_style_image_opa(o, LV_OPA_COVER, 0);
}

// Die i joins the cup: it glides from where it is into the cup starting at gatherStartMs.
static void cupAdopt(int i, uint32_t gatherStartMs)
{
    DieUi &d = s_dice[i];
    if (d.inCup || s_bodyCount >= YATZY_MAX_DICE) return;
    lv_anim_delete(d.obj, xExec);
    lv_anim_delete(d.obj, yExec);
    lv_anim_delete(d.obj, zoomExec);
    d.inCup = true;
    d.dragging = false;
    d.gx = lv_obj_get_x(d.obj);
    d.gy = lv_obj_get_y(d.obj);
    d.gScale = lv_image_get_scale(d.obj);
    d.gStartMs = gatherStartMs;
    lv_obj_set_clickable(d.obj, false);   // Presses go through to the cup
    if (d.face <= 0) setFace(d, rnd(1, 6));
    styleCupDie(i);
    s_body[s_bodyCount] = DiceCup::Body{(float)rnd(-10, 10), (float)rnd(-10, 10), (float)rnd(-150, 150),
                                        (float)rnd(-150, 150), (float)rnd(0, 359), (float)rnd(-240, 240)};
    s_bodyDie[s_bodyCount++] = i;
}

// Positions the cup visuals and the dice inside it (no allocations).
static void cupPlace(uint32_t now)
{
    const int32_t ox = (int32_t)s_cupOffX, oy = (int32_t)s_cupOffY;
    lv_obj_set_pos(s_cupRim, cupCenterX() - CUP_R + ox, cupCenterY() - s_layout.cupY - CUP_R + oy);
    // Parallax of the inner lip / bottom against the rim reads as a slight tilt towards the finger
    lv_obj_set_pos(s_cupLip, (CUP_D - CUP_LIP_D) / 2 - ox / 6, (CUP_D - CUP_LIP_D) / 2 - oy / 6);
    lv_obj_set_pos(s_cupBottom, (CUP_LIP_D - CUP_BOTTOM_D) / 2 - ox / 3, (CUP_LIP_D - CUP_BOTTOM_D) / 2 - oy / 3);
    const int32_t areaDy = lv_obj_get_y(s_cupArea) - s_layout.cupY;   // Cup sliding in / out
    const float cx = (float)cupCenterX() + s_cupOffX - (float)ox / 2.0f;   // Centre of the felt bottom
    const float cy = (float)(cupCenterY() + areaDy) + s_cupOffY - (float)oy / 2.0f;
    for (int k = 0; k < s_bodyCount; k++) {
        DieUi &d = s_dice[s_bodyDie[k]];
        const DiceCup::Body &b = s_body[k];
        int32_t x = (int32_t)(cx + b.x) - s_dieSize / 2;
        int32_t y = (int32_t)(cy + b.y) - s_dieSize / 2;
        int32_t scale = CUP_DIE_SCALE;
        int32_t rot = (int32_t)(b.ang * 10.0f);
        const int32_t el = (int32_t)(now - d.gStartMs);
        if (el < (int32_t)CUP_GATHER_MS) {
            float g = el <= 0 ? 0.0f : (float)el / (float)CUP_GATHER_MS;
            g = 1.0f - (1.0f - g) * (1.0f - g);   // Ease-out
            x = d.gx + (int32_t)((float)(x - d.gx) * g);
            y = d.gy + (int32_t)((float)(y - d.gy) * g);
            scale = d.gScale + (int32_t)((float)(scale - d.gScale) * g);
            rot = (int32_t)((float)rot * g);
        }
        lv_obj_set_pos(d.obj, x, y);
        lv_image_set_scale(d.obj, (uint32_t)scale);
        lv_image_set_rotation(d.obj, rot);
    }
}

static void cupTick(lv_timer_t *t)
{
    const uint32_t gen = (uint32_t)(uintptr_t)lv_timer_get_user_data(t);
    if (gen != s_gen || !s_cupActive) {
        if (s_cupTimer == t) s_cupTimer = nullptr;
        lv_timer_delete(t);
        return;
    }
    const uint32_t now = lv_tick_get();
    float dt = (float)(now - s_cupLastMs) / 1000.0f;
    s_cupLastMs = now;
    if (dt <= 0.0f) return;
    if (dt > 0.05f) dt = 0.05f;
    // The cup follows the finger a little (smoothed); its acceleration throws the dice around
    float tx = 0.0f, ty = 0.0f;
    if (s_cupPressed) {
        tx = LV_CLAMP(-CUP_FOLLOW_MAX, (s_shake.lastX() - (float)cupCenterX()) * CUP_FOLLOW, CUP_FOLLOW_MAX);
        ty = LV_CLAMP(-CUP_FOLLOW_MAX, (s_shake.lastY() - (float)cupCenterY()) * CUP_FOLLOW, CUP_FOLLOW_MAX);
    }
    const float k = dt * 16.0f > 1.0f ? 1.0f : dt * 16.0f;
    const float nx = s_cupOffX + (tx - s_cupOffX) * k, ny = s_cupOffY + (ty - s_cupOffY) * k;
    const float vx = (nx - s_cupOffX) / dt, vy = (ny - s_cupOffY) / dt;
    const float dvx = vx - s_cupVx, dvy = vy - s_cupVy;
    s_cupOffX = nx;
    s_cupOffY = ny;
    s_cupVx = vx;
    s_cupVy = vy;
    const DiceCup::StepResult r =
        DiceCup::step(s_body, s_bodyCount, dt, -dvx * CUP_INERTIA, -dvy * CUP_INERTIA, s_cupParams);
    for (int b = 0; b < s_bodyCount; b++) {
        if (!(r.hitMask & (1u << b))) continue;
        DieUi &d = s_dice[s_bodyDie[b]];
        int f = rnd(1, 5);
        if (f >= d.face) f++;   // A knock shows a new face
        setFace(d, f);
    }
    cupPlace(now);
    // LED: short warm flash per knock, brighter for harder impacts
    if (r.maxImpact >= s_cupParams.impactSpeed && now - s_cupFlashMs >= CUP_FLASH_GAP_MS) {
        s_cupFlashMs = now;
        float i = r.maxImpact / 700.0f;
        i = i < 0.25f ? 0.25f : (i > 1.0f ? 1.0f : i);
        Rgb::effectFlash((uint8_t)(255.0f * i), (uint8_t)(140.0f * i), (uint8_t)(30.0f * i), 60);
    }
}

static void cupThrow(const DiceCup::ThrowParams &tp)
{
    if (!s_cupActive || s_rolling || s_phase != Phase::ROLL || !s_game.canRoll()) return;
    s_cupHintDone = true;
    if (s_remoteMode) {
        if (s_remoteCommand && !webTurn()) s_remoteCommand(RemoteCommand::ROLL, -1);
        hideCup(true, false);
        return;
    }
    startRoll(&tp);
}

static void cupEvent(lv_event_t *e)
{
    const lv_event_code_t code = lv_event_get_code(e);
    lv_indev_t *indev = lv_indev_active();
    if (!indev) return;
    lv_point_t p;
    lv_indev_get_point(indev, &p);
    const uint32_t now = lv_tick_get();
    if (code == LV_EVENT_PRESSED) {
        if (!s_cupActive || s_rolling) return;
        const float dx = (float)p.x - ((float)cupCenterX() + s_cupOffX), dy = (float)p.y - ((float)cupCenterY() + s_cupOffY);
        const float rr = (float)(CUP_R + CUP_PRESS_SLACK);
        if (dx * dx + dy * dy > rr * rr) return;   // Next to the cup: ignore
        s_cupPressed = true;
        s_shake.begin((float)p.x, (float)p.y, now);
    } else if (code == LV_EVENT_PRESSING) {
        if (!s_cupPressed) return;
        s_shake.move((float)p.x, (float)p.y, now);
        if (s_shake.energy() > 30.0f) cupSetShaking(true);
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        if (!s_cupPressed) return;
        s_cupPressed = false;
        // No extra sample at release: the velocity is that of the last real movement
        const DiceCup::ReleaseInfo r = DiceCup::decideRelease(s_shake, s_shake.lastY(), (float)(cupCenterY() - CUP_R));
        s_shake.end();
        cupSetShaking(false);
        const int dir = rnd(0, 1) ? 1 : -1;
        if (r.kind == DiceCup::Release::TAP) cupThrow(DiceCup::defaultThrow(rollBaseMs(), dir));
        else if (r.kind == DiceCup::Release::THROW) cupThrow(DiceCup::mapThrow(r, &s_shake, rollBaseMs(), dir));
        // Release::NONE: the dice stay in the cup
    }
}

static void cupHiddenDone(lv_anim_t *a)
{
    if (!s_cupActive) lv_obj_set_hidden((lv_obj_t *)a->var, true);
}

static void showCup(bool animate)
{
    if (s_cupActive || !cupWanted()) return;
    s_cupActive = true;
    s_cupPressed = false;
    s_cupOffX = s_cupOffY = s_cupVx = s_cupVy = 0.0f;
    const float dieScaled = (float)s_dieSize * (float)CUP_DIE_SCALE / 256.0f;
    s_cupParams.wallR = (float)CUP_LIP_D / 2.0f - dieScaled * 0.55f;
    s_cupParams.dieR = dieScaled * 0.48f;
    // The dice to be thrown are collected into the cup (first roll: all of them)
    s_bodyCount = 0;
    const uint32_t now = lv_tick_get();
    const bool first = !s_game.hasRolled();
    int k = 0;
    for (int i = 0; i < s_game.diceCount(); i++) {
        if (first || !s_game.held(i)) cupAdopt(i, now + (uint32_t)(k++) * CUP_GATHER_STAGGER_MS);
    }
    DiceCup::layout(s_body, s_bodyCount, s_cupParams, (float)rnd(0, 628) / 100.0f);
    for (int b = 0; b < s_bodyCount; b++) {   // A little life from the start
        s_body[b].vx = (float)rnd(-120, 120);
        s_body[b].vy = (float)rnd(-120, 120);
        s_body[b].av = (float)rnd(-200, 200);
    }
    setVisible(s_rollBtn, false);
    setVisible(s_chooseBtn, false);
    lv_obj_set_hidden(s_sugPanel, true);
    const bool wasHidden = lv_obj_is_hidden(s_cupArea);
    lv_obj_set_hidden(s_cupArea, false);
    if (animate) {
        animInt(s_cupArea, yExec, wasHidden ? s_layout.h - 40 : lv_obj_get_y(s_cupArea), s_layout.cupY, CUP_SHOW_MS);
        animInt(s_cupArea, opaExec, wasHidden ? (int32_t)LV_OPA_TRANSP : (int32_t)lv_obj_get_style_opa(s_cupArea, LV_PART_MAIN),
                LV_OPA_COVER, CUP_SHOW_MS);
    } else {
        lv_anim_delete(s_cupArea, yExec);
        lv_anim_delete(s_cupArea, opaExec);
        lv_obj_set_y(s_cupArea, s_layout.cupY);
        lv_obj_set_style_opa(s_cupArea, LV_OPA_COVER, 0);
    }
    s_cupLastMs = now;
    if (s_cupTimer) lv_timer_delete(s_cupTimer);
    s_cupTimer = lv_timer_create(cupTick, CUP_TICK_MS, (void *)(uintptr_t)s_gen);
    cupPlace(now);
    refreshActions();
}

// moveBack: free dice glide back to the throw zone (not when they are being thrown).
static void hideCup(bool moveBack, bool animate)
{
    if (s_cupTimer) {
        lv_timer_delete(s_cupTimer);
        s_cupTimer = nullptr;
    }
    s_cupPressed = false;
    s_shake.end();
    cupSetShaking(false);
    const bool was = s_cupActive;
    s_cupActive = false;
    for (int k = 0; k < s_bodyCount; k++) {
        const int i = s_bodyDie[k];
        DieUi &d = s_dice[i];
        d.inCup = false;
        lv_obj_set_clickable(d.obj, true);
        if (moveBack) {
            const int32_t sc = lv_image_get_scale(d.obj);
            lv_image_set_rotation(d.obj, 0);
            moveDie(i, animate);
            if (animate) animInt(d.obj, zoomExec, sc, ZOOM_100, MOVE_MS);
            else lv_image_set_scale(d.obj, ZOOM_100);
        }
    }
    s_bodyCount = 0;
    s_cupOffX = s_cupOffY = s_cupVx = s_cupVy = 0.0f;
    if (!was) return;
    if (animate) {
        animInt(s_cupArea, yExec, lv_obj_get_y(s_cupArea), s_layout.h - 40, CUP_SHOW_MS, lv_anim_path_ease_in, cupHiddenDone);
        animInt(s_cupArea, opaExec, lv_obj_get_style_opa(s_cupArea, LV_PART_MAIN), LV_OPA_TRANSP, CUP_SHOW_MS);
    } else {
        lv_anim_delete(s_cupArea, yExec);
        lv_anim_delete(s_cupArea, opaExec);
        lv_obj_set_hidden(s_cupArea, true);
    }
    if (s_phase == Phase::ROLL) {   // Suggestions + [Kasta n] [Välj ruta] come back
        setVisible(s_rollBtn, true);
        setVisible(s_chooseBtn, true);
        lv_obj_set_hidden(s_sugPanel, false);
        refreshSuggestions(animate);
        refreshActions();
    }
}

// Leaving the game screen: stop the timer, no object access.
static void cupKill()
{
    if (s_cupTimer) {
        lv_timer_delete(s_cupTimer);
        s_cupTimer = nullptr;
    }
    s_cupActive = s_cupPressed = false;
    s_bodyCount = 0;
    s_shake.end();
    cupSetShaking(false);
}

static lv_obj_t *cupCircle(lv_obj_t *parent, int32_t d, uint32_t top, uint32_t bottom)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_size(o, d, d);
    lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(o, Theme::c(top), 0);
    lv_obj_set_style_bg_grad_color(o, Theme::c(bottom), 0);
    lv_obj_set_style_bg_grad_dir(o, LV_GRAD_DIR_VER, 0);
    lv_obj_set_clickable(o, false);
    lv_obj_set_scrollable(o, false);
    return o;
}

CupVisual createCupVisual(lv_obj_t *parent, int32_t diameter)
{
    const int32_t lipDiameter = diameter * CUP_LIP_D / CUP_D;
    const int32_t bottomDiameter = diameter * CUP_BOTTOM_D / CUP_D;
    CupVisual visual = {};
    visual.rim = cupCircle(parent, diameter, 0x8A5A34, 0x3B2213);
    lv_obj_set_style_outline_width(visual.rim, 2, 0);
    lv_obj_set_style_outline_color(visual.rim, Theme::c(0x24140A), 0);
    lv_obj_set_style_outline_opa(visual.rim, LV_OPA_COVER, 0);
    lv_obj_set_style_shadow_width(visual.rim, 22, 0);
    lv_obj_set_style_shadow_offset_y(visual.rim, 7, 0);
    lv_obj_set_style_shadow_color(visual.rim, Theme::c(0x000000), 0);
    lv_obj_set_style_shadow_opa(visual.rim, LV_OPA_60, 0);
    lv_obj_t *gloss = lv_obj_create(visual.rim);
    lv_obj_remove_style_all(gloss);
    const int32_t glossWidth = diameter * 74 / CUP_D;
    lv_obj_set_size(gloss, glossWidth, diameter * 12 / CUP_D);
    lv_obj_set_pos(gloss, (diameter - glossWidth) / 2, 2 * diameter / CUP_D);
    lv_obj_set_style_radius(gloss, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(gloss, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(gloss, 40, 0);
    lv_obj_set_clickable(gloss, false);
    visual.lip = cupCircle(visual.rim, lipDiameter, 0x0C0603, 0x2A180C);
    visual.bottom = cupCircle(visual.lip, bottomDiameter, 0x0B2629, 0x14403F);
    lv_obj_set_style_border_width(visual.bottom, 3, 0);
    lv_obj_set_style_border_color(visual.bottom, Theme::c(0x000000), 0);
    lv_obj_set_style_border_opa(visual.bottom, LV_OPA_50, 0);
    return visual;
}

static lv_obj_t *cupButton(const char *text, int32_t x, int32_t y, uint32_t color, bool filled, lv_event_cb_t cb)
{
    lv_obj_t *b = Theme::button(s_cupArea, text, 78, 38, color, filled);
    lv_obj_set_pos(b, x, y);
    lv_obj_set_style_text_font(lv_obj_get_child(b, 0), &my_font_14, 0);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, nullptr);
    return b;
}

// Leather cup seen from above: brown rim with a soft drop shadow and a gloss streak, a dark
// inner lip and a felt bottom. Plus the roll counter, the first-game hint and small buttons.
static void buildCup(lv_obj_t *scr)
{
    const int32_t areaH = s_layout.h - s_layout.cupY;
    s_cupArea = plainBox(scr, 0, s_layout.cupY, s_layout.w, areaH);
    lv_obj_set_clickable(s_cupArea, true);
    lv_obj_set_scroll_chain(s_cupArea, false);
    lv_obj_set_gesture_bubble(s_cupArea, false);
    lv_obj_add_event_cb(s_cupArea, cupEvent, LV_EVENT_PRESSED, nullptr);
    lv_obj_add_event_cb(s_cupArea, cupEvent, LV_EVENT_PRESSING, nullptr);
    lv_obj_add_event_cb(s_cupArea, cupEvent, LV_EVENT_RELEASED, nullptr);
    lv_obj_add_event_cb(s_cupArea, cupEvent, LV_EVENT_PRESS_LOST, nullptr);

    const CupVisual cup = createCupVisual(s_cupArea, CUP_D);
    s_cupRim = cup.rim;
    s_cupLip = cup.lip;
    s_cupBottom = cup.bottom;

    s_cupCount = Theme::label(s_cupArea, "", &my_font_18, Theme::GOLD);
    lv_obj_set_width(s_cupCount, 80);
    lv_obj_set_pos(s_cupCount, 6, 8);
    s_cupHint = Theme::label(s_cupArea, tr(Str::CUP_HINT), &my_font_14, Theme::MUTED);
    lv_obj_set_width(s_cupHint, 80);
    lv_obj_set_pos(s_cupHint, 6, 56);
    cupButton(trp(LV_SYMBOL_REFRESH " ", Str::GAME_ROLL), s_layout.w - 82, 8, Theme::ACCENT, true, [](lv_event_t *) {
        if (s_cupActive && !s_rolling) cupThrow(DiceCup::defaultThrow(rollBaseMs(), rnd(0, 1) ? 1 : -1));
    });
    s_cupChoose = cupButton(trp("", Str::GAME_CHOOSE, " " LV_SYMBOL_RIGHT), s_layout.w - 82, areaH - 44, Theme::TEAL, false,
                            [](lv_event_t *) {
                                if (!s_rolling && s_game.hasRolled()) setPhase(Phase::RESULT, true);
                            });
    s_cupHide = cupButton(trp(LV_SYMBOL_DOWN " ", Str::GAME_TIDY), 4, areaH - 44, Theme::MUTED, false, [](lv_event_t *) {
        if (s_cupActive && !s_rolling) hideCup(true, true);   // Put the cup away to move dice
    });
    lv_obj_set_hidden(s_cupArea, true);
}

static void onRoll(lv_event_t *)
{
    if (webTurn()) return;
    if (s_rolling || s_phase != Phase::ROLL || !s_game.canRoll()) return;
    if (s_remoteMode) {
        if (cupMode()) showCup(true);
        else if (s_remoteCommand) s_remoteCommand(RemoteCommand::ROLL, -1);
        return;
    }
    if (cupMode()) showCup(true);   // Cup mode: [Kasta n] brings the cup back
    else startRoll(nullptr);
}

// --- Suggestion card (roll phase) -------------------------------------------------------
static void sugChipEvent(lv_event_t *e)
{
    int k = (int)(intptr_t)lv_event_get_user_data(e);
    if (s_rolling || k >= s_sugCount || webTurn()) return;
    s_selected = s_sug[k].category;
    setPhase(Phase::RESULT, true);
}

static void refreshSuggestions(bool animateIn)
{
    const char *hint = nullptr;
    if (!s_game.hasRolled()) hint = tr(Str::GAME_HINT_ROLL);
    else if (s_rolling) hint = tr(Str::GAME_HINT_ROLLING);
    else if (s_sugCount == 0) hint = tr(Str::GAME_HINT_NO_BOXES);
    int shown = hint && (s_rolling || !s_game.hasRolled()) ? 0 : s_sugCount;
    for (int k = 0; k < SUG_MAX; k++) {
        if (k >= shown) {
            lv_obj_set_hidden(s_sugChip[k], true);
            continue;
        }
        lv_obj_set_hidden(s_sugChip[k], false);
        lv_label_set_text(s_sugName[k], trCategory(s_sug[k].category, s_game.variant()));
        lv_label_set_text_fmt(s_sugScore[k], "%d", s_sug[k].score);
        bool best = k == 0;
        lv_obj_set_style_bg_color(s_sugChip[k], Theme::c(best ? 0x4D3F10 : Theme::PANEL), 0);
        lv_obj_set_style_border_color(s_sugChip[k], Theme::c(best ? Theme::GOLD : Theme::LINE), 0);
        lv_obj_set_style_text_color(s_sugName[k], Theme::c(best ? Theme::GOLD : Theme::TEXT), 0);
        lv_obj_set_style_text_color(s_sugScore[k], Theme::c(best ? Theme::GOLD : 0x6FB7C6), 0);
    }
    if (hint) {
        lv_label_set_text(s_sugHint, hint);
        lv_obj_set_hidden(s_sugHint, false);
    } else {
        lv_obj_set_hidden(s_sugHint, true);
    }
    if (animateIn && s_phase == Phase::ROLL) {   // "Floats" in: slides up and fades in
        animInt(s_sugPanel, yExec, s_layout.sugY + 12, s_layout.sugY, 260);
        animInt(s_sugPanel, opaExec, LV_OPA_TRANSP, LV_OPA_COVER, 260);
    }
}

// --- Phases -----------------------------------------------------------------------------
static void hideWhenDone(lv_anim_t *a)
{
    lv_obj_t *o = (lv_obj_t *)a->var;
    bool keep = (o == s_table) ? s_phase == Phase::RESULT : s_phase == Phase::ROLL;
    if (!keep) lv_obj_set_hidden(o, true);
}

static void setVisible(lv_obj_t *o, bool on)
{
    if (on) lv_obj_set_hidden(o, false);
    else lv_obj_set_hidden(o, true);
}

static void setPhase(Phase p, bool animate)
{
    s_phase = p;
    bool res = p == Phase::RESULT;
    uint32_t ms = animate ? PHASE_MS : 1;
    if (res && s_cupActive) hideCup(false, animate);   // The dice are moved below
    int32_t feltH = res ? s_layout.feltResultH : s_layout.feltRollH;
    int32_t nestY = res ? s_layout.feltY : s_layout.nestY;
    int32_t nestH = res ? s_layout.feltResultH : NEST_H_ROLL;
    animInt(s_felt, hExec, lv_obj_get_height(s_felt), feltH, ms, lv_anim_path_ease_in_out);
    animInt(s_nest, yExec, lv_obj_get_y(s_nest), nestY, ms, lv_anim_path_ease_in_out);
    animInt(s_nest, hExec, lv_obj_get_height(s_nest), nestH, ms, lv_anim_path_ease_in_out);
    // Roll-phase widgets
    setVisible(s_rollBtn, !res);
    setVisible(s_chooseBtn, !res);
    if (res) {
        animInt(s_sugPanel, opaExec, lv_obj_get_style_opa(s_sugPanel, LV_PART_MAIN), LV_OPA_TRANSP, ms / 2 + 1,
                lv_anim_path_ease_out, hideWhenDone);
    } else {
        lv_obj_set_hidden(s_sugPanel, false);
        animInt(s_sugPanel, opaExec, lv_obj_get_style_opa(s_sugPanel, LV_PART_MAIN), LV_OPA_COVER, ms);
    }
    // Result-phase widgets
    setVisible(s_writeBtn, res);
    setVisible(s_backBtn, res && s_game.canRoll());
    lv_obj_set_hidden(s_table, false);
    animInt(s_table, yExec, lv_obj_get_y(s_table), res ? s_layout.tableY : s_layout.h, ms, lv_anim_path_ease_out,
            res ? nullptr : hideWhenDone);
    for (int i = 0; i < s_game.diceCount(); i++) {
        lv_obj_t *o = s_dice[i].obj;
        const int32_t sc = lv_image_get_scale(o);   // Dice coming out of the cup are smaller
        lv_anim_delete(o, zoomExec);
        lv_image_set_rotation(o, 0);
        if (animate && sc != ZOOM_100) animInt(o, zoomExec, sc, ZOOM_100, ms);
        else lv_image_set_scale(o, ZOOM_100);
        moveDie(i, animate);
    }
    if (res && s_selected == YatzyCategory::COUNT) s_selected = s_best;
    refreshTable();
    refreshActions();
    if (res) {
        int r = rowOfCategory(s_selected);
        lv_obj_scroll_to_y(s_table, r > 2 ? (r - 2) * 26 : 0, LV_ANIM_OFF);
    } else {
        showCup(animate);   // Cup mode: ready to shake (also after "< Kasta n")
    }
}

// --- Writing a score --------------------------------------------------------------------
static void newTurnUi()
{
    for (int i = 0; i < s_game.diceCount(); i++) {
        stopDieAnims(s_dice[i]);
        s_dice[i].rolling = false;
        s_dice[i].jx = s_dice[i].jy = 0;
        setFace(s_dice[i], 0);
    }
    s_selected = s_best = YatzyCategory::COUNT;
    s_sugCount = 0;
    const YatzyPlayer &p = s_game.player(s_game.currentPlayer());
    lv_label_set_text(s_playerLabel, p.name);
    char rl[48];
    snprintf(rl, sizeof(rl), tr(Str::GAME_ROUND), s_game.round(), s_game.totalRounds());
    lv_label_set_text(s_roundLabel, rl);
    lv_obj_update_layout(s_roundLabel);
    lv_obj_set_width(s_playerLabel, LV_MIN(s_layout.w - 150 - Theme::backContentX(),
                                         lv_obj_get_x(s_roundLabel) - 10 - UiMetrics::marginSmall() - Theme::backContentX()));
    setPhase(Phase::ROLL, true);
    updateWebOverlay();
    refreshSuggestions(true);
    // Prepare the table for the next result phase: current player's column in view, top row.
    int32_t colW = lv_table_get_column_width(s_table, 1);
    int32_t x = CAT_COL_W + s_game.currentPlayer() * colW;
    int32_t visible = lv_obj_get_content_width(s_table);
    int32_t target = x + colW > visible ? x + colW - visible : 0;
    lv_obj_scroll_to(s_table, target, 0, LV_ANIM_OFF);
}

static void writeSelected()
{
    if (s_rolling || s_phase != Phase::RESULT || s_selected == YatzyCategory::COUNT || !s_game.canScore(s_selected))
        return;
    if (s_remoteMode) {
        if (s_remoteCommand && !webTurn())
            s_remoteCommand(RemoteCommand::CHOOSE, (int)s_selected);
        return;
    }
    int pts = s_game.potentialScore(s_selected);
    s_game.score(s_selected);
    if (pts > 0) Rgb::effectFlash(40, 255, 90, 250);
    else Rgb::effectFlash(255, 60, 40, 250);
    Audio::play(pts > 0 ? Sound::Sfx::SCORE : Sound::Sfx::ZERO);
    if (s_game.finished()) {
        s_gen++;
        cupKill();
        showResults();
        return;
    }
    newTurnUi();
}

// --- Score table ------------------------------------------------------------------------
static void buildRows()
{
    int n;
    const YatzyCategory *cats = Yatzy::categories(s_game.variant(), n);
    s_rowCount = 0;
    s_rows[s_rowCount++] = {ROW_HEADER, YatzyCategory::COUNT};
    bool upperDone = false;
    for (int i = 0; i < n; i++) {
        if (!Yatzy::isUpper(cats[i]) && !upperDone) {
            s_rows[s_rowCount++] = {ROW_SUM, YatzyCategory::COUNT};
            s_rows[s_rowCount++] = {ROW_BONUS, YatzyCategory::COUNT};
            upperDone = true;
        }
        s_rows[s_rowCount++] = {ROW_CAT, cats[i]};
    }
    s_rows[s_rowCount++] = {ROW_TOTAL, YatzyCategory::COUNT};
}

static bool upperComplete(int p)
{
    int n;
    const YatzyCategory *cats = Yatzy::categories(s_game.variant(), n);
    for (int i = 0; i < n; i++)
        if (Yatzy::isUpper(cats[i]) && s_game.player(p).scores[(int)cats[i]] == YATZY_EMPTY) return false;
    return true;
}

static void refreshTable()
{
    int players = s_game.playerCount();
    int cur = s_game.currentPlayer();
    char buf[16];
    for (int r = 0; r < s_rowCount; r++) {
        const RowInfo &ri = s_rows[r];
        switch (ri.kind) {
        case ROW_HEADER: lv_table_set_cell_value(s_table, r, 0, s_game.variant() == YatzyVariant::MAXI ? "Maxi" : "Yatzy"); break;
        case ROW_CAT: lv_table_set_cell_value(s_table, r, 0, trCategory(ri.cat, s_game.variant())); break;
        case ROW_SUM: lv_table_set_cell_value(s_table, r, 0, tr(Str::GAME_SUM)); break;
        case ROW_BONUS: lv_table_set_cell_value(s_table, r, 0, tr(Str::GAME_BONUS)); break;
        case ROW_TOTAL: lv_table_set_cell_value(s_table, r, 0, tr(Str::GAME_TOTAL)); break;
        }
        for (int p = 0; p < players; p++) {
            const YatzyPlayer &pl = s_game.player(p);
            buf[0] = '\0';
            switch (ri.kind) {
            case ROW_HEADER: snprintf(buf, sizeof(buf), "%.10s", pl.name); break;
            case ROW_CAT: {
                int16_t v = pl.scores[(int)ri.cat];
                if (v != YATZY_EMPTY) snprintf(buf, sizeof(buf), "%d", v);
                else if (p == cur && s_game.hasRolled() && !s_rolling && s_game.canScore(ri.cat))
                    snprintf(buf, sizeof(buf), "%d", s_game.potentialScore(ri.cat));
                break;
            }
            case ROW_SUM: snprintf(buf, sizeof(buf), "%d", s_game.upperSum(p)); break;
            case ROW_BONUS: {
                int b = s_game.bonus(p);
                if (b > 0 || upperComplete(p)) snprintf(buf, sizeof(buf), "%d", b);
                else snprintf(buf, sizeof(buf), "-%d", Yatzy::bonusThreshold(s_game.variant()) - s_game.upperSum(p));
                break;
            }
            case ROW_TOTAL: snprintf(buf, sizeof(buf), "%d", s_game.total(p)); break;
            }
            lv_table_set_cell_value(s_table, r, p + 1, buf);
        }
    }
    lv_obj_invalidate(s_table);
}

static void tableDrawEvent(lv_event_t *e)
{
    // LVGL 9: recolour the fill / label draw tasks of each table cell (id1 = row, id2 = column).
    lv_draw_task_t *task = lv_event_get_draw_task(e);
    lv_draw_dsc_base_t *base = (lv_draw_dsc_base_t *)lv_draw_task_get_draw_dsc(task);
    if (!base || base->part != LV_PART_ITEMS) return;
    lv_draw_fill_dsc_t *fill = lv_draw_task_get_fill_dsc(task);
    lv_draw_label_dsc_t *text = lv_draw_task_get_label_dsc(task);
    if (!fill && !text) return;
    uint32_t row = base->id1, col = base->id2;
    if (row >= (uint32_t)s_rowCount) return;
    const RowInfo &ri = s_rows[row];
    int cur = s_game.currentPlayer();
    bool curCol = (int)col == cur + 1;
    uint32_t bg = curCol ? 0x1A2C44 : Theme::PANEL;
    uint32_t fg = col == 0 ? Theme::MUTED : Theme::TEXT;
    if (ri.kind == ROW_HEADER) {
        bg = Theme::PANEL_RAISED;
        fg = curCol ? Theme::ACCENT : Theme::MUTED;
    } else if (ri.kind != ROW_CAT) {
        bg = Theme::PANEL_RAISED;
        fg = ri.kind == ROW_TOTAL ? Theme::GOLD : Theme::TEAL;
    } else if (curCol && s_game.player(cur).scores[(int)ri.cat] == YATZY_EMPTY) {
        bool avail = s_game.hasRolled() && !s_rolling && s_game.canScore(ri.cat);
        if (avail) fg = 0x6FB7C6;                     // Potential score (not yet written)
        if (avail && ri.cat == s_best) { bg = 0x4D3F10; fg = Theme::GOLD; }
        if (avail && ri.cat == s_selected) { bg = Theme::ACCENT; fg = Theme::BG; }
    } else if (col == 0 && s_game.mode() == YatzyMode::ORDERED &&
               ri.cat == s_game.nextOrderedCategory(cur)) {
        fg = Theme::ACCENT;                           // Next row in "i ordning"
    }
    if (fill) {
        fill->color = Theme::c(bg);
        fill->opa = LV_OPA_COVER;
    }
    if (text) text->color = Theme::c(fg);
}

static void tableClickEvent(lv_event_t *)
{
    uint32_t row, col;
    lv_table_get_selected_cell(s_table, &row, &col);
    if (s_phase != Phase::RESULT || s_rolling || webTurn()) return;
    if (row == LV_TABLE_CELL_NONE || row >= s_rowCount || s_rows[row].kind != ROW_CAT) return;
    YatzyCategory c = s_rows[row].cat;
    if (!s_game.hasRolled() || !s_game.canScore(c)) return;
    if (c == s_selected) {   // Second tap on the selected row writes it
        writeSelected();
        return;
    }
    s_selected = c;
    refreshActions();
    lv_obj_invalidate(s_table);
}

// --- Buttons ----------------------------------------------------------------------------
static void refreshActions()
{
    int left = s_game.rollsLeft();
    bool canRoll = !s_rolling && s_game.canRoll();
    int base = YATZY_ROLLS_PER_TURN - LV_MIN(s_game.rollsUsed(), YATZY_ROLLS_PER_TURN);
    if (s_game.savedRollsRule() && left > base)
        lv_label_set_text_fmt(s_rollLabel, trp(LV_SYMBOL_REFRESH " ", Str::GAME_ROLL_N_EXTRA), base, left - base);
    else
        lv_label_set_text_fmt(s_rollLabel, trp(LV_SYMBOL_REFRESH " ", Str::GAME_ROLL_N), left);
    if (canRoll) lv_obj_remove_state(s_rollBtn, LV_STATE_DISABLED);
    else lv_obj_add_state(s_rollBtn, LV_STATE_DISABLED);
    if (!s_rolling && s_game.hasRolled()) lv_obj_remove_state(s_chooseBtn, LV_STATE_DISABLED);
    else lv_obj_add_state(s_chooseBtn, LV_STATE_DISABLED);

    // Result phase: "back to rolling" only while rolls remain; Skriv takes the full width otherwise.
    bool back = s_phase == Phase::RESULT && canRoll;
    setVisible(s_backBtn, back);
    lv_label_set_text_fmt(s_backLabel, trp(LV_SYMBOL_LEFT " ", Str::GAME_BACK_ROLL_N), left);
    lv_obj_set_x(s_writeBtn, back ? s_layout.writeX : s_layout.gap);
    lv_obj_set_width(s_writeBtn, back ? s_layout.writeW : s_layout.w - 2 * s_layout.gap);
    bool canWrite = !s_rolling && s_selected != YatzyCategory::COUNT && s_game.canScore(s_selected);
    if (canWrite) {
        lv_label_set_text_fmt(s_writeLabel, tr(Str::GAME_WRITE), s_game.potentialScore(s_selected),
                              trCategory(s_selected, s_game.variant()));
        lv_obj_remove_state(s_writeBtn, LV_STATE_DISABLED);
    } else {
        lv_label_set_text(s_writeLabel, tr(Str::GAME_PICK_BOX));
        lv_obj_add_state(s_writeBtn, LV_STATE_DISABLED);
    }
    if (s_cupArea) {
        if (s_game.savedRollsRule() && left > base)
            lv_label_set_text_fmt(s_cupCount, tr(Str::GAME_ROLLS_LEFT_EXTRA), base, left - base);
        else
            lv_label_set_text_fmt(s_cupCount, tr(Str::GAME_ROLLS_LEFT), left);
        setVisible(s_cupChoose, s_game.hasRolled());
        setVisible(s_cupHide, s_game.hasRolled());
        setVisible(s_cupHint, !s_cupHintDone);
    }
    if (!s_remoteMode) {
        if (s_rolling) GameLive::publish(s_preRoll, true, true, false, s_preRollMask);
        else GameLive::publish(s_game, true, false, s_phase == Phase::RESULT);
    }
}

static void quitEvent(lv_event_t *e)
{
    lv_msgbox_close((lv_obj_t *)lv_event_get_user_data(e));
    s_gen++;
    cupKill();
    if (s_remoteMode) {
        endRemoteGame();
        UiMultiplayer::leaveRemote();
        return;
    }
    GameLive::setActive(false);
    if (GameMode::active()) showMenu();   // Leaving a game: reboot back into normal mode
    else showDiceGames();
}

static void onMenu(lv_event_t *)
{
    lv_obj_t *m = lv_msgbox_create(nullptr);
    lv_obj_set_style_text_font(m, &my_font_18, 0);
    lv_msgbox_add_title(m, tr(Str::GAME_QUIT_Q));
    lv_msgbox_add_text(m, tr(Str::GAME_QUIT_TEXT));
    lv_obj_set_style_bg_color(m, Theme::c(Theme::PANEL_RAISED), 0);
    lv_obj_set_style_text_color(m, Theme::c(Theme::TEXT), 0);
    lv_obj_set_style_border_color(m, Theme::c(Theme::ACCENT), 0);
    lv_obj_set_style_border_width(m, 2, 0);
    lv_obj_center(m);
    lv_obj_t *bQuit = lv_msgbox_add_footer_button(m, tr(Str::GAME_QUIT));
    lv_obj_t *bCont = lv_msgbox_add_footer_button(m, tr(Str::BTN_CONTINUE));
    Theme::msgboxFonts(m);
    layoutDialog(m);
    lv_obj_add_event_cb(bQuit, quitEvent, LV_EVENT_CLICKED, m);
    lv_obj_add_event_cb(bCont, [](lv_event_t *e) { lv_msgbox_close((lv_obj_t *)lv_event_get_user_data(e)); },
                        LV_EVENT_CLICKED, m);
}

static lv_obj_t *plainBox(lv_obj_t *parent, int32_t x, int32_t y, int32_t w, int32_t h)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_scrollable(o, false);
    lv_obj_set_clickable(o, false);
    return o;
}

// --- Web play (v0.5.2) -------------------------------------------------------------------
// While a web seat has the turn a transparent blocker swallows all touches below the header and
// a panel at the bottom says who we are waiting for (plus the URL until a phone is bound).
// Commands from /ws/game arrive through GameLive's queue and are executed here, on the LVGL task.
static constexpr uint32_t WEB_TICK_MS = 50, WEB_WRITE_DELAY_MS = 700;
static lv_obj_t *s_webBlock = nullptr, *s_webPanel = nullptr, *s_webText = nullptr, *s_webLocal = nullptr;
static int s_webShownConn = -1;   // Connection state the panel text was built for
static YatzyCategory s_webPending = YatzyCategory::COUNT;

static void updateWebOverlay()
{
    if (!s_webBlock) return;
    const bool on = webTurn();
    lv_obj_set_hidden(s_webBlock, !on);
    lv_obj_set_hidden(s_webPanel, !on);
    if (!on) {
        s_webShownConn = -1;
        return;
    }
    if (s_remoteMode) {
        char status[96] = {};
        if (s_remoteState.status[0]) {
            strlcpy(status, s_remoteState.status, sizeof(status));
        } else if (!s_remoteState.connected) {
            strlcpy(status, tr(Str::MULTI_REMOTE_DISCONNECTED), sizeof(status));
        } else if (!s_remoteState.joined) {
            strlcpy(status, tr(Str::MULTI_REMOTE_CONNECTING), sizeof(status));
        } else {
            snprintf(status, sizeof(status), tr(Str::MULTI_REMOTE_WAIT_FMT), curName());
        }
        lv_label_set_text(s_webText, status);
        if (s_webLocal) lv_obj_set_hidden(s_webLocal, true);
        lv_obj_move_foreground(s_webBlock);
        lv_obj_move_foreground(s_webPanel);
        return;
    }
    const int cur = curPlayer();
    const char *name = curName();
    const int conn = GameLive::connections(cur) > 0 ? 1 : 0;
    s_webShownConn = conn;
    char line1[80], line2[96], all[180];
    snprintf(line1, sizeof(line1), tr(Str::GAME_WEB_WAIT), name);
    if (conn) snprintf(line2, sizeof(line2), tr(Str::GAME_WEB_CONNECTED), name);
    else snprintf(line2, sizeof(line2), tr(Str::GAME_WEB_CONNECT), MyWifi::ipStr());
    snprintf(all, sizeof(all), "%s\n%s", line1, line2);
    lv_label_set_text(s_webText, all);
    // v0.7.2: the device can take a pre-selected web seat back while no browser holds it
    if (s_webLocal) lv_obj_set_hidden(s_webLocal, conn != 0);
    lv_obj_move_foreground(s_webBlock);
    lv_obj_move_foreground(s_webPanel);
}

static void webWriteTimer(lv_timer_t *t)
{
    uint32_t gen = (uint32_t)(uintptr_t)lv_timer_get_user_data(t);
    YatzyCategory c = s_webPending;
    s_webPending = YatzyCategory::COUNT;
    if (gen != s_gen || !webTurn() || s_rolling || c == YatzyCategory::COUNT) return;
    s_selected = c;
    if (s_phase != Phase::RESULT) setPhase(Phase::RESULT, false);
    writeSelected();
}

static void miniWebCommand(const GameLive::Cmd &c);
static void miniRefresh();

// v0.7.2: seats handed back by the web ("leave") or by the device button continue locally. Only the
// per-seat web flag is cleared - no new session, so a browser can take the seat again later.
static void applyWebReleases()
{
    const uint32_t m = GameLive::takeReleased();
    for (int i = 0; m && i < YATZY_MAX_PLAYERS; i++)
        if (m & (1u << i)) s_web[i] = false;
}

static void webLocalEvent(lv_event_t *)
{
    const int cur = curPlayer();
    if (cur < 0 || cur >= YATZY_MAX_PLAYERS || GameLive::connections(cur) > 0) return;
    GameLive::releaseWeb(cur);   // Same path as a browser "leave"; webTimer refreshes the screen
}

static void webCommand(const GameLive::Cmd &c)
{
    if (s_gameType != GameType::YATZY) {
        miniWebCommand(c);
        return;
    }
    if (!webTurn() || c.player != s_game.currentPlayer() || s_rolling || s_webPending != YatzyCategory::COUNT) return;
    switch (c.type) {
    case GameLive::CmdType::HOLD: {
        const int i = c.arg;
        if (s_phase != Phase::ROLL || !s_game.hasRolled() || i < 0 || i >= s_game.diceCount()) return;
        const bool hold = !s_game.held(i);
        s_game.setHold(i, hold);
        if (!hold) {   // Back to the throw zone at a new random spot
            s_dice[i].jx = (int32_t)rnd(-scatterX(), scatterX());
            s_dice[i].jy = (int32_t)rnd(-scatterY(), scatterY());
        }
        moveDie(i, true);
        refreshActions();
        break;
    }
    case GameLive::CmdType::ROLL:
        if (!s_game.canRoll()) return;
        if (s_phase == Phase::RESULT) setPhase(Phase::ROLL, false);
        s_remoteRollFirst = c.arg == 1;
        startRoll(nullptr);   // Classic throw; the console shows the animation
        break;
    case GameLive::CmdType::CHOOSE: {
        const YatzyCategory cat = (YatzyCategory)c.arg;
        if (!s_game.hasRolled() || !s_game.canScore(cat)) return;
        // Show the table with the chosen box for a moment, then write it
        s_selected = cat;
        if (s_phase != Phase::RESULT) setPhase(Phase::RESULT, true);
        else refreshActions();
        lv_obj_invalidate(s_table);
        s_webPending = cat;
        lv_timer_t *t = lv_timer_create(webWriteTimer, WEB_WRITE_DELAY_MS, (void *)(uintptr_t)s_gen);
        lv_timer_set_repeat_count(t, 1);
        break;
    }
    default:   // BANK / END_TURN: not used by Yatzy
        break;
    }
}

static void webTimer(lv_timer_t *t)
{
    uint32_t gen = (uint32_t)(uintptr_t)lv_timer_get_user_data(t);
    if (gen != s_gen) {   // Game screen left
        lv_timer_delete(t);
        return;
    }
    if (s_rollRevealId) {
        const bool acknowledged = GameLive::rollResultAcknowledged(s_rollRevealId);
        const bool disconnected = !GameLive::connections(s_game.currentPlayer()) ||
                                  !GameLive::isWeb(s_game.currentPlayer());
        const bool timedOut = lv_tick_elaps(s_rollRevealStarted) >= 5000;
        if (acknowledged || disconnected || timedOut) {
            if (!acknowledged)
                ESP_LOGW("yatzy", "roll display acknowledgement %s; releasing host display",
                         disconnected ? "disconnected" : "timed out");
            GameLive::clearRollResult();
            s_rollRevealId = 0;
            s_remoteRollFirst = false;
            finishRollPresentation();
        } else {
            animatePendingRoll();
        }
    }
    GameLive::Cmd c;
    for (int n = 0; n < 4 && GameLive::popCmd(c); n++) {
        webCommand(c);
        if (gen != s_gen) return;   // The game ended (results screen)
    }
    applyWebReleases();
    // Overlay state: -1 = local turn, 0/1 = web turn without/with a connected browser
    const bool on = webTurn();
    const int want = on ? (GameLive::connections(curPlayer()) > 0 ? 1 : 0) : -1;
    if (want != s_webShownConn) {
        const bool flipped = (want < 0) != (s_webShownConn < 0);
        updateWebOverlay();
        if (flipped) {
            if (s_gameType == GameType::YATZY) refreshActions();
            else miniRefresh();
        }   // A browser took over / gave back a non-web seat
    }
}

static int32_t miniWebTop();

static void buildWebOverlay(lv_obj_t *scr)
{
    const int32_t inset = 2 * UiMetrics::marginSmall();
    const int32_t panelW = LV_MIN(UiMetrics::screenW() - 2 * inset, 600);
    const int32_t panelH = 3 * UiMetrics::buttonH() + UiMetrics::marginNormal() + UiMetrics::controlSpacing();
    const int32_t top = s_gameType == GameType::YATZY
                            ? UiMetrics::titleH() + UiMetrics::marginSmall()
                            : miniWebTop();
    s_webBlock = plainBox(scr, 0, top, UiMetrics::screenW(), UiMetrics::screenH() - top);
    lv_obj_set_clickable(s_webBlock, true);   // Swallows touches (dice, cup, buttons, table)
    lv_obj_set_scroll_chain(s_webBlock, false);
    lv_obj_set_gesture_bubble(s_webBlock, false);
    s_webPanel = plainBox(scr, (UiMetrics::screenW() - panelW) / 2,
                         UiMetrics::screenH() - inset - panelH, panelW, panelH);
    lv_obj_set_style_radius(s_webPanel, 14, 0);
    lv_obj_set_style_bg_color(s_webPanel, Theme::c(Theme::PANEL_RAISED), 0);
    lv_obj_set_style_bg_opa(s_webPanel, 235, 0);
    lv_obj_set_style_border_width(s_webPanel, 2, 0);
    lv_obj_set_style_border_color(s_webPanel, Theme::c(Theme::TEAL), 0);
    lv_obj_t *icon = Theme::label(s_webPanel, LV_SYMBOL_WIFI, &my_font_24, Theme::TEAL);
    lv_obj_set_pos(icon, UiMetrics::marginNormal(), UiMetrics::marginNormal());
    const int32_t textX = UiMetrics::titleH();
    const int32_t localH = UiMetrics::buttonH() - UiMetrics::controlSpacing();
    lv_obj_t *textArea = plainBox(s_webPanel, textX, inset, panelW - textX - UiMetrics::marginNormal(),
                                  panelH - localH - 3 * inset - 4);
    lv_obj_set_clickable(textArea, true);
    lv_obj_set_scrollable(textArea, true);
    lv_obj_set_scroll_dir(textArea, LV_DIR_VER);
    s_webText = Theme::label(textArea, "", &my_font_14);
    lv_obj_set_width(s_webText, LV_PCT(100));
    lv_label_set_long_mode(s_webText, LV_LABEL_LONG_MODE_WRAP);
    s_webLocal = Theme::button(s_webPanel, tr(Str::GAME_WEB_LOCAL),
                               LV_MIN(panelW - textX - UiMetrics::marginNormal(),
                                      UiMetrics::buttonWMax() - 2 * UiMetrics::buttonWMin() - UiMetrics::controlSpacing()),
                               localH, Theme::TEAL);
    lv_obj_align(s_webLocal, LV_ALIGN_BOTTOM_RIGHT, -UiMetrics::marginNormal(), -inset);
    lv_obj_add_event_cb(s_webLocal, webLocalEvent, LV_EVENT_CLICKED, nullptr);
    lv_obj_set_hidden(s_webBlock, true);
    lv_obj_set_hidden(s_webPanel, true);
    s_webShownConn = -1;
    s_webPending = YatzyCategory::COUNT;
    if (!s_remoteMode) {
        GameLive::clearCmds();
        lv_timer_create(webTimer, WEB_TICK_MS, (void *)(uintptr_t)s_gen);
    }
}

static void showGame()
{
    MemTrace::mark("yatzy game");
    s_layout = gameLayout();
    s_gen++;
    cupKill();
    s_cupArea = nullptr;
    s_webBlock = s_webPanel = s_webText = s_webLocal = nullptr;
    s_cupHintDone = false;   // "Skaka och svep uppåt" once per game
    s_rolling = 0;
    s_remoteRollFirst = false;
    s_rollRevealId = 0;
    if (!s_remoteMode) GameLive::clearRollResult();
    s_phase = Phase::ROLL;
    s_sugCount = 0;
    s_selected = s_best = YatzyCategory::COUNT;
    s_dieSize = s_game.diceCount() == 6 ? 46 : 52;
    s_faces = facesFor(s_dieSize);
    if (!s_faces) ESP_LOGE("yatzy", "die sprites: out of PSRAM");

    lv_obj_t *scr = Theme::screen();

    // Header: player, round, menu
    lv_obj_t *h = Theme::header(scr, "", false);
    lv_obj_set_height(h, s_layout.titleH);
    lv_obj_delete(lv_obj_get_child(h, 0));
    s_playerLabel = Theme::label(h, "", &my_font_24, Theme::ACCENT);
    lv_label_set_long_mode(s_playerLabel, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_width(s_playerLabel, s_layout.w - 150 - Theme::batteryStatusWidth() - 4 - Theme::backContentX());
    lv_obj_set_height(s_playerLabel, lv_font_get_line_height(&my_font_24));
    lv_obj_align(s_playerLabel, LV_ALIGN_LEFT_MID, Theme::backContentX(), 0);
    addGameBack(h, s_layout.titleH);
    s_roundLabel = Theme::label(h, "", &my_font_14, Theme::MUTED);
    lv_obj_align(s_roundLabel, LV_ALIGN_RIGHT_MID, -62 - Theme::batteryStatusWidth() - 4, 0);
    lv_obj_t *menu = Theme::button(h, LV_SYMBOL_LIST, 48, 34, Theme::LINE);
    lv_obj_align(menu, LV_ALIGN_RIGHT_MID, -6 - Theme::batteryStatusWidth() - 4, 0);
    lv_obj_add_event_cb(menu, onMenu, LV_EVENT_CLICKED, nullptr);

    // Felt dice area
    s_felt = plainBox(scr, s_layout.inset, s_layout.feltY, s_layout.feltW, s_layout.feltRollH);
    lv_obj_set_style_radius(s_felt, 14, 0);
    lv_obj_set_style_bg_color(s_felt, Theme::c(0x123A3F), 0);
    lv_obj_set_style_bg_grad_color(s_felt, Theme::c(0x0E2730), 0);
    lv_obj_set_style_bg_grad_dir(s_felt, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_bg_opa(s_felt, LV_OPA_COVER, 0);

    // Nest: subtle darker, framed strip at the bottom of the felt (no label)
    s_nest = plainBox(scr, s_layout.inset + s_layout.gap, s_layout.nestY,
                      s_layout.feltW - 2 * s_layout.gap, NEST_H_ROLL);
    lv_obj_set_style_radius(s_nest, 12, 0);
    lv_obj_set_style_bg_color(s_nest, Theme::c(0x000000), 0);
    lv_obj_set_style_bg_opa(s_nest, LV_OPA_30, 0);
    lv_obj_set_style_border_width(s_nest, 1, 0);
    lv_obj_set_style_border_color(s_nest, Theme::c(0x6B5418), 0);
    lv_obj_set_style_border_opa(s_nest, LV_OPA_70, 0);

    // Floating, translucent suggestion card
    s_sugPanel = plainBox(scr, s_layout.sugX, s_layout.sugY, s_layout.sugW, SUG_H);
    lv_obj_set_style_radius(s_sugPanel, 14, 0);
    lv_obj_set_style_bg_color(s_sugPanel, Theme::c(Theme::PANEL_RAISED), 0);
    lv_obj_set_style_bg_opa(s_sugPanel, SUG_OPA, 0);
    lv_obj_set_style_border_width(s_sugPanel, 1, 0);
    lv_obj_set_style_border_color(s_sugPanel, Theme::c(Theme::LINE), 0);
    lv_obj_set_style_shadow_width(s_sugPanel, 16, 0);
    lv_obj_set_style_shadow_color(s_sugPanel, Theme::c(0x000000), 0);
    lv_obj_set_style_shadow_opa(s_sugPanel, LV_OPA_50, 0);
    lv_obj_set_style_shadow_offset_y(s_sugPanel, 4, 0);
    lv_obj_t *sugTitle = Theme::label(s_sugPanel, tr(Str::GAME_SUGGESTIONS), &my_font_14, Theme::MUTED);
    lv_obj_set_pos(sugTitle, 10, 3);
    s_sugHint = Theme::label(s_sugPanel, "", &my_font_14, Theme::MUTED);
    lv_obj_align(s_sugHint, LV_ALIGN_CENTER, 0, 8);
    const int32_t chipW = (s_layout.sugW - 24) / 2;
    for (int k = 0; k < SUG_MAX; k++) {
        lv_obj_t *chip = lv_button_create(s_sugPanel);
        lv_obj_remove_style_all(chip);
        lv_obj_set_size(chip, chipW, 22);
        lv_obj_set_pos(chip, 8 + (k % 2) * (chipW + 8), 22 + (k / 2) * 24);
        lv_obj_set_style_radius(chip, 8, 0);
        lv_obj_set_style_bg_opa(chip, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(chip, 1, 0);
        lv_obj_set_style_bg_color(chip, Theme::c(Theme::ACCENT_DARK), LV_STATE_PRESSED);
        lv_obj_set_ext_click_area(chip, 2);
        s_sugName[k] = Theme::label(chip, "", &my_font_14);
        lv_label_set_long_mode(s_sugName[k], LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_width(s_sugName[k], chipW - 40);
        lv_obj_align(s_sugName[k], LV_ALIGN_LEFT_MID, 8, 0);
        s_sugScore[k] = Theme::label(chip, "", &my_font_14);
        lv_obj_align(s_sugScore[k], LV_ALIGN_RIGHT_MID, -8, 0);
        lv_obj_add_event_cb(chip, sugChipEvent, LV_EVENT_CLICKED, (void *)(intptr_t)k);
        lv_obj_set_hidden(chip, true);
        s_sugChip[k] = chip;
    }

    // Roll phase buttons
    s_rollBtn = Theme::button(scr, "", s_layout.rollW, s_layout.buttonH, Theme::ACCENT, true);
    lv_obj_set_pos(s_rollBtn, s_layout.gap, s_layout.buttonY);
    s_rollLabel = lv_obj_get_child(s_rollBtn, 0);
    lv_obj_add_event_cb(s_rollBtn, onRoll, LV_EVENT_CLICKED, nullptr);
    s_chooseBtn = Theme::button(scr, trp("", Str::GAME_PICK_BOX_BTN, " " LV_SYMBOL_RIGHT),
                               s_layout.chooseW, s_layout.buttonH, Theme::TEAL);
    lv_obj_set_pos(s_chooseBtn, s_layout.chooseX, s_layout.buttonY);
    lv_obj_add_event_cb(s_chooseBtn, [](lv_event_t *) {
        if (!s_rolling && s_game.hasRolled()) setPhase(Phase::RESULT, true);
    }, LV_EVENT_CLICKED, nullptr);

    // Result phase action bar
    s_backBtn = Theme::button(scr, "", s_layout.backW, s_layout.barH, Theme::MUTED);
    lv_obj_set_pos(s_backBtn, s_layout.gap, s_layout.barY);
    s_backLabel = lv_obj_get_child(s_backBtn, 0);
    lv_obj_set_style_text_font(s_backLabel, &my_font_14, 0);
    lv_obj_add_event_cb(s_backBtn, [](lv_event_t *) {
        if (!s_rolling && s_game.canRoll()) setPhase(Phase::ROLL, true);
    }, LV_EVENT_CLICKED, nullptr);
    s_writeBtn = Theme::button(scr, "", s_layout.writeW, s_layout.barH, Theme::ACCENT, true);
    lv_obj_set_pos(s_writeBtn, s_layout.writeX, s_layout.barY);
    s_writeLabel = lv_obj_get_child(s_writeBtn, 0);
    lv_obj_set_style_text_font(s_writeLabel, &my_font_14, 0);
    lv_obj_set_style_text_align(s_writeLabel, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_add_event_cb(s_writeBtn, [](lv_event_t *) { writeSelected(); }, LV_EVENT_CLICKED, nullptr);


    // Score table (lower half in the result phase; parked below the screen while rolling)
    buildRows();
    int players = s_game.playerCount();
    s_table = lv_table_create(scr);
    lv_obj_set_pos(s_table, 0, s_layout.h);
    lv_obj_set_size(s_table, s_layout.w, s_layout.h - s_layout.tableY);
    lv_table_set_column_count(s_table, players + 1);
    lv_table_set_row_count(s_table, s_rowCount);
    int32_t colW = LV_MAX(52, (s_layout.w - CAT_COL_W - 4) / players);
    if (colW > 100) colW = 100;
    lv_table_set_column_width(s_table, 0, CAT_COL_W);
    for (int p = 0; p < players; p++) lv_table_set_column_width(s_table, p + 1, colW);
    lv_obj_set_style_bg_color(s_table, Theme::c(Theme::BG), 0);
    lv_obj_set_style_border_width(s_table, 2, 0);
    lv_obj_set_style_border_side(s_table, LV_BORDER_SIDE_TOP, 0);   // Clear divider to the dice
    lv_obj_set_style_border_color(s_table, Theme::c(Theme::ACCENT), 0);
    lv_obj_set_style_radius(s_table, 0, 0);
    lv_obj_set_style_pad_all(s_table, 0, 0);
    lv_obj_set_style_text_font(s_table, &my_font_14, LV_PART_ITEMS);
    lv_obj_set_style_pad_top(s_table, 4, LV_PART_ITEMS);
    lv_obj_set_style_pad_bottom(s_table, 4, LV_PART_ITEMS);
    lv_obj_set_style_pad_left(s_table, 6, LV_PART_ITEMS);
    lv_obj_set_style_pad_right(s_table, 4, LV_PART_ITEMS);
    lv_obj_set_style_border_color(s_table, Theme::c(Theme::LINE), LV_PART_ITEMS);
    lv_obj_set_style_border_width(s_table, 1, LV_PART_ITEMS);
    lv_obj_set_style_border_side(s_table, LV_BORDER_SIDE_BOTTOM, LV_PART_ITEMS);
    for (int c = 0; c <= players; c++) lv_table_set_cell_ctrl(s_table, 0, c, LV_TABLE_CELL_CTRL_TEXT_CROP);
    lv_obj_add_event_cb(s_table, tableDrawEvent, LV_EVENT_DRAW_TASK_ADDED, nullptr);
    lv_obj_set_send_draw_task_events(s_table, true);
    lv_obj_add_event_cb(s_table, tableClickEvent, LV_EVENT_VALUE_CHANGED, nullptr);
    lv_obj_set_hidden(s_table, true);

    // Dice cup (roll phase, cup mode), below the dice
    buildCup(scr);

    // Dice last: children of the screen, on top of felt/nest/table so they can travel freely
    for (int i = 0; i < YATZY_MAX_DICE; i++) s_dice[i].obj = nullptr;
    for (int i = 0; i < s_game.diceCount(); i++) {
        createDie(scr, i);
        moveDie(i, false);
    }
    buildWebOverlay(scr);   // Above the dice: blocks local input on web turns

    Theme::loadScreen(scr);
    newTurnUi();
}

static void remoteDiceTick(lv_timer_t *timer)
{
    const uint32_t gen = (uint32_t)(uintptr_t)lv_timer_get_user_data(timer);
    if (gen != s_gen || !s_remoteMode) {
        if (s_remoteAnimTimer == timer) s_remoteAnimTimer = nullptr;
        lv_timer_delete(timer);
        return;
    }
    if (!s_remoteState.connected || !s_remoteState.joined) return;
    if (s_remoteState.resultId && !s_remoteState.rolling &&
        lv_tick_elaps(s_remoteResultAt) >= 100 &&
        (!s_remoteAckAt || lv_tick_elaps(s_remoteAckAt) >= 500)) {
        // Render the settled faces before allowing the host and spectators to reveal them.
        lv_refr_now(nullptr);
        s_remoteAckAt = lv_tick_get();
        if (s_remoteCommand)
            s_remoteCommand(RemoteCommand::RESULT_SHOWN, (int)s_remoteState.resultId);
    }
    if (!s_remoteState.rolling) return;
    const uint32_t tick = lv_tick_get();
    for (int i = 0; i < s_game.diceCount(); i++) {
        if (!s_dice[i].obj || !(s_remoteState.rollMask & (1u << i))) continue;
        const int face = (int)((tick / 70u + (uint32_t)i * 3u) % 6u) + 1;
        setFace(s_dice[i], face);
        lv_image_set_rotation(s_dice[i].obj,
                              (int32_t)((tick * 7u + (uint32_t)i * 900u) % 3600u));
    }
}

static void applyRemoteState(const RemoteState &state)
{
    const bool turnChanged = state.game.currentPlayer() != s_game.currentPlayer() ||
                             state.game.round() != s_game.round();
    const bool rollChanged = state.game.rollsUsed() != s_game.rollsUsed() ||
                             state.rolling != s_remoteState.rolling;
    const bool phaseChanged = state.resultPhase != s_remoteState.resultPhase;
    const bool finishedChanged = state.game.finished() != s_game.finished();
    if (state.resultId != s_remoteState.resultId) {
        s_remoteResultAt = lv_tick_get();
        s_remoteAckAt = 0;
    }
    s_remoteState = state;
    if (!s_remoteMode) return;
    if (!state.joined || !state.active || state.game.playerCount() < 1) {
        updateWebOverlay();
        return;
    }

    s_game = state.game;
    s_variant = s_game.variant();
    s_mode = s_game.mode();
    s_midi = s_game.savedRollsRule();
    s_gameType = GameType::YATZY;
    s_rolling = state.rolling ? 1 : 0;
    if (turnChanged || rollChanged) s_selected = YatzyCategory::COUNT;
    s_sugCount = s_game.getSuggestedCategories(s_sug, SUG_MAX);
    s_best = s_sugCount ? s_sug[0].category : YatzyCategory::COUNT;

    const int player = s_game.currentPlayer();
    lv_label_set_text(s_playerLabel, s_game.player(player).name);
    char round[48];
    snprintf(round, sizeof(round), tr(Str::GAME_ROUND),
             LV_MIN(s_game.round(), s_game.totalRounds()), s_game.totalRounds());
    lv_label_set_text(s_roundLabel, round);
    lv_obj_update_layout(s_roundLabel);
    lv_obj_set_width(s_playerLabel, LV_MIN(s_layout.w - 150 - Theme::backContentX(),
                                      lv_obj_get_x(s_roundLabel) - 10 - UiMetrics::marginSmall() - Theme::backContentX()));

    if (turnChanged || rollChanged || phaseChanged || finishedChanged) {
        const Phase wanted = state.resultPhase || s_game.finished() ||
                             (s_game.hasRolled() && s_game.rollsLeft() == 0) ?
                             Phase::RESULT : Phase::ROLL;
        if (s_phase != wanted) setPhase(wanted, false);
    }
    if (s_cupActive && !cupWanted()) hideCup(true, false);
    for (int i = 0; i < s_game.diceCount(); i++) {
        DieUi &die = s_dice[i];
        die.rolling = state.rolling && (state.rollMask & (1u << i));
        if (!die.rolling) {
            lv_image_set_rotation(die.obj, 0);
            setFace(die, s_game.die(i));
        }
        if (!die.dragging && !die.inCup) moveDie(i, false);
    }
    refreshSuggestions(false);
    refreshTable();
    refreshActions();
    updateWebOverlay();
    if (s_game.finished()) {
        lv_label_set_text(s_writeLabel, tr(Str::MULTI_REMOTE_FINISHED));
    }
    if (!s_cupActive && !s_game.hasRolled() && cupWanted()) showCup(false);
}

void showRemoteGame(const RemoteState &state, RemoteCommandCallback command)
{
    s_remoteMode = true;
    s_remoteCommand = command;
    s_remoteAnimTimer = nullptr;
    s_gameType = GameType::YATZY;
    memset(s_web, 0, sizeof(s_web));
    s_remoteState = {};
    s_game = state.game;
    s_variant = s_game.variant();
    s_mode = s_game.mode();
    s_midi = s_game.savedRollsRule();
    showGame();
    s_remoteState.rolling = !state.rolling;
    applyRemoteState(state);
    s_remoteAnimTimer = lv_timer_create(remoteDiceTick, 70, (void *)(uintptr_t)s_gen);
}

void updateRemoteGame(const RemoteState &state)
{
    if (!s_remoteMode || state.revision == s_remoteState.revision) return;
    applyRemoteState(state);
}

void endRemoteGame()
{
    if (s_remoteAnimTimer) {
        lv_timer_delete(s_remoteAnimTimer);
        s_remoteAnimTimer = nullptr;
    }
    cupKill();
    s_remoteMode = false;
    s_remoteCommand = nullptr;
    s_remoteState = {};
}

// ========================================================================================
// Results
// ========================================================================================
struct ResultLayout {
    int32_t w, h, scale, cardX, cardY, cardW, cardH, buttonY, buttonH;
    int32_t buttonX, buttonW, againX, rowH, badgeSize, nameX, nameW, scoreW, variantW;
};

static ResultLayout resultLayout(int32_t w, int32_t h, int32_t scale, int32_t titleH, int32_t normal)
{
    ResultLayout l{};
    l.w = w;
    l.h = h;
    l.scale = LV_CLAMP(100, scale, 150);
    l.cardX = normal / 2;
    l.cardY = titleH + normal;
    l.cardW = w - 2 * l.cardX;
    l.buttonH = LV_MAX(46 * l.scale / 100, my_font_18.line_height + 16);
    l.buttonY = h - normal - l.buttonH;
    l.cardH = LV_MAX(0, l.buttonY - normal - l.cardY);
    l.buttonX = normal;
    l.buttonW = (w - 3 * normal) / 2;
    l.againX = 2 * normal + l.buttonW;
    l.badgeSize = LV_MAX(32 * l.scale / 100, my_font_18.line_height + 8);
    l.rowH = LV_MAX(42 * l.scale / 100, LV_MAX(l.badgeSize, my_font_24.line_height + 4) + 8);
    l.nameX = 42 * l.scale / 100;
    lv_point_t scoreSize;
    lv_text_get_size(&scoreSize, "99999", &my_font_24, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    l.scoreW = LV_MAX(56 * l.scale / 100, scoreSize.x);
    l.nameW = LV_MAX(0, LV_MIN(170 * l.scale / 100, l.cardW - l.nameX - l.scoreW - 10 * l.scale / 100));
    l.variantW = LV_MIN(150 * l.scale / 100, w / 2);
    return l;
}

static ResultLayout resultLayout()
{
    const int32_t scale = 100 * UiMetrics::buttonH() / 42;
    return resultLayout(UiMetrics::screenW(), UiMetrics::screenH(), scale,
                        UiMetrics::titleH(), UiMetrics::marginNormal());
}

static void protocolCell(lv_obj_t *parent, const char *text, int32_t x, int32_t y, int32_t width,
                         uint32_t color, lv_text_align_t align)
{
    lv_obj_t *label = Theme::label(parent, text, &my_font_14, color);
    lv_obj_set_size(label, width, my_font_14.line_height);
    lv_obj_set_pos(label, x, y);
    lv_obj_set_style_text_align(label, align, 0);
    lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_DOTS);
}

static void showProtocol(lv_obj_t *card)
{
    int categoryCount = 0;
    const YatzyCategory *categories = Yatzy::categories(s_game.variant(), categoryCount);
    const int32_t labelW = MyFonts::uiPixels(112);
    const int32_t scoreW = MyFonts::uiPixels(68);
    const int32_t rowH = LV_MAX(MyFonts::uiPixels(28), my_font_14.line_height + 4);
    lv_obj_set_scrollable(card, true);
    lv_obj_set_scroll_dir(card, LV_DIR_ALL);
    lv_obj_set_scrollbar_mode(card, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_scroll_chain(card, false);

    protocolCell(card, s_game.variant() == YatzyVariant::MAXI ? "Maxi" : "Yatzy",
                 0, 0, labelW, Theme::ACCENT, LV_TEXT_ALIGN_LEFT);
    for (int p = 0; p < s_game.playerCount(); ++p)
        protocolCell(card, s_game.player(p).name, labelW + p * scoreW, 0, scoreW,
                     Theme::TEAL, LV_TEXT_ALIGN_CENTER);

    for (int i = 0; i < categoryCount; ++i) {
        const int32_t y = (i + 1) * rowH;
        const YatzyCategory category = categories[i];
        protocolCell(card, trCategory(category, s_game.variant()), 0, y, labelW,
                     Theme::TEXT, LV_TEXT_ALIGN_LEFT);
        for (int p = 0; p < s_game.playerCount(); ++p) {
            const int16_t score = s_game.player(p).scores[(int)category];
            char value[8];
            if (score == YATZY_EMPTY) snprintf(value, sizeof(value), "–");
            else snprintf(value, sizeof(value), "%d", score);
            protocolCell(card, value, labelW + p * scoreW, y, scoreW,
                         score == YATZY_EMPTY ? Theme::MUTED : Theme::TEXT, LV_TEXT_ALIGN_CENTER);
        }
    }

    const int32_t sumY = (categoryCount + 1) * rowH;
    const int32_t bonusY = (categoryCount + 2) * rowH;
    const int32_t totalY = (categoryCount + 3) * rowH;
    protocolCell(card, tr(Str::GAME_SUM), 0, sumY, labelW, Theme::TEAL, LV_TEXT_ALIGN_LEFT);
    protocolCell(card, tr(Str::GAME_BONUS), 0, bonusY, labelW, Theme::TEAL, LV_TEXT_ALIGN_LEFT);
    protocolCell(card, tr(Str::GAME_TOTAL), 0, totalY, labelW, Theme::GOLD, LV_TEXT_ALIGN_LEFT);
    for (int p = 0; p < s_game.playerCount(); ++p) {
        char sum[12], bonus[12], total[12];
        snprintf(sum, sizeof(sum), "%d", s_game.upperSum(p));
        snprintf(bonus, sizeof(bonus), "%d", s_game.bonus(p));
        snprintf(total, sizeof(total), "%d", s_game.total(p));
        const int32_t x = labelW + p * scoreW;
        protocolCell(card, sum, x, sumY, scoreW, Theme::TEXT, LV_TEXT_ALIGN_CENTER);
        protocolCell(card, bonus, x, bonusY, scoreW, Theme::TEXT, LV_TEXT_ALIGN_CENTER);
        protocolCell(card, total, x, totalY, scoreW, Theme::GOLD, LV_TEXT_ALIGN_CENTER);
    }
}

static void showResults(bool usePreferred)
{
    MemTrace::mark("yatzy results");
    if (usePreferred) s_resultsProtocol = Config::get().resultProtocolFirst;
    if (usePreferred) Audio::play(Sound::Sfx::WIN);
    lv_obj_t *scr = Theme::screen();
    Theme::header(scr, tr(Str::RES_TITLE), false);
    const ResultLayout layout = resultLayout();
    lv_obj_t *var = Theme::label(scr, trVariant(s_game.variant(), s_game.mode(), s_game.savedRollsRule()), &my_font_14, Theme::TEAL);
    lv_obj_set_width(var, layout.variantW);
    lv_obj_align(var, LV_ALIGN_TOP_RIGHT,
                 -12 * layout.scale / 100 - Theme::batteryStatusWidth() - UiMetrics::marginSmall(),
                 14 * layout.scale / 100);

    lv_obj_t *view = Theme::button(scr,
                                  tr(s_resultsProtocol ? Str::RES_RANKING_VIEW : Str::RES_PROTOCOL_VIEW),
                                  layout.w - 2 * layout.cardX, UiMetrics::buttonH(), Theme::TEAL);
    lv_obj_set_pos(view, layout.cardX, layout.cardY);
    lv_obj_add_event_cb(view, [](lv_event_t *) {
        s_resultsProtocol = !s_resultsProtocol;
        showResults(false);
    }, LV_EVENT_CLICKED, nullptr);

    int order[YATZY_MAX_PLAYERS], places[YATZY_MAX_PLAYERS];
    int n = s_game.ranking(order, places);
    const int32_t viewH = UiMetrics::buttonH() + UiMetrics::marginSmall();
    const int32_t contentY = layout.cardY + viewH;
    const int32_t contentH = LV_MAX(0, layout.cardH - viewH);
    lv_obj_t *card = Theme::card(scr, layout.cardW, contentH);
    lv_obj_set_pos(card, layout.cardX, contentY);
    lv_obj_set_scrollable(card, true);
    lv_obj_set_scroll_dir(card, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(card, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_scroll_chain(card, false);
    lv_obj_add_event_cb(card, [](lv_event_t *e) {
        lv_indev_t *indev = lv_indev_active();
        if (!indev) return;
        const lv_dir_t direction = lv_indev_get_gesture_dir(indev);
        if (direction != LV_DIR_LEFT && direction != LV_DIR_RIGHT) return;
        s_resultsProtocol = !s_resultsProtocol;
        showResults(false);
    }, LV_EVENT_GESTURE, nullptr);
    if (s_resultsProtocol) {
        showProtocol(card);
    } else {
        static const uint32_t MEDAL[3] = {Theme::GOLD, 0xC9D3DE, 0xD08A4A};
        for (int i = 0; i < n; i++) {
            const YatzyPlayer &p = s_game.player(order[i]);
            int32_t y = i * layout.rowH;
            lv_obj_t *badge = lv_obj_create(card);
            lv_obj_remove_style_all(badge);
            lv_obj_set_size(badge, layout.badgeSize, layout.badgeSize);
            lv_obj_set_pos(badge, 0, y);
            lv_obj_set_style_radius(badge, LV_RADIUS_CIRCLE, 0);
            lv_obj_set_style_bg_color(badge, Theme::c(places[i] <= 3 ? MEDAL[places[i] - 1] : Theme::PANEL_RAISED), 0);
            lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, 0);
            char num[6];
            snprintf(num, sizeof(num), "%d", places[i]);
            lv_obj_t *nl = Theme::label(badge, num, &my_font_18, places[i] <= 3 ? Theme::BG : Theme::TEXT);
            lv_obj_center(nl);
            lv_obj_t *name = Theme::label(card, p.name, &my_font_18, places[i] == 1 ? Theme::GOLD : Theme::TEXT);
            lv_label_set_long_mode(name, LV_LABEL_LONG_MODE_DOTS);
            lv_obj_set_width(name, layout.nameW);
            lv_obj_set_pos(name, layout.nameX, y + 5 * layout.scale / 100);
            char pts[12];
            snprintf(pts, sizeof(pts), "%d", s_game.total(order[i]));
            lv_obj_t *pl = Theme::label(card, pts, &my_font_24);
            lv_obj_set_width(pl, layout.scoreW);
            lv_obj_set_style_text_align(pl, LV_TEXT_ALIGN_RIGHT, 0);
            lv_obj_align(pl, LV_ALIGN_TOP_RIGHT, 0, y + 2);
        }
    }

    lv_obj_t *again = Theme::button(scr, trp(LV_SYMBOL_REFRESH " ", Str::RES_AGAIN),
                                    layout.buttonW, layout.buttonH, Theme::ACCENT, true);
    lv_obj_set_pos(again, layout.againX, layout.buttonY);
    lv_obj_add_event_cb(again, [](lv_event_t *) { s_game.restartSamePlayers(); showGame(); }, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *menu = Theme::button(scr, trp(LV_SYMBOL_HOME " ", Str::RES_MENU),
                                   layout.buttonW, layout.buttonH, Theme::MUTED);
    lv_obj_set_pos(menu, layout.buttonX, layout.buttonY);
    lv_obj_add_event_cb(menu, [](lv_event_t *) { showMenu(); }, LV_EVENT_CLICKED, nullptr);

    Rgb::effectFlash(255, 200, 60, 1200);
    GameLive::publish(s_game, true, false, true);   // Final scores stay on the live page
    Theme::loadScreen(scr);
}

// ========================================================================================
// v0.6.0: Pig, Farkle and Ship/Captain/Crew ("mini" screens)
//
// One shared layout, retaining the 320 x 480 baseline:
//   header      current player, round, menu (same quit dialog as Yatzy)
//   scoreboard  card with every player's total (current player in orange)
//   felt        dice row; held / locked dice glide down into the nest strip
//   info        turn total (Pig/Farkle) or ship/captain/crew chips + cargo (SCC), hint line
//   buttons     Banka / Spara (left) + Kasta (right)
// No dice cup here (the two-step cup flow is Yatzy only). Busts, Farkles and the end of an SCC
// turn are shown for a moment before the engine moves on (passTurn() / endTurn()).
// Web seats use the same overlay + command queue as Yatzy (HOLD / ROLL / BANK / END_TURN).
// ========================================================================================
static constexpr uint32_t M_ROLL_MS = 650, M_ROLL_TICK_MS = 50, M_BUST_MS = 1600, M_SCC_END_MS = 1500;
static constexpr int M_MAX_DICE = 6;

struct MiniLayout {
    int32_t w, h, scale, inset, gap, webTop;
    int32_t boardX, boardY, boardW, boardH, boardRowH;
    int32_t feltX, feltY, feltW, feltH, rowY, nestY, nestBoxY, nestBoxH;
    int32_t infoY, hintX, hintY, hintW, hintH, buttonY, buttonH, buttonX, buttonGap, actW, rollX, rollW;
    int32_t chipX, chipW, chipGap, flashX, flashY, flashW, flashH;
};

static MiniLayout miniLayout(int32_t w, int32_t h, int32_t scale, int32_t titleH, int32_t inset, int32_t gap)
{
    MiniLayout l{};
    l.w = w;
    l.h = h;
    l.scale = LV_CLAMP(100, scale, 150);
    l.inset = inset;
    l.gap = gap;
    l.webTop = titleH + inset;
    l.boardX = 5 * l.scale / 100;
    l.boardY = titleH + inset + 2 * l.scale / 100;
    l.boardW = w - 2 * l.boardX;
    l.boardRowH = 25 * l.scale / 100;
    l.boardH = 12 * l.scale / 100 + 4 * l.boardRowH;
    l.feltX = inset;
    l.feltY = l.boardY + l.boardH + gap;
    l.feltW = w - 2 * l.feltX;
    l.buttonH = 44 * l.scale / 100;
    l.buttonY = h - inset - l.buttonH;
    l.infoY = l.buttonY - 82 * l.scale / 100;
    l.feltH = LV_MAX(0, l.infoY - gap - l.feltY);
    l.hintX = w - 182 * l.scale / 100;
    l.hintY = l.infoY + 38 * l.scale / 100;
    l.hintW = 170 * l.scale / 100;
    l.hintH = LV_MAX(1, l.buttonY - l.hintY - gap);
    l.rowY = l.feltY + 30 * l.scale / 100 + LV_MAX(0, l.feltH - 176 * l.scale / 100) / 2;
    l.nestY = l.feltY + l.feltH - 72 * l.scale / 100;
    l.nestBoxY = l.nestY - 2 * l.scale / 100;
    l.nestBoxH = LV_MAX(0, l.feltY + l.feltH - l.nestY - 4 * l.scale / 100);
    l.buttonX = 6 * l.scale / 100;
    l.buttonGap = 6 * l.scale / 100;
    l.actW = (w - 2 * l.buttonX - l.buttonGap - 2 * l.scale / 100) / 2;
    l.rollX = l.buttonX + l.actW + l.buttonGap;
    l.rollW = w - l.buttonX - l.rollX;
    l.chipX = l.buttonX;
    l.chipGap = 4 * l.scale / 100;
    l.chipW = (w - 2 * l.chipX - 2 * l.chipGap) / 3;
    l.flashX = l.feltX + 26 * l.scale / 100;
    l.flashY = l.feltY + 50 * l.scale / 100 + LV_MAX(0, l.feltH - 176 * l.scale / 100) / 2;
    l.flashW = l.feltW - 52 * l.scale / 100;
    l.flashH = 70 * l.scale / 100;
    return l;
}

static MiniLayout miniLayout()
{
    const int32_t scale = 100 * UiMetrics::buttonH() / 42;
    return miniLayout(UiMetrics::screenW(), UiMetrics::screenH(), scale,
                      UiMetrics::titleH(), UiMetrics::marginSmall(), UiMetrics::controlSpacing());
}

static int32_t miniWebTop() { return miniLayout().webTop; }

static int32_t miniSlotStep(const MiniLayout &l, int dice, int32_t dieSize)
{
    if (dice < 2) return 0;
    const int32_t base = dice == 6 ? 51 : (dice == 5 ? 60 : 110);
    const int32_t available = (l.feltW - dieSize - 2 * l.inset) / (dice - 1);
    return LV_MAX(dieSize, LV_MIN(base * l.scale / 100, available));
}

static int32_t miniSlotX(const MiniLayout &l, int dice, int32_t dieSize, int i)
{
    const int32_t step = miniSlotStep(l, dice, dieSize);
    return l.w / 2 - step * (dice - 1) / 2 + step * i - dieSize / 2;
}

static int32_t miniDieY(const MiniLayout &l, bool pig, int dice, int32_t dieSize, bool down)
{
    if (down) return l.nestY + (dice == 6 ? 10 : 6) * l.scale / 100;
    return pig ? l.feltY + (l.feltH - dieSize) / 2 : l.rowY;
}

static int32_t miniBoardColW(const MiniLayout &l, bool two)
{
    const int32_t gap = 2 * l.scale / 100;
    return two ? (l.boardW - 2 * l.inset - gap) / 2 : l.boardW - 2 * l.inset;
}

static int32_t miniBoardNameX(const MiniLayout &l, bool two, int player)
{
    const int32_t colW = miniBoardColW(l, two);
    return l.inset + (two ? (player / 4) * (colW + 2 * l.scale / 100) : 0);
}

static int32_t miniBoardNameW(const MiniLayout &l, bool two)
{
    return miniBoardColW(l, two) - 72 * l.scale / 100;
}

static int32_t miniBoardTotalX(const MiniLayout &l, bool two, int player)
{
    return miniBoardNameX(l, two, player) + miniBoardColW(l, two) - 66 * l.scale / 100;
}

static int32_t miniBoardRowY(const MiniLayout &l, int player)
{
    return 6 * l.scale / 100 + (player % 4) * l.boardRowH;
}

static int32_t miniRollX(const MiniLayout &l, int32_t x, int32_t dieSize)
{
    return LV_CLAMP(l.feltX + l.inset, x, l.feltX + l.feltW - l.inset - dieSize);
}

static int32_t miniRollY(const MiniLayout &l, bool pig, int32_t y, int32_t dieSize)
{
    const int32_t minY = l.feltY + l.inset;
    const int32_t maxY = pig ? l.feltY + l.feltH - dieSize - l.inset
                             : l.nestY - dieSize - l.inset;
    return LV_CLAMP(minY, y, LV_MAX(minY, maxY));
}

static int32_t miniHitInset(const MiniLayout &l, int dice, int32_t dieSize, int imageScale)
{
    const int32_t step = miniSlotStep(l, dice, dieSize);
    const int32_t wanted = LV_MAX(4, (dieSize * (imageScale - 100) + 100) / 200);
    const int32_t available = dice < 2 ? (l.feltW - dieSize) / 2 : (step - dieSize) / 2;
    return LV_MAX(0, LV_MIN(wanted, available));
}

static lv_obj_t *s_mDie[M_MAX_DICE];
static int s_mFace[M_MAX_DICE];
static bool s_mRollMask[M_MAX_DICE];
static int s_mDice = 0;
static int32_t s_mSize = 52;
static int32_t s_mScale = ZOOM_100;
static MiniLayout s_mLayout{};
static lv_obj_t *s_mName[YATZY_MAX_PLAYERS], *s_mTotal[YATZY_MAX_PLAYERS];
static lv_obj_t *s_mBig, *s_mSub, *s_mHint, *s_mHintViewport, *s_mFlash, *s_mFlashText;
static lv_obj_t *s_mChip[3];
static lv_obj_t *s_mActBtn, *s_mActLabel, *s_mRollBtn, *s_mRollLabel;
static bool s_mRolling = false;
// v0.7.1: a roll is made on a copy of the engine; the copy replaces the engine only when the dice
// have stopped (mCommitRoll). Until then everything - turn total, busts, ship/captain/crew, the
// scoreboard and the web snapshot - still shows the state from before the roll.
static PigGame s_pigRolled;
static FarkleGame s_farkleRolled;
static SccGame s_sccRolled;
static uint8_t s_mRollBits = 0;
static bool s_mPending = false;   // Bust / Farkle / SCC turn end shown, engine not advanced yet
static uint32_t s_mRollStart = 0;

static int mPlayers()
{
    switch (s_gameType) {
    case GameType::PIG: return s_pig.playerCount();
    case GameType::FARKLE: return s_farkle.playerCount();
    default: return s_scc.playerCount();
    }
}

static int mTotal(int p)
{
    switch (s_gameType) {
    case GameType::PIG: return s_pig.total(p);
    case GameType::FARKLE: return s_farkle.player(p).total;
    default: return s_scc.player(p).total;
    }
}

static bool mFinished()
{
    switch (s_gameType) {
    case GameType::PIG: return s_pig.finished();
    case GameType::FARKLE: return s_farkle.finished();
    default: return s_scc.finished();
    }
}

static int mDieValue(int i)
{
    switch (s_gameType) {
    case GameType::PIG: return s_pig.hasRolled() ? s_pig.dice()[i] : 0;
    case GameType::FARKLE: return s_farkle.hasRolled() || s_farkle.locked(i) ? s_farkle.dice()[i] : 0;
    default: return s_scc.hasRolled() ? s_scc.dice()[i] : 0;
    }
}

static bool mDieDown(int i)   // In the nest strip
{
    switch (s_gameType) {
    case GameType::FARKLE: return s_farkle.held(i);
    case GameType::SCC: return s_scc.held(i);
    default: return false;
    }
}

static void mPublish()
{
    switch (s_gameType) {
    case GameType::PIG: GameLive::publish(s_pig, true, s_mRolling, s_mRollBits); break;
    case GameType::FARKLE: GameLive::publish(s_farkle, true, s_mRolling, s_mRollBits); break;
    default: GameLive::publish(s_scc, true, s_mRolling, s_scc.finished(), s_mRollBits); break;
    }
}

static void mSetFace(int i, int face)
{
    if (face < 0 || face > 6) face = 0;
    if (s_mFace[i] == face || !s_faces) return;
    s_mFace[i] = face;
    lv_image_set_src(s_mDie[i], &s_faces->buf[face]);
}

static int32_t mRowY()
{
    return miniDieY(s_mLayout, s_gameType == GameType::PIG, s_mDice, s_mSize, false);
}

static int32_t mSlotX(int i)
{
    return miniSlotX(s_mLayout, s_mDice, s_mSize, i);
}

static void mPlaceDie(int i, bool animate)
{
    const int32_t x = mSlotX(i);
    const int32_t y = miniDieY(s_mLayout, s_gameType == GameType::PIG, s_mDice, s_mSize, mDieDown(i));
    if (animate) animXY(s_mDie[i], x, y, MOVE_MS);
    else lv_obj_set_pos(s_mDie[i], x, y);
    // Farkle: dice set aside on an earlier roll are dimmed (they cannot be released)
    const bool dim = s_gameType == GameType::FARKLE && s_farkle.locked(i);
    lv_obj_set_style_image_opa(s_mDie[i], dim ? LV_OPA_50 : LV_OPA_COVER, 0);
}

static void mShowFlash(const char *text, uint32_t color)
{
    lv_label_set_text(s_mFlashText, text);
    lv_obj_set_style_text_color(s_mFlashText, Theme::c(color), 0);
    lv_obj_set_style_border_color(s_mFlash, Theme::c(color), 0);
    lv_obj_set_hidden(s_mFlash, false);
    lv_obj_move_foreground(s_mFlash);
    animInt(s_mFlash, opaExec, 0, LV_OPA_COVER, 220);
}

static void mHideFlash() { lv_obj_set_hidden(s_mFlash, true); }

static void mBoardRefresh()
{
    const int n = mPlayers(), cur = curPlayer();
    for (int p = 0; p < n; p++) {
        const bool me = p == cur && !mFinished();
        lv_obj_set_style_text_color(s_mName[p], Theme::c(me ? Theme::ACCENT : Theme::TEXT), 0);
        const int t = mTotal(p);
        if (s_gameType == GameType::FARKLE && !s_farkle.player(p).opened) lv_label_set_text(s_mTotal[p], "-");
        else lv_label_set_text_fmt(s_mTotal[p], "%d", t);
        lv_obj_set_style_text_color(s_mTotal[p], Theme::c(me ? Theme::GOLD : Theme::TEXT), 0);
    }
}

static void setBtn(lv_obj_t *b, bool on)
{
    if (on) lv_obj_remove_state(b, LV_STATE_DISABLED);
    else lv_obj_add_state(b, LV_STATE_DISABLED);
}

static void sccChip(int k, bool on)
{
    lv_obj_set_style_bg_color(s_mChip[k], Theme::c(on ? Theme::GREEN : Theme::PANEL_RAISED), 0);
    lv_obj_set_style_border_color(s_mChip[k], Theme::c(on ? Theme::GREEN : Theme::LINE), 0);
    lv_obj_set_style_text_color(lv_obj_get_child(s_mChip[k], 0), Theme::c(on ? Theme::BG : Theme::MUTED), 0);
}

static void miniRefresh()
{
    if (!s_mRollBtn) return;
    lv_label_set_text(s_playerLabel, curName());
    mBoardRefresh();
    const bool idle = !s_mRolling && !s_mPending && !webTurn();
    switch (s_gameType) {
    case GameType::PIG: {
        lv_label_set_text_fmt(s_roundLabel, tr(Str::G_ROUND_N), s_pig.round());
        lv_label_set_text_fmt(s_mBig, tr(Str::G_TURN_N), s_pig.turnTotal());
        lv_label_set_text_fmt(s_mSub, "%s %d", LV_SYMBOL_RIGHT, s_pig.total(s_pig.currentPlayer()) + s_pig.turnTotal());
        if (!s_mPending) lv_label_set_text(s_mHint, tr(s_mRolling ? Str::GAME_HINT_ROLLING
                                                       : s_pig.hasRolled() ? Str::G_PIG_HINT : Str::G_PIG_FIRST));
        lv_label_set_text_fmt(s_mActLabel, tr(Str::G_BANK_N), s_pig.turnTotal());
        setBtn(s_mActBtn, idle && s_pig.canBank());
        setBtn(s_mRollBtn, idle && s_pig.canRoll());
        break;
    }
    case GameType::FARKLE: {
        const FarkleGame &g = s_farkle;
        lv_label_set_text_fmt(s_roundLabel, tr(Str::G_ROUND_N), g.round());
        lv_label_set_text_fmt(s_mBig, tr(Str::G_TURN_N), g.turnTotal());
        lv_label_set_text_fmt(s_mSub, tr(Str::G_HELD_N), g.heldScore());
        if (!s_mPending) {
            uint32_t col = Theme::MUTED;
            char buf[64];
            const char *h = tr(Str::G_HOLD_HINT);
            bool anyHeld = false;
            for (int i = 0; i < FARKLE_DICE; i++) anyHeld |= g.held(i) && !g.locked(i);
            if (s_mRolling) {
                h = tr(Str::GAME_HINT_ROLLING);
            } else if (!g.hasRolled()) {
                h = g.finalRound() ? tr(Str::G_FINAL_ROUND) : tr(Str::G_PIG_FIRST);
                if (g.finalRound()) col = Theme::GOLD;
            } else if (g.hotDice()) {
                h = tr(Str::G_HOT_DICE);
                col = Theme::GOLD;
            } else if (anyHeld && !g.heldValid()) {
                h = tr(Str::G_INVALID_HOLD);
                col = Theme::RED;
            } else if (!g.player(g.currentPlayer()).opened && g.heldValid() && !g.canBank()) {
                snprintf(buf, sizeof(buf), tr(Str::G_OPEN_HINT), FARKLE_OPEN_THRESHOLD);
                h = buf;
            }
            lv_label_set_text(s_mHint, h);
            lv_obj_set_style_text_color(s_mHint, Theme::c(col), 0);
        }
        lv_label_set_text_fmt(s_mActLabel, tr(Str::G_BANK_N), g.turnTotal() + g.heldScore());
        setBtn(s_mActBtn, idle && g.canBank());
        setBtn(s_mRollBtn, idle && g.canRoll());
        break;
    }
    default: {
        const SccGame &g = s_scc;
        lv_label_set_text_fmt(s_roundLabel, tr(Str::GAME_ROUND), LV_MIN(g.round(), g.totalRounds()), g.totalRounds());
        sccChip(0, g.hasShip());
        sccChip(1, g.hasCaptain());
        sccChip(2, g.hasCrew());
        lv_label_set_text_fmt(s_mBig, tr(Str::G_CARGO_N), g.cargoScore());
        if (!s_mPending) {
            lv_label_set_text(s_mHint, tr(s_mRolling ? Str::GAME_HINT_ROLLING
                                             : g.hasCrew() ? Str::G_SCC_CARGO_HINT : Str::G_SCC_HINT));
            lv_obj_set_style_text_color(s_mHint, Theme::c(Theme::MUTED), 0);
        }
        lv_label_set_text_fmt(s_mActLabel, tr(Str::G_SAVE_N), g.cargoScore());
        lv_label_set_text_fmt(s_mRollLabel, trp(LV_SYMBOL_REFRESH " ", Str::GAME_ROLL_N), g.rollsLeft());
        setBtn(s_mActBtn, idle && g.canEnd());
        setBtn(s_mRollBtn, idle && g.canRoll());
        break;
    }
    }
    for (int i = 0; i < s_mDice; i++) {
        if (!s_mRolling) mSetFace(i, mDieValue(i));
        const bool tappable = idle && ((s_gameType == GameType::FARKLE && s_farkle.canHold(i)) ||
                                       (s_gameType == GameType::SCC && s_scc.canHold(i)));
        lv_obj_set_clickable(s_mDie[i], tappable);
    }
    mPublish();
}

static void showMiniResults();

// Moves the dice to their places, refreshes and handles results / end of game.
static void mAfterChange(bool animate)
{
    for (int i = 0; i < s_mDice; i++) mPlaceDie(i, animate);
    if (mFinished()) {
        s_gen++;   // Stops the web timer and pending timers of this screen
        Audio::play(Sound::Sfx::WIN);
        showMiniResults();
        return;
    }
    updateWebOverlay();
    miniRefresh();
}

static void mPendingTimer(lv_timer_t *t)
{
    const uint32_t gen = (uint32_t)(uintptr_t)lv_timer_get_user_data(t);
    if (gen != s_gen) return;
    s_mPending = false;
    mHideFlash();
    switch (s_gameType) {
    case GameType::PIG: s_pig.passTurn(); break;
    case GameType::FARKLE: s_farkle.passTurn(); break;
    default: s_scc.endTurn(); break;
    }
    for (int i = 0; i < s_mDice; i++) mSetFace(i, 0);
    mAfterChange(false);
}

static void mStartPending(uint32_t ms)
{
    s_mPending = true;
    lv_timer_t *t = lv_timer_create(mPendingTimer, ms, (void *)(uintptr_t)s_gen);
    lv_timer_set_repeat_count(t, 1);
}

// Called when the roll animation has landed: show busts / Farkles / the SCC turn result.
static void mRollLanded()
{
    Audio::play(Sound::Sfx::DIE_LAND);
    for (int i = 0; i < s_mDice; i++) {
        lv_image_set_rotation(s_mDie[i], 0);
        mSetFace(i, mDieValue(i));
        if (s_mRollMask[i]) animInt(s_mDie[i], zoomExec, s_mScale * ZOOM_LAND / ZOOM_100, s_mScale, BOUNCE_MS);
        mPlaceDie(i, true);
    }
    switch (s_gameType) {
    case GameType::PIG:
        if (s_pig.hasBusted()) {
            mShowFlash(s_pig.lostAll() ? tr(Str::G_LOST_ALL) : tr(Str::G_BUST), Theme::RED);
            lv_label_set_text(s_mHint, "");
            Rgb::effectFlash(255, 40, 30, 400);
            Audio::play(Sound::Sfx::BUST);
            mStartPending(M_BUST_MS);
        }
        break;
    case GameType::FARKLE:
        if (s_farkle.hasFarkled()) {
            mShowFlash(tr(Str::G_FARKLE), Theme::RED);
            lv_label_set_text(s_mHint, "");
            Rgb::effectFlash(255, 40, 30, 400);
            Audio::play(Sound::Sfx::BUST);
            mStartPending(M_BUST_MS);
        }
        break;
    default:
        if (s_scc.rollsLeft() == 0) {   // Turn over automatically
            if (s_scc.hasCrew()) {
                char buf[32];
                snprintf(buf, sizeof(buf), tr(Str::G_CARGO_N), s_scc.cargoScore());
                mShowFlash(buf, Theme::GREEN);
                Audio::play(Sound::Sfx::SCORE);
                Rgb::effectFlash(40, 255, 90, 300);
            } else {
                mShowFlash(tr(Str::G_NO_CARGO), Theme::RED);
                Audio::play(Sound::Sfx::ZERO);
                Rgb::effectFlash(255, 60, 40, 300);
            }
            mStartPending(M_SCC_END_MS);
        }
        break;
    }
    miniRefresh();
}

// The dice have stopped: the rolled copy becomes the game.
static void mCommitRoll()
{
    switch (s_gameType) {
    case GameType::PIG: s_pig = s_pigRolled; break;
    case GameType::FARKLE: s_farkle = s_farkleRolled; break;
    default: s_scc = s_sccRolled; break;
    }
    s_mRolling = false;
    s_mRollBits = 0;
}

static void mRollTimer(lv_timer_t *t)
{
    const uint32_t gen = (uint32_t)(uintptr_t)lv_timer_get_user_data(t);
    if (gen != s_gen) {
        lv_timer_delete(t);
        return;
    }
    const uint32_t el = lv_tick_elaps(s_mRollStart);
    if (el >= M_ROLL_MS) {
        lv_timer_delete(t);
        mCommitRoll();   // Only now are the new values known
        mRollLanded();
        return;
    }
    const float k = 1.0f - (float)el / (float)M_ROLL_MS;   // Shake fades out
    for (int i = 0; i < s_mDice; i++) {
        if (!s_mRollMask[i]) continue;
        mSetFace(i, rnd(1, 6));
        const int32_t x = miniRollX(s_mLayout, mSlotX(i) + (int32_t)(rnd(-6, 6) * k), s_mSize);
        const int32_t y = miniRollY(s_mLayout, s_gameType == GameType::PIG,
                                    mRowY() - 8 + (int32_t)(rnd(-10, 10) * k), s_mSize);
        lv_obj_set_pos(s_mDie[i], x, y);
        lv_image_set_rotation(s_mDie[i], (int32_t)(rnd(-300, 300) * k));
    }
}

static void mRoll()
{
    if (s_mRolling || s_mPending) return;
    // Which dice move: computed before the engine locks / re-throws them
    for (int i = 0; i < s_mDice; i++) {
        switch (s_gameType) {
        case GameType::PIG: s_mRollMask[i] = true; break;
        case GameType::FARKLE: s_mRollMask[i] = !s_farkle.hasRolled() || s_farkle.hotDice() || !s_farkle.held(i); break;
        default: s_mRollMask[i] = !s_scc.held(i); break;
        }
    }
    // Roll on a copy: the engine (what the screen and the web show) is untouched until the dice stop
    bool ok;
    switch (s_gameType) {
    case GameType::PIG: s_pigRolled = s_pig; ok = s_pigRolled.roll(); break;
    case GameType::FARKLE: s_farkleRolled = s_farkle; ok = s_farkleRolled.roll(); break;
    default: s_sccRolled = s_scc; ok = s_sccRolled.roll(); break;
    }
    if (!ok) return;
    s_mRollBits = 0;
    for (int i = 0; i < s_mDice; i++)
        if (s_mRollMask[i]) s_mRollBits |= (uint8_t)(1u << i);
    s_mRolling = true;
    s_mRollStart = lv_tick_get();
    Audio::play(Sound::Sfx::DICE_ROLL);
    for (int i = 0; i < s_mDice; i++) {
        if (!s_mRollMask[i]) continue;
        lv_anim_delete(s_mDie[i], xExec);
        lv_anim_delete(s_mDie[i], yExec);
        lv_obj_set_style_image_opa(s_mDie[i], LV_OPA_COVER, 0);
    }
    Rgb::effectDiceRoll(M_ROLL_MS + 100);
    lv_timer_create(mRollTimer, M_ROLL_TICK_MS, (void *)(uintptr_t)s_gen);
    miniRefresh();
}

static void mAction()   // Banka / Spara
{
    if (s_mRolling || s_mPending) return;
    bool ok = false;
    switch (s_gameType) {
    case GameType::PIG: ok = s_pig.bank(); break;
    case GameType::FARKLE: ok = s_farkle.bank(); break;
    default: ok = s_scc.endTurn(); break;
    }
    if (!ok) return;
    Rgb::effectFlash(40, 255, 90, 300);
    Audio::play(Sound::Sfx::SCORE);
    for (int i = 0; i < s_mDice; i++) mSetFace(i, 0);
    mAfterChange(false);
}

static void mToggle(int i)
{
    if (s_mRolling || s_mPending || i < 0 || i >= s_mDice) return;
    bool ok = false;
    if (s_gameType == GameType::FARKLE) ok = s_farkle.toggleHold(i);
    else if (s_gameType == GameType::SCC) ok = s_scc.toggleHold(i);
    if (!ok) return;
    mPlaceDie(i, true);
    miniRefresh();
}

static void miniWebCommand(const GameLive::Cmd &c)
{
    if (!webTurn() || c.player != curPlayer() || s_mRolling || s_mPending) return;
    switch (c.type) {
    case GameLive::CmdType::HOLD: mToggle(c.arg); break;
    case GameLive::CmdType::ROLL: mRoll(); break;
    case GameLive::CmdType::BANK:
        if (s_gameType != GameType::SCC) mAction();
        break;
    case GameLive::CmdType::END_TURN:
        if (s_gameType == GameType::SCC) mAction();
        break;
    default: break;
    }
}

static void showMini()
{
    MemTrace::mark("yatzy mini");
    s_gen++;
    cupKill();
    s_cupArea = nullptr;
    s_webBlock = s_webPanel = s_webText = s_webLocal = nullptr;
    s_mRolling = s_mPending = false;
    s_mRollBits = 0;
    s_mHintViewport = nullptr;
    s_mDice = s_gameType == GameType::PIG ? s_pig.numDice() : (s_gameType == GameType::FARKLE ? FARKLE_DICE : SCC_DICE);
    s_mSize = s_mDice == 6 ? 46 : 52;   // The two cached sprite sizes (shared with Yatzy)
    s_mScale = s_mDice <= 2 ? ZOOM_100 * 3 / 2 : ZOOM_100;   // Pig: bigger dice
    s_mLayout = miniLayout();
    s_faces = facesFor(s_mSize);
    if (!s_faces) ESP_LOGE("games", "die sprites: out of PSRAM");

    lv_obj_t *scr = Theme::screen();
    lv_obj_t *h = Theme::header(scr, "", false);
    lv_obj_delete(lv_obj_get_child(h, 0));
    s_playerLabel = Theme::label(h, "", &my_font_24, Theme::ACCENT);
    lv_label_set_long_mode(s_playerLabel, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_width(s_playerLabel,
                     s_mLayout.w - (160 + Theme::batteryStatusWidth()) * s_mLayout.scale / 100 - Theme::backContentX());
    lv_obj_align(s_playerLabel, LV_ALIGN_LEFT_MID, Theme::backContentX(), 0);
    addGameBack(h, lv_obj_get_height(h));
    s_roundLabel = Theme::label(h, "", &my_font_14, Theme::MUTED);
    lv_obj_align(s_roundLabel, LV_ALIGN_RIGHT_MID,
                 (-62 - Theme::batteryStatusWidth() - 4) * s_mLayout.scale / 100, 0);
    lv_obj_t *menu = Theme::button(h, LV_SYMBOL_LIST, 48 * s_mLayout.scale / 100,
                                   34 * s_mLayout.scale / 100, Theme::LINE);
    lv_obj_align(menu, LV_ALIGN_RIGHT_MID,
                 (-6 - Theme::batteryStatusWidth() - 4) * s_mLayout.scale / 100, 0);
    lv_obj_add_event_cb(menu, onMenu, LV_EVENT_CLICKED, nullptr);

    // Scoreboard: one column up to 4 players, two columns above
    lv_obj_t *board = plainBox(scr, s_mLayout.boardX, s_mLayout.boardY,
                               s_mLayout.boardW, s_mLayout.boardH);
    lv_obj_set_style_radius(board, 12, 0);
    lv_obj_set_style_bg_color(board, Theme::c(Theme::PANEL), 0);
    lv_obj_set_style_bg_opa(board, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(board, 1, 0);
    lv_obj_set_style_border_color(board, Theme::c(Theme::LINE), 0);
    const int n = mPlayers();
    const bool two = n > 4;
    for (int p = 0; p < n; p++) {
        const int32_t x = miniBoardNameX(s_mLayout, two, p);
        const int32_t y = miniBoardRowY(s_mLayout, p);
        s_mName[p] = Theme::label(board, s_names[p], &my_font_18);
        lv_label_set_long_mode(s_mName[p], LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_width(s_mName[p], miniBoardNameW(s_mLayout, two));
        lv_obj_set_pos(s_mName[p], x, y);
        s_mTotal[p] = Theme::label(board, "0", &my_font_18);
        lv_obj_set_width(s_mTotal[p], 56 * s_mLayout.scale / 100);
        lv_obj_set_style_text_align(s_mTotal[p], LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_set_pos(s_mTotal[p], miniBoardTotalX(s_mLayout, two, p), y);
    }

    // Felt + nest
    lv_obj_t *felt = plainBox(scr, s_mLayout.feltX, s_mLayout.feltY,
                              s_mLayout.feltW, s_mLayout.feltH);
    lv_obj_set_style_radius(felt, 14, 0);
    lv_obj_set_style_bg_color(felt, Theme::c(0x123A3F), 0);
    lv_obj_set_style_bg_grad_color(felt, Theme::c(0x0E2730), 0);
    lv_obj_set_style_bg_grad_dir(felt, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_bg_opa(felt, LV_OPA_COVER, 0);
    if (s_gameType != GameType::PIG) {
        lv_obj_t *nest = plainBox(scr, s_mLayout.feltX + s_mLayout.buttonX, s_mLayout.nestBoxY,
                                  s_mLayout.feltW - 2 * s_mLayout.buttonX, s_mLayout.nestBoxH);
        lv_obj_set_style_radius(nest, 12, 0);
        lv_obj_set_style_bg_color(nest, Theme::c(0x000000), 0);
        lv_obj_set_style_bg_opa(nest, LV_OPA_30, 0);
        lv_obj_set_style_border_width(nest, 1, 0);
        lv_obj_set_style_border_color(nest, Theme::c(0x6B5418), 0);
        lv_obj_set_style_border_opa(nest, LV_OPA_70, 0);
    }

    // Info area
    if (s_gameType == GameType::SCC) {
        static const Str CHIP[3] = {Str::G_SHIP, Str::G_CAPTAIN, Str::G_CREW};
        static const char *FACE[3] = {"6 ", "5 ", "4 "};
        for (int k = 0; k < 3; k++) {
            s_mChip[k] = plainBox(scr, s_mLayout.chipX + k * (s_mLayout.chipW + s_mLayout.chipGap),
                                  s_mLayout.infoY, s_mLayout.chipW, 30 * s_mLayout.scale / 100);
            lv_obj_set_style_radius(s_mChip[k], 15, 0);
            lv_obj_set_style_bg_opa(s_mChip[k], LV_OPA_COVER, 0);
            lv_obj_set_style_border_width(s_mChip[k], 1, 0);
            lv_obj_t *l = Theme::label(s_mChip[k], trp(FACE[k], CHIP[k]), &my_font_14);
            lv_obj_center(l);
        }
        s_mBig = Theme::label(scr, "", &my_font_24, Theme::GOLD);
        lv_obj_set_pos(s_mBig, 12 * s_mLayout.scale / 100,
                       s_mLayout.infoY + 38 * s_mLayout.scale / 100);
        s_mSub = nullptr;
        s_mHintViewport = plainBox(scr, s_mLayout.hintX, s_mLayout.hintY,
                                   s_mLayout.hintW, s_mLayout.hintH);
        lv_obj_set_scrollable(s_mHintViewport, true);
        lv_obj_set_clickable(s_mHintViewport, true);
        lv_obj_set_scroll_dir(s_mHintViewport, LV_DIR_VER);
        lv_obj_set_scrollbar_mode(s_mHintViewport, LV_SCROLLBAR_MODE_AUTO);
        lv_obj_set_scroll_chain(s_mHintViewport, false);
        s_mHint = Theme::label(s_mHintViewport, "", &my_font_14, Theme::MUTED);
        lv_obj_set_width(s_mHint, LV_PCT(100));
        lv_label_set_long_mode(s_mHint, LV_LABEL_LONG_MODE_WRAP);
        lv_obj_set_style_text_align(s_mHint, LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_align(s_mHint, LV_ALIGN_TOP_RIGHT, 0, 0);
    } else {
        s_mBig = Theme::label(scr, "", &my_font_36, Theme::GOLD);
        lv_obj_set_pos(s_mBig, 12 * s_mLayout.scale / 100,
                       s_mLayout.infoY - 2 * s_mLayout.scale / 100);
        s_mSub = Theme::label(scr, "", &my_font_18, Theme::TEAL);
        lv_obj_align(s_mSub, LV_ALIGN_TOP_RIGHT, -12 * s_mLayout.scale / 100,
                     s_mLayout.infoY + 10 * s_mLayout.scale / 100);
        s_mHint = Theme::label(scr, "", &my_font_14, Theme::MUTED);
        lv_label_set_long_mode(s_mHint, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_width(s_mHint, s_mLayout.w - 24 * s_mLayout.scale / 100);
        lv_obj_set_pos(s_mHint, 12 * s_mLayout.scale / 100,
                       s_mLayout.infoY + 50 * s_mLayout.scale / 100);
    }

    // Buttons: Banka (green) / Spara (blue) + Kasta
    const bool scc = s_gameType == GameType::SCC;
    s_mActBtn = Theme::button(scr, "", s_mLayout.actW, s_mLayout.buttonH, scc ? Theme::BLUE : Theme::GREEN, true);
    lv_obj_set_pos(s_mActBtn, s_mLayout.buttonX, s_mLayout.buttonY);
    s_mActLabel = lv_obj_get_child(s_mActBtn, 0);
    lv_obj_add_event_cb(s_mActBtn, [](lv_event_t *) { mAction(); }, LV_EVENT_CLICKED, nullptr);
    s_mRollBtn = Theme::button(scr, trp(LV_SYMBOL_REFRESH " ", Str::GAME_ROLL), s_mLayout.rollW, s_mLayout.buttonH,
                               scc ? Theme::ACCENT : Theme::BLUE, true);
    lv_obj_set_pos(s_mRollBtn, s_mLayout.rollX, s_mLayout.buttonY);
    s_mRollLabel = lv_obj_get_child(s_mRollBtn, 0);
    lv_obj_add_event_cb(s_mRollBtn, [](lv_event_t *) { mRoll(); }, LV_EVENT_CLICKED, nullptr);

    // Dice
    for (int i = 0; i < s_mDice; i++) {
        s_mDie[i] = lv_image_create(scr);
        s_mFace[i] = -1;
        mSetFace(i, 0);
        lv_obj_set_size(s_mDie[i], s_mSize, s_mSize);
        lv_image_set_pivot(s_mDie[i], s_mSize / 2, s_mSize / 2);
        lv_image_set_scale(s_mDie[i], (uint32_t)s_mScale);
        lv_obj_set_ext_click_area(s_mDie[i], miniHitInset(s_mLayout, s_mDice, s_mSize, s_mScale * 100 / ZOOM_100));
        lv_obj_add_event_cb(s_mDie[i], [](lv_event_t *e) { mToggle((int)(intptr_t)lv_event_get_user_data(e)); },
                            LV_EVENT_CLICKED, (void *)(intptr_t)i);
        mPlaceDie(i, false);
    }

    // Bust / Farkle / cargo flash (over the felt)
    s_mFlash = plainBox(scr, s_mLayout.flashX, s_mLayout.flashY,
                        s_mLayout.flashW, s_mLayout.flashH);
    lv_obj_set_style_radius(s_mFlash, 16, 0);
    lv_obj_set_style_bg_color(s_mFlash, Theme::c(Theme::PANEL_RAISED), 0);
    lv_obj_set_style_bg_opa(s_mFlash, 230, 0);
    lv_obj_set_style_border_width(s_mFlash, 3, 0);
    lv_obj_set_style_shadow_width(s_mFlash, 20, 0);
    lv_obj_set_style_shadow_color(s_mFlash, Theme::c(0x000000), 0);
    lv_obj_set_style_shadow_opa(s_mFlash, LV_OPA_60, 0);
    s_mFlashText = Theme::label(s_mFlash, "", &my_font_24);
    lv_obj_set_width(s_mFlashText, s_mLayout.flashW - 20 * s_mLayout.scale / 100);
    lv_obj_set_style_text_align(s_mFlashText, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(s_mFlashText, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_center(s_mFlashText);
    lv_obj_set_hidden(s_mFlash, true);

    buildWebOverlay(scr);
    Theme::loadScreen(scr);
    updateWebOverlay();
    miniRefresh();
}

static void showMiniResults()
{
    s_mRollBtn = nullptr;   // miniRefresh() is a no-op from here on
    lv_obj_t *scr = Theme::screen();
    Theme::header(scr, tr(Str::RES_TITLE), false);
    const ResultLayout layout = resultLayout();
    lv_obj_t *var = Theme::label(scr, gameTitle(), &my_font_14, Theme::TEAL);
    lv_label_set_long_mode(var, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_width(var, layout.variantW);
    lv_obj_set_style_text_align(var, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(var, LV_ALIGN_TOP_RIGHT,
                 -12 * layout.scale / 100 - Theme::batteryStatusWidth() - UiMetrics::marginSmall(),
                 14 * layout.scale / 100);

    int order[YATZY_MAX_PLAYERS], places[YATZY_MAX_PLAYERS];
    int n;
    switch (s_gameType) {
    case GameType::PIG: n = s_pig.ranking(order, places); break;
    case GameType::FARKLE: n = s_farkle.ranking(order, places); break;
    default: n = s_scc.ranking(order, places); break;
    }
    lv_obj_t *card = Theme::card(scr, layout.cardW, layout.cardH);
    lv_obj_set_pos(card, layout.cardX, layout.cardY);
    lv_obj_set_scrollable(card, true);
    lv_obj_set_scroll_dir(card, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(card, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_scroll_chain(card, false);
    static const uint32_t MEDAL[3] = {Theme::GOLD, 0xC9D3DE, 0xD08A4A};
    for (int i = 0; i < n; i++) {
        int32_t y = i * layout.rowH;
        lv_obj_t *badge = lv_obj_create(card);
        lv_obj_remove_style_all(badge);
        lv_obj_set_size(badge, layout.badgeSize, layout.badgeSize);
        lv_obj_set_pos(badge, 0, y);
        lv_obj_set_style_radius(badge, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(badge, Theme::c(places[i] <= 3 ? MEDAL[places[i] - 1] : Theme::PANEL_RAISED), 0);
        lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, 0);
        char num[6];
        snprintf(num, sizeof(num), "%d", places[i]);
        lv_obj_t *nl = Theme::label(badge, num, &my_font_18, places[i] <= 3 ? Theme::BG : Theme::TEXT);
        lv_obj_center(nl);
        lv_obj_t *name = Theme::label(card, s_names[order[i]], &my_font_18, places[i] == 1 ? Theme::GOLD : Theme::TEXT);
        lv_label_set_long_mode(name, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_width(name, layout.nameW);
        lv_obj_set_pos(name, layout.nameX, y + 5 * layout.scale / 100);
        char pts[12];
        snprintf(pts, sizeof(pts), "%d", mTotal(order[i]));
        lv_obj_t *pl = Theme::label(card, pts, &my_font_24);
        lv_obj_set_width(pl, layout.scoreW);
        lv_obj_set_style_text_align(pl, LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_align(pl, LV_ALIGN_TOP_RIGHT, 0, y + 2);
    }

    lv_obj_t *again = Theme::button(scr, trp(LV_SYMBOL_REFRESH " ", Str::RES_AGAIN),
                                    layout.buttonW, layout.buttonH, Theme::ACCENT, true);
    lv_obj_set_pos(again, layout.againX, layout.buttonY);
    lv_obj_add_event_cb(again, [](lv_event_t *) {
        switch (s_gameType) {
        case GameType::PIG: s_pig.start(); break;
        case GameType::FARKLE: s_farkle.start(); break;
        default: s_scc.start(); break;
        }
        showMini();
    }, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *menu = Theme::button(scr, trp(LV_SYMBOL_HOME " ", Str::RES_MENU),
                                   layout.buttonW, layout.buttonH, Theme::MUTED);
    lv_obj_set_pos(menu, layout.buttonX, layout.buttonY);
    lv_obj_add_event_cb(menu, [](lv_event_t *) { showMenu(); }, LV_EVENT_CLICKED, nullptr);

    Rgb::effectFlash(255, 200, 60, 1200);
    mPublish();   // Final scores stay on the live page
    Theme::loadScreen(scr);
}

}  // namespace UiYatzy
