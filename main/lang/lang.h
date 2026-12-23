// lang.h - user interface strings (i18n) for the on-device UI and the web API messages.
//
// Usage:   lv_label_set_text(l, tr(Str::BTN_SAVE));
//          trp(LV_SYMBOL_SAVE " ", Str::BTN_SAVE)   -> prefix + text (LVGL symbols, icons)
//
// Every visible string has an ID in LANG_STR_IDS below; each language is a table of
// {Str::ID, "text"} pairs in its own file (lang_sv.cpp, lang_en.cpp, ...). Missing entries fall
// back to Swedish (the base language, always complete), so a partial translation still works.
// Pure C++ (no ESP-IDF): the language code is persisted by AppConfig (NVS key "lang") and the
// module is host-tested by tests/test_lang.cpp.
//
// Contributing a new language (e.g. German, code "de"):
//   1. Copy main/lang/lang_en.cpp to main/lang/lang_de.cpp (English is the easiest template).
//   2. Rename LANG_EN / DEF_EN to LANG_DE / DEF_DE, set the code "de" and the native name
//      "Deutsch", and translate the strings. Keep printf placeholders (%s, %d, %u, %lu, %04u)
//      in the same order and keep "\n" line breaks - the test checks the placeholders.
//      The fonts cover ASCII + Latin-1 (U+00A0-U+00FF) and a few symbols: no emoji, use "...".
//   3. Add `extern const LangDef DEF_DE;` and `&DEF_DE` to the LANGS table in lang.cpp.
//   4. Add "lang/lang_de.cpp" to main/CMakeLists.txt and to the test_lang build line.
//   5. Run tests/test_lang (see README) and open a pull request.
// New strings: add the ID to LANG_STR_IDS and a line to EVERY language file (at least lang_sv).
#pragma once

#include <stddef.h>
#include <stdint.h>

// clang-format off
#define LANG_STR_IDS(X) \
    X(SUDOKU_TITLE) \
    X(SUDOKU_SUBTITLE) \
    X(SUDOKU_EASY) \
    X(SUDOKU_MEDIUM) \
    X(SUDOKU_HARD) \
    X(SUDOKU_EXTREME) \
    X(SUDOKU_VARIANT) \
    X(SUDOKU_VARIANT_CLASSIC) \
    X(SUDOKU_VARIANT_X) \
    X(SUDOKU_VARIANT_HYPER) \
    X(SUDOKU_VARIANT_ANTIKNIGHT) \
    X(SUDOKU_RULE_X) \
    X(SUDOKU_RULE_HYPER) \
    X(SUDOKU_RULE_ANTIKNIGHT) \
    X(SUDOKU_HINT) \
    X(SUDOKU_NOTES) \
    X(SUDOKU_ERASE) \
    X(SUDOKU_PAUSED) \
    X(SUDOKU_CHEER_1) \
    X(SUDOKU_CHEER_2) \
    X(SUDOKU_CHEER_3) \
    X(SUDOKU_CHEER_4) \
    X(SUDOKU_CHEER_5) \
    X(SUDOKU_CHEER_6) \
    X(SUDOKU_COMPLETE) \
    X(SUDOKU_NEXT_PROMPT) \
    X(SUDOKU_NEXT) \
    X(SUDOKU_RESUME) \
    X(SUDOKU_PROGRESS) \
    X(SUDOKU_SD_SCANNING) \
    X(SUDOKU_RESET_PROGRESS) \
    X(SUDOKU_RESET_CONFIRM) \
    X(SUDOKU_RESET_FAILED) \
    X(SUDOKU_MODE_DIGIT) \
    X(SUDOKU_MODE_NOTES) \
    X(SUDOKU_MODE_CHECK) \
    X(SUDOKU_MODE_ERASE) \
    X(SUDOKU_MODE_PAUSE) \
    X(SUDOKU_MODE_UNDO) \
    X(SUDOKU_MODE_REDO) \
    X(SUDOKU_SAVE_FAILED) \
    X(TOUCH_TEST_TITLE) \
    X(TOUCH_TEST_BOARD) \
    X(TOUCH_TEST_KEYS) \
    X(TOUCH_TEST_INSTRUCTION) \
    X(TOUCH_TEST_PROGRESS) \
    X(TOUCH_TEST_KEY_PROMPT) \
    X(TOUCH_TEST_MISS_PROMPT) \
    X(TOUCH_TEST_KEEP) \
    X(TOUCH_TEST_RETRY) \
    X(TOUCH_TEST_UNDO) \
    X(TOUCH_TEST_DISCARD) \
    X(TOUCH_TEST_DISCARD_CONFIRM) \
    X(TOUCH_TEST_RESULT) \
    X(TOUCH_TEST_ZONE_FMT) \
    X(TOUCH_TEST_NO_ZONE) \
    X(TOUCH_TEST_ZONE_INSUFFICIENT) \
    X(TOUCH_TEST_KEY_RESULT) \
    X(TOUCH_TEST_AGAIN) \
    X(TOUCH_TEST_SAVE) \
    X(TOUCH_TEST_DONE) \
    X(TOUCH_TEST_UNREGISTERED) \
    X(TOUCH_TEST_COUNTS) \
    X(TOUCH_TEST_CLOUD_HINT) \
    X(TOUCH_TEST_SCREEN) \
    X(TOUCH_TEST_CONTINUE) \
    X(TOUCH_TEST_MEMORY_FAILED) \
    X(TOUCH_TEST_SAVE_OK) \
    X(TOUCH_TEST_SAVE_FAILED) \
    X(SUDOKU_REPLACE) \
    X(SUDOKU_REPLACE_VALUE) \
    X(SUDOKU_CONFIRM_REPLACE) \
    X(SUDOKU_NEW) \
    X(MENU_PASTIMES) \
    X(BTN_CANCEL) \
    X(BTN_SAVE) \
    X(BTN_BACK) \
    X(SCREEN_TIMEOUT) \
    X(SET_TEXT_SIZE) \
    X(SET_SCREEN_ZOOM) \
    X(SET_SCREEN_ZOOM_OPTIONS) \
    X(SET_SCREEN_ZOOM_HELP) \
    X(SET_TEXT_SIZE_OPTIONS) \
    X(SCREEN_TIMEOUT_OPTIONS) \
    X(SCREEN_SLEEP_NOW) \
    X(SCREEN_SLEEP_HELP) \
    X(SCREEN_ECO) \
    X(SET_REBOOT) \
    X(SET_REBOOT_Q) \
    X(SET_REBOOT_BUSY) \
    X(SET_REBOOT_FAILED) \
    X(POWER_HISTORY) \
    X(FW_UPDATE_AUTO) \
    X(FW_INT_MANUAL) \
    X(FW_INT_DAILY) \
    X(FW_INT_WEEKLY) \
    X(FW_INT_MONTHLY) \
    X(FW_UPDATE_TITLE) \
    X(FW_UPDATE_PROMPT) \
    X(FW_UPDATE_INSTALL) \
    X(FW_UPDATE_LATER) \
    X(FW_CHECK_NOW) \
    X(WAIT_CHECKING) \
    X(WAIT_SD) \
    X(WAIT_UPDATE) \
    X(FW_CHECKING) \
    X(FW_UP_TO_DATE) \
    X(FW_CHECK_FAILED) \
    X(HITORI_TITLE) \
    X(HITORI_SUBTITLE) \
    X(HITORI_RULES) \
    X(HITORI_LEVEL_1) \
    X(HITORI_LEVEL_2) \
    X(HITORI_LEVEL_3) \
    X(HITORI_LEVEL_4) \
    X(SOLITAIRE_TITLE) \
    X(SOLITAIRE_SUBTITLE) \
    X(SOLITAIRE_RULES) \
    X(SOLITAIRE_RESUME) \
    X(SOLITAIRE_NEW) \
    X(COLORSORT_TITLE) \
    X(CHIPS_TITLE) \
    X(CHIPS_SUBTITLE) \
    X(CHIPS_NO_FILE) \
    X(CHIPS_PICK) \
    X(CHIPS_RESUME) \
    X(CHIPS_STATUS) \
    X(CHIPS_NEXT) \
    X(CHIPS_RETRY) \
    X(CHIPS_MUSIC_ON) \
    X(CHIPS_MUSIC_OFF) \
    X(CHIPS_CHEAT_ON) \
    X(CHIPS_CHEAT_OFF) \
    X(CHIPS_WOULD_DIE) \
    X(CHIPS_LEVELS) \
    X(CHIPS_PASSWORD) \
    X(CHIPS_BAD_PASSWORD) \
    X(LOOM_TITLE) \
    X(LOOM_SUBTITLE) \
    X(LOOM_NO_DATA) \
    X(LOOM_MENU) \
    X(LOOM_NOTEBOOK) \
    X(LOOM_SAVE_LAST) \
    X(LOOM_NEED_NOTES) \
    X(LOOM_VOLUME) \
    X(LOOM_VOLUME_NOTE) \
    X(HINT_MENU) \
    X(HINT_ROOM) \
    X(HINT_NONE) \
    X(HINT_NEXT) \
    X(BOOT_GAME_MODE) \
    X(LOOM_NAME_HINT) \
    X(DOTT_TITLE) \
    X(DOTT_SUBTITLE) \
    X(DOTT_NO_DATA) \
    X(MI1_TITLE) \
    X(MI1_SUBTITLE) \
    X(MI1_NO_DATA) \
    X(MI2_TITLE) \
    X(MI2_SUBTITLE) \
    X(MI2_NO_DATA) \
    X(ZAK_TITLE) \
    X(ZAK_SUBTITLE) \
    X(ZAK_NO_DATA) \
    X(SQ1_TITLE) \
    X(SQ1_SUBTITLE) \
    X(SQ1_NO_DATA) \
    X(SQ2_TITLE) \
    X(SQ2_NO_DATA) \
    X(PQ1_TITLE) \
    X(PQ1_NO_DATA) \
    X(PQ2_TITLE) \
    X(PQ2_NO_DATA) \
    X(SQ3_TITLE) \
    X(SQ3_NO_DATA) \
  X(LB1_TITLE) \
  X(LB1_NO_DATA) \
  X(LB2_TITLE) \
  X(LB2_NO_DATA) \
  X(DRB_TITLE) \
  X(DRB_NO_DATA) \
  X(MH1_TITLE) \
  X(MH1_NO_DATA) \
  X(MH2_TITLE) \
  X(MH2_NO_DATA) \
  X(PQ3_TITLE) \
  X(PQ3_NO_DATA) \
  X(GR_TITLE) \
  X(GR_NO_DATA) \
  X(SQ5_TITLE) \
  X(SQ5_NO_DATA) \
  X(SQ4_TITLE) \
  X(SQ4_NO_DATA) \
  X(SQ1VGA_TITLE) \
  X(SQ1VGA_NO_DATA) \
    X(AGI_TYPE) \
    X(INDY3_TITLE) \
    X(INDY3_SUBTITLE) \
    X(INDY3_NO_DATA) \
    X(INDY4_TITLE) \
    X(INDY4_SUBTITLE) \
    X(INDY4_NO_DATA) \
    X(SKY_TITLE) \
    X(SKY_SUBTITLE) \
    X(SKY_NO_DATA) \
    X(SKY_LOAD_FAIL) \
    X(SKY_ENDED) \
    X(SKY_SKIP_LINE) \
    X(SKY_FAST) \
    X(SKY_PAUSE) \
    X(SKY_SAVE) \
    X(SKY_LOAD) \
    X(SKY_SLOT) \
    X(SKY_EMPTY) \
    X(SKY_AUTOSAVE) \
    X(SKY_NEW_GAME) \
    X(SKY_SAVED) \
    X(SKY_LOADED) \
    X(SKY_SAVE_FAIL) \
    X(SKY_LOAD_ERR) \
    X(SKY_NOT_NOW) \
    X(SKY_SETTINGS) \
    X(SKY_SFX_VOL) \
    X(SKY_SPEECH_VOL) \
    X(SKY_MUSIC_VOL) \
    X(SKY_INVENTORY) \
    X(SKY_SUBTITLES) \
    X(UPDATE_MODE_BTN) \
    X(UPDATE_MODE_TITLE) \
    X(UPDATE_MODE_INFO) \
    X(UPDATE_MODE_STATUS) \
    X(UPDATE_MODE_EXIT) \
    X(BLE_SCAN_BTN) \
    X(BLE_SCAN_RUNNING) \
    X(BLE_SCAN_FAIL) \
    X(BLE_SCAN_NONE) \
    X(BLE_PAIR) \
    X(BLE_PAIRING) \
    X(BLE_PASSKEY) \
    X(BLE_PAIR_OK) \
    X(BLE_PAIR_FAIL) \
    X(BLE_TEST) \
    X(BLE_MOUSE_TEST) \
    X(BLE_MOUSE_TAG) \
    X(BLE_MANAGE_BTN) \
    X(BLE_MANAGE_NONE) \
    X(BLE_FORGET) \
    X(BLE_KEYBOARD) \
    X(BLE_MOUSE) \
    X(TIM_TITLE) \
    X(TIM_SUBTITLE) \
    X(TIM_NO_DATA) \
    X(KEEN1_TITLE) \
    X(KEEN2_TITLE) \
    X(KEEN3_TITLE) \
    X(KEEN_SUBTITLE) \
    X(KEEN_NO_DATA) \
    X(KEEN_JUMP) \
    X(KEEN_POGO) \
    X(KEEN_MENU) \
    X(KEEN_FIRE) \
    X(KEEN_ENDED) \
    X(CHIPS_LEVEL_ROW) \
    X(CHIPS_BEST) \
    X(CHIPS_SCORE) \
    X(COLORSORT_SUBTITLE) \
    X(COLORSORT_RULES) \
    X(COLORSORT_RESUME) \
    X(COLORSORT_RESTART) \
    X(COLORSORT_NEW) \
    X(COLORSORT_NEXT) \
    X(COLORSORT_WON) \
    X(COLORSORT_STUCK) \
    X(COLORSORT_REPLACE) \
    X(COLORSORT_LEVEL_1) \
    X(COLORSORT_LEVEL_2) \
    X(COLORSORT_LEVEL_3) \
    X(COLORSORT_LEVEL_4) \
    X(COLORSORT_LEVEL_5) \
    X(COLORSORT_LEVEL_6) \
    X(COLORSORT_LEVEL_7) \
    X(COLORSORT_LEVEL_8) \
    X(COLORSORT_LEVEL_9) \
    X(COLORSORT_LEVEL_10) \
    X(COLORSORT_TRAINING_ON) \
    X(COLORSORT_TRAINING_OFF) \
    X(COLORSORT_TRAINING_SHORT) \
    X(COLORSORT_BUY_ASK) \
    X(COLORSORT_BUY_NEED) \
    X(COLORSORT_BUY_MAX) \
    X(COLORSORT_BUY) \
    X(COLORSORT_PLAYER_INFO) \
    X(COLORSORT_LEVEL_LOCKED) \
    X(COLORSORT_WON_POINTS) \
    X(COLORSORT_DEAD) \
    X(COLORSORT_DEAD_NEW) \
    X(COLORSORT_UNDO) \
    X(STATS_BUTTON) \
    X(STATS_TITLE) \
    X(STATS_PLAYER) \
    X(STATS_NONE) \
    X(STATS_GUEST) \
    X(STATS_ROW1) \
    X(STATS_ROW2) \
    X(SOLITAIRE_REPLACE) \
    X(SOLITAIRE_WON) \
    X(SOLITAIRE_AUTO_ASK) \
    X(SOLITAIRE_AUTO_FAIL) \
    X(SOLITAIRE_AUTO_YES) \
    X(SOLITAIRE_AUTO_NO) \
    X(SOLITAIRE_DRAW_1) \
    X(SOLITAIRE_DRAW_3) \
    X(SOLITAIRE_STYLE_CLASSIC) \
    X(SOLITAIRE_STYLE_SIMPLE) \
    X(COLORSORT_PATTERNS_ON) \
    X(COLORSORT_PATTERNS_OFF) \
    X(COLORSORT_PATTERNS_STRIPES) \
    X(SOLITAIRE_SIDE_RIGHT) \
    X(SOLITAIRE_SIDE_LEFT) \
    X(SET_MENU_ANIMATIONS) \
    X(SET_TIME_ZONE) \
    X(SET_TIME_ZONE_SAVED) \
    X(SET_SAVE_FAILED) \
    X(POWER_OFF_CANCELLED) \
    X(POWER_OFF_FAILED) \
    X(BOOT_I2C) \
    X(BOOT_CLOCK) \
    X(BOOT_STORAGE) \
    X(BOOT_WEB) \
    X(BOOT_WAITING) \
    X(BOOT_STARTING) \
    X(BOOT_TESTING) \
    X(BOOT_FAIL) \
    X(BOOT_SKIPPED) \
    X(WDAY_SUN) \
    X(WDAY_MON) \
    X(WDAY_TUE) \
    X(WDAY_WED) \
    X(WDAY_THU) \
    X(WDAY_FRI) \
    X(WDAY_SAT) \
    X(MON_JAN) \
    X(MON_FEB) \
    X(MON_MAR) \
    X(MON_APR) \
    X(MON_MAY) \
    X(MON_JUN) \
    X(MON_JUL) \
    X(MON_AUG) \
    X(MON_SEP) \
    X(MON_OCT) \
    X(MON_NOV) \
    X(MON_DEC) \
    X(CLOCK_TITLE) \
    X(CLOCK_INFO) \
    X(CLOCK_DATE) \
    X(CLOCK_TIME) \
    X(OTA_TITLE) \
    X(OTA_DONT_POWER_OFF) \
    X(OTA_DONE) \
    X(OTA_RESTARTING) \
    X(OTA_FAILED) \
    X(OTA_KEPT) \
    X(SET_NET_INFO_CONNECTED) \
    X(SET_NET_INFO) \
    X(SET_TOUCH_INFO) \
    X(SET_MISSING) \
    X(SET_TITLE) \
    X(SET_ADMIN) \
    X(SET_ADMIN_PIN_INFO) \
    X(STATUS_POWER_ON) \
    X(STATUS_POWER_OFF) \
    X(SET_LANGUAGE) \
    X(SET_BRIGHTNESS) \
    X(SET_RGB_LED) \
    X(SET_LED_BRIGHTNESS) \
    X(SET_ROLL_ANIM) \
    X(SET_DEFAULT_VARIANT) \
    X(SET_MAXI_SAVED) \
    X(SET_THROW_MODE) \
    X(SET_ADV_FONT) \
    X(SET_THROW_CUP) \
    X(SET_THROW_BUTTON) \
    X(SET_CLOCK) \
    X(SET_BATTERY) \
    X(BATTERY_HELP) \
    X(BATTERY_PMIC_HELP) \
    X(BATTERY_PMIC_FAILED) \
    X(BATTERY_PMIC_INFO_FMT) \
    X(BATTERY_ABSENT) \
    X(BATTERY_UNSUPPORTED) \
    X(BATTERY_ADC_FAILED) \
    X(BATTERY_WAIT) \
    X(BATTERY_ADC_CAL_MISSING) \
    X(BATTERY_RAW_FMT) \
    X(BATTERY_ADC_MV_FMT) \
    X(BATTERY_VOLTAGE_FMT) \
    X(BATTERY_UNKNOWN) \
    X(BATTERY_CALIBRATE) \
    X(BATTERY_RESET) \
    X(BATTERY_ENTER_MV) \
    X(BATTERY_CALIBRATION_FAILED) \
    X(BATTERY_SAVE_FAILED) \
    X(SET_NETWORK) \
    X(SET_CHANGE_WIFI) \
    X(VAR_YATZY) \
    X(VAR_MAXI) \
    X(VAR_YATZY_ORDER) \
    X(VAR_MAXI_ORDER) \
    X(WIFI_CONNECTING_TO_FMT) \
    X(WIFI_SEARCHING_SAVED) \
    X(WIFI_NOT_CONNECTED_FORGET) \
    X(WIFI_NOT_CONNECTED) \
    X(WIFI_FORGET_Q) \
    X(WIFI_SAVED_NETWORK) \
    X(WIFI_FORGET) \
    X(WIFI_NONE_FOUND) \
    X(WIFI_OPEN) \
    X(WIFI_SCANNING) \
    X(WIFI_SCAN_FAILED) \
    X(WIFI_CHOOSE) \
    X(WIFI_REFRESH) \
    X(WIFI_ENTER_PASSWORD) \
    X(WIFI_MIN8) \
    X(WIFI_HEX64) \
    X(WIFI_MAX63) \
    X(WIFI_PASSWORD_FOR) \
    X(WIFI_SAVED_FILLED) \
    X(WIFI_CONNECTED) \
    X(WIFI_CONNECT_FAILED) \
    X(BTN_CONTINUE) \
    X(WIFI_SAVED_NETWORK_DOTS) \
    X(WIFI_SEARCHING) \
    X(WIFI_UNKNOWN_ERROR) \
    X(WIFI_CONNECTING_TO) \
    X(WIFI_INVALID) \
    X(WIFI_AUTO_CONNECT) \
    X(CAT_ONES) \
    X(CAT_TWOS) \
    X(CAT_THREES) \
    X(CAT_FOURS) \
    X(CAT_FIVES) \
    X(CAT_SIXES) \
    X(CAT_ONE_PAIR) \
    X(CAT_TWO_PAIRS) \
    X(CAT_THREE_PAIRS) \
    X(CAT_THREE_KIND) \
    X(CAT_FOUR_KIND) \
    X(CAT_FIVE_KIND) \
    X(CAT_SMALL_STRAIGHT) \
    X(CAT_LARGE_STRAIGHT) \
    X(CAT_FULL_STRAIGHT) \
    X(CAT_FULL_HOUSE) \
    X(CAT_VILLA) \
    X(CAT_TOWER) \
    X(CAT_CHANCE) \
    X(CAT_YATZY) \
    X(CAT_MAXI_YATZY) \
    X(PERR_INVALID) \
    X(PERR_DUPLICATE) \
    X(PERR_FULL) \
    X(PERR_NOT_FOUND) \
    X(PERR_BAD_PIN) \
    X(MENU_CHOOSE_GAME) \
    X(MENU_DICE_GAMES) \
    X(MENU_ADVENTURES) \
    X(MENU_SETTINGS_GAME) \
    X(MENU_SETTINGS_PLAYERS) \
    X(MENU_SETTINGS_USER) \
    X(MENU_SETTINGS_ADMIN) \
    X(MENU_SETTINGS_GAME_DESC) \
    X(SETTINGS_APPLIES_GUEST) \
    X(SETTINGS_APPLIES_PLAYER) \
    X(MENU_SETTINGS_PLAYERS_DESC) \
    X(MENU_SETTINGS_USER_DESC) \
    X(MENU_SETTINGS_ADMIN_DESC) \
    X(MENU_NO_RESULTS) \
    X(MULTI_TITLE) \
    X(MULTI_HINT) \
    X(MULTI_SEARCHING) \
    X(MULTI_NO_GAMES) \
    X(MULTI_WIFI_REQUIRED) \
    X(MULTI_NOT_READY) \
    X(MULTI_REFRESH) \
    X(MULTI_HOST_FMT) \
    X(MULTI_SEATS_FMT) \
    X(MULTI_JOIN_SEAT_FMT) \
    X(MULTI_PIN_TITLE_FMT) \
    X(MULTI_PIN_INFO) \
    X(MULTI_REMOTE_TITLE) \
    X(MULTI_REMOTE_START_FAILED) \
    X(MULTI_REMOTE_CONNECTING) \
    X(MULTI_REMOTE_DISCONNECTED) \
    X(MULTI_REMOTE_TURN_FMT) \
    X(MULTI_REMOTE_WAIT_FMT) \
    X(MULTI_REMOTE_ROUND_FMT) \
    X(MULTI_REMOTE_FINISHED) \
    X(MULTI_REMOTE_SCORECARD) \
    X(MULTI_REMOTE_PLAY) \
    X(MULTI_REMOTE_CHOOSE_HINT) \
    X(MULTI_SESSION_CHANGED) \
    X(MULTI_SEAT_TAKEN) \
    X(MENU_SUB_YATZY) \
    X(MENU_SUB_MAXI) \
    X(MENU_SUB_YATZY_ORDER) \
    X(MENU_SUB_MAXI_ORDER) \
    X(MENU_SUB_MIDI_ORDER) \
    X(PL_GUEST_TAG) \
    X(PL_ADD_AT_LEAST_ONE) \
    X(PL_DEFAULT_NAME) \
    X(PL_TITLE) \
    X(PL_ADD) \
    X(PL_START) \
    X(PL_WEB_HINT) \
    X(PL_NAME_EMPTY) \
    X(PICK_CHOOSE) \
    X(PICK_CHANGE) \
    X(PICK_COUNT) \
    X(PICK_NEW) \
    X(PICK_NEW_SAVED) \
    X(PICK_SEARCH) \
    X(PICK_SEARCH_DOTS) \
    X(PICK_SEARCH_PLAYER) \
    X(PICK_EMPTY) \
    X(PICK_NO_MATCH) \
    X(PICK_ALL_SEATED) \
    X(PICK_GUEST) \
    X(PICK_GUEST_NAME_FMT) \
    X(PICK_GUEST_NAME) \
    X(CUP_HINT) \
    X(GAME_ROLL) \
    X(GAME_CHOOSE) \
    X(GAME_TIDY) \
    X(GAME_HINT_ROLL) \
    X(GAME_HINT_ROLLING) \
    X(GAME_HINT_NO_BOXES) \
    X(GAME_ROUND) \
    X(GAME_SUM) \
    X(GAME_BONUS) \
    X(GAME_TOTAL) \
    X(GAME_ROLL_N_EXTRA) \
    X(GAME_ROLL_N) \
    X(GAME_BACK_ROLL_N) \
    X(GAME_WRITE) \
    X(GAME_PICK_BOX) \
    X(GAME_ROLLS_LEFT_EXTRA) \
    X(GAME_ROLLS_LEFT) \
    X(GAME_QUIT_Q) \
    X(GAME_QUIT_TEXT) \
    X(GAME_QUIT) \
    X(GAME_SUGGESTIONS) \
    X(GAME_PICK_BOX_BTN) \
    X(GAME_WEB_WAIT) \
    X(GAME_WEB_CONNECT) \
    X(GAME_WEB_CONNECTED) \
    X(GAME_WEB_LOCAL) \
    X(RES_TITLE) \
    X(RES_AGAIN) \
    X(RES_MENU) \
    X(RES_RANKING_VIEW) \
    X(RES_PROTOCOL_VIEW) \
    X(SET_RESULT_VIEW) \
    X(VAR_MIDI) \
    X(VAR_MIDI_ORDER) \
    X(MENU_SUB_MIDI) \
    X(MENU_CHOOSE_VARIANT) \
    X(GAME_NAME_PIG) \
    X(GAME_NAME_FARKLE) \
    X(GAME_NAME_SCC) \
    X(MENU_SUB_GAME_YATZY) \
    X(MENU_SUB_GAME_PIG) \
    X(MENU_SUB_GAME_FARKLE) \
    X(MENU_SUB_GAME_SCC) \
    X(VAR_PIG_1) \
    X(VAR_PIG_2) \
    X(MENU_SUB_PIG_1) \
    X(MENU_SUB_PIG_2) \
    X(VAR_FARKLE) \
    X(MENU_SUB_FARKLE) \
    X(VAR_SCC_3) \
    X(MENU_SUB_SCC_3) \
    X(G_BANK) \
    X(G_BANK_N) \
    X(G_BUST) \
    X(G_LOST_ALL) \
    X(G_FARKLE) \
    X(G_HOT_DICE) \
    X(G_TURN_N) \
    X(G_HELD_N) \
    X(G_ROUND_N) \
    X(G_PIG_HINT) \
    X(G_PIG_FIRST) \
    X(G_HOLD_HINT) \
    X(G_INVALID_HOLD) \
    X(G_OPEN_HINT) \
    X(G_FINAL_ROUND) \
    X(G_SHIP) \
    X(G_CAPTAIN) \
    X(G_CREW) \
    X(G_CARGO_N) \
    X(G_SAVE) \
    X(G_SAVE_N) \
    X(G_NO_CARGO) \
    X(G_SCC_HINT) \
    X(G_SCC_CARGO_HINT) \
    X(GAME_NAME_ADV) \
    X(MENU_SUB_GAME_ADV) \
    X(ADV_TITLE) \
    X(ADV_HIT) \
    X(ADV_JUMP) \
    X(ADV_SWAP) \
    X(ADV_ZOOM) \
    X(ADV_ZOOM_IN) \
    X(ADV_ZOOM_OUT) \
    X(ADV_SOUND_ON) \
    X(ADV_SOUND_OFF) \
    X(ADV_STATS) \
    X(ADV_BOAT_TAG) \
    X(ADV_GEM) \
    X(ADV_ALL_GEMS) \
    X(ADV_KEY) \
    X(ADV_NEED_KEY) \
    X(ADV_DOOR) \
    X(ADV_BOAT) \
    X(ADV_NEED_BOAT) \
    X(ADV_SPLASH) \
    X(ADV_SIZZLE) \
    X(ADV_BURNED) \
    X(ADV_GATE_OPEN) \
    X(ADV_GATE_CLOSE) \
    X(ADV_CRACK) \
    X(ADV_HELP) \
    X(ADV_RESTART_Q) \
    X(ADV_RESTART) \
    X(ADV_SETUP_TITLE) \
    X(ADV_WORLD_TEST) \
    X(ADV_WORLD_MINES) \
    X(ADV_WORLD_TEST_DESC) \
    X(ADV_WORLD_MINES_DESC) \
    X(ADV_WHO) \
    X(ADV_PICK_WORLD) \
    X(ADV_PICK_PLAYER) \
    X(ADV_GUEST) \
    X(ADV_HAS_SAVE) \
    X(ADV_CONTINUE_Q) \
    X(ADV_CONTINUE) \
    X(ADV_NEW_GAME) \
    X(ADV_LOAD_FAIL) \
    X(ADV_KEYS) \
    X(ADV_ENERGY) \
    X(ADV_LIVES) \
    X(ADV_LIVES_USED) \
    X(ADV_SUIT_TAG) \
    X(ADV_CANT_GO) \
    X(ADV_NO_WAY) \
    X(ADV_DANGER) \
    X(ADV_NEED_BOAT_GO) \
    X(ADV_UNKNOWN) \
    X(ADV_SUIT_OK) \
    X(ADV_TREASURE) \
    X(ADV_POTION) \
    X(ADV_HEART) \
    X(ADV_SUIT) \
    X(ADV_LIFE) \
    X(ADV_SUIT_USED) \
    X(ADV_MINE) \
    X(ADV_DIED) \
    X(ADV_DIED_LEFT) \
    X(ADV_GAME_OVER_Q) \
    X(ADV_CHECKPOINT) \
    X(ADV_PORTAL_BLOCKED) \
    X(ADV_EXIT) \
    X(ADV_SAVED) \
    X(ADV_SAVE_FAIL) \
    X(ADV_MENU_TITLE) \
    X(ADV_MODE_PRO) \
    X(ADV_MODE_ASSIST) \
    X(ADV_MODE_HELP) \
    X(ADV_SAVE) \
    X(ADV_LEAVE) \
    X(ADV_HELP_MINES) \
    X(ADV_TALK) \
    X(ADV_TALK_OK) \
    X(ADV_TALK_BYE) \
    X(ADV_TALK_NONE) \
    X(ADV_TALK_READ) \
    X(ADV_ITEM_GOT) \
    X(ADV_ITEM_GOT_N) \
    X(ADV_ITEM_LOST) \
    X(ADV_QUEST_NEW) \
    X(ADV_QUEST_DONE) \
    X(ADV_WORLD_VILLAGE) \
    X(ADV_WORLD_VILLAGE_DESC) \
    X(ADV_WORLD_JOSEPH) \
    X(ADV_WORLD_JOSEPH_DESC) \
    X(WEB_ERR_NUMBER) \
    X(WEB_ERR_TZ) \
    X(WEB_ERR_PIN) \
    X(WEB_ERR_PIN_FORMAT) \
    X(WEB_ERR_HOSTNAME) \
    X(WEB_ERR_NVS) \
    X(WEB_ERR_LANG) \
    X(WEB_ERR_SSID_MISSING) \
    X(WEB_ERR_SSID_LONG) \
    X(WEB_ERR_PASS) \
    X(WEB_ERR_WIFI_OFF) \
    X(WEB_ERR_MEMORY) \
    X(WEB_ERR_ACTION_MISSING) \
    X(WEB_ERR_SSID) \
    X(WEB_ERR_DELTA) \
    X(WEB_ERR_ACTION) \
    X(WEB_ERR_NET_NOT_FOUND) \
    X(WEB_ERR_EPOCH) \
    X(WEB_ERR_TIME) \
    X(WEB_ERR_NAME) \
    X(WEB_ERR_ID_NAME) \
    X(WEB_ERR_ID) \
    X(BOOT_TOUCH_NO_REPLY) \
    X(BOOT_PSRAM_INFO) \
    X(BOOT_PSRAM_MISSING) \
    X(BOOT_NO_DEVICES) \
    X(BOOT_RTC_MISSING) \
    X(BOOT_FS_INFO) \
    X(BOOT_FS_FAIL) \
    X(BOOT_STARTING_WIFI) \
    X(BOOT_WIFI_SAVED) \
    X(BOOT_WIFI_NONE) \
    X(BOOT_WIFI_FAIL) \
    X(BOOT_WEB_INFO) \
    X(BOOT_WEB_FAIL) \
    X(BOOT_FAILURES) \
    X(BOOT_DONE) \
    X(WEB_ERR_WS_NOGAME) \
    X(WEB_ERR_WS_PIN) \
    X(WEB_ERR_WS_NOPIN) \
    X(WEB_ERR_WS_LOCKED) \
    X(WEB_ERR_WS_SEAT) \
    X(WEB_ERR_WS_JOIN) \
    X(WEB_ERR_WS_FULL) \
    X(WEB_ERR_WS_CMD) \
    X(WEB_ERR_WS_TURN) \
    X(WEB_ERR_WS_PINEXISTS) \
    X(WEB_ERR_WS_BADPIN) \
    X(WEB_ERR_WS_SETPIN) \
    X(PIN_TITLE_FOR) \
    X(PIN_INFO_WEB) \
    X(PIN_INFO_NEW) \
    X(PIN_SKIP) \
    X(PIN_WEB_TITLE) \
    X(PIN_GUEST_NO_WEB) \
    X(SET_ROTATION) \
    X(SET_ROT_0) \
    X(SET_ROT_180) \
    X(SET_SOUND) \
    X(SET_SOUND_ON) \
    X(SET_MASTER_VOL) \
    X(SET_SFX_VOL) \
    X(SET_MUSIC_ON) \
    X(SET_MUSIC_VOL) \
    X(SET_JOY) \
    X(SET_JOY_ZONES) \
    X(SET_JOY_SLOW) \
    X(SET_JOY_FAST) \
    X(SET_JOY_HOLD) \
    X(SET_JOY_DIAG) \
    X(SET_JOY_DIAG_DOM) \
    X(SET_JOY_DIAG_ALT) \
    X(SET_SUDOKU_DEAD_ZONE) \
    X(SET_SUDOKU_DEAD_ZONE_HELP) \
    X(SET_SUDOKU_HELP_HINTS) \
    X(SET_MS_PER_STEP) \
    X(SET_SD_INFO) \
    X(SET_SD_NONE) \
    X(SET_AUDIO_INFO) \
    X(SET_SD_REMOUNT) \
    X(SET_BACKUP_SD) \
    X(SET_BACKUP_OK) \
    X(SET_BACKUP_FAIL) \
    X(BOOT_SD_FREE) \
    X(BOOT_SD_NONE) \
    X(WEB_ERR_FS_PATH) \
    X(WEB_ERR_FS_NOCARD) \
    X(WEB_ERR_FS_NOTFOUND) \
    X(WEB_ERR_FS_EXISTS) \
    X(WEB_ERR_FS_NOTEMPTY) \
    X(WEB_ERR_FS_IO) \
    X(WEB_ERR_FS_FULL) \
    X(WEB_ERR_FS_ROOT) \
    X(WEB_ERR_FS_REPAIR) \
    X(WEB_FS_REPAIR_DONE) \
    X(MENU_KARAOKE) \
    X(MENU_SUB_KARAOKE) \
    X(MENU_SUPERNOVA) \
    X(MENU_SUB_SUPERNOVA) \
    X(SUPERNOVA_EMPTY) \
    X(SUPERNOVA_NO_SD) \
    X(SUPERNOVA_CATALOG_ERROR) \
    X(SUPERNOVA_START_FAILED) \
    X(SUPERNOVA_STOP_FAILED) \
    X(SUPERNOVA_BAD_LYRICS) \
    X(SUPERNOVA_ROTATION_FAILED) \
    X(SUPERNOVA_P4_ONLY) \
    X(SUPERNOVA_SEARCH_TITLE) \
    X(SUPERNOVA_SORT_ARTIST) \
    X(SUPERNOVA_SORT_TITLE) \
    X(SUPERNOVA_SORT_YEAR) \
    X(SUPERNOVA_FILTER) \
    X(SUPERNOVA_FILTER_ALL) \
    X(SUPERNOVA_FILTER_GENRE) \
    X(SUPERNOVA_FILTER_LANGUAGE) \
    X(SUPERNOVA_FILTER_DECADE) \
    X(SUPERNOVA_FILTER_COLLECTION) \
    X(SUPERNOVA_SCANNING) \
    X(SUPERNOVA_RESCAN) \
    X(SUPERNOVA_CHOOSE_AUDIO) \
    X(SUPERNOVA_WITH_VOCALS) \
    X(SUPERNOVA_WITHOUT_VOCALS) \
    X(SUPERNOVA_SYNC) \
    X(SUPERNOVA_SYNC_RESET) \
    X(SUPERNOVA_SYNC_BAD) \
    X(SUPERNOVA_SYNC_DONE) \
    X(SUPERNOVA_PLAYLISTS) \
    X(SUPERNOVA_WEB_REMOTE) \
    X(SUPERNOVA_WEB_NO_BROWSER) \
    X(SUPERNOVA_WEB_NOTHING) \
    X(SUPERNOVA_WEB_RANDOM) \
    X(SUPERNOVA_WEB_PLAYLIST) \
    X(SUPERNOVA_WEB_CHOOSE) \
    X(SUPERNOVA_WEB_CANCEL) \
    X(SUPERNOVA_WEB_NO_LISTS) \
    X(SUPERNOVA_WEB_SHUFFLE_ON) \
    X(SUPERNOVA_WEB_SHUFFLE_OFF) \
    X(KARA_FONT_LOADING) \
    X(KARA_FONT_READY) \
    X(KARA_SONGS) \
    X(KARA_NO_SONGS) \
    X(KARA_SILENT) \
    X(KARA_WAIT_FONT) \
    X(KARA_ERR_NO_SD) \
    X(KARA_ERR_NO_SF2) \
    X(KARA_ERR_SF2_BIG) \
    X(KARA_ERR_SF2_BAD) \
    X(KARA_ERR_MEMORY) \
    X(KARA_ERR_NO_FILE) \
    X(KARA_ERR_FILE_BIG) \
    X(KARA_ERR_FILE_BAD) \
    X(KARA_ERR_LYRICS_BAD) \
    X(KARA_ERR_LYRICS_BIG) \
    X(KARA_NO_LYRICS) \
    X(KARA_END) \
    X(KARA_BTN_SETTINGS) \
    X(KARA_MELODY_ON) \
    X(KARA_MELODY_OFF) \
    X(KARA_BTN_TRACK) \
    X(KARA_TEMPO) \
    X(KARA_KEY) \
    X(KARA_VOLUME) \
    X(KARA_PICK_MELODY) \
    X(KARA_PICK_HINT) \
    X(KARA_CH_NONE) \
    X(KARA_CH_FMT) \
    X(KARA_AUTO) \
    X(KARA_MATCH) \
    X(KARA_SAVED_NOTE) \
    X(KARA_REVERB) \
    X(KARA_CHORUS) \
    X(KARA_FX_ON) \
    X(KARA_FX_OFF) \
    X(KARA_FX_NOTE) \
    X(KARA_UNSAVED) \
    X(KARA_DISCARD) \
    X(KARA_SAVE_SONG) \
    X(KARA_ERR_SETTINGS) \
    X(KARA_ERR_SONG_SETTINGS) \
    X(KARA_FONT_FALLBACK) \
    X(KARA_MELODY_GAIN) \
    X(KARA_INSTRUMENTS) \
    X(KARA_AUDITION) \
    X(KARA_APPLY_INSTRUMENT) \
    X(KARA_SELECT_CHANNEL) \
    X(KARA_SELECT_SOURCE) \
    X(KARA_SELECT_REPLACEMENT) \
    X(KARA_REMOVE_MAPPING) \
    X(KARA_USE_MIDI_INSTRUMENT) \
    X(KARA_ERR_SF2_SF3) \
    X(KARA_ERR_SONG_BIG) \
    X(KARA_TR_REJECTED) \
    X(KARA_OVERLOAD) \
    X(KARA_WEB_ACTIVE) \
    X(KARA_SOUND_OFF_Q) \
    X(KARA_YES) \
    X(KARA_NO) \
    X(KARA_BTN_FONT) \
    X(KARA_FONT_DEFAULT) \
    X(KARA_FONT_SONG) \
    X(KARA_FONT_AUTO) \
    X(KARA_FONT_USE_DEFAULT) \
    X(KARA_FONT_NONE) \
    X(KARA_FONT_SAVED) \
    X(KARA_FONT_SONG_HINT) \
    X(KARA_VOICE_LIMIT) \
    X(KARA_ALL_SONGS) \
    X(KARA_SEARCH_HINT) \
    X(KARA_SEARCH_TITLE) \
    X(KARA_RESCAN) \
    X(KARA_SCANNING) \
    X(KARA_UP) \
    X(KARA_PAGE) \
    X(KARA_N_SONGS) \
    X(KARA_SEARCH_RESULT) \
    X(KARA_NO_MATCH) \
    X(KARA_LIMIT)
// clang-format on

enum class Str : uint16_t {
#define LANG_X_ENUM(id) id,
    LANG_STR_IDS(LANG_X_ENUM)
#undef LANG_X_ENUM
    ADV_STAGE,
    ADV_SHIELD_SHORT,
    ADV_BOMB,
    ADV_BOMB_PICK,
    ADV_BOMB_PREVIEW,
    ADV_BOMB_EMPTY,
    ADV_SHIELD_HIT,
    ADV_MINE_WIN,
    ADV_CAMPAIGN_WIN,
    ADV_MINE_LOSS,
    ADV_NEXT_STAGE,
    ADV_MINE_RESTART,
    PERR_STORAGE,
    ADV_MEADOW,
    ADV_VILLAGE_MAP,
    ADV_MAP_FAILED,
    ADV_MINE_HELP,
    ADV_TRAVEL_HELP,
    ADV_JOSEPH_CAMP,
    ADV_JOSEPH_ROAD,
    ADV_JOSEPH_DONE,
    ADV_NO_ADVENTURES,       // SD card has no adventures folder / no adventures in it
    ADV_NO_ADVENTURES_HELP,  // where to put them
    ADV_ADVENTURE_DONE,      // finished the last map of an SD adventure
    ADV_SD_LOAD_FAIL,        // an SD adventure failed to load/parse
    ADV_FLASHLIGHT,          // v0.18.0 flashlight pickup name
    ADV_POGO,                // v0.18.0 pogo-stick pickup name
    ADV_FLASHLIGHT_TAG,      // v0.18.0 HUD indicator "Ficklampa %d" (level)
    ADV_POGO_TAG,            // v0.18.0 HUD indicator "Hoppstylta %d" (level)
    ADV_FLASHLIGHT_GOT,      // v0.18.0 pickup toast (level)
    ADV_POGO_GOT,            // v0.18.0 pickup toast (level)
    COUNT
};

// Text of `id` in the current language (never null; "" for an invalid id).
const char *tr(Str id);

// prefix + tr(id) + suffix in one of 8 rotating static buffers (UI thread only; LVGL copies
// label texts, so the result only has to live until the next call or two).
const char *trp(const char *prefix, Str id, const char *suffix = "");

namespace Lang {

constexpr int MAX_LANGS = 8;
constexpr int CODE_CAP = 4;   // "sv" + NUL, room for 3-letter codes

struct Entry {
    Str id;
    const char *text;
};

struct LangDef {
    const char *code;   // ISO 639-1 ("sv", "en")
    const char *name;   // Native name for the language picker ("Svenska", "English")
    const Entry *entries;
    size_t count;
};

bool setLang(const char *code);   // Unknown code -> false, Swedish stays/is selected
const char *currentLang();        // Code of the active language
bool valid(const char *code);

int count();                      // Number of available languages
const char *code(int i);
const char *name(int i);
int indexOf(const char *code);    // -1 if unknown

// Raw lookup in one language without fallback (nullptr if missing) - for tests and tools.
const char *lookup(int lang, Str id);
const char *idName(Str id);       // "BTN_SAVE" (for diagnostics)

}  // namespace Lang
