#include "ui_loom.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "app_config.h"
#include "app_web.h"
#include "board_audio.h"
#include "board_display.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "lang.h"
#include "my_theme.h"
#include "otr_scumm.h"
#include "otr_sky.h"
#include "sky_touch.h"
#include "ui_metrics.h"
#include "ui_yatzy.h"

// Experimental: unverified on hardware. Loom runs on the SCUMM engine (components/otr_scumm) in the same engine
// task, frame and input plumbing as Beneath a Steel Sky; this screen is the reduced version of ui_sky.cpp
// (no saves, settings or sound yet).
namespace UiLoom {
namespace {

constexpr const char *TAG = "loom_ui";
constexpr const char *DATA_DIR = "/sdcard/otr/loom";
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
OtrSky::Cursor s_cursor;
uint32_t s_cursorSeq = 0;
int s_ptrX = OtrSky::WIDTH / 2, s_ptrY = OtrSky::HEIGHT / 2;
bool s_ptrDirty = false;
bool s_pausedOn = false;
int s_padAccX = 0, s_padAccY = 0;
char s_draft[4] = {0, 0, 0, 0};   // the last four notes played; every Loom draft is four notes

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

void stopGame()
{
    Audio::setExternal(nullptr, nullptr);
    OtrSky::stop();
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
    Theme::header(screen, tr(Str::LOOM_TITLE));
    auto *msg = Theme::label(screen, text, &my_font_14);
    lv_obj_set_width(msg, UiMetrics::screenW() - 24);
    lv_label_set_long_mode(msg, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_pos(msg, 12, UiMetrics::headerH() + 12);
    auto *back = Theme::button(screen, tr(Str::BTN_BACK), 100, 34, Theme::MUTED);
    lv_obj_align(back, LV_ALIGN_BOTTOM_MID, 0, -6);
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

void tick(lv_timer_t *)
{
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
    AppWeb::suspend();   // Frees RAM for the engine; no file transfer while the game runs
    if (!OtrScumm::startLoom(DATA_DIR)) {
        AppWeb::resume();
        const char *why = OtrSky::failReason();
        ESP_LOGW(TAG, "cannot start: %s", why ? why : "?");
        messageScreen(tr(Str::LOOM_NO_DATA));
        return;
    }
    Audio::setExternal([](int32_t *acc, int n, int gainQ8, void *) { OtrSky::audioRender(acc, n, gainQ8); }, nullptr);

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
    const int sideX = s_viewW + 6;
    const int bw = SIDE_W - 12, bh = 56;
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

    const int padY = 4 + 3 * (bh + 6);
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
    lv_obj_set_pos(s_status, 4, s_viewH - 22);

    // Distaff keys and draft replay under the picture
    const int keyY = s_viewH + 4;
    const int keyH = LV_MAX(32, UiMetrics::screenH() - keyY - 4);
    const int kw = (s_viewW - 9 * 4) / 10;
    static const char NOTES[8] = {'c', 'd', 'e', 'f', 'g', 'a', 'b', 'C'};
    for (int i = 0; i < 8; ++i) {
        const char label[2] = {NOTES[i], 0};
        auto *kb = Theme::button(screen, label, kw, keyH, Theme::BLUE);
        lv_obj_set_pos(kb, i * (kw + 4), keyY);
        lv_obj_add_event_cb(kb, [](lv_event_t *e) { playNote(char(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)))); },
                            LV_EVENT_CLICKED, reinterpret_cast<void *>(intptr_t(NOTES[i])));
    }
    auto *fwd = Theme::button(screen, ">>", kw, keyH, Theme::GREEN);
    lv_obj_set_pos(fwd, 8 * (kw + 4), keyY);
    lv_obj_add_event_cb(fwd, [](lv_event_t *) { replayDraft(false); }, LV_EVENT_CLICKED, nullptr);
    auto *rev = Theme::button(screen, "<<", kw, keyH, Theme::GREEN);
    lv_obj_set_pos(rev, 9 * (kw + 4), keyY);
    lv_obj_add_event_cb(rev, [](lv_event_t *) { replayDraft(true); }, LV_EVENT_CLICKED, nullptr);
    auto *timer = lv_timer_create(tick, 40, nullptr);
    lv_obj_add_event_cb(screen, [](lv_event_t *event) {
        if (lv_event_get_code(event) != LV_EVENT_DELETE) return;
        lv_timer_delete(static_cast<lv_timer_t *>(lv_event_get_user_data(event)));
        stopGame();
        freeBuffers();
    }, LV_EVENT_DELETE, timer);

    Theme::loadScreen(screen);
}

}  // namespace UiLoom
