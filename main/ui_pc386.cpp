#include <atomic>
#include <stdint.h>
#include "app_config.h"
#include "ble_scan.h"
#include "board_display.h"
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

// LVGL lock held (the Back button's handler).
void leave()
{
    if (!s_active.exchange(false)) return;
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

void show()
{
    DisplayLock lock;
    if (!Display::setLandscape(true, Config::get().karaFlip != 0)) {
        ESP_LOGW(TAG, "landscape not available");
        return;
    }
    Theme::setStatusShareAvailable(false);
    auto *screen = Theme::screen();
    auto *back = Theme::screenBack(screen);
    lv_obj_add_event_cb(back, [](lv_event_t *) { leave(); }, LV_EVENT_CLICKED, nullptr);
    // Another screen replacing this one (for example the Wi-Fi flow) stops the blitting.
    lv_obj_add_event_cb(screen, [](lv_event_t *e) {
        if (lv_event_get_code(e) == LV_EVENT_DELETE) {
            s_active = false;
            BleHid::stop();
            BleHid::stop(BleHid::Kind::Mouse);
        }
    }, LV_EVENT_DELETE, nullptr);
    Theme::loadScreen(screen);
    s_warned = false;
    s_active = true;
    s_mods = 0;
    if (BleHid::hasSaved()) BleHid::autoConnect(onKey);
    if (BleHid::hasSaved(BleHid::Kind::Mouse)) BleHid::autoConnectMouse(onMouse);
}

void present(const uint16_t *fb, int w, int h)
{
    if (!s_active) return;
    const int sw = UiMetrics::screenW(), sh = UiMetrics::screenH();
    // 12/16 of 800x600 is 600x450, the largest multiple of 1/16 that fits the 480 pixel height.
    const int k = 12;
    const int dw = w * k / 16, dh = h * k / 16;
    if (!Display::videoBlitScaled(fb, w, h, (sw - dw) / 2, (sh - dh) / 2, k, k) && !s_warned) {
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
