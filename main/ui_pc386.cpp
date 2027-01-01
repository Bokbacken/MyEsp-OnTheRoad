#include <atomic>
#include <stdint.h>
#include "app_config.h"
#include "board_display.h"
#include "esp_log.h"
#include "esp_timer.h"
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

// LVGL lock held (the Back button's handler).
void leave()
{
    if (!s_active.exchange(false)) return;
    Display::setLandscape(false);
    UiYatzy::showMenu();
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
        if (lv_event_get_code(e) == LV_EVENT_DELETE) s_active = false;
    }, LV_EVENT_DELETE, nullptr);
    Theme::loadScreen(screen);
    s_warned = false;
    s_active = true;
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
