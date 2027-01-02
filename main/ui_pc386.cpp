#include <algorithm>
#include <atomic>
#include <stdint.h>
#include <sys/stat.h>
#include "app_config.h"
#include "ble_scan.h"
#include "board_audio.h"
#include "board_display.h"
#include "board_touch.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "game_mode.h"
#include "my_theme.h"
#include "otr_pc386.h"
#include "ui_metrics.h"
#include "ui_yatzy.h"

// Screen for the x86 PC track's VGA test: the guest's 800x600 RGB565 frame is scaled by the PPA into the landscape panel.
// Experimental: unverified on hardware.
namespace UiPc386 {
namespace {

constexpr const char *TAG = "pc386_ui";
std::atomic<bool> s_active{false};
bool s_warned = false;

// USB HID usage -> Linux input keycode (what the guest's PS/2 layer takes); 0 = none.
int linuxKey(uint8_t u)
{
    static const uint8_t letters[26] = {30, 48, 46, 32, 18, 33, 34, 35, 23, 36, 37, 38, 50, 49, 24, 25, 16, 19, 31, 20, 22, 47, 17, 45, 21, 44};
    if (u >= 0x04 && u <= 0x1D) return letters[u - 4];
    if (u >= 0x1E && u <= 0x26) return 2 + (u - 0x1E);   // 1..9
    if (u >= 0x3A && u <= 0x43) return 59 + (u - 0x3A);  // F1..F10
    switch (u) {
    case 0x27: return 11;  case 0x28: return 28;  case 0x29: return 1;   case 0x2A: return 14;
    case 0x2B: return 15;  case 0x2C: return 57;  case 0x2D: return 12;  case 0x2E: return 13;
    case 0x2F: return 26;  case 0x30: return 27;  case 0x31: return 43;  case 0x33: return 39;
    case 0x34: return 40;  case 0x35: return 41;  case 0x36: return 51;  case 0x37: return 52;
    case 0x38: return 53;  case 0x39: return 58;  case 0x44: return 87;  case 0x45: return 88;
    case 0x49: return 110; case 0x4A: return 102; case 0x4B: return 104; case 0x4C: return 111;
    case 0x4D: return 107; case 0x4E: return 109; case 0x4F: return 106; case 0x50: return 105;
    case 0x51: return 108; case 0x52: return 103;
    default: return 0;
    }
}

uint8_t s_mods = 0;

void onKey(uint8_t usage, uint8_t mods, bool down)
{
    // Modifiers come as a bit mask: LCtrl, LShift, LAlt, LGui, RCtrl, RShift, RAlt, RGui.
    static const int modKeys[8] = {29, 42, 56, 0, 97, 54, 100, 0};
    const uint8_t changed = mods ^ s_mods;
    s_mods = mods;
    for (int i = 0; i < 8; i++)
        if ((changed >> i & 1) && modKeys[i]) otr_pc386_key(modKeys[i], mods >> i & 1);
    if (usage >= 0xE0) return;
    if (const int k = linuxKey(usage)) otr_pc386_key(k, down);
}

void onMouse(int dx, int dy, int wheel, uint8_t buttons)
{
    // HID bits: 0 left, 1 right, 2 middle; the guest takes the same order.
    otr_pc386_mouse(dx, dy, -wheel, buttons & 7);
}

void releaseButtons();

// LVGL lock held (the Back button's handler).
void leave()
{
    if (!s_active.exchange(false)) return;
    Audio::setExternal(nullptr, nullptr);   // returns once the mixer task no longer runs the callback
    releaseButtons();
    Touch::setMultiTouch(false);
    BleHid::stop();
    BleHid::stop(BleHid::Kind::Mouse);
    Display::setLandscape(false);
    UiYatzy::showMenu();
    GameMode::leaveToNormal();   // reboots to a normal boot when the guest ran in game mode
}

// Called from the test task when it ends.
void leaveLocked()
{
    DisplayLock lock;
    leave();
}

// Touch keys in the margins beside the 600x450 picture. They are held by the controller's contacts (two fingers at
// once, for example an arrow and Ctrl); Back is an ordinary LVGL click.
struct Btn {
    int key;   // Linux input keycode
    int x, y, w, h;
    lv_obj_t *obj;
    bool down;
};
constexpr int kMaxBtns = 16;
Btn s_btns[kMaxBtns];
int s_nBtns = 0;

void addKey(lv_obj_t *screen, const char *text, int key, int x, int y, int w, int h, uint32_t color)
{
    if (s_nBtns >= kMaxBtns) return;
    Btn &b = s_btns[s_nBtns++];
    b = Btn{key, x, y, w, h, Theme::button(screen, text, w, h, color), false};
    lv_obj_set_pos(b.obj, x, y);
}

void releaseButtons()
{
    for (int i = 0; i < s_nBtns; ++i) {
        if (s_btns[i].down) otr_pc386_key(s_btns[i].key, false);
        s_btns[i].down = false;
    }
}

void pollButtons(lv_timer_t *)
{
    if (!s_active) return;
    const Touch::Contacts c = Touch::contacts();
    const bool fresh = c.count > 0 && uint32_t(esp_timer_get_time() / 1000) - c.sampledAt < 250;
    for (int i = 0; i < s_nBtns; ++i) {
        Btn &b = s_btns[i];
        bool hit = false;
        for (int p = 0; fresh && p < c.count && p < 2; ++p) {
            lv_point_t pt = {c.points[p].x, c.points[p].y};
            lv_display_rotate_point(lv_display_get_default(), &pt);
            if (pt.x >= b.x && pt.x < b.x + b.w && pt.y >= b.y && pt.y < b.y + b.h) hit = true;
        }
        if (hit == b.down) continue;
        b.down = hit;
        otr_pc386_key(b.key, hit);
        lv_obj_set_style_bg_opa(b.obj, hit ? LV_OPA_50 : LV_OPA_COVER, 0);
    }
}

void buildButtons(lv_obj_t *screen, int sw, int sh)
{
    s_nBtns = 0;
    const int side = (sw - 600) / 2;   // free margin left and right of the picture
    const int gap = 6, w = side - 2 * gap;
    const int h = (sh - 7 * gap) / 6;
    auto *back = Theme::button(screen, LV_SYMBOL_LEFT, w, h, Theme::MUTED);
    lv_obj_set_pos(back, gap, gap);
    lv_obj_add_event_cb(back, [](lv_event_t *) { leave(); }, LV_EVENT_CLICKED, nullptr);
    struct L { const char *t; int key; } left[] = {{"Esc", 1}, {"Enter", 28}, {"Space", 57}, {"Y", 21}, {"N", 49}};
    for (int i = 0; i < 5; ++i)
        addKey(screen, left[i].t, left[i].key, gap, gap + (i + 1) * (h + gap), w, h, Theme::BLUE);
    // Arrow cross on the right, then Ctrl / Alt / Shift.
    const int rx = sw - side + gap, cw = (w - 2 * 4) / 3;
    addKey(screen, LV_SYMBOL_UP, 103, rx + cw + 4, gap, cw, h, Theme::GREEN);
    addKey(screen, LV_SYMBOL_LEFT, 105, rx, gap + h + gap, cw, h, Theme::GREEN);
    addKey(screen, LV_SYMBOL_DOWN, 108, rx + cw + 4, gap + h + gap, cw, h, Theme::GREEN);
    addKey(screen, LV_SYMBOL_RIGHT, 106, rx + 2 * (cw + 4), gap + h + gap, cw, h, Theme::GREEN);
    addKey(screen, "Ctrl", 29, rx, gap + 3 * (h + gap), w, h, Theme::ACCENT);
    addKey(screen, "Alt", 56, rx, gap + 4 * (h + gap), w, h, Theme::ACCENT);
    addKey(screen, "Shift", 42, rx, gap + 5 * (h + gap), w, h, Theme::ACCENT);
}

void show()
{
    DisplayLock lock;
    if (!Display::setLandscape(true, Config::get().karaFlip != 0)) {
        ESP_LOGW(TAG, "landscape not available");
        return;
    }
    Theme::setStatusShareAvailable(false);
    auto *screen = Theme::screen();
    buildButtons(screen, UiMetrics::screenW(), UiMetrics::screenH());
    Touch::setMultiTouch(true);
    auto *timer = lv_timer_create(pollButtons, 20, nullptr);
    // Another screen replacing this one (for example the Wi-Fi flow) stops the blitting.
    lv_obj_add_event_cb(screen, [](lv_event_t *e) {
        if (lv_event_get_code(e) == LV_EVENT_DELETE) {
            s_active = false;
            lv_timer_delete(static_cast<lv_timer_t *>(lv_event_get_user_data(e)));
            Audio::setExternal(nullptr, nullptr);
            releaseButtons();
            s_nBtns = 0;
            Touch::setMultiTouch(false);
            BleHid::stop();
            BleHid::stop(BleHid::Kind::Mouse);
        }
    }, LV_EVENT_DELETE, timer);
    Theme::loadScreen(screen);
    s_warned = false;
    // Diagnostic: a file /sdcard/pc386_cpublit makes the picture go to the screen without the PPA.
    struct stat st;
    Display::setVideoCpuBlit(stat("/sdcard/pc386_cpublit", &st) == 0);
    ESP_LOGI(TAG, "picture to screen: %s", stat("/sdcard/pc386_cpublit", &st) == 0 ? "CPU" : "PPA");
    s_active = true;
    s_mods = 0;
    Audio::setExternal([](int32_t *acc, int n, int gainQ8, void *) { otr_pc386_audio_render(acc, n, gainQ8); }, nullptr);
    if (BleHid::hasSaved()) BleHid::autoConnect(onKey);
    if (BleHid::hasSaved(BleHid::Kind::Mouse)) BleHid::autoConnectMouse(onMouse);
}

void present(const uint16_t *fb, int w, int h, int px, int py, int pw, int ph)
{
    if (!s_active) return;
    const int sw = UiMetrics::screenW(), sh = UiMetrics::screenH();
    // Only the guest's picture is scaled, as large as fits between the button columns (600 wide) and the height;
    // in sixteenths, and at most 2x.
    const int k = std::max(1, std::min({600 * 16 / pw, sh * 16 / ph, 32}));
    const int dw = pw * k / 16, dh = ph * k / 16;
    if (!Display::videoBlitScaled(fb, w, h, (sw - dw) / 2, (sh - dh) / 2, k, k, px, py, pw, ph) && !s_warned) {
        s_warned = true;
        ESP_LOGW(TAG, "scaled blit failed");
    }
}

bool active() { return s_active; }

}  // namespace

const Pc386View *view()
{
    static const Pc386View v = {show, present, active, leaveLocked};
    return &v;
}

}  // namespace UiPc386
