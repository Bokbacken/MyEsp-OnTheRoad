#include "ui_tim.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "app_config.h"
#include "app_web.h"
#include "board_audio.h"
#include "board_display.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "game_mode.h"
#include "lang.h"
#include "my_theme.h"
#include "otr_tim.h"
#include "ui_metrics.h"
#include "ui_yatzy.h"

// Experimental: unverified on hardware. The DOS emulator (components/otr_dos) runs in its own task; this screen
// shows its frame in landscape with a narrow button column on the left. Touching the picture moves the mouse
// and holds the left button (right button while "R" is toggled on).
namespace UiTim {
namespace {

constexpr const char *TAG = "tim_ui";
constexpr const char *kDir = "/sdcard/otr/tim";
constexpr const char *kExe = "TIM.EXE";

uint8_t *s_pix = nullptr;      // W*H palette indices
uint8_t *s_pal = nullptr;      // 256 RGB triplets
uint16_t *s_fb = nullptr;      // scaled RGB565 canvas buffer
uint16_t *s_lut = nullptr;
int *s_xmap = nullptr;
int *s_ymap = nullptr;
size_t s_stride = 0;
int s_viewW = 0, s_viewH = 0;
int s_rows = 0;                // source rows currently mapped by s_ymap
int s_frameRows = 400;
uint32_t s_seq = 0;
bool s_ended = false;
bool s_right = false;
lv_obj_t *s_canvas = nullptr;
lv_obj_t *s_status = nullptr;

void freeBuffers()
{
    heap_caps_free(s_pix);
    heap_caps_free(s_pal);
    heap_caps_free(s_fb);
    heap_caps_free(s_lut);
    heap_caps_free(s_xmap);
    heap_caps_free(s_ymap);
    s_pix = s_pal = nullptr;
    s_fb = nullptr;
    s_lut = nullptr;
    s_xmap = s_ymap = nullptr;
    s_canvas = s_status = nullptr;
}

void stopTim()
{
    Audio::setExternal(nullptr, nullptr);   // returns once the mixer task no longer runs the callback
    OtrTim::stop();
    AppWeb::resume();
}

void leave()
{
    stopTim();
    Display::setLandscape(false);
    UiYatzy::showMenu();
}

void messageScreen(const char *text)
{
    Theme::setStatusShareAvailable(false);
    auto *screen = Theme::screen();
    Theme::header(screen, tr(Str::TIM_TITLE));
    auto *msg = Theme::label(screen, text, &my_font_14);
    lv_obj_set_width(msg, UiMetrics::screenW() - 24);
    lv_label_set_long_mode(msg, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_pos(msg, 12, UiMetrics::headerH() + 12);
    auto *back = Theme::button(screen, tr(Str::BTN_BACK), 100, 34, Theme::MUTED);
    lv_obj_align(back, LV_ALIGN_BOTTOM_MID, 0, -6);
    lv_obj_add_event_cb(back, [](lv_event_t *) { UiYatzy::showMenu(); }, LV_EVENT_CLICKED, nullptr);
    Theme::loadScreen(screen);
}

void rebuildYMap(int rows)
{
    s_rows = rows;
    for (int y = 0; y < s_viewH; ++y) s_ymap[y] = y * rows / s_viewH;
}

// Nearest-neighbour scale of the palette frame into the RGB565 canvas.
void redraw()
{
    if (!s_fb) return;
    for (int i = 0; i < 256; ++i) {
        const uint8_t r = s_pal[i * 3], g = s_pal[i * 3 + 1], b = s_pal[i * 3 + 2];
        s_lut[i] = uint16_t(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
    }
    if (s_frameRows != s_rows) rebuildYMap(s_frameRows);
    for (int y = 0; y < s_viewH; ++y) {
        const uint8_t *src = s_pix + size_t(s_ymap[y]) * OtrTim::W;
        uint16_t *dst = s_fb + size_t(y) * s_stride;
        for (int x = 0; x < s_viewW; ++x) dst[x] = s_lut[src[s_xmap[x]]];
    }
    lv_obj_invalidate(s_canvas);
}

void sendMouse(bool down)
{
    lv_indev_t *indev = lv_indev_active();
    if (!indev || !s_canvas) return;
    lv_point_t p;
    lv_indev_get_point(indev, &p);
    lv_area_t a;
    lv_obj_get_coords(s_canvas, &a);
    const int x = (p.x - a.x1) * OtrTim::W / s_viewW;
    const int y = (p.y - a.y1) * s_frameRows / s_viewH;
    const int cx = x < 0 ? 0 : (x >= OtrTim::W ? OtrTim::W - 1 : x);
    const int cy = y < 0 ? 0 : (y >= s_frameRows ? s_frameRows - 1 : y);
    OtrTim::mouse(cx, cy, down ? (s_right ? 2 : 1) : 0);
}

void tick(lv_timer_t *)
{
    int rows = s_frameRows;
    if (OtrTim::copyFrame(s_pix, s_pal, rows, s_seq)) {
        s_frameRows = rows;
        redraw();
    }
    static int s_statTick = 0;
    if (++s_statTick >= 50 && s_status && !s_ended) {
        s_statTick = 0;
        char buf[40];
        const int m = OtrTim::mips10();
        snprintf(buf, sizeof(buf), "%d.%d MIPS", m / 10, m % 10);
        lv_label_set_text(s_status, buf);
    }
    const OtrTim::State st = OtrTim::state();
    if (!s_ended && (st == OtrTim::State::Ended || st == OtrTim::State::Failed)) {
        s_ended = true;
        const char *why = OtrTim::message();
        lv_label_set_text(s_status, why && *why ? why : tr(Str::BTN_BACK));
        if (st == OtrTim::State::Failed) ESP_LOGW(TAG, "emulator failed: %s", why ? why : "?");
    }
}

}  // namespace

void show()
{
    if (GameMode::enterFor("tim")) return;   // Reboots into the lean game mode first

    char path[80];
    snprintf(path, sizeof(path), "%s/%s", kDir, kExe);
    if (FILE *f = fopen(path, "rb")) {
        fclose(f);
    } else {
        messageScreen(tr(Str::TIM_NO_DATA));
        return;
    }

    AppWeb::suspend();   // Frees RAM for the emulator; no file transfer while the game runs
    if (!OtrTim::start(kDir, kExe)) {
        AppWeb::resume();
        const char *why = OtrTim::message();
        ESP_LOGW(TAG, "cannot start: %s", why ? why : "?");
        messageScreen(tr(Str::TIM_NO_DATA));
        return;
    }
    Audio::setExternal([](int32_t *acc, int n, int gainQ8, void *) { OtrTim::audioRender(acc, n, gainQ8); }, nullptr);

    if (!Display::setLandscape(true, Config::get().karaFlip != 0)) {
        stopTim();
        messageScreen(tr(Str::TIM_NO_DATA));
        return;
    }
    freeBuffers();
    const int sw = UiMetrics::screenW(), sh = UiMetrics::screenH();
    constexpr int colW = 96;
    // Largest picture that fits beside the button column; the 640x448 game screen is the tallest in practice.
    s_frameRows = 400;
    s_viewH = sh;
    s_viewW = s_viewH * OtrTim::W / 448;
    if (s_viewW > sw - colW - 8) s_viewW = sw - colW - 8;
    s_viewH = s_viewW * 448 / OtrTim::W;
    s_stride = lv_draw_buf_width_to_stride(s_viewW, LV_COLOR_FORMAT_RGB565) / 2;
    s_pix = static_cast<uint8_t *>(heap_caps_calloc(size_t(OtrTim::W) * OtrTim::H, 1, MALLOC_CAP_SPIRAM));
    s_pal = static_cast<uint8_t *>(heap_caps_calloc(768, 1, MALLOC_CAP_8BIT));
    s_lut = static_cast<uint16_t *>(heap_caps_calloc(256, sizeof(uint16_t), MALLOC_CAP_8BIT));
    s_xmap = static_cast<int *>(heap_caps_calloc(size_t(s_viewW), sizeof(int), MALLOC_CAP_8BIT));
    s_ymap = static_cast<int *>(heap_caps_calloc(size_t(s_viewH), sizeof(int), MALLOC_CAP_8BIT));
    s_fb = static_cast<uint16_t *>(heap_caps_aligned_calloc(64, s_stride * s_viewH, 2, MALLOC_CAP_SPIRAM));
    if (!s_pix || !s_pal || !s_lut || !s_xmap || !s_ymap || !s_fb) {
        stopTim();
        freeBuffers();
        Display::setLandscape(false);
        messageScreen(tr(Str::TIM_NO_DATA));
        return;
    }
    for (int x = 0; x < s_viewW; ++x) s_xmap[x] = x * OtrTim::W / s_viewW;
    rebuildYMap(s_frameRows);
    s_seq = 0;
    s_ended = false;
    s_right = false;

    Theme::setStatusShareAvailable(false);
    auto *screen = Theme::screen();
    const int side = colW + 4;
    s_canvas = lv_canvas_create(screen);
    lv_canvas_set_buffer(s_canvas, s_fb, s_viewW, s_viewH, LV_COLOR_FORMAT_RGB565);
    lv_obj_set_pos(s_canvas, side, 0);
    lv_obj_remove_flag(s_canvas, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_canvas, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s_canvas, [](lv_event_t *e) {
        const lv_event_code_t code = lv_event_get_code(e);
        if (code == LV_EVENT_PRESSED || code == LV_EVENT_PRESSING) sendMouse(true);
        else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) sendMouse(false);
    }, LV_EVENT_ALL, nullptr);

    auto *back = Theme::button(screen, LV_SYMBOL_LEFT, colW, 72, Theme::MUTED);
    lv_obj_set_pos(back, 4, 4);
    lv_obj_add_event_cb(back, [](lv_event_t *) { leave(); }, LV_EVENT_CLICKED, nullptr);
    auto *rb = Theme::button(screen, "R", colW, 72, Theme::MUTED);
    lv_obj_set_pos(rb, 4, 4 + 72 + 4);
    lv_obj_add_event_cb(rb, [](lv_event_t *e) {
        s_right = !s_right;
        lv_obj_set_style_bg_color(static_cast<lv_obj_t *>(lv_event_get_current_target(e)),
                                  lv_color_hex(s_right ? Theme::GREEN : Theme::MUTED), 0);
    }, LV_EVENT_CLICKED, nullptr);
    auto *esc = Theme::button(screen, "Esc", colW, 72, Theme::MUTED);
    lv_obj_set_pos(esc, 4, 4 + 2 * (72 + 4));
    lv_obj_add_event_cb(esc, [](lv_event_t *) {
        OtrTim::key(0x01, 27, true);
        OtrTim::key(0x01, 27, false);
    }, LV_EVENT_CLICKED, nullptr);

    s_status = Theme::label(screen, "", &my_font_14, Theme::MUTED);
    lv_obj_set_width(s_status, colW);
    lv_label_set_long_mode(s_status, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_pos(s_status, 4, sh - 80);

    auto *timer = lv_timer_create(tick, 20, nullptr);
    lv_obj_add_event_cb(screen, [](lv_event_t *event) {
        if (lv_event_get_code(event) != LV_EVENT_DELETE) return;
        lv_timer_delete(static_cast<lv_timer_t *>(lv_event_get_user_data(event)));
        stopTim();
        Display::setLandscape(false);
        freeBuffers();
    }, LV_EVENT_DELETE, timer);

    Theme::loadScreen(screen);
}

}  // namespace UiTim
