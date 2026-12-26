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
#include "board_sd.h"
#include "board_touch.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "game_mode.h"
#include "hw_profile.h"
#include "otr_synth.h"
#include <dirent.h>
#include <strings.h>
#include <sys/stat.h>
#include <algorithm>
#include <string>
#include <vector>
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
const char *s_dir = "/sdcard/otr/tim";
const char *s_exe = "TIM.EXE";
bool s_cosmo = false;   // the folder is a Cosmo game: another data-missing message

uint8_t *s_pix = nullptr;      // W*H palette indices
uint8_t *s_pal = nullptr;      // 256 RGB triplets
uint16_t *s_fb = nullptr;      // full-screen RGB565 landscape buffer, blitted by the PPA straight into the DPI framebuffer
uint16_t *s_src = nullptr;     // native-size RGB565 frame; the PPA scales and rotates it into the panel
bool s_ppa = true;             // false after the PPA refused a scaled blit: software scaling through s_fb
uint16_t *s_lut = nullptr;
int *s_xmap = nullptr;
int *s_ymap = nullptr;
int s_scrW = 0, s_scrH = 0, s_side = 0;
int s_viewW = 0, s_viewH = 0;
int s_rows = 0;                // source rows currently mapped by s_ymap
int s_frameRows = 400;
uint32_t s_seq = 0;
bool s_ended = false;
bool s_right = false;
lv_obj_t *s_pad = nullptr;
lv_obj_t *s_status = nullptr;
lv_timer_t *s_cursorTimer = nullptr;

// Cosmo: Keen-style touch buttons held through the controller contacts (two fingers at once).
struct Btn {
    uint8_t sc;
    int x, y, w, h;
    lv_obj_t *obj;
    bool down;
};
Btn s_btns[16];
int s_nBtns = 0;
uint8_t s_cheatKeys[3] = {0, 0, 0};

void freeBuffers()
{
    heap_caps_free(s_pix);
    heap_caps_free(s_pal);
    heap_caps_free(s_fb);
    heap_caps_free(s_src);
    heap_caps_free(s_lut);
    heap_caps_free(s_xmap);
    heap_caps_free(s_ymap);
    s_pix = s_pal = nullptr;
    s_fb = nullptr;
    s_src = nullptr;
    s_lut = nullptr;
    s_xmap = s_ymap = nullptr;
    s_pad = s_status = nullptr;
}

// General MIDI for programs that select the MPU-401 (The Incredible Machine: "General Midi"): the karaoke SoundFont synth,
// loaded whole in a task while the game starts, with at most 32 voices and no reverb/chorus to keep the mixer load low.
// Without a SoundFont in /sdcard/otr/sf2 the MPU-401 answers but stays silent.
constexpr const char *DIR_SF2 = "/sdcard/otr/sf2";
class SynthOut : public OtrTim::MidiOut {
public:
    Sf::Synth syn;
    void send(uint8_t st, uint8_t d1, uint8_t d2) override { syn.midi(st, d1, d2); }
    void reset() override { syn.reset(); }
    void render(int32_t *acc, int n, int gainQ8) override { syn.render(acc, n, gainQ8); }
    int voices() const override { return syn.activeVoices(); }
};
SynthOut *s_synth = nullptr;
volatile bool s_synthLoading = false;

bool pickFont(char *path, size_t cap)
{
    auto tryName = [&](const char *n) {
        if (!n || !*n || strchr(n, '/') || strlen(DIR_SF2) + strlen(n) + 2 > cap) return false;
        snprintf(path, cap, "%s/%s", DIR_SF2, n);
        struct stat st;
        return stat(path, &st) == 0 && Sf::probeFile(path) == Sf::LoadErr::OK;
    };
    if (tryName(Config::get().advFont) || tryName("default.sf2")) return true;
    DIR *d = opendir(DIR_SF2);
    if (!d) return false;
    std::vector<std::string> names;
    while (dirent *e = readdir(d)) {
        const size_t l = strlen(e->d_name);
        if (e->d_name[0] != '.' && l > 4 && strcasecmp(e->d_name + l - 4, ".sf2") == 0) names.emplace_back(e->d_name);
    }
    closedir(d);
    std::sort(names.begin(), names.end(), [](const std::string &a, const std::string &b) { return strcasecmp(a.c_str(), b.c_str()) < 0; });
    for (const std::string &n : names)
        if (tryName(n.c_str())) return true;
    return false;
}

void synthTask(void *)
{
    char path[160];
    bool found;
    {
        BoardSd::Guard g;
        found = pickFont(path, sizeof(path));
    }
    if (found) {
        Audio::releaseClips();   // Cached effect clips give their PSRAM to the SoundFont
        const HwProfile::Info &hw = HwProfile::active();
        SynthOut *out = new SynthOut();
        out->syn.setMemoryLimits(hw.soundFontMaxBytes, hw.psramReserveBytes);
        out->syn.setVoiceCapacity(hw.maxKaraokeVoices < 32 ? hw.maxKaraokeVoices : 32);
        out->syn.setMaxVoices(out->syn.voiceCapacity());
        Sf::Effects fx;
        fx.reverb = false;
        fx.chorus = false;
        out->syn.setEffects(fx);
        Sf::LoadErr le;
        {
            BoardSd::Guard g;
            le = out->syn.load(path, 22050);
        }
        ESP_LOGI(TAG, "MIDI font %s: %s", path, Sf::loadErrName(le));
        if (le == Sf::LoadErr::OK) {
            s_synth = out;
            OtrTim::setMidiOut(out);
        } else {
            delete out;
        }
    } else {
        ESP_LOGW(TAG, "MIDI: no SoundFont in %s", DIR_SF2);
    }
    s_synthLoading = false;
    vTaskDelete(nullptr);
}

void dropSynth()
{
    while (s_synthLoading) vTaskDelay(pdMS_TO_TICKS(50));
    OtrTim::setMidiOut(nullptr);
    delete s_synth;
    s_synth = nullptr;
}

void stopTim()
{
    Audio::setExternal(nullptr, nullptr);   // returns once the mixer task no longer runs the callback
    dropSynth();
    OtrTim::stop();
    AppWeb::resume();
}

void leave()
{
    if (s_cosmo) Touch::setMultiTouch(false);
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

float s_cx = 320, s_cy = 200;

// Pointer overlay drawn by us at display rate; the game draws its own pointer at the emulator's pace.
constexpr int CUR_W = 11, CUR_H = 16;
const char *const kCursor[CUR_H] = {
    "#          ", "##         ", "#1#        ", "#11#       ", "#111#      ", "#1111#     ",
    "#11111#    ", "#111111#   ", "#1111111#  ", "#11111#### ", "#11#11#    ", "#1# #11#   ",
    "##  #11#   ", "#    #11#  ", "     #11#  ", "      ##   "};
int s_curX = 0, s_curY = 0;
bool s_curDrawn = false;
int s_forceFull = 0;
bool s_blitWarned = false;

void blitView(int vx, int vy, int w, int h)
{
    if (vx < 0) { w += vx; vx = 0; }
    if (vy < 0) { h += vy; vy = 0; }
    if (vx + w > s_viewW) w = s_viewW - vx;
    if (vy + h > s_viewH) h = s_viewH - vy;
    if (w <= 0 || h <= 0) return;
    if (!Display::videoBlit(s_fb, s_scrW, s_scrH, s_side + vx, vy, w, h) && !s_blitWarned) {
        s_blitWarned = true;
        ESP_LOGW(TAG, "video blit failed");
    }
}

void scaleRect(int vx, int vy, int w, int h)
{
    for (int y = vy < 0 ? 0 : vy; y < vy + h && y < s_viewH; ++y) {
        const uint8_t *src = s_pix + size_t(s_ymap[y]) * OtrTim::W;
        uint16_t *dst = s_fb + size_t(y) * s_scrW + s_side;
        for (int x = vx < 0 ? 0 : vx; x < vx + w && x < s_viewW; ++x) dst[x] = s_lut[src[s_xmap[x]]];
    }
}

void cursorPos(int &vx, int &vy)
{
    vx = int(s_cx * float(s_viewW) / float(OtrTim::W));
    vy = int(s_cy * float(s_viewH) / float(s_frameRows));
}

void paintCursor(int vx, int vy)
{
    for (int y = 0; y < CUR_H; ++y) {
        if (vy + y < 0 || vy + y >= s_viewH) continue;
        uint16_t *dst = s_fb + size_t(vy + y) * s_scrW + s_side;
        for (int x = 0; x < CUR_W; ++x) {
            const char c = kCursor[y][x];
            if (c == ' ' || vx + x < 0 || vx + x >= s_viewW) continue;
            dst[vx + x] = c == '#' ? 0x0000 : 0xFFFF;
        }
    }
    s_curX = vx;
    s_curY = vy;
    s_curDrawn = true;
}

// Moves only the pointer: restores the pixels under the old one from the frame, paints the new one, and
// blits the two small rectangles.
void updateCursorPpa();
void updateCursor()
{
    if (s_ppa) { updateCursorPpa(); return; }
    if (!s_fb || s_cosmo) return;
    int nx, ny;
    cursorPos(nx, ny);
    if (s_curDrawn && nx == s_curX && ny == s_curY) return;
    const int ox = s_curX, oy = s_curY;
    if (s_curDrawn) scaleRect(ox, oy, CUR_W, CUR_H);
    paintCursor(nx, ny);
    if (s_curDrawn) blitView(ox, oy, CUR_W, CUR_H);
    blitView(nx, ny, CUR_W, CUR_H);
}

// PPA path: the palette frame is converted to native-size RGB565 (no per-pixel scaling on the CPU), then the PPA scales
// it by a multiple of 1/16 and rotates it into the panel. The picture is centred in the layout box.
void convertRows(int y0, int y1, int x0, int x1)
{
    for (int y = y0; y < y1; ++y) {
        const uint8_t *src = s_pix + size_t(y) * OtrTim::W;
        uint16_t *dst = s_src + size_t(y) * OtrTim::W;
        for (int x = x0; x < x1; ++x) dst[x] = s_lut[src[x]];
    }
}

void paintCursorSrc()
{
    const int cx = int(s_cx), cy = int(s_cy);
    for (int y = 0; y < CUR_H; ++y) {
        if (cy + y >= s_frameRows) break;
        for (int x = 0; x < CUR_W; ++x) {
            const char c = kCursor[y][x];
            if (c == ' ' || cx + x >= OtrTim::W) continue;
            s_src[size_t(cy + y) * OtrTim::W + cx + x] = c == '#' ? 0x0000 : 0xFFFF;
        }
    }
    s_curX = cx;
    s_curY = cy;
    s_curDrawn = true;
}

// Returns false (and switches to software scaling) when the PPA cannot do it.
bool presentPpa()
{
    const int rows = s_frameRows;
    const int kx = s_viewW * 16 / OtrTim::W;
    int ky = s_viewH * 16 / rows;
    if (s_cosmo) {
        const int k43 = (kx * OtrTim::W / 16 * 3 / 4 * 16 + rows / 2) / rows;   // keep the 4:3 picture shape
        if (k43 < ky) ky = k43;
    }
    if (kx < 1 || ky < 1) return false;
    const int dw = OtrTim::W * kx / 16, dh = rows * ky / 16;
    const int64_t t0 = esp_timer_get_time();
    const bool ok = Display::videoBlitScaled(s_src, OtrTim::W, rows, s_side + (s_viewW - dw) / 2, (s_viewH - dh) / 2, kx, ky);
    static int64_t s_acc = 0;
    static int s_n = 0;
    s_acc += esp_timer_get_time() - t0;
    if (++s_n >= 100) {
        char pl[120];
        snprintf(pl, sizeof(pl), "ppa blit %d us avg (%dx%d -> %dx%d, k %d/16 %d/16)", int(s_acc / s_n), OtrTim::W, rows, dw, dh, kx, ky);
        ESP_LOGI(TAG, "%s", pl);
        OtrTim::perfNote(pl);
        s_acc = 0;
        s_n = 0;
    }
    return ok;
}

void fallbackSoftware()
{
    ESP_LOGW(TAG, "scaled PPA blit failed, using software scaling");
    s_ppa = false;
    if (!s_fb) s_fb = static_cast<uint16_t *>(heap_caps_aligned_calloc(64, size_t(s_scrW) * s_scrH, 2, MALLOC_CAP_SPIRAM));
    s_rows = 0;
    s_curDrawn = false;
    s_forceFull = 3;
}

void updateCursorPpa()
{
    if (!s_src || s_cosmo) return;
    if (s_curDrawn && int(s_cx) == s_curX && int(s_cy) == s_curY) return;
    if (s_curDrawn) {
        const int x1 = s_curX + CUR_W < OtrTim::W ? s_curX + CUR_W : OtrTim::W;
        const int y1 = s_curY + CUR_H < s_frameRows ? s_curY + CUR_H : s_frameRows;
        for (int y = s_curY; y < y1; ++y) {
            const uint8_t *src = s_pix + size_t(y) * OtrTim::W;
            for (int x = s_curX; x < x1; ++x) s_src[size_t(y) * OtrTim::W + x] = s_lut[src[x]];
        }
    }
    paintCursorSrc();
    if (!presentPpa()) fallbackSoftware();
}

void redraw()
{
    for (int i = 0; i < 256; ++i) {
        const uint8_t r = s_pal[i * 3], g = s_pal[i * 3 + 1], b = s_pal[i * 3 + 2];
        s_lut[i] = uint16_t(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
    }
    if (s_ppa && s_src) {
        convertRows(0, s_frameRows, 0, OtrTim::W);
        if (!s_cosmo) paintCursorSrc();
        if (presentPpa()) return;
        fallbackSoftware();
    }
    if (!s_fb) return;
    if (s_frameRows != s_rows) rebuildYMap(s_frameRows);
    scaleRect(0, 0, s_viewW, s_viewH);
    if (!s_cosmo) {
        int cx, cy;
        cursorPos(cx, cy);
        paintCursor(cx, cy);
    }
    blitView(0, 0, s_viewW, s_viewH);
}

// Touchpad: dragging on the picture moves the pointer relative to the finger, with speed-dependent gain.
// A short tap clicks at the pointer; tap and then touch again within 350 ms holds the button while dragging.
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

// Maps the controller contacts (panel coordinates) to held keys.
void pollButtons()
{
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
        OtrTim::key(b.sc, 0, hit);
        lv_obj_set_style_bg_opa(b.obj, hit ? LV_OPA_50 : LV_OPA_COVER, 0);
    }
}

// Holds a key combination (Cosmo reads cheats from held keys). The emulated keyboard has one scancode register
// per IRQ, so the keys are pressed and released one at a time, 80 ms apart.
lv_timer_t *s_pulse = nullptr;
int s_pulseStep = 0;

void pulseKeys(uint8_t a, uint8_t b, uint8_t c)
{
    if (s_pulse) return;
    s_cheatKeys[0] = a;
    s_cheatKeys[1] = b;
    s_cheatKeys[2] = c;
    s_pulseStep = 0;
    s_pulse = lv_timer_create([](lv_timer_t *tm) {
        const int n = s_cheatKeys[2] ? 3 : 2;
        const int hold = 12;
        const int st = s_pulseStep++;
        if (st < n) OtrTim::key(s_cheatKeys[st], 0, true);
        else if (st < n + hold) OtrTim::key(s_cheatKeys[n - 1], 0, true);   // typematic repeat of the last key, as a held key on a real keyboard
        else if (st < 2 * n + hold) OtrTim::key(s_cheatKeys[st - n - hold], 0, false);
        else if (st >= 2 * n + hold) {
            s_pulse = nullptr;
            lv_timer_delete(tm);
        }
    }, 80, nullptr);
}

void addBtn(lv_obj_t *screen, uint8_t sc, const char *text, uint32_t color, int x, int y, int w, int h)
{
    if (s_nBtns >= int(sizeof(s_btns) / sizeof(s_btns[0]))) return;
    Btn &b = s_btns[s_nBtns++];
    b = Btn{sc, x, y, w, h, nullptr, false};
    b.obj = Theme::button(screen, text, w, h, color);
    lv_obj_set_pos(b.obj, x, y);
}

void cheatBtn(lv_obj_t *screen, const char *text, int x, int y, int w, int h, lv_event_cb_t cb)
{
    lv_obj_t *b = Theme::button(screen, text, w, h, Theme::MUTED);
    lv_obj_set_pos(b, x, y);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, nullptr);
}

// Scan codes (set 1) used by the Cosmo buttons.
constexpr uint8_t SC_ESC = 0x01, SC_TAB = 0x0F, SC_ENTER = 0x1C, SC_CTRL = 0x1D, SC_ALT = 0x38, SC_SPACE = 0x39;
constexpr uint8_t SC_UP = 0x48, SC_LEFT = 0x4B, SC_RIGHT = 0x4D, SC_DOWN = 0x50, SC_F10 = 0x44, SC_F12 = 0x58, SC_DEL = 0x53;
constexpr uint8_t SC_C = 0x2E, SC_G = 0x22, SC_W = 0x11, SC_0 = 0x0B, SC_SHIFT = 0x2A;

void buildCosmoButtons(lv_obj_t *screen, int sw, int sh)
{
    s_nBtns = 0;
    const int side = s_side, gap = 2, rowH = 72;
    const int colW = side - 8, lx = 4, rx = sw - side + 4;
    const int rowY = sh - 4 - rowH;
    const int bh = (rowY - gap - (4 + 48 + gap)) / 5 - gap;
    auto *back = Theme::button(screen, LV_SYMBOL_LEFT, colW, 48, Theme::MUTED);
    lv_obj_set_pos(back, lx, 4);
    lv_obj_add_event_cb(back, [](lv_event_t *) { leave(); }, LV_EVENT_CLICKED, nullptr);
    addBtn(screen, SC_ESC, tr(Str::KEEN_MENU), Theme::MUTED, rx, 4, colW, 48);
    const int cols[2] = {lx, rx};
    for (int x : cols) {
        int yy = 4 + 48 + gap;
        addBtn(screen, SC_UP, "^", Theme::BLUE, x, yy, colW, bh);
        yy += bh + gap;
        addBtn(screen, SC_DOWN, "v", Theme::BLUE, x, yy, colW, bh);
        yy += bh + gap;
        addBtn(screen, SC_ALT, "Bomb", Theme::RED, x, yy, colW, bh);
        yy += bh + gap;
        addBtn(screen, SC_CTRL, tr(Str::KEEN_JUMP), Theme::GREEN, x, yy, colW, bh);
        yy += bh + gap;
        addBtn(screen, SC_ENTER, "Enter", Theme::MUTED, x, yy, colW, bh);
    }
    addBtn(screen, SC_LEFT, "<", Theme::BLUE, lx, rowY, colW, rowH);
    addBtn(screen, SC_RIGHT, ">", Theme::BLUE, rx, rowY, colW, rowH);
    // Cheat strip: full health and bombs (C+0+F10), debug mode (Tab+F12+Del), then god mode / level warp (F10+G, F10+W).
    const int cw = (s_viewW - 3 * gap) / 4;
    cheatBtn(screen, "Life", side, rowY, cw, rowH, [](lv_event_t *) { pulseKeys(SC_C, SC_0, SC_F10); });
    cheatBtn(screen, "Debug", side + cw + gap, rowY, cw, rowH, [](lv_event_t *) { pulseKeys(SC_TAB, SC_F12, SC_DEL); });
    cheatBtn(screen, "God", side + 2 * (cw + gap), rowY, cw, rowH, [](lv_event_t *) { pulseKeys(SC_F10, SC_SHIFT, SC_G); });
    cheatBtn(screen, "Warp", side + 3 * (cw + gap), rowY, cw, rowH, [](lv_event_t *) { pulseKeys(SC_F10, SC_SHIFT, SC_W); });
}

void tick(lv_timer_t *)
{
    if (s_cosmo) pollButtons();
    if (s_clickEnd && int32_t(lv_tick_get() - s_clickEnd) >= 0) {
        s_clickEnd = 0;
        pushMouse();
    }
    int rows = s_frameRows;
    const bool fresh = OtrTim::copyFrame(s_pix, s_pal, rows, s_seq);
    if (fresh) s_frameRows = rows;
    // LVGL paints the screen on load; repaint the picture over it a few times.
    if (fresh || s_forceFull > 0) {
        if (s_forceFull > 0) --s_forceFull;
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

void showGame(const char *id, const char *dir, const char *exe)
{
    if (GameMode::enterFor(id)) return;   // Reboots into the lean game mode first
    s_dir = dir;
    s_exe = exe;
    s_cosmo = strcmp(id, "tim") != 0;
    const char *noData = tr(s_cosmo ? Str::COSMO_NO_DATA : Str::TIM_NO_DATA);

    char path[80];
    snprintf(path, sizeof(path), "%s/%s", s_dir, s_exe);
    if (FILE *f = fopen(path, "rb")) {
        fclose(f);
    } else {
        messageScreen(noData);
        return;
    }

    AppWeb::suspend();   // Frees RAM for the emulator; no file transfer while the game runs
    if (!s_cosmo) {
        s_synthLoading = true;
        if (xTaskCreate(synthTask, "tim_sf2", 8192, nullptr, 4, nullptr) != pdPASS) s_synthLoading = false;
    }
    if (!OtrTim::start(s_dir, s_exe)) {
        dropSynth();
        AppWeb::resume();
        const char *why = OtrTim::message();
        ESP_LOGW(TAG, "cannot start: %s", why ? why : "?");
        messageScreen(noData);
        return;
    }
    Audio::setExternal([](int32_t *acc, int n, int gainQ8, void *) { OtrTim::audioRender(acc, n, gainQ8); }, nullptr);

    if (!Display::setLandscape(true, Config::get().karaFlip != 0)) {
        stopTim();
        messageScreen(noData);
        return;
    }
    freeBuffers();
    const int sw = UiMetrics::screenW(), sh = UiMetrics::screenH();
    constexpr int colW = 96;
    s_scrW = sw;
    s_scrH = sh;
    if (s_cosmo) {
        // 4:3 picture centred between two button columns, with a strip for the cheat buttons below it.
        s_frameRows = 200;
        s_viewH = sh - 100;
        s_viewW = s_viewH * 4 / 3;
        if (s_viewW > sw - 160) {
            s_viewW = sw - 160;
            s_viewH = s_viewW * 3 / 4;
        }
        s_side = (sw - s_viewW) / 2;
    } else {
        // Largest picture that fits beside the button column; the 640x448 game screen is the tallest in practice.
        s_frameRows = 400;
        s_viewH = sh;
        s_viewW = s_viewH * OtrTim::W / 448;
        if (s_viewW > sw - colW - 8) s_viewW = sw - colW - 8;
        s_viewH = s_viewW * 448 / OtrTim::W;
        s_side = colW + 4;
    }
    s_pix = static_cast<uint8_t *>(heap_caps_calloc(size_t(OtrTim::W) * OtrTim::H, 1, MALLOC_CAP_SPIRAM));
    s_pal = static_cast<uint8_t *>(heap_caps_calloc(768, 1, MALLOC_CAP_8BIT));
    s_lut = static_cast<uint16_t *>(heap_caps_calloc(256, sizeof(uint16_t), MALLOC_CAP_8BIT));
    s_xmap = static_cast<int *>(heap_caps_calloc(size_t(s_viewW), sizeof(int), MALLOC_CAP_8BIT));
    s_ymap = static_cast<int *>(heap_caps_calloc(size_t(s_viewH), sizeof(int), MALLOC_CAP_8BIT));
    s_src = static_cast<uint16_t *>(heap_caps_aligned_calloc(64, size_t(OtrTim::W) * OtrTim::H, 2, MALLOC_CAP_SPIRAM));
    s_ppa = true;
    if (!s_pix || !s_pal || !s_lut || !s_xmap || !s_ymap || !s_src) {
        stopTim();
        freeBuffers();
        Display::setLandscape(false);
        messageScreen(noData);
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
    s_curDrawn = false;
    s_forceFull = 10;
    s_blitWarned = false;
    for (int i = 0; i < 256; ++i) s_lut[i] = 0;

    Theme::setStatusShareAvailable(false);
    auto *screen = Theme::screen();
    if (s_cosmo) {
        buildCosmoButtons(screen, sw, sh);
        Touch::setMultiTouch(true);
    }
    // Invisible touch surface: the picture itself is blitted past LVGL, which must not draw here.
    s_pad = lv_obj_create(screen);
    lv_obj_remove_style_all(s_pad);
    lv_obj_set_size(s_pad, s_viewW, s_viewH);
    lv_obj_set_pos(s_pad, s_side, 0);
    lv_obj_remove_flag(s_pad, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_pad, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s_pad, [](lv_event_t *e) {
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
    if (s_cosmo) {
        lv_obj_add_flag(back, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(rb, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(esc, LV_OBJ_FLAG_HIDDEN);
    }

    s_status = Theme::label(screen, "", &my_font_14, Theme::MUTED);
    lv_obj_set_width(s_status, colW);
    lv_label_set_long_mode(s_status, LV_LABEL_LONG_MODE_WRAP);
    if (s_cosmo) {
        lv_obj_set_width(s_status, s_viewW - 16);
        lv_obj_set_pos(s_status, s_side + 8, s_viewH + 2);
    } else {
        lv_obj_set_pos(s_status, 4, sh - 80);
    }

    auto *timer = lv_timer_create(tick, 20, nullptr);
    s_cursorTimer = lv_timer_create([](lv_timer_t *) { updateCursor(); }, 8, nullptr);
    lv_obj_add_event_cb(screen, [](lv_event_t *event) {
        if (lv_event_get_code(event) != LV_EVENT_DELETE) return;
        lv_timer_delete(static_cast<lv_timer_t *>(lv_event_get_user_data(event)));
        if (s_cursorTimer) lv_timer_delete(s_cursorTimer);
        s_cursorTimer = nullptr;
        BleHid::stop();
        BleHid::stop(BleHid::Kind::Mouse);
        if (s_cosmo) Touch::setMultiTouch(false);
        if (s_pulse) { lv_timer_delete(s_pulse); s_pulse = nullptr; }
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

void show()
{
    showGame("tim", "/sdcard/otr/tim", "TIM.EXE");
}

}  // namespace UiTim
