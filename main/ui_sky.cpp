#include "ui_sky.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include "app_config.h"
#include "app_web.h"
#include "board_audio.h"
#include "board_display.h"
#include "board_sd.h"
#include "hw_profile.h"
#include "otr_synth.h"
#include <dirent.h>
#include <strings.h>
#include <string>
#include <vector>
#include <algorithm>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "game_mode.h"
#include "game_players.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "lang.h"
#include "my_theme.h"
#include "otr_sky.h"
#include "sky_touch.h"
#include "ui_metrics.h"
#include "ui_yatzy.h"

// Experimental: unverified on hardware. The engine runs in its own task (components/otr_sky); this screen
// scales its 320x200 palette frame in landscape and turns touch into mouse input.
namespace UiSky {
namespace {

constexpr const char *TAG = "sky_ui";
constexpr const char *DATA_DIR = "/sdcard/otr/bass";
constexpr int SIDE_W = 160;           // button column right of the picture in landscape
constexpr int VIEW_MAX_W = 640;      // 2x the 320x200 frame: crisp integer scale, 80 px left below it

uint8_t *s_pix = nullptr;            // 320x200 palette indices from the engine
uint8_t *s_pal = nullptr;            // 256 RGB triplets
uint16_t *s_fb = nullptr;            // scaled RGB565 canvas buffer
uint16_t *s_lut = nullptr;           // palette -> RGB565
int *s_xmap = nullptr;               // canvas column -> source column
size_t s_stride = 0;                 // canvas stride in pixels
int s_viewW = 0, s_viewH = 0;
uint32_t s_seq = 0;
bool s_ended = false;
lv_obj_t *s_canvas = nullptr;
lv_obj_t *s_status = nullptr;
SkyTouch::Gesture s_gesture;
OtrSky::Cursor s_cursor;
uint32_t s_cursorSeq = 0;
int s_ptrX = OtrSky::WIDTH / 2, s_ptrY = OtrSky::HEIGHT / 2;
bool s_ptrDirty = false;
bool s_fastOn = false, s_pausedOn = false;
int s_padAccX = 0, s_padAccY = 0;
GamePlayers::Session s_session{"/bass_stats.bin", "bass"};
lv_obj_t *s_dlg = nullptr;
bool s_dlgWasPaused = false;
bool s_resultPending = false;
bool s_resultIsSave = false;
bool s_dlgSave = false;
int s_sfxVol = 100, s_speechVol = 100, s_musicVol = 70;
bool s_subs = true;

// General MIDI music: the SoundFont synth of the karaoke player, loaded whole in a task while the game starts.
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
    if (tryName(Config::get().karaFont) || tryName("default.sf2")) return true;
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
    if (xTaskCreate(synthTask, "sky_sf2", 8192, nullptr, 4, nullptr) != pdPASS) s_synthLoading = false;
}
char s_cfgPath[140] = "";

void launch();

uint32_t nowMs() { return uint32_t(esp_timer_get_time() / 1000); }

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
}

void closeDialog(bool restorePause)
{
    if (!s_dlg) return;
    lv_obj_delete_async(s_dlg);
    s_dlg = nullptr;
    if (restorePause) OtrSky::setPaused(s_dlgWasPaused);
}

// One last autosave so the player can continue where they left; waits briefly for the engine task.
void autosaveOnLeave()
{
    if (OtrSky::state() != OtrSky::State::Running || !OtrSky::requestSave(0)) return;
    for (int i = 0; i < 40 && !OtrSky::takeResult(); ++i) vTaskDelay(pdMS_TO_TICKS(50));
}

void stopSky()
{
    Audio::setExternal(nullptr, nullptr);   // returns once the mixer task no longer runs the callback
    OtrSky::stop();
    while (s_synthLoading) vTaskDelay(pdMS_TO_TICKS(50));
    OtrSky::setMidiOut(nullptr);
    delete s_synth;
    s_synth = nullptr;
    AppWeb::resume();
}

void leave()
{
    if (!Display::setLandscape(false)) return;   // Keeps the 180-degree setting
    autosaveOnLeave();
    stopSky();
    UiYatzy::showMenu();
}

void messageScreen(const char *text)
{
    Theme::setStatusShareAvailable(false);
    auto *screen = Theme::screen();
    Theme::header(screen, tr(Str::SKY_TITLE));
    auto *msg = Theme::label(screen, text, &my_font_14);
    lv_obj_set_width(msg, UiMetrics::screenW() - 24);
    lv_label_set_long_mode(msg, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_pos(msg, 12, UiMetrics::headerH() + 12);
    auto *back = Theme::button(screen, tr(Str::BTN_BACK), 100, 34, Theme::MUTED);
    lv_obj_align(back, LV_ALIGN_BOTTOM_MID, 0, -6);
    lv_obj_add_event_cb(back, [](lv_event_t *) { UiYatzy::showMenu(); }, LV_EVENT_CLICKED, nullptr);
    Theme::loadScreen(screen);
}

// Draws the engine's cursor sprite at the last touch position, scaled like the frame.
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

// Nearest-neighbour scale of the palette frame into the RGB565 canvas.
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
    if (gy < 4) gy = 0;   // the top edge opens the inventory; make it easy to hit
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

void applyAudio() { OtrSky::setAudio(s_sfxVol, s_speechVol, s_musicVol, s_subs); }

void loadSettings()
{
    s_sfxVol = s_speechVol = 100;
    s_musicVol = 70;
    s_subs = true;
    BoardSd::Guard g;
    if (FILE *f = fopen(s_cfgPath, "r")) {
        int a = 100, b = 100, c = 1, m = 70;
        const int got = fscanf(f, "%d %d %d %d", &a, &b, &c, &m);
        if (got >= 3) {
            s_sfxVol = LV_CLAMP(0, a, 100);
            s_speechVol = LV_CLAMP(0, b, 100);
            s_subs = c != 0;
            if (got >= 4) s_musicVol = LV_CLAMP(0, m, 100);
        }
        fclose(f);
    }
    applyAudio();
}

void saveSettings()
{
    BoardSd::Guard g;
    if (FILE *f = fopen(s_cfgPath, "w")) {
        fprintf(f, "%d %d %d %d\n", s_sfxVol, s_speechVol, s_subs ? 1 : 0, s_musicVol);
        fclose(f);
    }
}

void openSettings()
{
    if (s_dlg || s_ended) return;
    s_dlgWasPaused = s_pausedOn;
    OtrSky::setPaused(true);
    s_dlg = lv_obj_create(lv_screen_active());
    lv_obj_remove_style_all(s_dlg);
    lv_obj_set_size(s_dlg, UiMetrics::screenW(), UiMetrics::screenH());
    lv_obj_set_style_bg_color(s_dlg, lv_color_hex(Theme::BG), 0);
    lv_obj_set_style_bg_opa(s_dlg, LV_OPA_90, 0);
    lv_obj_remove_flag(s_dlg, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_dlg, LV_OBJ_FLAG_CLICKABLE);

    auto *title = Theme::label(s_dlg, tr(Str::SKY_SETTINGS), &my_font_18);
    lv_obj_set_pos(title, 16, 14);
    auto *back = Theme::button(s_dlg, tr(Str::BTN_BACK), 120, 40, Theme::MUTED);
    lv_obj_align(back, LV_ALIGN_TOP_RIGHT, -12, 6);
    lv_obj_add_event_cb(back, [](lv_event_t *) { saveSettings(); closeDialog(true); }, LV_EVENT_CLICKED, nullptr);

    const int w = UiMetrics::screenW() - 60;
    auto addSlider = [&](const char *label, int y, int value, int kind) {
        auto *l = Theme::label(s_dlg, label, &my_font_18);
        lv_obj_set_pos(l, 24, y);
        auto *s = lv_slider_create(s_dlg);
        lv_obj_set_size(s, w, 14);
        lv_obj_set_pos(s, 30, y + 40);
        lv_obj_set_ext_click_area(s, 18);
        lv_slider_set_range(s, 0, 100);
        lv_slider_set_value(s, value, LV_ANIM_OFF);
        lv_obj_set_style_bg_color(s, lv_color_hex(0x404040), LV_PART_MAIN);
        lv_obj_set_style_bg_color(s, Theme::c(Theme::ACCENT), LV_PART_INDICATOR);
        lv_obj_set_style_bg_color(s, lv_color_white(), LV_PART_KNOB);
        lv_obj_set_style_pad_all(s, 8, LV_PART_KNOB);
        lv_obj_add_event_cb(s, [](lv_event_t *e) {
            auto *sl = static_cast<lv_obj_t *>(lv_event_get_target(e));
            const int v = lv_slider_get_value(sl);
            const intptr_t kind = reinterpret_cast<intptr_t>(lv_event_get_user_data(e));
            if (kind == 1) s_speechVol = v; else if (kind == 2) s_musicVol = v; else s_sfxVol = v;
            applyAudio();
        }, LV_EVENT_VALUE_CHANGED, reinterpret_cast<void *>(static_cast<intptr_t>(kind)));
    };
    addSlider(tr(Str::SKY_SFX_VOL), 70, s_sfxVol, 0);
    addSlider(tr(Str::SKY_SPEECH_VOL), 150, s_speechVol, 1);
    addSlider(tr(Str::SKY_MUSIC_VOL), 230, s_musicVol, 2);

    char text[64];
    snprintf(text, sizeof(text), "%s: %s", tr(Str::SKY_SUBTITLES), s_subs ? "ON" : "OFF");
    auto *sub = Theme::button(s_dlg, text, 300, 50, s_subs ? Theme::GREEN : Theme::MUTED);
    lv_obj_set_pos(sub, 24, 315);
    lv_obj_add_event_cb(sub, [](lv_event_t *e) {
        s_subs = !s_subs;
        applyAudio();
        auto *b = static_cast<lv_obj_t *>(lv_event_get_target(e));
        lv_obj_t *lab = lv_obj_get_child(b, 0);
        char t[64];
        snprintf(t, sizeof(t), "%s: %s", tr(Str::SKY_SUBTITLES), s_subs ? "ON" : "OFF");
        if (lab) lv_label_set_text(lab, t);
        lv_obj_set_style_bg_color(b, Theme::c(s_subs ? Theme::GREEN : Theme::MUTED), 0);
    }, LV_EVENT_CLICKED, nullptr);
}

bool slotInfo(int slot, char *out, size_t cap)
{
    char path[160];
    if (!OtrSky::slotPath(slot, path, sizeof(path))) return false;
    BoardSd::Guard g;
    struct stat st;
    if (stat(path, &st) != 0 || st.st_size <= 0) return false;
    struct tm tmv;
    time_t t = st.st_mtime;
    if (t > 1700000000 && localtime_r(&t, &tmv)) {
        strftime(out, cap, "%Y-%m-%d %H:%M", &tmv);
    } else {
        out[0] = 0;
    }
    return true;
}

void slotChosen(lv_event_t *e)
{
    const int slot = static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
    const bool save = s_dlgSave;
    closeDialog(true);
    const bool ok = save ? OtrSky::requestSave(slot) : OtrSky::requestLoad(slot);
    s_resultPending = ok;
    s_resultIsSave = save;
    if (!ok) lv_label_set_text(s_status, tr(save ? Str::SKY_SAVE_FAIL : Str::SKY_LOAD_ERR));
}

void openSlots(bool save)
{
    if (s_dlg || s_ended) return;
    s_dlgSave = save;
    s_dlgWasPaused = s_pausedOn;
    OtrSky::setPaused(true);
    s_dlg = lv_obj_create(lv_screen_active());
    lv_obj_remove_style_all(s_dlg);
    lv_obj_set_size(s_dlg, UiMetrics::screenW(), UiMetrics::screenH());
    lv_obj_set_style_bg_color(s_dlg, lv_color_hex(Theme::BG), 0);
    lv_obj_set_style_bg_opa(s_dlg, LV_OPA_90, 0);
    lv_obj_remove_flag(s_dlg, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_dlg, LV_OBJ_FLAG_CLICKABLE);

    auto *title = Theme::label(s_dlg, tr(save ? Str::SKY_SAVE : Str::SKY_LOAD), &my_font_18);
    lv_obj_set_pos(title, 16, 14);
    auto *cancel = Theme::button(s_dlg, tr(Str::BTN_BACK), 120, 40, Theme::MUTED);
    lv_obj_align(cancel, LV_ALIGN_TOP_RIGHT, -12, 6);
    lv_obj_add_event_cb(cancel, [](lv_event_t *) { closeDialog(true); }, LV_EVENT_CLICKED, nullptr);

    auto *list = lv_obj_create(s_dlg);
    lv_obj_remove_style_all(list);
    lv_obj_set_size(list, UiMetrics::screenW() - 24, UiMetrics::screenH() - 62);
    lv_obj_set_pos(list, 12, 54);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(list, 6, 0);
    lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLLABLE);

    const int rowW = UiMetrics::screenW() - 36;
    auto addRow = [&](const char *text, int slot, bool enabled) {
        auto *b = Theme::button(list, text, rowW, 46, Theme::BLUE);
        if (!enabled) lv_obj_add_state(b, LV_STATE_DISABLED);
        lv_obj_add_event_cb(b, slotChosen, LV_EVENT_CLICKED, reinterpret_cast<void *>(static_cast<intptr_t>(slot)));
    };
    char when[32], text[96];
    if (!save) {
        const bool has = slotInfo(0, when, sizeof(when));
        snprintf(text, sizeof(text), "%s - %s", tr(Str::SKY_AUTOSAVE), has ? when : tr(Str::SKY_EMPTY));
        addRow(text, 0, has);
    }
    for (int slot = 1; slot <= OtrSky::SAVE_SLOTS; ++slot) {
        const bool has = slotInfo(slot, when, sizeof(when));
        snprintf(text, sizeof(text), "%s %d - %s", tr(Str::SKY_SLOT), slot, has ? when : tr(Str::SKY_EMPTY));
        addRow(text, slot, save || has);
    }
    if (!save) addRow(tr(Str::SKY_NEW_GAME), -1, true);
}

void tick(lv_timer_t *)
{
    if (s_resultPending) {
        const int r = OtrSky::takeResult();
        if (r != 0) {
            s_resultPending = false;
            const char *msg = r == 1 ? tr(s_resultIsSave ? Str::SKY_SAVED : Str::SKY_LOADED)
                            : r == -2 ? tr(Str::SKY_NOT_NOW)
                            : tr(s_resultIsSave ? Str::SKY_SAVE_FAIL : Str::SKY_LOAD_ERR);
            lv_label_set_text(s_status, msg);
        }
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
    if (GameMode::enterFor("sky")) return;   // Reboots into the lean game mode first
    s_session.chosen = false;
    GamePlayers::pick(s_session, launch);
}

namespace {

void launch()
{
    char dir[120];
    snprintf(dir, sizeof(dir), "%s/saves/%s%u", DATA_DIR, s_session.id ? "p" : "guest", s_session.id ? unsigned(s_session.id) : 0u);
    {
        BoardSd::Guard g;
        BoardSd::ensureDir(dir);
    }
    OtrSky::setSaveDir(dir);
    snprintf(s_cfgPath, sizeof(s_cfgPath), "%s/settings.cfg", dir);
    loadSettings();
    AppWeb::suspend();   // Frees RAM for the engine; no file transfer while the game runs
    if (!OtrSky::start(DATA_DIR)) {
        AppWeb::resume();
        const char *why = OtrSky::failReason();
        ESP_LOGW(TAG, "cannot start: %s", why ? why : "?");
        messageScreen(tr(Str::SKY_NO_DATA));
        return;
    }
    Audio::setExternal([](int32_t *acc, int n, int gainQ8, void *) { OtrSky::audioRender(acc, n, gainQ8); }, nullptr);
    startSynth();

    // Landscape gives the 8:5 frame far more room; the right-hand strip holds the buttons.
    if (!Display::setLandscape(true, Config::get().karaFlip != 0)) {
        stopSky();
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
    s_stride = lv_draw_buf_width_to_stride(s_viewW, LV_COLOR_FORMAT_RGB565) / 2;
    s_pix = static_cast<uint8_t *>(heap_caps_calloc(OtrSky::PIXELS, 1, MALLOC_CAP_SPIRAM));
    s_pal = static_cast<uint8_t *>(heap_caps_calloc(768, 1, MALLOC_CAP_8BIT));
    s_lut = static_cast<uint16_t *>(heap_caps_calloc(256, sizeof(uint16_t), MALLOC_CAP_8BIT));
    s_xmap = static_cast<int *>(heap_caps_calloc(size_t(s_viewW), sizeof(int), MALLOC_CAP_8BIT));
    s_fb = static_cast<uint16_t *>(heap_caps_aligned_calloc(64, s_stride * s_viewH, 2, MALLOC_CAP_SPIRAM));
    if (!s_pix || !s_pal || !s_lut || !s_xmap || !s_fb) {
        stopSky();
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

    Theme::setStatusShareAvailable(false);
    auto *screen = Theme::screen();
    const int sideX = s_viewW + 6;
    const int bw = SIDE_W - 12, bh = 56;
    auto *back = Theme::button(screen, LV_SYMBOL_LEFT, bw, bh, Theme::MUTED);
    lv_obj_set_pos(back, sideX, 4);
    lv_obj_add_event_cb(back, [](lv_event_t *) { leave(); }, LV_EVENT_CLICKED, nullptr);

    auto *skip = Theme::button(screen, tr(Str::SKY_SKIP_LINE), bw, bh, Theme::BLUE);
    lv_obj_set_pos(skip, sideX, 4 + (bh + 6));
    lv_obj_add_event_cb(skip, [](lv_event_t *) { OtrSky::skipLine(); }, LV_EVENT_CLICKED, nullptr);

    s_fastOn = false;
    s_pausedOn = false;
    OtrSky::setFast(false);
    OtrSky::setPaused(false);
    auto *fast = Theme::button(screen, tr(Str::SKY_FAST), bw, bh, Theme::MUTED);
    lv_obj_set_pos(fast, sideX, 4 + 2 * (bh + 6));
    lv_obj_add_event_cb(fast, [](lv_event_t *e) {
        s_fastOn = !s_fastOn;
        OtrSky::setFast(s_fastOn);
        lv_obj_set_style_bg_color(static_cast<lv_obj_t *>(lv_event_get_current_target(e)),
                                  lv_color_hex(s_fastOn ? Theme::GREEN : Theme::MUTED), 0);
    }, LV_EVENT_CLICKED, nullptr);

    auto *pause = Theme::button(screen, tr(Str::SKY_PAUSE), bw, bh, Theme::MUTED);
    lv_obj_set_pos(pause, sideX, 4 + 3 * (bh + 6));
    lv_obj_add_event_cb(pause, [](lv_event_t *e) {
        s_pausedOn = !s_pausedOn;
        OtrSky::setPaused(s_pausedOn);
        lv_obj_set_style_bg_color(static_cast<lv_obj_t *>(lv_event_get_current_target(e)),
                                  lv_color_hex(s_pausedOn ? Theme::GREEN : Theme::MUTED), 0);
    }, LV_EVENT_CLICKED, nullptr);

    auto *inv = Theme::button(screen, tr(Str::SKY_INVENTORY), bw, bh, Theme::BLUE);
    lv_obj_set_pos(inv, sideX, 4 + 4 * (bh + 6));
    lv_obj_add_event_cb(inv, [](lv_event_t *) {
        // The inventory bar opens when the pointer reaches the top edge; a second press moves it back down
        s_ptrY = s_ptrY <= 1 ? OtrSky::HEIGHT / 2 : 0;
        s_ptrDirty = true;
        OtrSky::pointerMove(s_ptrX, s_ptrY);
    }, LV_EVENT_CLICKED, nullptr);

    const int padY = 4 + 5 * (bh + 6);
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

    s_canvas = lv_canvas_create(screen);
    lv_canvas_set_buffer(s_canvas, s_fb, s_viewW, s_viewH, LV_COLOR_FORMAT_RGB565);
    lv_obj_set_pos(s_canvas, 0, 0);
    lv_obj_set_clickable(s_canvas, true);
    lv_obj_remove_flag(s_canvas, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(s_canvas, touchEvent, LV_EVENT_ALL, nullptr);

    s_status = Theme::label(screen, "", &my_font_14, Theme::MUTED);
    lv_obj_set_width(s_status, s_viewW - 8);
    lv_label_set_long_mode(s_status, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_pos(s_status, 4, s_viewH + 2);
    s_dlg = nullptr;
    s_resultPending = false;
    const int sbw = 150, sbh = 50, sby = s_viewH + 26;
    auto *saveBtn = Theme::button(screen, tr(Str::SKY_SAVE), sbw, sbh, Theme::GREEN);
    lv_obj_set_pos(saveBtn, 4, sby);
    lv_obj_add_event_cb(saveBtn, [](lv_event_t *) { openSlots(true); }, LV_EVENT_CLICKED, nullptr);
    auto *loadBtn = Theme::button(screen, tr(Str::SKY_LOAD), sbw, sbh, Theme::BLUE);
    lv_obj_set_pos(loadBtn, 4 + sbw + 10, sby);
    lv_obj_add_event_cb(loadBtn, [](lv_event_t *) { openSlots(false); }, LV_EVENT_CLICKED, nullptr);
    auto *setBtn = Theme::button(screen, tr(Str::SKY_SETTINGS), sbw, sbh, Theme::MUTED);
    lv_obj_set_pos(setBtn, 4 + 2 * (sbw + 10), sby);
    lv_obj_add_event_cb(setBtn, [](lv_event_t *) { openSettings(); }, LV_EVENT_CLICKED, nullptr);
    auto *timer = lv_timer_create(tick, 40, nullptr);
    lv_obj_add_event_cb(screen, [](lv_event_t *event) {
        if (lv_event_get_code(event) != LV_EVENT_DELETE) return;
        lv_timer_delete(static_cast<lv_timer_t *>(lv_event_get_user_data(event)));
        stopSky();
        freeBuffers();
    }, LV_EVENT_DELETE, timer);

    Theme::loadScreen(screen);
}

}  // namespace

}  // namespace UiSky
