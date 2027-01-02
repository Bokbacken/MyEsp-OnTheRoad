// board_display.h - ST77922 QSPI panel (esp_lcd panel IO) on top of the generic my_lvgl port.
//
// - SPI2_HOST in quad mode, 40 MHz, RGB565 big-endian (my_lvgl swaps the bytes before flush)
// - LVGL draw buffers in PSRAM (my_lvgl), flush copies PSRAM -> internal DMA bounce buffers in
//   chunks (ping-pong) so DMA never reads PSRAM and the copy of chunk N+1 overlaps chunk N
// - Areas rounded to 4 px (ST77922 requirement)
// - TE (GPIO42) synchronisation: the first flush of each frame waits for a TE edge
#pragma once

#include <stdint.h>

#include "my_lvgl.h"

namespace Display {

struct Stats {
    uint32_t flushes;
    uint32_t frames;
    uint32_t teEdges;
    uint32_t teTimeouts;
    bool teActive;
    float fps;
    uint32_t bufBytes;
    bool bufInPsram;
};

bool begin();                       // Panel + lv_init + LVGL display (task not started yet)
// S3 3.5B only: one shared-reset/reinit attempt before the LVGL task starts.
bool recoverTouchStartup();
bool ok();
bool panelOk();                     // Panel IO + init sequence succeeded (LVGL may still have failed)
const char *failReason();           // Short text for the boot screen / log, "" when ok
void fillScreen(uint16_t rgb565);   // Blocking full-screen fill, bypasses LVGL
bool startTask();                   // LVGL handler task on core 1
inline bool lock(uint32_t timeoutMs = 0) { return MyLvgl::lock(timeoutMs); }
inline void unlock() { MyLvgl::unlock(); }
Stats stats();
bool panelSleepSupported();
bool panelSleeping();
bool setPanelSleeping(bool sleeping);  // LVGL lock held; CPU/touch stay awake.
// v0.5.6: 180-degree rotation through MADCTL (0x36) MX|MY = 0xC0 - the controller mirrors the
// memory address order, so LVGL, the flush windows and the 4-px alignment stay unchanged.
// Can be called before begin() (used by the init sequence) or later with the LVGL lock held
// (sends MADCTL and invalidates the screen). NOT verified on hardware yet; fallback if the
// image is offset/garbled: lv_display_set_rotation(LV_DISPLAY_ROTATION_180) (software, slower).
void setRotation(bool rot180);
bool rotated();
// v0.13.1: landscape (480x320) for the karaoke screen through LVGL software rotation (90 or 270
// degrees, composes with the MADCTL 180 setting above; touch is mapped by LVGL). MADCTL is not
// touched (MV changes garble the ST77922 QSPI window). Call with the LVGL lock held, before the
// screen for the new orientation is created. NOT verified on hardware yet.
bool setLandscape(bool on, bool flip = false);
bool landscape();
// P4 only (declared for all boards, defined in board_display_p4.cpp): rotates an RGB565 block of a
// landscape picture with the PPA straight into the DPI framebuffer, bypassing LVGL. Needs landscape().
// P4: the panel frame buffer (RGB565, little-endian, w x h = native panel size) exactly as shown, or nullptr.
// Valid while the display lives; read-only use (screenshots).
const uint16_t *framebuffer(int *w, int *h);
bool videoBlit(const void *src, int picW, int picH, int x, int y, int w, int h);
// Scales a RGB565 picture by kx/16 and ky/16 with the PPA and rotates it into the landscape framebuffer at (x, y);
// the result is (srcW*kx/16) x (srcH*ky/16). srcW/srcH 0 = the whole picture, otherwise the part at srcX, srcY.
// Returns false if the PPA refuses the operation.
bool videoBlitScaled(const void *src, int picW, int picH, int x, int y, int kx16, int ky16,
                     int srcX = 0, int srcY = 0, int srcW = 0, int srcH = 0);
// Diagnostic: videoBlitScaled does the scaling and rotation with the CPU (nearest) instead of the PPA.
void setVideoCpuBlit(bool on);

}  // namespace Display

using DisplayLock = LvLock;
