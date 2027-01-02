// board_display_p4.cpp - Waveshare ESP32-P4 4.3": ST7701 over 2-lane MIPI-DSI (480x800 RGB565).
//
// Implements the Display API (board_display.h). The DPI panel owns one frame buffer
// in PSRAM; the LVGL flush copies each partial area into it (synchronous CPU copy + cache write
// back), so my_lvgl can call lv_display_flush_ready() right after the callback. Rotation (180 deg
// and the karaoke landscape mode) is done by LVGL in software. Panel init sequence and timing
// come from the Waveshare BSP esp32_p4_wifi6_touch_lcd_4_3 v1.0.1.
#include "board_display.h"

#include <atomic>
#include "board_pins.h"
#include "driver/gpio.h"
#include "driver/ppa.h"
#include "esp_cache.h"
#include "esp_heap_caps.h"
#include "esp_lcd_mipi_dsi.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_ldo_regulator.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace {

const char *TAG = "lcd";
bool g_cpuBlit = false;
}  // namespace

namespace Display {
void setVideoCpuBlit(bool on) { g_cpuBlit = on; }
}  // namespace Display

namespace {
constexpr int DRAW_BUF_LINES = 80;

struct InitCmd {
    uint8_t cmd;
    uint8_t len;
    uint16_t delayMs;
    uint8_t data[16];
};

const InitCmd INIT_CMDS[] = {
    {0xFF, 5, 0, {0x77, 0x01, 0x00, 0x00, 0x13}},
    {0xEF, 1, 0, {0x08}},
    {0xFF, 5, 0, {0x77, 0x01, 0x00, 0x00, 0x10}},
    {0xC0, 2, 0, {0x63, 0x00}},
    {0xC1, 2, 0, {0x0D, 0x02}},
    {0xC2, 2, 0, {0x17, 0x08}},
    {0xCC, 1, 0, {0x10}},
    {0xB0, 16, 0, {0x40, 0xC9, 0x94, 0x0E, 0x10, 0x05, 0x0B, 0x09, 0x08, 0x26, 0x04, 0x52, 0x10, 0x69, 0x6B, 0x69}},
    {0xB1, 16, 0, {0x40, 0xD2, 0x98, 0x0C, 0x92, 0x07, 0x09, 0x08, 0x07, 0x25, 0x02, 0x0E, 0x0C, 0x6E, 0x78, 0x55}},
    {0xFF, 5, 0, {0x77, 0x01, 0x00, 0x00, 0x11}},
    {0xB0, 1, 0, {0x5D}},
    {0xB1, 1, 0, {0x4E}},
    {0xB2, 1, 0, {0x87}},
    {0xB3, 1, 0, {0x80}},
    {0xB5, 1, 0, {0x4E}},
    {0xB7, 1, 0, {0x85}},
    {0xB8, 1, 0, {0x21}},
    {0xB9, 2, 0, {0x10, 0x1F}},
    {0xBB, 1, 0, {0x03}},
    {0xBC, 1, 0, {0x00}},
    {0xC1, 1, 0, {0x78}},
    {0xC2, 1, 0, {0x78}},
    {0xD0, 1, 0, {0x88}},
    {0xE0, 3, 0, {0x00, 0x3A, 0x02}},
    {0xE1, 11, 0, {0x04, 0xA0, 0x00, 0xA0, 0x05, 0xA0, 0x00, 0xA0, 0x00, 0x40, 0x40}},
    {0xE2, 13, 0, {0x30, 0x00, 0x40, 0x40, 0x32, 0xA0, 0x00, 0xA0, 0x00, 0xA0, 0x00, 0xA0, 0x00}},
    {0xE3, 4, 0, {0x00, 0x00, 0x33, 0x33}},
    {0xE4, 2, 0, {0x44, 0x44}},
    {0xE5, 16, 0, {0x09, 0x2E, 0xA0, 0xA0, 0x0B, 0x30, 0xA0, 0xA0, 0x05, 0x2A, 0xA0, 0xA0, 0x07, 0x2C, 0xA0, 0xA0}},
    {0xE6, 4, 0, {0x00, 0x00, 0x33, 0x33}},
    {0xE7, 2, 0, {0x44, 0x44}},
    {0xE8, 16, 0, {0x08, 0x2D, 0xA0, 0xA0, 0x0A, 0x2F, 0xA0, 0xA0, 0x04, 0x29, 0xA0, 0xA0, 0x06, 0x2B, 0xA0, 0xA0}},
    {0xEB, 7, 0, {0x00, 0x00, 0x4E, 0x4E, 0x00, 0x00, 0x00}},
    {0xEC, 2, 0, {0x08, 0x01}},
    {0xED, 16, 0, {0xB0, 0x2B, 0x98, 0xA4, 0x56, 0x7F, 0xFF, 0xFF, 0xFF, 0xFF, 0xF7, 0x65, 0x4A, 0x89, 0xB2, 0x0B}},
    {0xEF, 6, 0, {0x08, 0x08, 0x08, 0x45, 0x3F, 0x54}},
    {0xFF, 5, 0, {0x77, 0x01, 0x00, 0x00, 0x00}},
    {0x11, 0, 120, {}},   // Sleep out
    {0x29, 0, 0, {}},     // Display on
};

esp_ldo_channel_handle_t g_ldo = nullptr;
esp_lcd_dsi_bus_handle_t g_bus = nullptr;
esp_lcd_panel_io_handle_t g_io = nullptr;
esp_lcd_panel_handle_t g_panel = nullptr;
bool g_panelOk = false;
std::atomic<bool> g_panelSleeping{false};
bool g_ok = false;
bool g_rot180 = false;
bool g_land = false;
bool g_landFlip = false;
const char *g_fail = "";

void flush(int x1, int y1, int x2, int y2, const uint16_t *px, bool)
{
    if (g_panelSleeping) return;
    esp_lcd_panel_draw_bitmap(g_panel, x1, y1, x2 + 1, y2 + 1, px);
}

bool fail(const char *what, esp_err_t err)
{
    ESP_LOGE(TAG, "%s: %s", what, esp_err_to_name(err));
    g_fail = what;
    return false;
}

bool initPanel()
{
    esp_ldo_channel_config_t ldo = {};
    ldo.chan_id = LCD_DSI_PHY_LDO_CHAN;
    ldo.voltage_mv = LCD_DSI_PHY_LDO_MV;
    esp_err_t err = esp_ldo_acquire_channel(&ldo, &g_ldo);
    if (err != ESP_OK) return fail("DSI-PHY LDO", err);

    esp_lcd_dsi_bus_config_t bus = {};
    bus.bus_id = 0;
    bus.num_data_lanes = LCD_DSI_LANES;
    bus.phy_clk_src = (mipi_dsi_phy_pllref_clock_source_t)0;   // IDF picks the revision-correct reference
    bus.lane_bit_rate_mbps = LCD_DSI_LANE_MBPS;
    err = esp_lcd_new_dsi_bus(&bus, &g_bus);
    if (err != ESP_OK) return fail("DSI-buss", err);

    esp_lcd_dbi_io_config_t dbi = {};
    dbi.virtual_channel = 0;
    dbi.lcd_cmd_bits = 8;
    dbi.lcd_param_bits = 8;
    err = esp_lcd_new_panel_io_dbi(g_bus, &dbi, &g_io);
    if (err != ESP_OK) return fail("DBI-IO", err);

    esp_lcd_dpi_panel_config_t dpi = {};
    dpi.virtual_channel = 0;
    dpi.dpi_clk_src = MIPI_DSI_DPI_CLK_SRC_DEFAULT;
    dpi.dpi_clock_freq_mhz = LCD_DPI_CLK_MHZ;
    dpi.in_color_format = LCD_COLOR_FMT_RGB565;
    dpi.num_fbs = 1;
    dpi.video_timing.h_size = LCD_H_RES;
    dpi.video_timing.v_size = LCD_V_RES;
    dpi.video_timing.hsync_back_porch = 42;
    dpi.video_timing.hsync_pulse_width = 12;
    dpi.video_timing.hsync_front_porch = 42;
    dpi.video_timing.vsync_back_porch = 2;
    dpi.video_timing.vsync_pulse_width = 8;
    dpi.video_timing.vsync_front_porch = 60;
    err = esp_lcd_new_panel_dpi(g_bus, &dpi, &g_panel);
    if (err != ESP_OK) return fail("DPI-panel", err);

    if (PIN_LCD_RST >= 0) {
        gpio_config_t io = {};
        io.pin_bit_mask = 1ULL << PIN_LCD_RST;
        io.mode = GPIO_MODE_OUTPUT;
        gpio_config(&io);
        gpio_set_level((gpio_num_t)PIN_LCD_RST, 0);
        vTaskDelay(pdMS_TO_TICKS(10));
        gpio_set_level((gpio_num_t)PIN_LCD_RST, 1);
        vTaskDelay(pdMS_TO_TICKS(120));
    } else {
        esp_lcd_panel_io_tx_param(g_io, 0x01, nullptr, 0);   // Software reset
        vTaskDelay(pdMS_TO_TICKS(120));
    }

    const uint8_t madctl = 0x00;   // RGB order, no mirroring
    const uint8_t colmod = 0x55;   // 16 bit/pixel
    err = esp_lcd_panel_io_tx_param(g_io, 0x36, &madctl, 1);
    if (err == ESP_OK) err = esp_lcd_panel_io_tx_param(g_io, 0x3A, &colmod, 1);
    for (const InitCmd &c : INIT_CMDS) {
        if (err != ESP_OK) break;
        err = esp_lcd_panel_io_tx_param(g_io, c.cmd, c.len ? c.data : nullptr, c.len);
        if (c.delayMs) vTaskDelay(pdMS_TO_TICKS(c.delayMs));
    }
    if (err != ESP_OK) return fail("ST7701-init", err);

    err = esp_lcd_panel_init(g_panel);   // Starts the DPI video stream
    if (err != ESP_OK) return fail("DPI-start", err);
    return true;
}

lv_display_rotation_t lvRotation()
{
    if (!g_land) return g_rot180 ? LV_DISPLAY_ROTATION_180 : LV_DISPLAY_ROTATION_0;
    const bool r270 = g_landFlip != g_rot180;
    return r270 ? LV_DISPLAY_ROTATION_270 : LV_DISPLAY_ROTATION_90;
}

void applyRotation()
{
    if (!g_ok) return;
    MyLvgl::setRotation(lvRotation());
    lv_obj_invalidate(lv_screen_active());
    lv_obj_invalidate(lv_layer_top());
}

}  // namespace

namespace Display {

bool begin()
{
    if (!initPanel()) return false;
    g_panelOk = true;
    ESP_LOGI(TAG, "ST7701 MIPI-DSI %dx%d, %d lanes @ %u Mbps, DPI %u MHz", LCD_H_RES, LCD_V_RES, LCD_DSI_LANES,
             (unsigned)LCD_DSI_LANE_MBPS, (unsigned)LCD_DPI_CLK_MHZ);

    MyLvgl::Config cfg;
    cfg.hres = LCD_H_RES;
    cfg.vres = LCD_V_RES;
    cfg.bufLines = DRAW_BUF_LINES;
    cfg.fallbackLines = 16;
    cfg.align = 1;
    cfg.swapBytes = false;   // DPI takes little-endian RGB565 straight from memory
    cfg.flush = flush;
    g_ok = MyLvgl::begin(cfg);
    if (!g_ok) {
        ESP_LOGE(TAG, "LVGL display setup failed");
        g_fail = "LVGL";
        return false;
    }
    if (g_rot180) MyLvgl::setRotation(lvRotation());
    return true;
}

void setRotation(bool rot180)
{
    if (rot180 == g_rot180) return;
    g_rot180 = rot180;
    ESP_LOGI(TAG, "rotation %d (software)", rot180 ? 180 : 0);
    applyRotation();
}

bool rotated() { return g_rot180; }

bool setLandscape(bool on, bool flip)
{
    if (!g_ok) return false;
    g_land = on;
    g_landFlip = flip;
    return MyLvgl::setRotation(lvRotation());
}

bool landscape() { return g_ok && g_land; }

const uint16_t *framebuffer(int *w, int *h)
{
    void *fb = nullptr;
    if (!g_panelOk || esp_lcd_dpi_panel_get_frame_buffer(g_panel, 1, &fb) != ESP_OK || !fb) return nullptr;
    // The PPA writes straight to memory: drop stale cache lines before the CPU reads.
    esp_cache_msync(fb, LCD_H_RES * LCD_V_RES * 2, ESP_CACHE_MSYNC_FLAG_DIR_M2C);
    if (w) *w = LCD_H_RES;
    if (h) *h = LCD_V_RES;
    return static_cast<const uint16_t *>(fb);
}

bool videoBlit(const void *src, int picW, int picH, int x, int y, int w, int h)
{
    static ppa_client_handle_t client = nullptr;
    if (!g_ok || !g_land || g_panelSleeping || !src || w <= 0 || h <= 0) return false;
    if (x < 0 || y < 0 || x + w > picW || y + h > picH || picW != LCD_V_RES || picH != LCD_H_RES) return false;
    if (!client) {
        ppa_client_config_t cc = {};
        cc.oper_type = PPA_OPERATION_SRM;
        cc.max_pending_trans_num = 1;
        if (ppa_register_client(&cc, &client) != ESP_OK) return false;
    }
    void *fb = nullptr;
    if (esp_lcd_dpi_panel_get_frame_buffer(g_panel, 1, &fb) != ESP_OK || !fb) return false;
    // Same mapping as LVGL's software rotation: 90 = (x,y)->(y,H-1-x), 270 = (x,y)->(W-1-y,x).
    const bool r270 = g_landFlip != g_rot180;
    ppa_srm_oper_config_t op = {};
    op.in.buffer = src;
    op.in.pic_w = picW;
    op.in.pic_h = picH;
    op.in.block_w = w;
    op.in.block_h = h;
    op.in.block_offset_x = x;
    op.in.block_offset_y = y;
    op.in.srm_cm = PPA_SRM_COLOR_MODE_RGB565;
    op.out.buffer = fb;
    op.out.buffer_size = LCD_H_RES * LCD_V_RES * 2;
    op.out.pic_w = LCD_H_RES;
    op.out.pic_h = LCD_V_RES;
    op.out.block_offset_x = r270 ? LCD_H_RES - y - h : y;
    op.out.block_offset_y = r270 ? x : LCD_V_RES - x - w;
    op.out.srm_cm = PPA_SRM_COLOR_MODE_RGB565;
    op.rotation_angle = r270 ? PPA_SRM_ROTATION_ANGLE_270 : PPA_SRM_ROTATION_ANGLE_90;
    op.scale_x = 1.0f;
    op.scale_y = 1.0f;
    op.mode = PPA_TRANS_MODE_BLOCKING;
    return ppa_do_scale_rotate_mirror(client, &op) == ESP_OK;
}

bool videoBlitScaled(const void *src, int picW, int picH, int x, int y, int kx16, int ky16, int srcX, int srcY, int srcW, int srcH)
{
    static ppa_client_handle_t client = nullptr;
    if (srcW <= 0 || srcH <= 0) { srcX = srcY = 0; srcW = picW; srcH = picH; }
    if (!g_ok || !g_land || g_panelSleeping || !src || picW <= 0 || picH <= 0 || kx16 < 1 || ky16 < 1) return false;
    if (srcX < 0 || srcY < 0 || srcX + srcW > picW || srcY + srcH > picH) return false;
    const int w = srcW * kx16 / 16, h = srcH * ky16 / 16;
    if (w <= 0 || h <= 0 || x < 0 || y < 0 || x + w > LCD_V_RES || y + h > LCD_H_RES) return false;
    if (!client) {
        ppa_client_config_t cc = {};
        cc.oper_type = PPA_OPERATION_SRM;
        cc.max_pending_trans_num = 1;
        if (ppa_register_client(&cc, &client) != ESP_OK) return false;
    }
    void *fb = nullptr;
    if (esp_lcd_dpi_panel_get_frame_buffer(g_panel, 1, &fb) != ESP_OK || !fb) return false;
    const bool r270 = g_landFlip != g_rot180;
    if (g_cpuBlit) {
        // Diagnostic: the same picture, scaled (nearest) and rotated by the CPU instead of the PPA.
        const uint16_t *s16 = static_cast<const uint16_t *>(src);
        uint16_t *dst = static_cast<uint16_t *>(fb);
        for (int lx = 0; lx < w; ++lx) {
            const uint16_t *col = s16 + (size_t)(srcY) * picW + srcX + lx * 16 / kx16;
            const int py = r270 ? x + lx : LCD_V_RES - 1 - (x + lx);
            uint16_t *row = dst + (size_t)py * LCD_H_RES;
            for (int ly = 0; ly < h; ++ly) {
                const int px = r270 ? LCD_H_RES - 1 - (y + ly) : y + ly;
                row[px] = col[(size_t)(ly * 16 / ky16) * picW];
            }
        }
        const int y0 = r270 ? x : LCD_V_RES - x - w;
        uintptr_t a = ((uintptr_t)dst + (size_t)y0 * LCD_H_RES * 2) & ~(uintptr_t)127;
        uintptr_t b = ((uintptr_t)dst + (size_t)(y0 + w) * LCD_H_RES * 2 + 127) & ~(uintptr_t)127;
        if (a < (uintptr_t)dst) a = (uintptr_t)dst;
        esp_cache_msync((void *)a, b - a, ESP_CACHE_MSYNC_FLAG_DIR_C2M);
        return true;
    }
    ppa_srm_oper_config_t op = {};
    op.in.buffer = src;
    op.in.pic_w = picW;
    op.in.pic_h = picH;
    op.in.block_w = srcW;
    op.in.block_h = srcH;
    op.in.block_offset_x = srcX;
    op.in.block_offset_y = srcY;
    op.in.srm_cm = PPA_SRM_COLOR_MODE_RGB565;
    op.out.buffer = fb;
    op.out.buffer_size = LCD_H_RES * LCD_V_RES * 2;
    op.out.pic_w = LCD_H_RES;
    op.out.pic_h = LCD_V_RES;
    op.out.block_offset_x = r270 ? LCD_H_RES - y - h : y;
    op.out.block_offset_y = r270 ? x : LCD_V_RES - x - w;
    op.out.srm_cm = PPA_SRM_COLOR_MODE_RGB565;
    op.rotation_angle = r270 ? PPA_SRM_ROTATION_ANGLE_270 : PPA_SRM_ROTATION_ANGLE_90;
    op.scale_x = kx16 / 16.0f;
    op.scale_y = ky16 / 16.0f;
    op.mode = PPA_TRANS_MODE_BLOCKING;
    return ppa_do_scale_rotate_mirror(client, &op) == ESP_OK;
}

bool ok() { return g_ok; }
bool panelOk() { return g_panelOk; }
const char *failReason() { return g_fail; }

bool panelSleepSupported() { return true; }
bool panelSleeping() { return g_panelSleeping; }

bool setPanelSleeping(bool sleeping)
{
    if (!g_panelOk) {
        ESP_LOGE(TAG, "panel power requested before initialization");
        return false;
    }
    if (sleeping == g_panelSleeping) return true;
    if (sleeping) {
        esp_err_t err = esp_lcd_panel_io_tx_param(g_io, 0x28, nullptr, 0);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "display-off failed: %s", esp_err_to_name(err));
            return false;
        }
        // Keep the light off and suppress flushes even if sleep-in fails.
        g_panelSleeping = true;
        err = esp_lcd_panel_io_tx_param(g_io, 0x10, nullptr, 0);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "sleep-in failed: %s", esp_err_to_name(err));
            return false;
        }
        vTaskDelay(pdMS_TO_TICKS(120));
        ESP_LOGI(TAG, "panel asleep; DSI stream and CPU remain powered");
        return true;
    }
    esp_err_t err = esp_lcd_panel_io_tx_param(g_io, 0x11, nullptr, 0);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "sleep-out failed: %s", esp_err_to_name(err));
        return false;
    }
    vTaskDelay(pdMS_TO_TICKS(120));
    err = esp_lcd_panel_io_tx_param(g_io, 0x29, nullptr, 0);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "display-on failed: %s", esp_err_to_name(err));
        return false;
    }
    g_panelSleeping = false;
    if (g_ok) {
        lv_obj_invalidate(lv_screen_active());
        lv_obj_invalidate(lv_layer_top());
    }
    ESP_LOGI(TAG, "panel awake");
    return true;
}

void fillScreen(uint16_t rgb565)
{
    if (!g_panel || g_panelSleeping) return;
    constexpr int ROWS = 40;
    uint16_t *band = (uint16_t *)heap_caps_malloc(LCD_H_RES * ROWS * 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!band) band = (uint16_t *)heap_caps_malloc(LCD_H_RES * ROWS * 2, MALLOC_CAP_8BIT);
    if (!band) return;
    for (int i = 0; i < LCD_H_RES * ROWS; i++) band[i] = rgb565;
    for (int y = 0; y < LCD_V_RES; y += ROWS) {
        const int y2 = y + ROWS > LCD_V_RES ? LCD_V_RES : y + ROWS;
        esp_lcd_panel_draw_bitmap(g_panel, 0, y, LCD_H_RES, y2, band);
    }
    heap_caps_free(band);
}

bool startTask() { return g_ok && MyLvgl::startTask(1, 2, 12 * 1024); }

Stats stats()
{
    MyLvgl::Stats l = MyLvgl::stats();
    Stats s = {};
    s.flushes = l.flushes;
    s.frames = l.frames;
    s.fps = l.fps;
    s.bufBytes = l.bufBytes;
    s.bufInPsram = l.bufInPsram;
    return s;
}

}  // namespace Display
