#include "ui_tim.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "app_config.h"
#include "app_web.h"
#include "ble_hid_map.h"
#include "ble_scan.h"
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
    auto *back = Theme::screenBack(screen);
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

// Touchpad: dragging on the picture moves the pointer relative to the finger, with speed-dependent gain.
// A short tap clicks at the pointer; tap and then touch again within 350 ms holds the button while dragging.
float s_cx = 320, s_cy = 200;
int s_lastX = 0, s_lastY = 0;
uint32_t s_lastT = 0, s_downT = 0, s_lastTapT = 0, s_clickEnd = 0;
bool s_moved = false, s_dragHold = false, s_touching = false;

void pushMouse()
{
    const bool held = s_touching && s_dragHold;
    const bool clicking = s_clickEnd != 0;
    OtrTim::mouse(int(s_cx), int(s_cy), (held || clicking) ? (s_right ? 2 : 1) : 0);
}

void padEvent(lv_event_code_t code)
{
    lv_indev_t *indev = lv_indev_active();
    if (!indev) return;
    lv_point_t p;
    lv_indev_get_point(indev, &p);
    const uint32_t now = lv_tick_get();
    if (code == LV_EVENT_PRESSED) {
        s_touching = true;
        s_moved = false;
        s_dragHold = s_lastTapT && now - s_lastTapT < 350;
        s_lastX = p.x;
        s_lastY = p.y;
        s_lastT = s_downT = now;
        pushMouse();
    } else if (code == LV_EVENT_PRESSING && s_touching) {
        const int dx = p.x - s_lastX, dy = p.y - s_lastY;
        const uint32_t dt = now - s_lastT;
        if (!dx && !dy) return;
        if (!s_moved && dx * dx + dy * dy < 36) return;   // ignore jitter until the finger really moves
        s_moved = true;
        const float dist = sqrtf(float(dx * dx + dy * dy));
        const float v = dist / float(dt ? dt : 1);   // view px per ms
        float f = 0.4f + 2.5f * v;
        if (f > 3.0f) f = 3.0f;
        const float base = 0.5f * OtrTim::W / float(s_viewW);   // full-width drag = half the frame width
        s_cx += dx * base * f;
        s_cy += dy * 0.5f * float(s_frameRows) / float(s_viewH) * f;
        if (s_cx < 0) s_cx = 0;
        if (s_cx > OtrTim::W - 1) s_cx = OtrTim::W - 1;
        if (s_cy < 0) s_cy = 0;
        if (s_cy > s_frameRows - 1) s_cy = float(s_frameRows - 1);
        s_lastX = p.x;
        s_lastY = p.y;
        s_lastT = now;
        pushMouse();
    } else if ((code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) && s_touching) {
        s_touching = false;
        if (!s_moved && now - s_downT < 250) {
            s_clickEnd = now + 120;
            s_lastTapT = now;
        } else if (s_moved) {
            s_lastTapT = 0;
        }
        pushMouse();
    }
}

void tick(lv_timer_t *)
{
    if (s_clickEnd && int32_t(lv_tick_get() - s_clickEnd) >= 0) {
        s_clickEnd = 0;
        pushMouse();
    }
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
    s_cx = 320;
    s_cy = 200;
    s_touching = s_moved = s_dragHold = false;
    s_clickEnd = s_lastTapT = 0;

    Theme::setStatusShareAvailable(false);
    auto *screen = Theme::screen();
    const int side = colW + 4;
    s_canvas = lv_canvas_create(screen);
    lv_canvas_set_buffer(s_canvas, s_fb, s_viewW, s_viewH, LV_COLOR_FORMAT_RGB565);
    lv_obj_set_pos(s_canvas, side, 0);
    lv_obj_remove_flag(s_canvas, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_canvas, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s_canvas, [](lv_event_t *e) {
        padEvent(lv_event_get_code(e));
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
        BleHid::stop();
        BleHid::stop(BleHid::Kind::Mouse);
        stopTim();
        Display::setLandscape(false);
        freeBuffers();
    }, LV_EVENT_DELETE, timer);

    Theme::loadScreen(screen);
    if (BleHid::hasSaved()) {
        BleHid::autoConnect([](uint8_t usage, uint8_t mods, bool down) {
            uint8_t sc = 0;
            BleHidMap::XtKey k{};
            if (BleHidMap::modifierScancode(usage, sc)) k = {sc, 0};
            else if (!BleHidMap::map(usage, mods, k)) return;
            OtrTim::key(k.scancode, k.ascii, down);
        });
    }
    if (BleHid::hasSaved(BleHid::Kind::Mouse)) {
        // Runs on the NimBLE task; the emulator takes absolute position and button bits, like the touchpad.
        BleHid::autoConnectMouse([](int dx, int dy, int, uint8_t buttons) {
            s_cx = fminf(fmaxf(s_cx + float(dx), 0.f), float(OtrTim::W - 1));
            s_cy = fminf(fmaxf(s_cy + float(dy), 0.f), float(s_frameRows - 1));
            OtrTim::mouse(int(s_cx), int(s_cy), (buttons & 1) ? 1 : (buttons & 2) ? 2 : 0);
        });
    }
}

}  // namespace UiTim
