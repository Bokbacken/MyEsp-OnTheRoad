#include "ui_tim.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "app_config.h"
#include "app_web.h"
#include "ble_hid_map.h"
#include "otr_joystick.h"
#include "ble_scan.h"
#include "board_audio.h"
#include "board_display.h"
#include "board_touch.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "game_ini.h"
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
const char *s_dir = "/sdcard/otr/tim";
const char *s_exe = "TIM.EXE";
bool s_noCur = false;   // game.ini pointer=off: the game draws its own pointer, so ours is hidden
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
int s_logLevel = 0;   // game.ini log=: shown as a reminder in the status line
float s_mouseGain = 1.f;   // game.ini sensitivity= (touch)
float s_extGain = 1.f;     // game.ini extmouse= (BLE mouse)
bool s_showMips = true;   // game.ini mips=off hides the MIPS counter
bool s_statRoom = false;  // the status line only fits in the margin below the picture; otherwise it would cover the game
lv_timer_t *s_cursorTimer = nullptr;

// Cosmo: Keen-style touch buttons held through the controller contacts (two fingers at once).
struct Btn {
    uint8_t sc;
    int x, y, w, h;
    lv_obj_t *obj;
    bool down;
};
// Touch joystick from the game.ini (`joystick=`): a contact inside the square steers; the direction holds its keys.
struct JoyUi {
    bool on = false;
    int cx = 0, cy = 0, r = 0, x = 0, y = 0, size = 0;
    int deadzone = 25;
    bool diagonals = true;
    int dir = -1;                 // JoyDir currently held (-1 = none)
    uint8_t held[4] = {0, 0, 0, 0};
    int nHeld = 0;
    lv_obj_t *knob = nullptr;
    GameIni::JoyDef def;
} s_joy;
bool s_multi = false;           // Touch controller reports two contacts (buttons mode or a joystick)
constexpr int MAX_BTNS = GameIni::kMaxButtons;
Btn s_btns[MAX_BTNS];   // buttons that hold a key while touched (buttons mode)
int s_nBtns = 0;
int s_viewTop = 0;
int s_aspW = 4, s_aspH = 3;   // shape of the picture on screen
uint8_t s_cheatKeys[3] = {0, 0, 0};

// ASCII of an unshifted US key. Games that read the BIOS keyboard (INT 16h, e.g. menus) need it besides the scancode.
uint8_t scToAscii(uint8_t sc)
{
    static const char kRow1[] = "qwertyuiop", kRow2[] = "asdfghjkl", kRow3[] = "zxcvbnm", kDig[] = "1234567890";
    if (sc >= 0x02 && sc <= 0x0B) return uint8_t(kDig[sc - 0x02]);
    if (sc >= 0x10 && sc <= 0x19) return uint8_t(kRow1[sc - 0x10]);
    if (sc >= 0x1E && sc <= 0x26) return uint8_t(kRow2[sc - 0x1E]);
    if (sc >= 0x2C && sc <= 0x32) return uint8_t(kRow3[sc - 0x2C]);
    switch (sc) {
    case 0x01: return 27;
    case 0x0E: return 8;
    case 0x0F: return 9;
    case 0x1C: return 13;
    case 0x39: return 32;
    default: return 0;
    }
}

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

void stopTim()
{
    Audio::setExternal(nullptr, nullptr);   // returns once the mixer task no longer runs the callback
    OtrTim::stop();
    AppWeb::resume();
}

void leave()
{
    if (s_multi) Touch::setMultiTouch(false);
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
    if (!Display::videoBlit(s_fb, s_scrW, s_scrH, s_side + vx, s_viewTop + vy, w, h) && !s_blitWarned) {
        s_blitWarned = true;
        ESP_LOGW(TAG, "video blit failed");
    }
}

void scaleRect(int vx, int vy, int w, int h)
{
    for (int y = vy < 0 ? 0 : vy; y < vy + h && y < s_viewH; ++y) {
        const uint8_t *src = s_pix + size_t(s_ymap[y]) * OtrTim::W;
        uint16_t *dst = s_fb + size_t(y + s_viewTop) * s_scrW + s_side;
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
        uint16_t *dst = s_fb + size_t(s_viewTop + vy + y) * s_scrW + s_side;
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
    if (!s_fb || s_cosmo || s_noCur) return;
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
    {
        const int ka = (kx * OtrTim::W / 16 * s_aspH / s_aspW * 16 + rows / 2) / rows;   // keep the picture shape
        if (ka < ky) ky = ka;
    }
    if (kx < 1 || ky < 1) return false;
    const int dw = OtrTim::W * kx / 16, dh = rows * ky / 16;
    const int64_t t0 = esp_timer_get_time();
    const bool ok = Display::videoBlitScaled(s_src, OtrTim::W, rows, s_side + (s_viewW - dw) / 2, s_viewTop + (s_viewH - dh) / 2, kx, ky);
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
    if (!s_src || s_cosmo || s_noCur) return;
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
        if (!s_cosmo && !s_noCur) paintCursorSrc();
        if (presentPpa()) return;
        fallbackSoftware();
    }
    if (!s_fb) return;
    if (s_frameRows != s_rows) rebuildYMap(s_frameRows);
    scaleRect(0, 0, s_viewW, s_viewH);
    if (!s_cosmo && !s_noCur) {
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
        f *= s_mouseGain;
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

void runMacro(const char *spec);

void joyRelease()
{
    for (int i = 0; i < s_joy.nHeld; ++i) OtrTim::key(s_joy.held[i], scToAscii(s_joy.held[i]), false);
    s_joy.nHeld = 0;
    s_joy.dir = -1;
}

// Steers with the contact inside the joystick square; the 8 directions come from the sector logic of the Chips pad.
void pollJoystick(const Touch::Contacts &c, bool fresh)
{
    int dir = -1, kx = 0, ky = 0;
    for (int p = 0; fresh && p < c.count && p < 2; ++p) {
        lv_point_t pt = {c.points[p].x, c.points[p].y};
        lv_display_rotate_point(lv_display_get_default(), &pt);
        if (pt.x < s_joy.x || pt.x >= s_joy.x + s_joy.size || pt.y < s_joy.y || pt.y >= s_joy.y + s_joy.size) continue;
        const int dx = pt.x - s_joy.cx, dy = pt.y - s_joy.cy;
        const int lim = s_joy.r * 2 / 3;
        kx = LV_CLAMP(-lim, dx, lim);
        ky = LV_CLAMP(-lim, dy, lim);
        Otr::JoyConfig cfg;
        cfg.zones = 1;
        const Otr::JoySample s = Otr::joySample(dx, dy, s_joy.r, s_joy.r * s_joy.deadzone / 100, cfg);
        if (!s.moving) { dir = int(GameIni::JoyCenter); break; }
        auto straight = [](Otr::Dir d) {
            return d == Otr::Dir::UP ? int(GameIni::JoyUp) : d == Otr::Dir::DOWN ? int(GameIni::JoyDown)
                 : d == Otr::Dir::LEFT ? int(GameIni::JoyLeft) : int(GameIni::JoyRight);
        };
        dir = straight(s.dir);
        if (s_joy.diagonals && s.alt != s.dir) {
            const bool up = s.dir == Otr::Dir::UP || s.alt == Otr::Dir::UP;
            const bool left = s.dir == Otr::Dir::LEFT || s.alt == Otr::Dir::LEFT;
            dir = up ? (left ? int(GameIni::JoyUpLeft) : int(GameIni::JoyUpRight))
                     : (left ? int(GameIni::JoyDownLeft) : int(GameIni::JoyDownRight));
        }
        const Otr::Dir dominant = s.dir;
        uint8_t sc[4];
        int n;
        const char *macro;
        if (dir >= GameIni::JoyUpLeft && !GameIni::joyBinding(s_joy.def, dir, sc, n, macro)) dir = straight(dominant);
        break;
    }
    if (s_joy.knob) lv_obj_set_pos(s_joy.knob, s_joy.cx + kx - lv_obj_get_width(s_joy.knob) / 2, s_joy.cy + ky - lv_obj_get_height(s_joy.knob) / 2);
    if (dir == s_joy.dir) return;
    joyRelease();
    s_joy.dir = dir;
    if (dir < 0) return;
    uint8_t sc[4];
    int n;
    const char *macro = nullptr;
    if (!GameIni::joyBinding(s_joy.def, dir, sc, n, macro)) return;
    if (macro) { runMacro(macro); return; }
    for (int i = 0; i < n; ++i) {
        s_joy.held[s_joy.nHeld++] = sc[i];
        OtrTim::key(sc[i], scToAscii(sc[i]), true);
    }
}

// Maps the controller contacts (panel coordinates) to held keys.
void pollButtons()
{
    const Touch::Contacts c = Touch::contacts();
    const bool fresh = c.count > 0 && uint32_t(esp_timer_get_time() / 1000) - c.sampledAt < 250;
    if (s_joy.on) pollJoystick(c, fresh);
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
        OtrTim::key(b.sc, scToAscii(b.sc), hit);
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

// Runs a compiled '>' macro: one key event per timer tick, each followed by its own delay.
lv_timer_t *s_macroTimer = nullptr;
GameIni::Macro s_macro;
int s_macroStep = 0;

void runMacro(const char *spec)
{
    if (s_macroTimer || !GameIni::compileMacro(spec, s_macro)) return;
    s_macroStep = 0;
    s_macroTimer = lv_timer_create([](lv_timer_t *tm) {
        const GameIni::MacroStep &st = s_macro.steps[s_macroStep++];
        OtrTim::key(st.sc, st.ascii, st.down);
        if (s_macroStep >= s_macro.n) {
            s_macroTimer = nullptr;
            lv_timer_delete(tm);
        } else {
            lv_timer_set_period(tm, st.delayMs ? st.delayMs : 1);
        }
    }, 1, nullptr);
}

// Joystick graphics: a ring and a knob that follows the finger (square s_joy.size centred in the configured rectangle).
void buildJoystick(lv_obj_t *screen, const GameIni::JoyDef &j, int sw, int sh)
{
    s_joy = JoyUi();
    if (!j.present) return;
    const int x = j.x * sw / 1000, y = j.y * sh / 1000, w = j.w * sw / 1000, h = j.h * sh / 1000;
    const int size = LV_MIN(w, h);
    if (size < 40) return;
    s_joy.def = j;
    s_joy.on = true;
    s_joy.size = size;
    s_joy.x = x + (w - size) / 2;
    s_joy.y = y + (h - size) / 2;
    s_joy.r = size / 2;
    s_joy.cx = s_joy.x + s_joy.r;
    s_joy.cy = s_joy.y + s_joy.r;
    s_joy.deadzone = j.deadzone;
    s_joy.diagonals = j.diagonals;
    auto *ring = lv_obj_create(screen);
    lv_obj_remove_style_all(ring);
    lv_obj_set_size(ring, size, size);
    lv_obj_set_pos(ring, s_joy.x, s_joy.y);
    lv_obj_set_style_radius(ring, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(ring, lv_color_hex(Theme::MUTED), 0);
    lv_obj_set_style_bg_opa(ring, LV_OPA_30, 0);
    lv_obj_set_style_border_color(ring, lv_color_hex(Theme::MUTED), 0);
    lv_obj_set_style_border_width(ring, 2, 0);
    lv_obj_remove_flag(ring, LV_OBJ_FLAG_CLICKABLE);
    const int k = size / 3;
    s_joy.knob = lv_obj_create(screen);
    lv_obj_remove_style_all(s_joy.knob);
    lv_obj_set_size(s_joy.knob, k, k);
    lv_obj_set_pos(s_joy.knob, s_joy.cx - k / 2, s_joy.cy - k / 2);
    lv_obj_set_style_radius(s_joy.knob, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(s_joy.knob, lv_color_hex(Theme::BLUE), 0);
    lv_obj_set_style_bg_opa(s_joy.knob, LV_OPA_COVER, 0);
    lv_obj_remove_flag(s_joy.knob, LV_OBJ_FLAG_CLICKABLE);
}

uint32_t colorOf(const char *name)
{
    if (!strcasecmp(name, "blue")) return Theme::BLUE;
    if (!strcasecmp(name, "red")) return Theme::RED;
    if (!strcasecmp(name, "green")) return Theme::GREEN;
    if (!strcasecmp(name, "accent")) return Theme::ACCENT;
    if (!strcasecmp(name, "gold")) return 0xF2B632;
    if (!strcasecmp(name, "teal")) return 0x2DD4BF;
    return Theme::MUTED;
}

// Builds the touch buttons of the game.ini layout (positions are tenths of a percent of the screen).
void buildButtons(lv_obj_t *screen, const GameIni::Layout &lay, int sw, int sh)
{
    s_nBtns = 0;
    for (int i = 0; i < lay.nButtons; ++i) {
        const GameIni::ButtonDef &d = lay.buttons[i];
        GameIni::KeySpec ks;
        if (!GameIni::resolveKeys(d.keys, ks)) continue;
        const int x = d.x * sw / 1000, y = d.y * sh / 1000, w = d.w * sw / 1000, h = d.h * sh / 1000;
        const char *text = d.label;
        if (ks.kind == GameIni::KeySpec::Back && !strcmp(text, "<")) text = LV_SYMBOL_LEFT;
        const uint32_t color = colorOf(d.color);
        if (ks.kind == GameIni::KeySpec::Key && s_cosmo) {
            if (s_nBtns >= MAX_BTNS) continue;
            Btn &b = s_btns[s_nBtns++];
            b = Btn{ks.sc[0], x, y, w, h, nullptr, false};
            b.obj = Theme::button(screen, text, w, h, color);
            lv_obj_set_pos(b.obj, x, y);
            continue;
        }
        lv_obj_t *o = Theme::button(screen, text, w, h, color);
        lv_obj_set_pos(o, x, y);
        switch (ks.kind) {
        case GameIni::KeySpec::Back:
            lv_obj_add_event_cb(o, [](lv_event_t *) { leave(); }, LV_EVENT_CLICKED, nullptr);
            break;
        case GameIni::KeySpec::RightClick:
            lv_obj_add_event_cb(o, [](lv_event_t *e) {
                s_right = !s_right;
                lv_obj_set_style_bg_color(static_cast<lv_obj_t *>(lv_event_get_current_target(e)),
                                          lv_color_hex(s_right ? Theme::GREEN : Theme::MUTED), 0);
            }, LV_EVENT_CLICKED, nullptr);
            break;
        case GameIni::KeySpec::Macro: {
            // Held-key combinations (Cosmo cheats) are pulsed; the spec is decoded again at click time.
            static char s_specs[MAX_BTNS][80];
            strlcpy(s_specs[i], d.keys, sizeof(s_specs[i]));
            lv_obj_add_event_cb(o, [](lv_event_t *e) {
                GameIni::KeySpec k;
                if (GameIni::resolveKeys(static_cast<const char *>(lv_event_get_user_data(e)), k))
                    pulseKeys(k.sc[0], k.n > 1 ? k.sc[1] : 0, k.n > 2 ? k.sc[2] : 0);
            }, LV_EVENT_CLICKED, s_specs[i]);
            break;
        }
        case GameIni::KeySpec::Sequence: {
            static char s_seqSpecs[MAX_BTNS][80];
            strlcpy(s_seqSpecs[i], d.keys, sizeof(s_seqSpecs[i]));
            lv_obj_add_event_cb(o, [](lv_event_t *e) {
                runMacro(static_cast<const char *>(lv_event_get_user_data(e)));
            }, LV_EVENT_CLICKED, s_seqSpecs[i]);
            break;
        }
        case GameIni::KeySpec::Key: {
            // Mouse mode: a tap presses and releases the key.
            static uint8_t s_taps[MAX_BTNS];
            s_taps[i] = ks.sc[0];
            lv_obj_add_event_cb(o, [](lv_event_t *e) {
                const uint8_t sc = *static_cast<const uint8_t *>(lv_event_get_user_data(e));
                const uint8_t ascii = scToAscii(sc);
                OtrTim::key(sc, ascii, true);
                OtrTim::key(sc, ascii, false);
            }, LV_EVENT_CLICKED, &s_taps[i]);
            break;
        }
        }
    }
}
void tick(lv_timer_t *)
{
    if (s_multi) pollButtons();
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
        char buf[64] = "";
        const int m = OtrTim::mips10();
        if (s_logLevel) snprintf(buf, sizeof(buf), "LOG %s (slower, writes to SD)%s", s_logLevel >= 2 ? "debug" : "basic", s_showMips ? " - " : "");
        if (s_showMips) snprintf(buf + strlen(buf), sizeof(buf) - strlen(buf), "%d.%d MIPS", m / 10, m % 10);
        lv_label_set_text(s_status, buf);
    }
    const OtrTim::State st = OtrTim::state();
    if (!s_ended && (st == OtrTim::State::Ended || st == OtrTim::State::Failed)) {
        s_ended = true;
        const char *why = OtrTim::message();
        lv_label_set_text(s_status, why && *why ? why : tr(Str::BTN_BACK));
        lv_obj_remove_flag(s_status, LV_OBJ_FLAG_HIDDEN);
        if (st == OtrTim::State::Failed) ESP_LOGW(TAG, "emulator failed: %s", why ? why : "?");
    }
}

}  // namespace

void showGame(const char *id, const char *dir, const char *exe, const Options &opt)
{
    if (GameMode::enterFor(id)) return;   // Reboots into the lean game mode first
    static char dirBuf[300], exeBuf[64];   // the emulator task keeps reading these after this call returns
    strlcpy(dirBuf, dir, sizeof(dirBuf));
    strlcpy(exeBuf, exe, sizeof(exeBuf));
    s_dir = dirBuf;
    s_exe = exeBuf;
    s_cosmo = opt.buttons;
    s_noCur = opt.hidePointer;
    s_logLevel = opt.logLevel;
    s_showMips = opt.showMips;
    s_extGain = float(opt.extMouseSpeed < 25 ? 25 : (opt.extMouseSpeed > 400 ? 400 : opt.extMouseSpeed)) / 100.f;
    s_mouseGain = float(opt.mouseSpeed < 25 ? 25 : (opt.mouseSpeed > 400 ? 400 : opt.mouseSpeed)) / 100.f;
    const char *noData = tr(s_cosmo ? Str::COSMO_NO_DATA : Str::TIM_NO_DATA);

    char path[240];
    snprintf(path, sizeof(path), "%s/%s", s_dir, s_exe);
    if (FILE *f = fopen(path, "rb")) {
        fclose(f);
    } else {
        messageScreen(noData);
        return;
    }

    AppWeb::suspend();   // Frees RAM for the emulator; no file transfer while the game runs
    if (!OtrTim::start(s_dir, s_exe, opt.clockIps, opt.fixes, opt.args, opt.logLevel, opt.optimize)) {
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
    s_scrW = sw;
    s_scrH = sh;
    static GameIni::Layout s_layout;
    s_layout = opt.layout;
    s_frameRows = s_cosmo ? 200 : 400;
    s_aspW = s_layout.aspectW > 0 ? s_layout.aspectW : 4;
    s_aspH = s_layout.aspectH > 0 ? s_layout.aspectH : 3;
    {
        // Largest picture of the given shape inside the screen minus the margins, centred there.
        const int mL = s_layout.margin[0] * sw / 1000, mT = s_layout.margin[1] * sh / 1000;
        const int availW = sw - mL - s_layout.margin[2] * sw / 1000;
        const int availH = sh - mT - s_layout.margin[3] * sh / 1000;
        s_viewW = availW;
        s_viewH = s_viewW * s_aspH / s_aspW;
        if (s_viewH > availH) {
            s_viewH = availH;
            s_viewW = s_viewH * s_aspW / s_aspH;
        }
        if (s_viewW < 64 || s_viewH < 48) {
            s_viewW = sw / 2;
            s_viewH = sh / 2;
        }
        s_side = mL + (availW - s_viewW) / 2;
        s_viewTop = mT + (availH - s_viewH) / 2;
    }    s_pix = static_cast<uint8_t *>(heap_caps_calloc(size_t(OtrTim::W) * OtrTim::H, 1, MALLOC_CAP_SPIRAM));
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
    buildButtons(screen, s_layout, sw, sh);
    buildJoystick(screen, s_layout.joy, sw, sh);
    s_multi = s_cosmo || s_joy.on;
    if (s_multi) Touch::setMultiTouch(true);
    // Invisible touch surface: the picture itself is blitted past LVGL, which must not draw here.
    s_pad = lv_obj_create(screen);
    lv_obj_remove_style_all(s_pad);
    lv_obj_set_size(s_pad, s_viewW, s_viewH);
    lv_obj_set_pos(s_pad, s_side, s_viewTop);
    lv_obj_remove_flag(s_pad, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_pad, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s_pad, [](lv_event_t *e) {
        padEvent(lv_event_get_code(e));
    }, LV_EVENT_ALL, nullptr);

    s_status = Theme::label(screen, "", &my_font_14, Theme::MUTED);
    lv_obj_set_width(s_status, s_viewW - 16);
    lv_label_set_long_mode(s_status, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_pos(s_status, s_side + 8, LV_MIN(s_viewTop + s_viewH + 2, sh - 18));
    s_statRoom = s_viewTop + s_viewH + 18 <= sh;
    if (!s_statRoom) lv_obj_add_flag(s_status, LV_OBJ_FLAG_HIDDEN);
    auto *timer = lv_timer_create(tick, 20, nullptr);
    s_cursorTimer = lv_timer_create([](lv_timer_t *) { updateCursor(); }, 8, nullptr);
    lv_obj_add_event_cb(screen, [](lv_event_t *event) {
        if (lv_event_get_code(event) != LV_EVENT_DELETE) return;
        lv_timer_delete(static_cast<lv_timer_t *>(lv_event_get_user_data(event)));
        if (s_cursorTimer) lv_timer_delete(s_cursorTimer);
        s_cursorTimer = nullptr;
        BleHid::stop();
        BleHid::stop(BleHid::Kind::Mouse);
        if (s_multi) Touch::setMultiTouch(false);
        s_joy = JoyUi();
        if (s_pulse) { lv_timer_delete(s_pulse); s_pulse = nullptr; }
        if (s_macroTimer) { lv_timer_delete(s_macroTimer); s_macroTimer = nullptr; }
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
            s_cx = fminf(fmaxf(s_cx + float(dx) * s_extGain, 0.f), float(OtrTim::W - 1));
            s_cy = fminf(fmaxf(s_cy + float(dy) * s_extGain, 0.f), float(s_frameRows - 1));
            OtrTim::mouse(int(s_cx), int(s_cy), (buttons & 1) ? 1 : (buttons & 2) ? 2 : 0);
        });
    }
}

}  // namespace UiTim
