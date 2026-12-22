#include "ui_keen.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "app_config.h"
#include "app_web.h"
#include "ble_hid_map.h"
#include "ble_scan.h"
#include "board_audio.h"
#include "board_display.h"
#include "board_touch.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "game_mode.h"
#include "lang.h"
#include "my_theme.h"
#include "otr_keen.h"
#include "ui_metrics.h"
#include "ui_yatzy.h"

// Experimental: unverified on hardware. CloneKeen runs in its own task (components/otr_keen); this screen
// shows its 320x240 frame in portrait with the touch buttons below. The buttons are hit-tested against the
// touch controller's two contacts so a direction and jump/pogo/fire can be held at the same time.
namespace UiKeen {
namespace {

constexpr const char *TAG = "keen_ui";

// SDL 1.2 key codes understood by the engine shim.
constexpr int K_RETURN = 13, K_ESCAPE = 27, K_SPACE = 32;
constexpr int K_TAB = 9, K_C = 99, K_D = 100, K_G = 103, K_O = 111, K_T = 116;
constexpr int K_UP = 273, K_DOWN = 274, K_RIGHT = 275, K_LEFT = 276, K_LCTRL = 306, K_LALT = 308;

struct Btn {
    int key;
    const char *label;     // nullptr: use labelStr
    Str labelStr;
    lv_color_t color;
    int x, y, w, h;
    lv_obj_t *obj;
    bool down;
};

int s_episode = 1;
uint8_t *s_pix = nullptr;      // 320x240 palette indices
uint8_t *s_pal = nullptr;      // 256 RGB triplets
uint16_t *s_fb = nullptr;      // scaled RGB565 canvas buffer
uint16_t *s_lut = nullptr;
int *s_xmap = nullptr;
int *s_ymap = nullptr;
size_t s_stride = 0;
int s_viewW = 0, s_viewH = 0;
uint32_t s_seq = 0;
bool s_ended = false;
lv_obj_t *s_canvas = nullptr;
lv_obj_t *s_status = nullptr;
Btn s_btns[16];
int s_nBtns = 0;
bool s_pass = false;
int s_cheatKeys[3] = {0, 0, 0};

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

void stopKeen()
{
    Audio::setExternal(nullptr, nullptr);   // returns once the mixer task no longer runs the callback
    OtrKeen::stop();
    AppWeb::resume();
}

void leave()
{
    Touch::setMultiTouch(false);
    stopKeen();
    Display::setLandscape(false);
    UiYatzy::showMenu();
}

void messageScreen(const char *text)
{
    Theme::setStatusShareAvailable(false);
    auto *screen = Theme::screen();
    Theme::header(screen, tr(s_episode == 1 ? Str::KEEN1_TITLE : s_episode == 2 ? Str::KEEN2_TITLE : Str::KEEN3_TITLE));
    auto *msg = Theme::label(screen, text, &my_font_14);
    lv_obj_set_width(msg, UiMetrics::screenW() - 24);
    lv_label_set_long_mode(msg, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_pos(msg, 12, UiMetrics::headerH() + 12);
    auto *back = Theme::button(screen, tr(Str::BTN_BACK), 100, 34, Theme::MUTED);
    lv_obj_align(back, LV_ALIGN_BOTTOM_MID, 0, -6);
    lv_obj_add_event_cb(back, [](lv_event_t *) { UiYatzy::showMenu(); }, LV_EVENT_CLICKED, nullptr);
    Theme::loadScreen(screen);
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
        const uint8_t *src = s_pix + size_t(s_ymap[y]) * OtrKeen::W;
        uint16_t *dst = s_fb + size_t(y) * s_stride;
        for (int x = 0; x < s_viewW; ++x) dst[x] = s_lut[src[s_xmap[x]]];
    }
    lv_obj_invalidate(s_canvas);
}

// Maps the controller's contacts (panel coordinates = portrait screen coordinates) to held buttons.
void pollButtons()
{
    const Touch::Contacts c = Touch::contacts();
    const bool fresh = c.count > 0 && uint32_t(esp_timer_get_time() / 1000) - c.sampledAt < 250;
    for (int i = 0; i < s_nBtns; ++i) {
        Btn &b = s_btns[i];
        bool hit = false;
        for (int p = 0; fresh && p < c.count && p < 2; ++p) {
            lv_point_t pt = {c.points[p].x, c.points[p].y};
            lv_display_rotate_point(lv_display_get_default(), &pt);   // raw portrait panel -> landscape screen
            if (pt.x >= b.x && pt.x < b.x + b.w && pt.y >= b.y && pt.y < b.y + b.h) hit = true;
        }
        if (hit == b.down) continue;
        b.down = hit;
        OtrKeen::key(b.key, hit);
        lv_obj_set_style_bg_opa(b.obj, hit ? LV_OPA_50 : LV_OPA_COVER, 0);
    }
}

void tick(lv_timer_t *)
{
    pollButtons();
    if (OtrKeen::copyFrame(s_pix, s_pal, s_seq)) redraw();
    const OtrKeen::State st = OtrKeen::state();
    if (!s_ended && (st == OtrKeen::State::Ended || st == OtrKeen::State::Failed)) {
        s_ended = true;
        const char *why = OtrKeen::message();
        lv_label_set_text(s_status, why && *why ? why : tr(Str::KEEN_ENDED));
        if (st == OtrKeen::State::Failed) ESP_LOGW(TAG, "engine failed: %s", why ? why : "?");
    }
}

// Presses a key combination the engine reads as a cheat code, releasing it shortly afterwards.
void pulseKeys(int a, int b, int c)
{
    s_cheatKeys[0] = a;
    s_cheatKeys[1] = b;
    s_cheatKeys[2] = c;
    for (int k : s_cheatKeys) OtrKeen::key(k, true);
    lv_timer_t *timer = lv_timer_create([](lv_timer_t *tm) {
        for (int k : s_cheatKeys) OtrKeen::key(k, false);
        lv_timer_delete(tm);
    }, 200, nullptr);
    lv_timer_set_repeat_count(timer, 1);
}

lv_obj_t *cheatBtn(lv_obj_t *screen, const char *text, uint32_t color, int x, int y, int w, int h, lv_event_cb_t cb)
{
    lv_obj_t *b = Theme::button(screen, text, w, h, color);
    lv_obj_set_pos(b, x, y);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, nullptr);
    return b;
}

void addBtn(lv_obj_t *screen, int key, const char *text, Str str, uint32_t color, int x, int y, int w, int h)
{
    if (s_nBtns >= int(sizeof(s_btns) / sizeof(s_btns[0]))) return;
    Btn &b = s_btns[s_nBtns++];
    b = Btn{key, text, str, lv_color_hex(color), x, y, w, h, nullptr, false};
    b.obj = Theme::button(screen, text ? text : tr(str), w, h, color);
    lv_obj_set_pos(b.obj, x, y);
}

}  // namespace

void show(int episode)
{
    char id[8];
    snprintf(id, sizeof(id), "keen%d", episode);
    if (GameMode::enterFor(id)) return;   // Reboots into the lean game mode first
    s_episode = episode;

    char dir[40];
    snprintf(dir, sizeof(dir), "/sdcard/otr/keen%d", episode);
    AppWeb::suspend();   // Frees RAM for the engine; no file transfer while the game runs
    if (!OtrKeen::start(dir, episode)) {
        AppWeb::resume();
        const char *why = OtrKeen::message();
        ESP_LOGW(TAG, "cannot start: %s", why ? why : "?");
        messageScreen(tr(Str::KEEN_NO_DATA));
        return;
    }
    Audio::setExternal([](int32_t *acc, int n, int gainQ8, void *) { OtrKeen::audioRender(acc, n, gainQ8); }, nullptr);

    if (!Display::setLandscape(true, Config::get().karaFlip != 0)) {
        stopKeen();
        messageScreen(tr(Str::KEEN_ENDED));
        return;
    }
    freeBuffers();
    const int sw = UiMetrics::screenW(), sh = UiMetrics::screenH();
    // 4:3 picture centred between two button columns, with a strip for the cheat buttons below it.
    s_viewH = sh - 80;   // leaves a 76 px row for Left/Right and the cheat buttons
    s_viewW = s_viewH * OtrKeen::W / OtrKeen::H;
    if (s_viewW > sw - 160) {
        s_viewW = sw - 160;
        s_viewH = s_viewW * OtrKeen::H / OtrKeen::W;
    }
    const int side = (sw - s_viewW) / 2;
    s_stride = lv_draw_buf_width_to_stride(s_viewW, LV_COLOR_FORMAT_RGB565) / 2;
    s_pix = static_cast<uint8_t *>(heap_caps_calloc(size_t(OtrKeen::W) * OtrKeen::H, 1, MALLOC_CAP_SPIRAM));
    s_pal = static_cast<uint8_t *>(heap_caps_calloc(768, 1, MALLOC_CAP_8BIT));
    s_lut = static_cast<uint16_t *>(heap_caps_calloc(256, sizeof(uint16_t), MALLOC_CAP_8BIT));
    s_xmap = static_cast<int *>(heap_caps_calloc(size_t(s_viewW), sizeof(int), MALLOC_CAP_8BIT));
    s_ymap = static_cast<int *>(heap_caps_calloc(size_t(s_viewH), sizeof(int), MALLOC_CAP_8BIT));
    s_fb = static_cast<uint16_t *>(heap_caps_aligned_calloc(64, s_stride * s_viewH, 2, MALLOC_CAP_SPIRAM));
    if (!s_pix || !s_pal || !s_lut || !s_xmap || !s_ymap || !s_fb) {
        stopKeen();
        freeBuffers();
        Display::setLandscape(false);
        messageScreen(tr(Str::KEEN_ENDED));
        return;
    }
    for (int x = 0; x < s_viewW; ++x) s_xmap[x] = x * OtrKeen::W / s_viewW;
    for (int y = 0; y < s_viewH; ++y) s_ymap[y] = y * OtrKeen::H / s_viewH;
    s_seq = 0;
    s_ended = false;
    s_nBtns = 0;

    Theme::setStatusShareAvailable(false);
    auto *screen = Theme::screen();
    s_canvas = lv_canvas_create(screen);
    lv_canvas_set_buffer(s_canvas, s_fb, s_viewW, s_viewH, LV_COLOR_FORMAT_RGB565);
    lv_obj_set_pos(s_canvas, side, 0);
    lv_obj_remove_flag(s_canvas, LV_OBJ_FLAG_SCROLLABLE);

    // Mirrored side columns (left-hand and right-hand play): exit/menu on top (48 px), then Up, Down, Pogo,
    // Fire, Jump (72 px), and Left/Right in the bottom corners beside the cheat strip.
    // Space fires (2-button firing is switched off in the engine options). Menu = Esc opens the game's own
    // menu (save, load, options with sound); Up/Down move and Fire/Jump select there.
    const int colW = side - 8, lx = 4, rx = sw - side + 4, gap = 2, rowH = 72;
    const int rowY = sh - 4 - rowH;
    const int bh = (rowY - gap - (4 + 48 + gap)) / 5 - gap;   // 5 buttons fit between the top row and Left/Right
    auto *back = Theme::button(screen, LV_SYMBOL_LEFT, colW, 48, Theme::MUTED);
    lv_obj_set_pos(back, lx, 4);
    lv_obj_add_event_cb(back, [](lv_event_t *) { leave(); }, LV_EVENT_CLICKED, nullptr);
    addBtn(screen, K_ESCAPE, nullptr, Str::KEEN_MENU, Theme::MUTED, rx, 4, colW, 48);
    int y = 4 + 48 + gap;
    const int cols[2] = {lx, rx};
    for (int x : cols) {
        int yy = y;
        addBtn(screen, K_UP, "^", Str::BTN_BACK, Theme::BLUE, x, yy, colW, bh);
        yy += bh + gap;
        addBtn(screen, K_DOWN, "v", Str::BTN_BACK, Theme::BLUE, x, yy, colW, bh);
        yy += bh + gap;
        addBtn(screen, K_LALT, nullptr, Str::KEEN_POGO, Theme::BLUE, x, yy, colW, bh);
        yy += bh + gap;
        addBtn(screen, K_SPACE, nullptr, Str::KEEN_FIRE, Theme::RED, x, yy, colW, bh);
        yy += bh + gap;
        addBtn(screen, K_LCTRL, nullptr, Str::KEEN_JUMP, Theme::GREEN, x, yy, colW, bh);
    }
    addBtn(screen, K_LEFT, "<", Str::BTN_BACK, Theme::BLUE, lx, rowY, colW, rowH);
    addBtn(screen, K_RIGHT, ">", Str::BTN_BACK, Theme::BLUE, rx, rowY, colW, rowH);
    // Cheat strip under the picture: C+T+Space, G+O+D, and a held Tab (no-clip / pass unplayed levels).
    const int cw = (s_viewW - 3 * gap) / 4, cy = rowY, ch = rowH;
    cheatBtn(screen, "Items", Theme::MUTED, side, cy, cw, ch, [](lv_event_t *) { pulseKeys(K_C, K_T, K_SPACE); });
    cheatBtn(screen, "God", Theme::MUTED, side + cw + gap, cy, cw, ch, [](lv_event_t *) { pulseKeys(K_G, K_O, K_D); });
    addBtn(screen, K_RETURN, "Enter", Str::BTN_BACK, Theme::MUTED, side + 3 * (cw + gap), cy, cw, ch);
    s_pass = false;
    cheatBtn(screen, "Pass", Theme::MUTED, side + 2 * (cw + gap), cy, cw, ch, [](lv_event_t *e) {
        s_pass = !s_pass;
        OtrKeen::key(K_TAB, s_pass);
        lv_obj_set_style_bg_color(static_cast<lv_obj_t *>(lv_event_get_current_target(e)),
                                  lv_color_hex(s_pass ? Theme::GREEN : Theme::MUTED), 0);
    });

    s_status = Theme::label(screen, "", &my_font_14, Theme::MUTED);
    lv_obj_set_width(s_status, s_viewW - 16);
    lv_label_set_long_mode(s_status, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_pos(s_status, side + 8, s_viewH - 60);

    Touch::setMultiTouch(true);
    auto *timer = lv_timer_create(tick, 20, nullptr);
    lv_obj_add_event_cb(screen, [](lv_event_t *event) {
        if (lv_event_get_code(event) != LV_EVENT_DELETE) return;
        lv_timer_delete(static_cast<lv_timer_t *>(lv_event_get_user_data(event)));
        BleHid::stop();
        Touch::setMultiTouch(false);
        stopKeen();
        Display::setLandscape(false);
        freeBuffers();
    }, LV_EVENT_DELETE, timer);

    Theme::loadScreen(screen);
    if (BleHid::hasSaved()) {
        BleHid::autoConnect([](uint8_t usage, uint8_t, bool down) {
            const int sym = BleHidMap::sdlSym(usage);
            ESP_LOGI("ble", "key usage=0x%02x sym=%d down=%d", usage, sym, down ? 1 : 0);
            if (sym) OtrKeen::key(sym, down);
        });
    }
}

}  // namespace UiKeen
