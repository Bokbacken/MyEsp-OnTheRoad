#include "ui_loom.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include "app_config.h"
#include "app_web.h"
#include "board_audio.h"
#include "esp_attr.h"
#include "board_display.h"
#include "ble_hid_map.h"
#include "ble_scan.h"
#include "board_sd.h"
#include "game_mode.h"
#include "game_players.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "lang.h"
#include "my_theme.h"
#include "otr_scumm.h"
#include "otr_sky.h"
#include "otr_synth.h"
#include "hw_profile.h"
#include <dirent.h>
#include <strings.h>
#include <string>
#include <vector>
#include <algorithm>
#include "sky_touch.h"
#include "ui_metrics.h"
#include "ui_yatzy.h"

// Experimental: unverified on hardware. Loom runs on the SCUMM engine (components/otr_scumm) in the same engine
// task, frame and input plumbing as Beneath a Steel Sky; this screen is the reduced version of ui_sky.cpp
// (sound: Day of the Tentacle only): save slots, a notebook of draft sequences and a volume setting are added on top.
namespace UiLoom {
namespace {

constexpr const char *TAG = "loom_ui";
constexpr int SAVE_SLOTS = 6;
constexpr int MAX_BOOK = 16;
constexpr int SIDE_W = 160;
constexpr int VIEW_MAX_W = 640;

uint8_t *s_pix = nullptr;
uint8_t *s_pal = nullptr;
uint16_t *s_fb = nullptr;
uint16_t *s_lut = nullptr;
int *s_xmap = nullptr;
size_t s_stride = 0;
int s_viewW = 0, s_viewH = 0;
uint32_t s_seq = 0;
bool s_ended = false;
lv_obj_t *s_canvas = nullptr;
lv_obj_t *s_status = nullptr;
SkyTouch::Gesture s_gesture;
EXT_RAM_BSS_ATTR OtrSky::Cursor s_cursor;   // PSRAM: keeps internal DMA RAM free for the C6 link
uint32_t s_cursorSeq = 0;
int s_ptrX = OtrSky::WIDTH / 2, s_ptrY = OtrSky::HEIGHT / 2;
bool s_ptrDirty = false;
bool s_pausedOn = false;
int s_padAccX = 0, s_padAccY = 0;
char s_saveDir[96] = {0};   // saves/guest or saves/pN, like Beneath a Steel Sky
GamePlayers::Session s_session{"/loom_stats.bin", "loom"};
bool s_tentacle = false;   // Every game except Loom shares this screen: no distaff, notebook or notes
GameIni::Layout s_layout;   // game.ini layout of a library game (type=scumm)
bool s_useLayout = false;    // true when it sets aspect/margin/buttons/pad; otherwise the built-in layout is used
int s_viewX = 0, s_viewY = 0;
bool s_specOn = false;     // data-driven game from game.ini (OtrScumm::Spec), see showSpec
OtrScumm::Spec s_spec;
int s_mi = 0;              // 1/2 = Monkey Island, 3/4 = Indiana Jones, 5 = Zak, 6 = Space Quest I (AGI) (with s_tentacle set)
char s_typed[40] = {0};    // AGI parser line waiting to be fed to the engine, key by key
int s_typedPos = 0;
uint32_t s_typedNext = 0;
// Game-library folder (game.ini type=scumm) overriding the legacy /sdcard/otr/<game> location; empty = legacy.
char s_libDir[64] = "";   // short so every path built from it fits the existing buffers
char s_libSave[72] = "";
char s_libId[100] = "";
const char *bootTag(const char *legacy) { return s_libId[0] ? s_libId : legacy; }
const char *dataDir() { if (s_libDir[0]) return s_libDir; return s_mi == 16 ? "/sdcard/otr/lb1" : s_mi == 17 ? "/sdcard/otr/lb2" : s_mi == 18 ? "/sdcard/otr/drbrain" : s_mi == 19 ? "/sdcard/otr/mh1" : s_mi == 20 ? "/sdcard/otr/mh2" : s_mi == 15 ? "/sdcard/otr/goldrush" : s_mi == 14 ? "/sdcard/otr/pq3" : s_mi == 13 ? "/sdcard/otr/sq5" : s_mi == 12 ? "/sdcard/otr/sq4" : s_mi == 11 ? "/sdcard/otr/sq1vga" : s_mi == 10 ? "/sdcard/otr/sq3" : s_mi == 9 ? "/sdcard/otr/pq2" : s_mi == 8 ? "/sdcard/otr/pq1" : s_mi == 7 ? "/sdcard/otr/sq2" : s_mi == 6 ? "/sdcard/otr/sq1" : s_mi == 5 ? "/sdcard/otr/zak/enhanced" : s_mi == 3 ? "/sdcard/otr/indy3" : s_mi == 4 ? "/sdcard/otr/indy4" : s_mi == 1 ? "/sdcard/otr/monkey" : s_mi == 2 ? "/sdcard/otr/monkey2" : s_tentacle ? "/sdcard/otr/tentacle" : "/sdcard/otr/loom"; }
const char *saveRoot() { if (s_libDir[0]) return s_libSave; return s_mi == 16 ? "/sdcard/otr/lb1/saves" : s_mi == 17 ? "/sdcard/otr/lb2/saves" : s_mi == 18 ? "/sdcard/otr/drbrain/saves" : s_mi == 19 ? "/sdcard/otr/mh1/saves" : s_mi == 20 ? "/sdcard/otr/mh2/saves" : s_mi == 15 ? "/sdcard/otr/goldrush/saves" : s_mi == 14 ? "/sdcard/otr/pq3/saves" : s_mi == 13 ? "/sdcard/otr/sq5/saves" : s_mi == 12 ? "/sdcard/otr/sq4/saves" : s_mi == 11 ? "/sdcard/otr/sq1vga/saves" : s_mi == 10 ? "/sdcard/otr/sq3/saves" : s_mi == 9 ? "/sdcard/otr/pq2/saves" : s_mi == 8 ? "/sdcard/otr/pq1/saves" : s_mi == 7 ? "/sdcard/otr/sq2/saves" : s_mi == 6 ? "/sdcard/otr/sq1/saves" : s_mi == 5 ? "/sdcard/otr/zak/enhanced/saves" : s_mi == 3 ? "/sdcard/otr/indy3/saves" : s_mi == 4 ? "/sdcard/otr/indy4/saves" : s_mi == 1 ? "/sdcard/otr/monkey/saves" : s_mi == 2 ? "/sdcard/otr/monkey2/saves" : s_tentacle ? "/sdcard/otr/tentacle/saves" : "/sdcard/otr/loom/saves"; }
const char *gameName() { return s_mi == 16 ? "lb1" : s_mi == 17 ? "lb2" : s_mi == 18 ? "drbrain" : s_mi == 19 ? "mh1" : s_mi == 20 ? "mh2" : s_mi == 15 ? "gr" : s_mi == 14 ? "pq3" : s_mi == 13 ? "sq5" : s_mi == 12 ? "sq4" : s_mi == 11 ? "sq1vga" : s_mi == 10 ? "sq3" : s_mi == 9 ? "pq2" : s_mi == 8 ? "pq1" : s_mi == 7 ? "sq2" : s_mi == 6 ? "sq1" : s_mi == 5 ? "zak" : s_mi == 3 ? "indy3" : s_mi == 4 ? "atlantis" : s_mi == 1 ? "monkey" : s_mi == 2 ? "monkey2" : s_tentacle ? "tentacle" : "loom"; }
Str gameTitle() { return s_mi == 16 ? Str::LB1_TITLE : s_mi == 17 ? Str::LB2_TITLE : s_mi == 18 ? Str::DRB_TITLE : s_mi == 19 ? Str::MH1_TITLE : s_mi == 20 ? Str::MH2_TITLE : s_mi == 15 ? Str::GR_TITLE : s_mi == 14 ? Str::PQ3_TITLE : s_mi == 13 ? Str::SQ5_TITLE : s_mi == 12 ? Str::SQ4_TITLE : s_mi == 11 ? Str::SQ1VGA_TITLE : s_mi == 10 ? Str::SQ3_TITLE : s_mi == 9 ? Str::PQ2_TITLE : s_mi == 8 ? Str::PQ1_TITLE : s_mi == 7 ? Str::SQ2_TITLE : s_mi == 6 ? Str::SQ1_TITLE : s_mi == 5 ? Str::ZAK_TITLE : s_mi == 3 ? Str::INDY3_TITLE : s_mi == 4 ? Str::INDY4_TITLE : s_mi == 1 ? Str::MI1_TITLE : s_mi == 2 ? Str::MI2_TITLE : s_tentacle ? Str::DOTT_TITLE : Str::LOOM_TITLE; }
Str gameNoData() { return s_mi == 16 ? Str::LB1_NO_DATA : s_mi == 17 ? Str::LB2_NO_DATA : s_mi == 18 ? Str::DRB_NO_DATA : s_mi == 19 ? Str::MH1_NO_DATA : s_mi == 20 ? Str::MH2_NO_DATA : s_mi == 15 ? Str::GR_NO_DATA : s_mi == 14 ? Str::PQ3_NO_DATA : s_mi == 13 ? Str::SQ5_NO_DATA : s_mi == 12 ? Str::SQ4_NO_DATA : s_mi == 11 ? Str::SQ1VGA_NO_DATA : s_mi == 10 ? Str::SQ3_NO_DATA : s_mi == 9 ? Str::PQ2_NO_DATA : s_mi == 8 ? Str::PQ1_NO_DATA : s_mi == 7 ? Str::SQ2_NO_DATA : s_mi == 6 ? Str::SQ1_NO_DATA : s_mi == 5 ? Str::ZAK_NO_DATA : s_mi == 3 ? Str::INDY3_NO_DATA : s_mi == 4 ? Str::INDY4_NO_DATA : s_mi == 1 ? Str::MI1_NO_DATA : s_mi == 2 ? Str::MI2_NO_DATA : s_tentacle ? Str::DOTT_NO_DATA : Str::LOOM_NO_DATA; }
void launch();
char s_draft[4] = {0, 0, 0, 0};   // the last four notes played; every Loom draft is four notes

struct BookEntry {
    char name[24];
    char notes[5];
};
EXT_RAM_BSS_ATTR BookEntry s_book[MAX_BOOK];
int s_bookN = 0;
int s_volume = 70;
int s_master = -1;   // DAC master volume; -1 keeps the device setting
lv_obj_t *s_dlg = nullptr;
bool s_dlgOpen = false;
bool s_resultPending = false;
bool s_resultIsSave = false;
uint32_t s_statusUntil = 0;
char s_pendingNotes[5] = {0};
lv_obj_t *s_nameInput = nullptr;

uint32_t nowMs() { return uint32_t(esp_timer_get_time() / 1000); }

// Day of the Tentacle plays General MIDI through the karaoke SoundFont synth, loaded whole in a task while the game starts.
constexpr const char *DIR_SF2 = "/sdcard/otr/sf2";
class SynthOut : public OtrSky::MidiOut {
public:
    Sf::Synth syn;
    void send(uint8_t st, uint8_t d1, uint8_t d2) override { syn.midi(st, d1, d2); }
    void reset() override { syn.reset(); }
    void render(int32_t *acc, int n, int gainQ8) override { syn.render(acc, n, gainQ8); }
};
SynthOut *s_synth = nullptr;
volatile bool s_synthLoading = false;

bool pickFont(char *path, size_t cap)
{
    auto tryName = [&](const char *n) {
        if (!n || !*n || strchr(n, '/') || strlen(DIR_SF2) + strlen(n) + 2 > cap) return false;
        snprintf(path, cap, "%s/%s", DIR_SF2, n);
        struct stat st;
        return stat(path, &st) == 0 && Sf::probeFile(path) == Sf::LoadErr::OK;
    };
    if (tryName(Config::get().advFont) || tryName("default.sf2")) return true;
    DIR *d = opendir(DIR_SF2);
    if (!d) return false;
    std::vector<std::string> names;
    while (dirent *e = readdir(d)) {
        const size_t l = strlen(e->d_name);
        if (e->d_name[0] != '.' && l > 4 && strcasecmp(e->d_name + l - 4, ".sf2") == 0) names.emplace_back(e->d_name);
    }
    closedir(d);
    std::sort(names.begin(), names.end(), [](const std::string &a, const std::string &b) { return strcasecmp(a.c_str(), b.c_str()) < 0; });
    for (const std::string &n : names)
        if (tryName(n.c_str())) return true;
    return false;
}

void synthTask(void *)
{
    char path[160];
    bool found;
    {
        BoardSd::Guard g;
        found = pickFont(path, sizeof(path));
    }
    if (found) {
        Audio::releaseClips();   // Cached effect clips give their PSRAM to the SoundFont
        const HwProfile::Info &hw = HwProfile::active();
        SynthOut *out = new SynthOut();
        out->syn.setMemoryLimits(hw.soundFontMaxBytes, hw.psramReserveBytes);
        out->syn.setVoiceCapacity(hw.maxKaraokeVoices < 32 ? hw.maxKaraokeVoices : 32);
        out->syn.setMaxVoices(out->syn.voiceCapacity());
        Sf::LoadErr le;
        {
            BoardSd::Guard g;
            le = out->syn.load(path, 22050);
        }
        ESP_LOGI(TAG, "music font %s: %s", path, Sf::loadErrName(le));
        if (le == Sf::LoadErr::OK) {
            s_synth = out;
            OtrSky::setMidiOut(out);
        } else {
            delete out;
        }
    } else {
        ESP_LOGW(TAG, "music: no SoundFont in %s", DIR_SF2);
    }
    s_synthLoading = false;
    vTaskDelete(nullptr);
}

void startSynth()
{
    s_synthLoading = true;
    if (xTaskCreate(synthTask, "scumm_sf2", 8192, nullptr, 4, nullptr) != pdPASS) s_synthLoading = false;
}

void freeBuffers()
{
    heap_caps_free(s_pix);
    heap_caps_free(s_pal);
    heap_caps_free(s_fb);
    heap_caps_free(s_lut);
    heap_caps_free(s_xmap);
    s_pix = s_pal = nullptr;
    s_fb = nullptr;
    s_lut = nullptr;
    s_xmap = nullptr;
    s_canvas = s_status = nullptr;
    s_dlg = nullptr;
    s_nameInput = nullptr;
}

void stopGame()
{
    Audio::setExternal(nullptr, nullptr);
    OtrSky::stop();
    while (s_synthLoading) vTaskDelay(pdMS_TO_TICKS(50));
    OtrSky::setMidiOut(nullptr);
    delete s_synth;
    s_synth = nullptr;
    AppWeb::resume();
}

void leave()
{
    if (!Display::setLandscape(false)) return;
    stopGame();
    UiYatzy::showMenu();
}

void messageScreen(const char *text)
{
    Theme::setStatusShareAvailable(false);
    auto *screen = Theme::screen();
    Theme::header(screen, tr(gameTitle()));
    auto *msg = Theme::label(screen, text, &my_font_14);
    lv_obj_set_width(msg, UiMetrics::screenW() - 24);
    lv_label_set_long_mode(msg, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_pos(msg, 12, UiMetrics::headerH() + 12);
    auto *back = Theme::screenBack(screen);
    lv_obj_add_event_cb(back, [](lv_event_t *) { UiYatzy::showMenu(); }, LV_EVENT_CLICKED, nullptr);
    Theme::loadScreen(screen);
}

void drawCursor()
{
    if (!s_cursor.visible || s_cursor.w <= 0) return;
    for (int cy = 0; cy < s_cursor.h; ++cy) {
        const int y0 = (s_ptrY - s_cursor.hotY + cy) * s_viewH / SkyTouch::GAME_H;
        const int y1 = (s_ptrY - s_cursor.hotY + cy + 1) * s_viewH / SkyTouch::GAME_H;
        for (int cx = 0; cx < s_cursor.w; ++cx) {
            const uint8_t c = s_cursor.px[cy * OtrSky::CURSOR_MAX + cx];
            if (c == s_cursor.key) continue;
            const int x0 = (s_ptrX - s_cursor.hotX + cx) * s_viewW / SkyTouch::GAME_W;
            const int x1 = (s_ptrX - s_cursor.hotX + cx + 1) * s_viewW / SkyTouch::GAME_W;
            for (int y = LV_MAX(y0, 0); y < LV_MIN(y1, s_viewH); ++y)
                for (int x = LV_MAX(x0, 0); x < LV_MIN(x1, s_viewW); ++x) s_fb[size_t(y) * s_stride + x] = s_lut[c];
        }
    }
}

void redraw()
{
    if (!s_fb) return;
    for (int i = 0; i < 256; ++i) {
        const uint8_t r = s_pal[i * 3], g = s_pal[i * 3 + 1], b = s_pal[i * 3 + 2];
        s_lut[i] = uint16_t(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
    }
    for (int y = 0; y < s_viewH; ++y) {
        const uint8_t *src = s_pix + size_t(y * SkyTouch::GAME_H / s_viewH) * OtrSky::WIDTH;
        uint16_t *dst = s_fb + size_t(y) * s_stride;
        for (int x = 0; x < s_viewW; ++x) dst[x] = s_lut[src[s_xmap[x]]];
    }
    drawCursor();
    lv_obj_invalidate(s_canvas);
}

void touchEvent(lv_event_t *e)
{
    const lv_event_code_t code = lv_event_get_code(e);
    if (code != LV_EVENT_PRESSED && code != LV_EVENT_PRESSING && code != LV_EVENT_RELEASED &&
        code != LV_EVENT_PRESS_LOST)
        return;
    auto *area = static_cast<lv_obj_t *>(lv_event_get_current_target(e));
    lv_point_t pt;
    lv_indev_get_point(lv_indev_active(), &pt);
    lv_area_t a;
    lv_obj_get_coords(area, &a);
    int gx, gy;
    SkyTouch::toGame(pt.x - a.x1, pt.y - a.y1, s_viewW, s_viewH, gx, gy);
    s_ptrX = gx;
    s_ptrY = gy;
    s_ptrDirty = true;
    const uint32_t now = nowMs();

    if (code == LV_EVENT_PRESSED) {
        OtrSky::pointerMove(gx, gy);
        OtrSky::pointerHold(true);
        s_gesture.press(now);
    } else if (code == LV_EVENT_PRESSING) {
        OtrSky::pointerMove(gx, gy);
        if (s_gesture.hold(now) == SkyTouch::Gesture::Right) OtrSky::pointerClick(true);
    } else {
        OtrSky::pointerHold(false);
        if (code == LV_EVENT_RELEASED) {
            OtrSky::pointerMove(gx, gy);
            if (s_gesture.release() == SkyTouch::Gesture::Left) OtrSky::pointerClick(false);
        } else {
            s_gesture.release();
        }
    }
}

// Relative trackpad: dragging nudges the pointer at a third of the finger speed for precise aiming.
void padEvent(lv_event_t *e)
{
    const lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_PRESSED) {
        s_padAccX = s_padAccY = 0;
        return;
    }
    if (code != LV_EVENT_PRESSING) return;
    lv_point_t v;
    lv_indev_get_vect(lv_indev_active(), &v);
    s_padAccX += v.x;
    s_padAccY += v.y;
    const int dx = s_padAccX / 3, dy = s_padAccY / 3;
    if (!dx && !dy) return;
    s_padAccX -= dx * 3;
    s_padAccY -= dy * 3;
    s_ptrX = LV_CLAMP(0, s_ptrX + dx, SkyTouch::GAME_W - 1);
    s_ptrY = LV_CLAMP(0, s_ptrY + dy, SkyTouch::GAME_H - 1);
    s_ptrDirty = true;
    OtrSky::pointerMove(s_ptrX, s_ptrY);
}

void padClick(bool right)
{
    OtrSky::pointerMove(s_ptrX, s_ptrY);
    OtrSky::pointerClick(right);
}

void playNote(char note)
{
    for (int i = 0; i < 3; ++i) s_draft[i] = s_draft[i + 1];
    s_draft[3] = note;
    OtrSky::pressKey(note);
}

void replayDraft(bool backwards)
{
    for (int i = 0; i < 4; ++i) {
        const char n = s_draft[backwards ? 3 - i : i];
        if (n) OtrSky::pressKey(n);
    }
}

void notePath(char *out, size_t cap) { snprintf(out, cap, "%s/notebook.txt", s_saveDir); }

void saveBook()
{
    char path[160];
    notePath(path, sizeof(path));
    BoardSd::Guard g;
    FILE *f = fopen(path, "w");
    if (!f) return;
    for (int i = 0; i < s_bookN; ++i) fprintf(f, "%s %s\n", s_book[i].notes, s_book[i].name);
    fclose(f);
}

void loadBook()
{
    s_bookN = 0;
    char path[160];
    notePath(path, sizeof(path));
    BoardSd::Guard g;
    FILE *f = fopen(path, "r");
    if (!f) return;   // Drafts differ per game, so the notebook starts empty
    char line[64];
    while (s_bookN < MAX_BOOK && fgets(line, sizeof(line), f)) {
        size_t n = strlen(line);
        while (n && (line[n - 1] == '\n' || line[n - 1] == '\r')) line[--n] = 0;
        if (n < 6 || line[4] != ' ') continue;
        memcpy(s_book[s_bookN].notes, line, 4);
        s_book[s_bookN].notes[4] = 0;
        snprintf(s_book[s_bookN].name, sizeof(s_book[s_bookN].name), "%.23s", line + 5);
        ++s_bookN;
    }
    fclose(f);
}

void settingsPath(char *out, size_t cap) { snprintf(out, cap, "%s/settings.cfg", s_saveDir); }

void applyVolume() { OtrSky::setAudio(s_volume, s_volume, s_volume, true); }

void loadSettings()
{
    char path[160];
    settingsPath(path, sizeof(path));
    BoardSd::Guard g;
    if (FILE *f = fopen(path, "r")) {
        int v = s_volume;
        int m = -1;
        const int n = fscanf(f, "%d %d", &v, &m);
        if (n >= 1) s_volume = LV_CLAMP(0, v, 100);
        if (n >= 2) s_master = LV_CLAMP(0, m, 100);
        fclose(f);
    }
    applyVolume();
    if (s_master >= 0) Audio::setMasterVolume(static_cast<uint8_t>(s_master));
}

void saveSettings()
{
    char path[160];
    settingsPath(path, sizeof(path));
    BoardSd::Guard g;
    if (FILE *f = fopen(path, "w")) {
        fprintf(f, "%d %d\n", s_volume, s_master);
        fclose(f);
    }
}

void clearDlg()
{
    if (s_dlg) lv_obj_delete_async(s_dlg);
    s_dlg = nullptr;
    s_nameInput = nullptr;
}

void closeAll()
{
    clearDlg();
    s_dlgOpen = false;
    OtrSky::setPaused(s_pausedOn);
}

void showStatus(const char *text)
{
    if (!s_status) return;
    lv_label_set_text(s_status, text);
    s_statusUntil = nowMs() + 3000;
}

void openMenu();
void openTyping();

// Full-screen overlay with a title and a back button that returns to the menu (or closes it from the menu itself)
void newDlg(const char *title, bool isMenu)
{
    clearDlg();
    if (!s_dlgOpen) {
        s_dlgOpen = true;
        OtrSky::setPaused(true);
    }
    s_dlg = lv_obj_create(lv_screen_active());
    lv_obj_remove_style_all(s_dlg);
    lv_obj_set_size(s_dlg, UiMetrics::screenW(), UiMetrics::screenH());
    lv_obj_set_style_bg_color(s_dlg, lv_color_hex(Theme::BG), 0);
    lv_obj_set_style_bg_opa(s_dlg, LV_OPA_COVER, 0);
    lv_obj_remove_flag(s_dlg, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_dlg, LV_OBJ_FLAG_CLICKABLE);
    auto *t = Theme::label(s_dlg, title, &my_font_18);
    lv_obj_set_pos(t, 16, 14);
    auto *back = Theme::button(s_dlg, tr(Str::BTN_BACK), 120, 40, Theme::MUTED);
    lv_obj_align(back, LV_ALIGN_TOP_RIGHT, -12, 6);
    lv_obj_add_event_cb(back, [](lv_event_t *e) {
        if (lv_event_get_user_data(e)) closeAll(); else openMenu();
    }, LV_EVENT_CLICKED, isMenu ? reinterpret_cast<void *>(1) : nullptr);
}

lv_obj_t *newList()
{
    auto *list = lv_obj_create(s_dlg);
    lv_obj_remove_style_all(list);
    lv_obj_set_size(list, UiMetrics::screenW() - 24, UiMetrics::screenH() - 62);
    lv_obj_set_pos(list, 12, 54);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(list, 6, 0);
    lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLLABLE);
    return list;
}

void slotPathOf(int slot, char *out, size_t cap)
{
    // AGI (ScummVM default naming) saves as name.NNN; the SCUMM engines use name.sNN.
    if (s_mi >= 6) snprintf(out, cap, "%s/%s.%03d", s_saveDir, gameName(), slot);
    else snprintf(out, cap, "%s/%s.s%02d", s_saveDir, gameName(), slot);
}

bool slotInfo(int slot, char *out, size_t cap)
{
    char path[160];
    slotPathOf(slot, path, sizeof(path));
    BoardSd::Guard g;
    struct stat st;
    if (stat(path, &st) != 0 || st.st_size <= 0) return false;
    struct tm tmv;
    time_t t = st.st_mtime;
    if (t > 1700000000 && localtime_r(&t, &tmv)) strftime(out, cap, "%Y-%m-%d %H:%M", &tmv);
    else out[0] = 0;
    return true;
}

void slotChosen(lv_event_t *e)
{
    const intptr_t v = reinterpret_cast<intptr_t>(lv_event_get_user_data(e));
    const bool save = v < 0;
    const int slot = int(save ? -v : v);
    closeAll();
    const bool ok = save ? OtrSky::requestSave(slot) : OtrSky::requestLoad(slot);
    s_resultPending = ok;
    s_resultIsSave = save;
    if (!ok) showStatus(tr(save ? Str::SKY_SAVE_FAIL : Str::SKY_LOAD_ERR));
}

void openSlots(bool save)
{
    newDlg(tr(save ? Str::SKY_SAVE : Str::SKY_LOAD), false);
    auto *list = newList();
    const int rowW = UiMetrics::screenW() - 36;
    char when[32], text[96];
    for (int slot = 1; slot <= SAVE_SLOTS; ++slot) {
        const bool has = slotInfo(slot, when, sizeof(when));
        snprintf(text, sizeof(text), "%s %d - %s", tr(Str::SKY_SLOT), slot, has ? when : tr(Str::SKY_EMPTY));
        auto *b = Theme::button(list, text, rowW, 46, Theme::BLUE);
        if (!save && !has) lv_obj_add_state(b, LV_STATE_DISABLED);
        lv_obj_add_event_cb(b, slotChosen, LV_EVENT_CLICKED, reinterpret_cast<void *>(intptr_t(save ? -slot : slot)));
    }
}

void openSettings()
{
    newDlg(tr(Str::SKY_SETTINGS), false);
    auto styleSlider = [](lv_obj_t *s, int y, int value) {
        lv_obj_set_size(s, UiMetrics::screenW() - 60, 14);
        lv_obj_set_pos(s, 30, y);
        lv_obj_set_ext_click_area(s, 18);
        lv_slider_set_range(s, 0, 100);
        lv_slider_set_value(s, value, LV_ANIM_OFF);
        lv_obj_set_style_bg_color(s, lv_color_hex(0x404040), LV_PART_MAIN);
        lv_obj_set_style_bg_color(s, Theme::c(Theme::ACCENT), LV_PART_INDICATOR);
        lv_obj_set_style_bg_color(s, lv_color_white(), LV_PART_KNOB);
        lv_obj_set_style_pad_all(s, 8, LV_PART_KNOB);
    };
    auto *ml = Theme::label(s_dlg, tr(Str::SET_MASTER_VOL), &my_font_18);
    lv_obj_set_pos(ml, 24, 70);
    auto *ms = lv_slider_create(s_dlg);
    styleSlider(ms, 110, s_master >= 0 ? s_master : Config::get().masterVol);
    lv_obj_add_event_cb(ms, [](lv_event_t *e) {
        s_master = lv_slider_get_value(static_cast<lv_obj_t *>(lv_event_get_target(e)));
        Audio::setMasterVolume(static_cast<uint8_t>(s_master));
        saveSettings();
    }, LV_EVENT_VALUE_CHANGED, nullptr);
    auto *l = Theme::label(s_dlg, tr(Str::LOOM_VOLUME), &my_font_18);
    lv_obj_set_pos(l, 24, 150);
    auto *s = lv_slider_create(s_dlg);
    styleSlider(s, 190, s_volume);
    lv_obj_add_event_cb(s, [](lv_event_t *e) {
        s_volume = lv_slider_get_value(static_cast<lv_obj_t *>(lv_event_get_target(e)));
        applyVolume();
        saveSettings();
    }, LV_EVENT_VALUE_CHANGED, nullptr);
    auto *note = Theme::label(s_dlg, tr(Str::LOOM_VOLUME_NOTE), &my_font_14, Theme::MUTED);
    lv_obj_set_width(note, UiMetrics::screenW() - 48);
    lv_label_set_long_mode(note, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_pos(note, 24, 230);
}

void playEntry(int i, bool backwards)
{
    if (i < 0 || i >= s_bookN) return;
    closeAll();
    for (int k = 0; k < 4; ++k) playNote(s_book[i].notes[backwards ? 3 - k : k]);
}

void openNotebook();

void addEntry(const char *name)
{
    if (s_bookN >= MAX_BOOK || !s_pendingNotes[0]) return;
    memcpy(s_book[s_bookN].notes, s_pendingNotes, 5);
    snprintf(s_book[s_bookN].name, sizeof(s_book[s_bookN].name), "%s", name && *name ? name : "?");
    ++s_bookN;
    saveBook();
}

void openNameEntry()
{
    newDlg(tr(Str::LOOM_NAME_HINT), false);
    char head[24];
    snprintf(head, sizeof(head), "%s", s_pendingNotes);
    auto *notes = Theme::label(s_dlg, head, &my_font_18, Theme::ACCENT);
    lv_obj_set_pos(notes, 16, 54);
    s_nameInput = lv_textarea_create(s_dlg);
    lv_obj_set_size(s_nameInput, UiMetrics::screenW() - 24, 44);
    lv_obj_set_pos(s_nameInput, 12, 84);
    lv_textarea_set_one_line(s_nameInput, true);
    lv_textarea_set_max_length(s_nameInput, 23);
    lv_obj_set_style_text_font(s_nameInput, &my_font_18, 0);
    auto *kb = lv_keyboard_create(s_dlg);
    lv_obj_set_align(kb, LV_ALIGN_TOP_LEFT);
    lv_obj_set_pos(kb, 0, 140);
    lv_obj_set_size(kb, UiMetrics::screenW(), UiMetrics::screenH() - 140);
    lv_obj_set_style_text_font(kb, &my_font_18, 0);
    lv_keyboard_set_textarea(kb, s_nameInput);
    lv_obj_add_event_cb(kb, [](lv_event_t *) {
        addEntry(s_nameInput ? lv_textarea_get_text(s_nameInput) : "");
        openNotebook();
    }, LV_EVENT_READY, nullptr);
    lv_obj_add_event_cb(kb, [](lv_event_t *) { openNotebook(); }, LV_EVENT_CANCEL, nullptr);
}

// Text line for the AGI parser: typed here, then fed to the game as key presses ending with Enter
void openTyping()
{
    newDlg(tr(Str::AGI_TYPE), true);
    s_nameInput = lv_textarea_create(s_dlg);
    lv_obj_set_size(s_nameInput, UiMetrics::screenW() - 24, 44);
    lv_obj_set_pos(s_nameInput, 12, 54);
    lv_textarea_set_one_line(s_nameInput, true);
    lv_textarea_set_max_length(s_nameInput, 38);
    lv_obj_set_style_text_font(s_nameInput, &my_font_18, 0);
    auto *kb = lv_keyboard_create(s_dlg);
    lv_obj_set_align(kb, LV_ALIGN_TOP_LEFT);
    lv_obj_set_pos(kb, 0, 108);
    lv_obj_set_size(kb, UiMetrics::screenW(), UiMetrics::screenH() - 108);
    lv_obj_set_style_text_font(kb, &my_font_18, 0);
    lv_keyboard_set_textarea(kb, s_nameInput);
    lv_obj_add_event_cb(kb, [](lv_event_t *) {
        snprintf(s_typed, sizeof(s_typed) - 1, "%s", s_nameInput ? lv_textarea_get_text(s_nameInput) : "");
        strcat(s_typed, "\n");
        s_typedPos = 0;
        s_typedNext = nowMs();
        closeAll();
    }, LV_EVENT_READY, nullptr);
    lv_obj_add_event_cb(kb, [](lv_event_t *) { closeAll(); }, LV_EVENT_CANCEL, nullptr);
}

void openNotebook()
{
    newDlg(tr(Str::LOOM_NOTEBOOK), false);
    auto *list = newList();
    const int rowW = UiMetrics::screenW() - 36;
    const int smallW = 64;
    for (int i = 0; i < s_bookN; ++i) {
        auto *row = lv_obj_create(list);
        lv_obj_remove_style_all(row);
        lv_obj_set_size(row, rowW, 46);
        lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
        char text[64];
        snprintf(text, sizeof(text), "%.4s   %.23s", s_book[i].notes, s_book[i].name);
        auto *play = Theme::button(row, text, rowW - 2 * (smallW + 6), 46, Theme::GREEN);
        lv_obj_set_pos(play, 0, 0);
        lv_obj_add_event_cb(play, [](lv_event_t *e) { playEntry(int(reinterpret_cast<intptr_t>(lv_event_get_user_data(e))), false); },
                            LV_EVENT_CLICKED, reinterpret_cast<void *>(intptr_t(i)));
        auto *rev = Theme::button(row, "<<", smallW, 46, Theme::BLUE);
        lv_obj_set_pos(rev, rowW - 2 * smallW - 6, 0);
        lv_obj_add_event_cb(rev, [](lv_event_t *e) { playEntry(int(reinterpret_cast<intptr_t>(lv_event_get_user_data(e))), true); },
                            LV_EVENT_CLICKED, reinterpret_cast<void *>(intptr_t(i)));
        auto *del = Theme::button(row, LV_SYMBOL_TRASH, smallW, 46, Theme::RED);
        lv_obj_set_pos(del, rowW - smallW, 0);
        lv_obj_add_event_cb(del, [](lv_event_t *e) {
            const int k = int(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
            if (k < 0 || k >= s_bookN) return;
            for (int j = k; j + 1 < s_bookN; ++j) s_book[j] = s_book[j + 1];
            --s_bookN;
            saveBook();
            openNotebook();
        }, LV_EVENT_CLICKED, reinterpret_cast<void *>(intptr_t(i)));
    }
    auto *add = Theme::button(list, tr(Str::LOOM_SAVE_LAST), rowW, 46, Theme::BLUE);
    if (s_bookN >= MAX_BOOK) lv_obj_add_state(add, LV_STATE_DISABLED);
    lv_obj_add_event_cb(add, [](lv_event_t *) {
        if (!s_draft[0]) {
            showStatus(tr(Str::LOOM_NEED_NOTES));
            closeAll();
            return;
        }
        memcpy(s_pendingNotes, s_draft, 4);
        s_pendingNotes[4] = 0;
        openNameEntry();
    }, LV_EVENT_CLICKED, nullptr);
}

// Hints: hints.txt in the game folder, one line per room: "room|hint 1|hint 2|hint 3" (# starts a comment).
// The player reveals them one by one.
constexpr int HINT_MAX = 6;
char s_hintBuf[1400];
const char *s_hintTier[HINT_MAX];
int s_hintCount = 0;
int s_hintShown = 0;
int s_hintRoom = -1;
lv_obj_t *s_hintText = nullptr;
lv_obj_t *s_hintBtn = nullptr;

void loadHints(int room)
{
    s_hintCount = 0;
    char path[160];
    snprintf(path, sizeof(path), "%s/hints.txt", dataDir());
    BoardSd::Guard g;
    FILE *f = fopen(path, "r");
    if (!f) return;
    char line[sizeof(s_hintBuf)];
    while (fgets(line, sizeof(line), f)) {
        if (line[0] == '#') continue;
        char *end = nullptr;
        const long r = strtol(line, &end, 10);
        if (end == line || *end != '|' || r != room) continue;
        memcpy(s_hintBuf, end + 1, strlen(end + 1) + 1);
        s_hintBuf[strcspn(s_hintBuf, "\r\n")] = 0;
        char *p = s_hintBuf;
        while (s_hintCount < HINT_MAX) {
            s_hintTier[s_hintCount++] = p;
            char *bar = strchr(p, '|');
            if (!bar) break;
            *bar = 0;
            p = bar + 1;
        }
        break;
    }
    fclose(f);
}

void refreshHint()
{
    char room[48];
    snprintf(room, sizeof(room), "%s %d", tr(Str::HINT_ROOM), s_hintRoom);
    if (s_hintCount == 0) {
        char text[200];
        snprintf(text, sizeof(text), "%s\n\n%s", room, tr(Str::HINT_NONE));
        lv_label_set_text(s_hintText, text);
        lv_obj_add_flag(s_hintBtn, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    static char text[1700];
    int n = snprintf(text, sizeof(text), "%s", room);
    for (int i = 0; i < s_hintShown && i < s_hintCount && n < int(sizeof(text)) - 4; ++i)
        n += snprintf(text + n, sizeof(text) - n, "\n\n%d. %s", i + 1, s_hintTier[i]);
    lv_label_set_text(s_hintText, text);
    if (s_hintShown >= s_hintCount) lv_obj_add_flag(s_hintBtn, LV_OBJ_FLAG_HIDDEN);
}

void openHint()
{
    newDlg(tr(Str::HINT_MENU), false);
    s_hintRoom = OtrScumm::currentRoom();
    s_hintShown = 0;
    loadHints(s_hintRoom);
    s_hintText = Theme::label(s_dlg, "", &my_font_18);
    lv_obj_set_width(s_hintText, UiMetrics::screenW() - 32);
    lv_label_set_long_mode(s_hintText, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_pos(s_hintText, 16, 64);
    s_hintBtn = Theme::button(s_dlg, tr(Str::HINT_NEXT), UiMetrics::screenW() - 32, 52, Theme::GREEN);
    lv_obj_align(s_hintBtn, LV_ALIGN_BOTTOM_MID, 0, -10);
    lv_obj_add_event_cb(s_hintBtn, [](lv_event_t *) {
        if (s_hintShown < s_hintCount) ++s_hintShown;
        refreshHint();
    }, LV_EVENT_CLICKED, nullptr);
    refreshHint();
}

void openMenu()
{
    newDlg(tr(Str::LOOM_MENU), true);
    auto *list = newList();
    const int rowW = UiMetrics::screenW() - 36;
    auto add = [&](const char *text, uint32_t color, void (*fn)()) {
        auto *b = Theme::button(list, text, rowW, 56, color);
        lv_obj_add_event_cb(b, [](lv_event_t *e) { reinterpret_cast<void (*)()>(lv_event_get_user_data(e))(); },
                            LV_EVENT_CLICKED, reinterpret_cast<void *>(fn));
    };
    add(tr(Str::SKY_SAVE), Theme::BLUE, [] { openSlots(true); });
    add(tr(Str::SKY_LOAD), Theme::BLUE, [] { openSlots(false); });
    if (!s_tentacle) add(tr(Str::LOOM_NOTEBOOK), Theme::GREEN, [] { openNotebook(); });
    add(tr(Str::HINT_MENU), Theme::GREEN, [] { openHint(); });
    add(tr(Str::SKY_SETTINGS), Theme::MUTED, [] { openSettings(); });
}

void tick(lv_timer_t *)
{
    if (s_resultPending) {
        const int r = OtrSky::takeResult();
        if (r) {
            s_resultPending = false;
            showStatus(r == 1 ? tr(s_resultIsSave ? Str::SKY_SAVED : Str::SKY_LOADED)
                       : r == -2 ? tr(Str::SKY_NOT_NOW)
                                 : tr(s_resultIsSave ? Str::SKY_SAVE_FAIL : Str::SKY_LOAD_ERR));
        }
    }
    if (s_typed[s_typedPos] && int32_t(nowMs() - s_typedNext) >= 0) {
        OtrSky::pressKey(s_typed[s_typedPos++] == '\n' ? 13 : s_typed[s_typedPos - 1]);
        s_typedNext = nowMs() + 130;
        if (!s_typed[s_typedPos]) { s_typed[0] = 0; s_typedPos = 0; }
    }
    if (s_statusUntil && int32_t(nowMs() - s_statusUntil) > 0 && !s_ended) {
        s_statusUntil = 0;
        if (s_status) lv_label_set_text(s_status, "");
    }
    const bool frame = OtrSky::copyFrame(s_pix, s_pal, &s_seq);
    const bool cursor = OtrSky::copyCursor(s_cursor, &s_cursorSeq);
    if (frame || cursor || s_ptrDirty) {
        s_ptrDirty = false;
        redraw();
    }
    const OtrSky::State st = OtrSky::state();
    if (!s_ended && (st == OtrSky::State::Ended || st == OtrSky::State::Failed)) {
        s_ended = true;
        lv_label_set_text(s_status, st == OtrSky::State::Failed ? tr(Str::SKY_LOAD_FAIL) : tr(Str::SKY_ENDED));
        const char *why = OtrSky::failReason();
        if (st == OtrSky::State::Failed && why && *why) ESP_LOGW(TAG, "engine failed: %s", why);
    }
}

}  // namespace

void show()
{
    s_tentacle = false;
    s_mi = 0;
    s_session.file = "/loom_stats.bin";
    s_session.tag = "loom";
    if (GameMode::enterFor(bootTag("loom"))) return;   // Reboots into the lean game mode first
    s_session.chosen = false;
    GamePlayers::pick(s_session, launch);
}

void showTentacle()
{
    s_tentacle = true;
    s_mi = 0;
    s_session.file = "/tentacle_stats.bin";
    s_session.tag = "tentacle";
    if (GameMode::enterFor(bootTag("tentacle"))) return;
    s_session.chosen = false;
    GamePlayers::pick(s_session, launch);
}

void showMonkey(int episode)
{
    s_tentacle = true;
    s_mi = episode == 2 ? 2 : 1;
    s_session.file = s_mi == 2 ? "/monkey2_stats.bin" : "/monkey_stats.bin";
    s_session.tag = s_mi == 2 ? "monkey2" : "monkey";
    if (GameMode::enterFor(bootTag(s_session.tag))) return;
    s_session.chosen = false;
    GamePlayers::pick(s_session, launch);
}

void showIndy(int episode)
{
    s_tentacle = true;
    s_mi = episode == 3 ? 3 : 4;
    s_session.file = s_mi == 3 ? "/indy3_stats.bin" : "/indy4_stats.bin";
    s_session.tag = s_mi == 3 ? "indy3" : "indy4";
    if (GameMode::enterFor(bootTag(s_session.tag))) return;
    s_session.chosen = false;
    GamePlayers::pick(s_session, launch);
}

void showSq1()
{
    s_tentacle = true;
    s_mi = 6;
    s_session.file = "/sq1_stats.bin";
    s_session.tag = "sq1";
    if (GameMode::enterFor(bootTag(s_session.tag))) return;
    s_session.chosen = false;
    GamePlayers::pick(s_session, launch);
}

void showPq1()
{
    s_tentacle = true;
    s_mi = 8;
    s_session.file = "/pq1_stats.bin";
    s_session.tag = "pq1";
    if (GameMode::enterFor(bootTag(s_session.tag))) return;
    s_session.chosen = false;
    GamePlayers::pick(s_session, launch);
}

void showPq2()
{
    s_tentacle = true;
    s_mi = 9;
    s_session.file = "/pq2_stats.bin";
    s_session.tag = "pq2";
    if (GameMode::enterFor(bootTag(s_session.tag))) return;
    s_session.chosen = false;
    GamePlayers::pick(s_session, launch);
}

void showSq3()
{
    s_tentacle = true;
    s_mi = 10;
    s_session.file = "/sq3_stats.bin";
    s_session.tag = "sq3";
    if (GameMode::enterFor(bootTag(s_session.tag))) return;
    s_session.chosen = false;
    GamePlayers::pick(s_session, launch);
}

void showSq1Vga()
{
    s_tentacle = true;
    s_mi = 11;
    s_session.file = "/sq1vga_stats.bin";
    s_session.tag = "sq1vga";
    if (GameMode::enterFor(bootTag(s_session.tag))) return;
    s_session.chosen = false;
    GamePlayers::pick(s_session, launch);
}

void showSq4()
{
    s_tentacle = true;
    s_mi = 12;
    s_session.file = "/sq4_stats.bin";
    s_session.tag = "sq4";
    if (GameMode::enterFor(bootTag(s_session.tag))) return;
    s_session.chosen = false;
    GamePlayers::pick(s_session, launch);
}

void showSq5()
{
    s_tentacle = true;
    s_mi = 13;
    s_session.file = "/sq5_stats.bin";
    s_session.tag = "sq5";
    if (GameMode::enterFor(bootTag(s_session.tag))) return;
    s_session.chosen = false;
    GamePlayers::pick(s_session, launch);
}

void showPq3()
{
    s_tentacle = true;
    s_mi = 14;
    s_session.file = "/pq3_stats.bin";
    s_session.tag = "pq3";
    if (GameMode::enterFor(bootTag(s_session.tag))) return;
    s_session.chosen = false;
    GamePlayers::pick(s_session, launch);
}

void showGoldRush()
{
    s_tentacle = true;
    s_mi = 15;
    s_session.file = "/goldrush_stats.bin";
    s_session.tag = "goldrush";
    if (GameMode::enterFor(bootTag(s_session.tag))) return;
    s_session.chosen = false;
    GamePlayers::pick(s_session, launch);
}

void showLb1()
{
    s_tentacle = true;
    s_mi = 16;
    s_session.file = "/lb1_stats.bin";
    s_session.tag = "lb1";
    if (GameMode::enterFor(bootTag(s_session.tag))) return;
    s_session.chosen = false;
    GamePlayers::pick(s_session, launch);
}

void showLb2()
{
    s_tentacle = true;
    s_mi = 17;
    s_session.file = "/lb2_stats.bin";
    s_session.tag = "lb2";
    if (GameMode::enterFor(bootTag(s_session.tag))) return;
    s_session.chosen = false;
    GamePlayers::pick(s_session, launch);
}

void showDrb()
{
    s_tentacle = true;
    s_mi = 18;
    s_session.file = "/drbrain_stats.bin";
    s_session.tag = "drbrain";
    if (GameMode::enterFor(bootTag(s_session.tag))) return;
    s_session.chosen = false;
    GamePlayers::pick(s_session, launch);
}

void showMh1()
{
    s_tentacle = true;
    s_mi = 19;
    s_session.file = "/mh1_stats.bin";
    s_session.tag = "mh1";
    if (GameMode::enterFor(bootTag(s_session.tag))) return;
    s_session.chosen = false;
    GamePlayers::pick(s_session, launch);
}

void showMh2()
{
    s_tentacle = true;
    s_mi = 20;
    s_session.file = "/mh2_stats.bin";
    s_session.tag = "mh2";
    if (GameMode::enterFor(bootTag(s_session.tag))) return;
    s_session.chosen = false;
    GamePlayers::pick(s_session, launch);
}

void showSq2()
{
    s_tentacle = true;
    s_mi = 7;
    s_session.file = "/sq2_stats.bin";
    s_session.tag = "sq2";
    if (GameMode::enterFor(bootTag(s_session.tag))) return;
    s_session.chosen = false;
    GamePlayers::pick(s_session, launch);
}

void showZak()
{
    s_tentacle = true;
    s_mi = 5;
    s_session.file = "/zak_stats.bin";
    s_session.tag = "zak";
    if (GameMode::enterFor(bootTag(s_session.tag))) return;
    s_session.chosen = false;
    GamePlayers::pick(s_session, launch);
}

namespace {
uint32_t layoutColor(const char *name)
{
    if (!strcasecmp(name, "blue")) return Theme::BLUE;
    if (!strcasecmp(name, "red")) return Theme::RED;
    if (!strcasecmp(name, "green")) return Theme::GREEN;
    if (!strcasecmp(name, "accent")) return Theme::ACCENT;
    if (!strcasecmp(name, "gold")) return 0xF2B632;
    if (!strcasecmp(name, "teal")) return 0x2DD4BF;
    return Theme::MUTED;
}

GameIni::ScummAct s_acts[GameIni::kMaxButtons];

void layoutAction(lv_event_t *e)
{
    const auto *a = static_cast<const GameIni::ScummAct *>(lv_event_get_user_data(e));
    switch (a->kind) {
    case GameIni::ScummAct::Key: OtrSky::pressKey(a->code); break;
    case GameIni::ScummAct::Back: leave(); break;
    case GameIni::ScummAct::Skip: OtrSky::skipLine(); break;
    case GameIni::ScummAct::Pause:
        s_pausedOn = !s_pausedOn;
        OtrSky::setPaused(s_pausedOn);
        lv_obj_set_style_bg_color(static_cast<lv_obj_t *>(lv_event_get_current_target(e)),
                                  lv_color_hex(s_pausedOn ? Theme::GREEN : Theme::MUTED), 0);
        break;
    case GameIni::ScummAct::Menu: if (!s_dlgOpen) openMenu(); break;
    case GameIni::ScummAct::LClick: padClick(false); break;
    case GameIni::ScummAct::RClick: padClick(true); break;
    case GameIni::ScummAct::Type: openTyping(); break;
    case GameIni::ScummAct::DraftFwd: if (!s_tentacle) replayDraft(false); break;
    case GameIni::ScummAct::DraftRev: if (!s_tentacle) replayDraft(true); break;
    case GameIni::ScummAct::Note: if (!s_tentacle) playNote(char(a->code)); break;
    }
}

// Buttons and touch pad of the game.ini layout (positions are tenths of a percent of the screen).
void buildLayoutControls(lv_obj_t *screen, int sw, int sh)
{
    const GameIni::Layout::Pad &p = s_layout.pad;
    if (p.present) {
        auto *pad = lv_obj_create(screen);
        lv_obj_remove_style_all(pad);
        lv_obj_set_size(pad, p.w * sw / 1000, p.h * sh / 1000);
        lv_obj_set_pos(pad, p.x * sw / 1000, p.y * sh / 1000);
        lv_obj_set_style_bg_color(pad, lv_color_hex(0x303030), 0);
        lv_obj_set_style_bg_opa(pad, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(pad, 8, 0);
        lv_obj_remove_flag(pad, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(pad, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(pad, padEvent, LV_EVENT_ALL, nullptr);
    }
    for (int i = 0; i < s_layout.nButtons; ++i) {
        const GameIni::ButtonDef &d = s_layout.buttons[i];
        if (!GameIni::resolveScumm(d.keys, s_acts[i])) continue;
        const char *text = d.label;
        if (s_acts[i].kind == GameIni::ScummAct::Back && !strcmp(text, "<")) text = LV_SYMBOL_LEFT;
        auto *b = Theme::button(screen, text, d.w * sw / 1000, d.h * sh / 1000, layoutColor(d.color));
        lv_obj_set_pos(b, d.x * sw / 1000, d.y * sh / 1000);
        lv_obj_add_event_cb(b, layoutAction, LV_EVENT_CLICKED, &s_acts[i]);
    }
}

void launch()
{
    AppWeb::suspend();   // Frees RAM for the engine; no file transfer while the game runs
    snprintf(s_saveDir, sizeof(s_saveDir), "%s/%s%u", saveRoot(), s_session.id ? "p" : "guest", s_session.id ? unsigned(s_session.id) : 0u);
    {
        BoardSd::Guard g;
        BoardSd::ensureDir(s_saveDir);
    }
    OtrSky::setSaveDir(s_saveDir);
    loadSettings();
    loadBook();
    s_dlgOpen = false;
    s_resultPending = false;
    s_statusUntil = 0;
    if (!(s_specOn ? OtrScumm::startSpec(s_spec, dataDir()) : s_mi == 15 ? OtrScumm::startAgi(4, dataDir()) : s_mi >= 19 ? OtrScumm::startAgi(s_mi - 14, dataDir()) : s_mi >= 9 ? OtrScumm::startSci(s_mi - 8, dataDir()) : s_mi >= 6 ? OtrScumm::startAgi(s_mi - 5, dataDir()) : s_mi == 5 ? OtrScumm::startZak(dataDir()) : s_mi >= 3 ? OtrScumm::startIndy(s_mi, dataDir()) : s_mi ? OtrScumm::startMonkey(s_mi, dataDir()) : s_tentacle ? OtrScumm::startTentacle(dataDir()) : OtrScumm::startLoom(dataDir()))) {
        AppWeb::resume();
        const char *why = OtrSky::failReason();
        ESP_LOGW(TAG, "cannot start: %s", why ? why : "?");
        messageScreen(tr(gameNoData()));
        return;
    }
    Audio::setExternal([](int32_t *acc, int n, int gainQ8, void *) { OtrSky::audioRender(acc, n, gainQ8); }, nullptr);
    if (s_specOn ? !strcmp(s_spec.music, "soundfont") : (s_tentacle && s_mi != 1 && s_mi != 3 && s_mi != 5 && s_mi < 6)) startSynth();

    if (!Display::setLandscape(true, Config::get().karaFlip != 0)) {
        stopGame();
        messageScreen(tr(Str::SKY_LOAD_FAIL));
        return;
    }
    freeBuffers();
    s_viewW = LV_MIN(UiMetrics::screenW() - SIDE_W, VIEW_MAX_W);
    s_viewH = SkyTouch::viewH(s_viewW);
    if (s_viewH > UiMetrics::screenH() - 40) {
        s_viewH = UiMetrics::screenH() - 40;
        s_viewW = s_viewH * SkyTouch::GAME_W / SkyTouch::GAME_H;
    }
    s_viewX = s_viewY = 0;
    if (s_useLayout && (s_layout.aspectW || s_layout.hasMargin)) {
        // Largest picture of the given shape inside the screen minus the margins, centred there.
        const int sw = UiMetrics::screenW(), sh = UiMetrics::screenH();
        const int aw = s_layout.aspectW > 0 ? s_layout.aspectW : SkyTouch::GAME_W;
        const int ah = s_layout.aspectH > 0 ? s_layout.aspectH : SkyTouch::GAME_H;
        const int mL = s_layout.margin[0] * sw / 1000, mT = s_layout.margin[1] * sh / 1000;
        const int availW = sw - mL - s_layout.margin[2] * sw / 1000;
        const int availH = sh - mT - s_layout.margin[3] * sh / 1000;
        int w = availW, h = w * ah / aw;
        if (h > availH) {
            h = availH;
            w = h * aw / ah;
        }
        if (w >= 64 && h >= 40) {
            s_viewW = w;
            s_viewH = h;
            s_viewX = mL + (availW - w) / 2;
            s_viewY = mT + (availH - h) / 2;
        }
    }
    const bool custom = s_useLayout && (s_layout.nButtons > 0 || s_layout.pad.present);
    s_stride = lv_draw_buf_width_to_stride(s_viewW, LV_COLOR_FORMAT_RGB565) / 2;
    s_pix = static_cast<uint8_t *>(heap_caps_calloc(OtrSky::PIXELS, 1, MALLOC_CAP_SPIRAM));
    s_pal = static_cast<uint8_t *>(heap_caps_calloc(768, 1, MALLOC_CAP_8BIT));
    s_lut = static_cast<uint16_t *>(heap_caps_calloc(256, sizeof(uint16_t), MALLOC_CAP_8BIT));
    s_xmap = static_cast<int *>(heap_caps_calloc(size_t(s_viewW), sizeof(int), MALLOC_CAP_8BIT));
    s_fb = static_cast<uint16_t *>(heap_caps_aligned_calloc(64, s_stride * s_viewH, 2, MALLOC_CAP_SPIRAM));
    if (!s_pix || !s_pal || !s_lut || !s_xmap || !s_fb) {
        stopGame();
        freeBuffers();
        Display::setLandscape(false);
        messageScreen(tr(Str::SKY_LOAD_FAIL));
        return;
    }
    for (int x = 0; x < s_viewW; ++x) s_xmap[x] = x * SkyTouch::GAME_W / s_viewW;
    s_seq = 0;
    s_cursorSeq = 0;
    s_cursor = OtrSky::Cursor();
    s_ptrDirty = false;
    s_ended = false;
    s_pausedOn = false;
    memset(s_draft, 0, sizeof(s_draft));
    OtrSky::setFast(false);
    OtrSky::setPaused(false);

    Theme::setStatusShareAvailable(false);
    auto *screen = Theme::screen();
    if (!custom) {
    const int sideX = s_viewW + 6;
    const int bw = SIDE_W - 12, bh = 46;
    auto *back = Theme::button(screen, LV_SYMBOL_LEFT, bw, bh, Theme::MUTED);
    lv_obj_set_pos(back, sideX, 4);
    lv_obj_add_event_cb(back, [](lv_event_t *) { leave(); }, LV_EVENT_CLICKED, nullptr);

    auto *skip = Theme::button(screen, tr(Str::SKY_SKIP_LINE), bw, bh, Theme::BLUE);
    lv_obj_set_pos(skip, sideX, 4 + (bh + 6));
    lv_obj_add_event_cb(skip, [](lv_event_t *) { OtrSky::skipLine(); }, LV_EVENT_CLICKED, nullptr);

    auto *pause = Theme::button(screen, tr(Str::SKY_PAUSE), bw, bh, Theme::MUTED);
    lv_obj_set_pos(pause, sideX, 4 + 2 * (bh + 6));
    lv_obj_add_event_cb(pause, [](lv_event_t *e) {
        s_pausedOn = !s_pausedOn;
        OtrSky::setPaused(s_pausedOn);
        lv_obj_set_style_bg_color(static_cast<lv_obj_t *>(lv_event_get_current_target(e)),
                                  lv_color_hex(s_pausedOn ? Theme::GREEN : Theme::MUTED), 0);
    }, LV_EVENT_CLICKED, nullptr);

    auto *menu = Theme::button(screen, tr(Str::LOOM_MENU), bw, bh, Theme::BLUE);
    lv_obj_set_pos(menu, sideX, 4 + 3 * (bh + 6));
    lv_obj_add_event_cb(menu, [](lv_event_t *) { if (!s_dlgOpen) openMenu(); }, LV_EVENT_CLICKED, nullptr);

    const int padY = 4 + 4 * (bh + 6);
    const int padH = LV_MAX(60, UiMetrics::screenH() - padY - bh - 10);
    auto *pad = lv_obj_create(screen);
    lv_obj_remove_style_all(pad);
    lv_obj_set_size(pad, bw, padH);
    lv_obj_set_pos(pad, sideX, padY);
    lv_obj_set_style_bg_color(pad, lv_color_hex(0x303030), 0);
    lv_obj_set_style_bg_opa(pad, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(pad, 8, 0);
    lv_obj_remove_flag(pad, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(pad, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(pad, padEvent, LV_EVENT_ALL, nullptr);
    const int hw = (bw - 6) / 2;
    auto *lb = Theme::button(screen, "L", hw, bh, Theme::BLUE);
    lv_obj_set_pos(lb, sideX, padY + padH + 6);
    lv_obj_add_event_cb(lb, [](lv_event_t *) { padClick(false); }, LV_EVENT_CLICKED, nullptr);
    auto *rb = Theme::button(screen, "R", hw, bh, Theme::BLUE);
    lv_obj_set_pos(rb, sideX + hw + 6, padY + padH + 6);
    lv_obj_add_event_cb(rb, [](lv_event_t *) { padClick(true); }, LV_EVENT_CLICKED, nullptr);
    }

    s_canvas = lv_canvas_create(screen);
    lv_canvas_set_buffer(s_canvas, s_fb, s_viewW, s_viewH, LV_COLOR_FORMAT_RGB565);
    lv_obj_set_pos(s_canvas, s_viewX, s_viewY);
    lv_obj_set_clickable(s_canvas, true);
    lv_obj_remove_flag(s_canvas, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(s_canvas, touchEvent, LV_EVENT_ALL, nullptr);

    s_status = Theme::label(screen, "", &my_font_14, Theme::MUTED);
    lv_obj_set_width(s_status, s_viewW - 8);
    lv_label_set_long_mode(s_status, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_pos(s_status, s_viewX + 4, s_viewY + s_viewH - 22);
    if (custom) buildLayoutControls(screen, UiMetrics::screenW(), UiMetrics::screenH());

    // Distaff keys and draft replay under the picture
    if (!custom) {
    const int keyY = s_viewH + 4;
    const int keyH = LV_MAX(32, UiMetrics::screenH() - keyY - 4);
    const int kw = (s_viewW - 9 * 4) / 10;
    static const char NOTES[8] = {'c', 'd', 'e', 'f', 'g', 'a', 'b', 'C'};
    for (int i = 0; i < (s_tentacle ? 0 : 8); ++i) {
        const char label[2] = {NOTES[i], 0};
        auto *kb = Theme::button(screen, label, kw, keyH, Theme::BLUE);
        lv_obj_set_pos(kb, i * (kw + 4), keyY);
        lv_obj_add_event_cb(kb, [](lv_event_t *e) { playNote(char(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)))); },
                            LV_EVENT_CLICKED, reinterpret_cast<void *>(intptr_t(NOTES[i])));
    }
    if (!s_tentacle) {
        auto *fwd = Theme::button(screen, ">>", kw, keyH, Theme::GREEN);
        lv_obj_set_pos(fwd, 8 * (kw + 4), keyY);
        lv_obj_add_event_cb(fwd, [](lv_event_t *) { replayDraft(false); }, LV_EVENT_CLICKED, nullptr);
        auto *rev = Theme::button(screen, "<<", kw, keyH, Theme::GREEN);
        lv_obj_set_pos(rev, 9 * (kw + 4), keyY);
        lv_obj_add_event_cb(rev, [](lv_event_t *) { replayDraft(true); }, LV_EVENT_CLICKED, nullptr);
    }
    if (s_mi >= 6) {
        // AGI parser: keyboard dialog, arrows (17..20), stop (21, keypad 5), backspace and Enter
        static const struct { const char *label; int key; } AK[] = {
            {nullptr, 0}, {LV_SYMBOL_UP, 17}, {LV_SYMBOL_DOWN, 18}, {LV_SYMBOL_LEFT, 20}, {LV_SYMBOL_RIGHT, 19}, {LV_SYMBOL_STOP, 21}, {LV_SYMBOL_BACKSPACE, 8}, {LV_SYMBOL_NEW_LINE, 13}};
        const int aw = (s_viewW - 7 * 4) / 8;
        for (int i = 0; i < 8; ++i) {
            auto *kb = Theme::button(screen, i ? AK[i].label : tr(Str::AGI_TYPE), aw, keyH, i ? Theme::BLUE : Theme::GREEN);
            lv_obj_set_pos(kb, i * (aw + 4), keyY);
            lv_obj_add_event_cb(kb, [](lv_event_t *e) {
                const int k = int(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
                if (k) OtrSky::pressKey(k); else openTyping();
            }, LV_EVENT_CLICKED, reinterpret_cast<void *>(intptr_t(AK[i].key)));
        }
    }
    if (s_mi == 2 || s_mi == 3) {
        // MI2 code-wheel screen: digits, backspace and Enter. Indy3 fist fights: keys 1-9 only.
        static const char *KEYS[12] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "0", LV_SYMBOL_BACKSPACE, LV_SYMBOL_NEW_LINE};
        const int nKeys = s_mi == 3 ? 9 : 12;
        const int mw = (s_viewW - (nKeys - 1) * 3) / nKeys;
        for (int i = 0; i < nKeys; ++i) {
            auto *kb = Theme::button(screen, KEYS[i], mw, keyH, i < 10 ? Theme::BLUE : Theme::GREEN);
            lv_obj_set_pos(kb, i * (mw + 3), keyY);
            lv_obj_add_event_cb(kb, [](lv_event_t *e) {
                OtrSky::pressKey(int(reinterpret_cast<intptr_t>(lv_event_get_user_data(e))));
            }, LV_EVENT_CLICKED, reinterpret_cast<void *>(intptr_t(i < 9 ? '1' + i : i == 9 ? '0' : i == 10 ? 8 : 13)));
        }
    }
    }
    auto *timer = lv_timer_create(tick, 40, nullptr);
    lv_obj_add_event_cb(screen, [](lv_event_t *event) {
        if (lv_event_get_code(event) != LV_EVENT_DELETE) return;
        lv_timer_delete(static_cast<lv_timer_t *>(lv_event_get_user_data(event)));
        BleHid::stop();
        BleHid::stop(BleHid::Kind::Mouse);
        stopGame();
        freeBuffers();
    }, LV_EVENT_DELETE, timer);

    Theme::loadScreen(screen);
    if (BleHid::hasSaved()) {
        // A paired BLE keyboard types into the parser (AGI/SCI) and plays Loom notes next to the touch input
        BleHid::autoConnect([](uint8_t usage, uint8_t mods, bool down) {
            if (!down) return;
            int key = 0;
            switch (usage) {
            case 0x52: key = 17; break;   // Up
            case 0x51: key = 18; break;   // Down
            case 0x4F: key = 19; break;   // Right
            case 0x50: key = 20; break;   // Left
            case 0x5D: key = 21; break;   // Keypad 5 = stop
            default: {
                BleHidMap::XtKey k{};
                if (BleHidMap::map(usage, mods & 0xEE, k) && k.ascii >= 8 && k.ascii < 127) key = k.ascii;
            }
            }
            if (key) OtrSky::pressKey(key);
        });
    }
    if (BleHid::hasSaved(BleHid::Kind::Mouse)) {
        // A paired BLE mouse moves the pointer like the touch pad and clicks with its left/right buttons
        BleHid::autoConnectMouse([](int dx, int dy, int, uint8_t buttons) {
            static uint8_t prev = 0;
            if (dx || dy) {
                s_ptrX = LV_CLAMP(0, s_ptrX + dx, SkyTouch::GAME_W - 1);
                s_ptrY = LV_CLAMP(0, s_ptrY + dy, SkyTouch::GAME_H - 1);
                s_ptrDirty = true;
                OtrSky::pointerMove(s_ptrX, s_ptrY);
            }
            const uint8_t pressed = (uint8_t)(buttons & ~prev);
            prev = buttons;
            if (pressed & 1) padClick(false);
            else if (pressed & 2) padClick(true);
        });
    }
}
}  // namespace

bool showLibrary(const char *game, const char *dir, const char *bootId, const GameIni::Layout *layout)
{
    s_useLayout = layout && (layout->aspectW || layout->hasMargin || layout->nButtons > 0 || layout->pad.present);
    if (s_useLayout) s_layout = *layout;
    struct Entry { const char *name; void (*fn)(); };
    static const Entry kTable[] = {
        {"loom", show}, {"tentacle", showTentacle}, {"zak", showZak},
        {"monkey", [] { showMonkey(1); }}, {"monkey2", [] { showMonkey(2); }},
        {"indy3", [] { showIndy(3); }}, {"indy4", [] { showIndy(4); }},
        {"sq1", showSq1}, {"sq2", showSq2}, {"sq3", showSq3}, {"sq4", showSq4}, {"sq5", showSq5},
        {"sq1vga", showSq1Vga}, {"pq1", showPq1}, {"pq2", showPq2}, {"pq3", showPq3},
        {"lb1", showLb1}, {"lb2", showLb2}, {"drbrain", showDrb}, {"mh1", showMh1}, {"mh2", showMh2},
        {"goldrush", showGoldRush},
    };
    for (const Entry &e : kTable) {
        if (strcmp(e.name, game)) continue;
        if (strlen(dir) >= sizeof(s_libDir)) return false;
        snprintf(s_libDir, sizeof(s_libDir), "%s", dir);
        snprintf(s_libSave, sizeof(s_libSave), "%s/saves", dir);
        snprintf(s_libId, sizeof(s_libId), "%s", bootId);
        e.fn();
        return true;
    }
    return false;
}

static void fillSpec(const GameIni::Game &g, OtrScumm::Spec &s)
{
    snprintf(s.gameId, sizeof(s.gameId), "%s", g.gameId);
    s.version = g.version;
    snprintf(s.pattern, sizeof(s.pattern), "%s", g.pattern);
    snprintf(s.index, sizeof(s.index), "%s", g.index);
    snprintf(s.features, sizeof(s.features), "%s", g.features);
    snprintf(s.platform, sizeof(s.platform), "%s", g.platform);
    snprintf(s.music, sizeof(s.music), "%s", g.music);
    snprintf(s.files, sizeof(s.files), "%s", g.files);
    snprintf(s.variant, sizeof(s.variant), "%s", g.variant);
}

bool specGame(const GameIni::Game &g)
{
    OtrScumm::Spec s;
    fillSpec(g, s);
    return OtrScumm::specValid(s);
}

bool showSpec(const GameIni::Game &g, const char *dir, const char *bootId)
{
    if (strlen(dir) >= sizeof(s_libDir)) return false;
    fillSpec(g, s_spec);
    s_specOn = true;
    s_useLayout = g.layout.aspectW || g.layout.hasMargin || g.layout.nButtons > 0 || g.layout.pad.present;
    if (s_useLayout) s_layout = g.layout;
    snprintf(s_libDir, sizeof(s_libDir), "%s", dir);
    snprintf(s_libSave, sizeof(s_libSave), "%s/saves", dir);
    snprintf(s_libId, sizeof(s_libId), "%s", bootId);
    s_tentacle = true;
    s_mi = 0;
    s_session.file = "/spec_stats.bin";
    s_session.tag = "spec";
    if (GameMode::enterFor(bootTag("spec"))) return true;
    s_session.chosen = false;
    GamePlayers::pick(s_session, launch);
    return true;
}

bool libraryGame(const char *game)
{
    static const char *const k[] = {"loom", "tentacle", "zak", "monkey", "monkey2", "indy3", "indy4", "sq1", "sq2", "sq3", "sq4", "sq5",
                                    "sq1vga", "pq1", "pq2", "pq3", "lb1", "lb2", "drbrain", "mh1", "mh2", "goldrush"};
    for (const char *n : k) if (!strcmp(n, game)) return true;
    return false;
}
}  // namespace UiLoom
