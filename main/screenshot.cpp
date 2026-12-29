#include "screenshot.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include "board_display.h"
#include "board_pins.h"
#include "board_sd.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "lvgl.h"

static const char *TAG = "shot";

namespace Screenshot {
namespace {

constexpr uint32_t kPollMs = 30;
constexpr int64_t kDoubleClickUs = 700 * 1000;
constexpr const char *kDir = "/sdcard/screenshots";

bool s_started = false;
bool s_down = false;
int64_t s_lastPress = 0;
lv_obj_t *s_flash = nullptr;

void le32(uint8_t *p, uint32_t v)
{
    p[0] = uint8_t(v); p[1] = uint8_t(v >> 8); p[2] = uint8_t(v >> 16); p[3] = uint8_t(v >> 24);
}

// Writes a 24-bit bottom-up BMP from the panel's RGB565 frame buffer.
bool writeBmp(const char *path, const uint16_t *fb, int w, int h)
{
    const uint32_t row = (uint32_t(w) * 3 + 3) & ~3u;
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    uint8_t head[54] = {'B', 'M'};
    le32(head + 2, 54 + row * uint32_t(h));
    le32(head + 10, 54);
    le32(head + 14, 40);
    le32(head + 18, uint32_t(w));
    le32(head + 22, uint32_t(h));
    head[26] = 1;
    head[28] = 24;
    le32(head + 34, row * uint32_t(h));
    bool ok = fwrite(head, 1, sizeof head, f) == sizeof head;
    static uint8_t line[1600 * 3 + 4];
    if (row > sizeof line) ok = false;
    for (int y = h - 1; ok && y >= 0; --y) {
        const uint16_t *src = fb + size_t(y) * w;
        memset(line, 0, row);
        for (int x = 0; x < w; ++x) {
            const uint16_t p = src[x];
            line[x * 3] = uint8_t((p & 31) * 255 / 31);
            line[x * 3 + 1] = uint8_t(((p >> 5) & 63) * 255 / 63);
            line[x * 3 + 2] = uint8_t(((p >> 11) & 31) * 255 / 31);
        }
        ok = fwrite(line, 1, row, f) == row;
    }
    ok = (fclose(f) == 0) && ok;
    return ok;
}

void flash()
{
    if (!s_flash) {
        s_flash = lv_obj_create(lv_layer_top());
        lv_obj_remove_style_all(s_flash);
        lv_obj_set_size(s_flash, LV_PCT(100), LV_PCT(100));
        lv_obj_set_style_bg_color(s_flash, lv_color_white(), 0);
        lv_obj_set_style_bg_opa(s_flash, LV_OPA_50, 0);
        lv_obj_set_clickable(s_flash, false);
    }
    lv_obj_remove_flag(s_flash, LV_OBJ_FLAG_HIDDEN);
    lv_timer_t *t = lv_timer_create([](lv_timer_t *timer) {
        if (s_flash) lv_obj_add_flag(s_flash, LV_OBJ_FLAG_HIDDEN);
        lv_timer_delete(timer);
    }, 150, nullptr);
    lv_timer_set_repeat_count(t, 1);
}

void capture()
{
    if (!BoardSd::mounted()) { ESP_LOGW(TAG, "no SD card"); return; }
    BoardSd::ensureDir(kDir);
    char path[64] = {};
    struct stat st;
    for (int n = 1; n < 10000; ++n) {
        snprintf(path, sizeof path, "%s/shot_%04d.bmp", kDir, n);
        if (stat(path, &st) != 0) break;
    }
    int w = 0, h = 0;
    const uint16_t *fb = Display::framebuffer(&w, &h);
    if (!fb) { ESP_LOGW(TAG, "no frame buffer"); return; }
    BoardSd::TryGuard guard(2000);
    const bool ok = guard.held() && writeBmp(path, fb, w, h);
    ESP_LOGI(TAG, "%s %s", ok ? "saved" : "FAILED", path);
    if (ok) flash();
}

}  // namespace

void begin()
{
    if (s_started) return;
    s_started = true;
    gpio_config_t cfg = {};
    cfg.pin_bit_mask = 1ULL << PIN_BOOT_BTN;
    cfg.mode = GPIO_MODE_INPUT;
    cfg.pull_up_en = GPIO_PULLUP_ENABLE;
    gpio_config(&cfg);
    lv_timer_create([](lv_timer_t *) {
        const bool down = gpio_get_level(gpio_num_t(PIN_BOOT_BTN)) == 0;
        if (down == s_down) return;
        s_down = down;
        if (!down) return;
        const int64_t now = esp_timer_get_time();
        if (s_lastPress && now - s_lastPress < kDoubleClickUs) {
            s_lastPress = 0;
            capture();
        } else {
            s_lastPress = now;
        }
    }, kPollMs, nullptr);
}

}  // namespace Screenshot
