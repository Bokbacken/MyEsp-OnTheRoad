#include "otr_dos.h"
#include "vga_font.h"

#include <dirent.h>
#ifdef _WIN32
#include <direct.h>
#define mkdir(p, m) _mkdir(p)
#endif
#include <sys/stat.h>

#include <algorithm>
#include <cstdarg>
#include <cstring>

using namespace otr_x86;

namespace otr_dos {

namespace {
constexpr uint16_t kRomSeg = 0xF000;
constexpr uint16_t kMouseStub = 0x0F00;
constexpr uint16_t kMouseVec = 0x0F80;
constexpr uint16_t kFontOff = 0xC000;
static const uint8_t kEgaRgb[16][3] = {{0,0,0},{0,0,42},{0,42,0},{0,42,42},{42,0,0},{42,0,42},{42,21,0},{42,42,42},
                                       {21,21,21},{21,21,63},{21,63,21},{21,63,63},{63,21,21},{63,21,63},{63,63,21},{63,63,63}};
constexpr uint32_t kPitHz = 1193182;
constexpr uint16_t kTopSeg = 0xA000;

bool wildMatch(const char* pat, const char* s) {
    if (*pat == 0) return *s == 0;
    if (*pat == '*') {
        for (const char* t = s;; t++) {
            if (wildMatch(pat + 1, t)) return true;
            if (!*t) return false;
        }
    }
    if (!*s) return false;
    if (*pat == '?' || toupper((unsigned char)*pat) == toupper((unsigned char)*s)) return wildMatch(pat + 1, s + 1);
    return false;
}
}  // namespace

Dos::Dos() {}

void Dos::setPlanarMode(bool keepVram) {
    if (!keepVram) memset(planes_, 0, kPlaneBytes);
    startLog_ = 0;
    lastStartLog_ = 0xFFFFFFFFu;
    memset(dirty_, 0xFF, sizeof(dirty_));
    acLog_ = 0;
    dacLog_ = 0;
    panelTrace_ = 0;
    pwN_ = 0;
    pwTotal_ = pwNonZero_ = 0;
    cpu.vgaPlanar = true;
    static const uint8_t kAc[16] = {0, 1, 2, 3, 4, 5, 0x14, 7, 0x38, 0x39, 0x3A, 0x3B, 0x3C, 0x3D, 0x3E, 0x3F};
    memcpy(ac_, kAc, 16);
    ac_[0x13] = 0;
    // Default VGA DAC entries used by the EGA-compatible palette.
    static const uint8_t kBase[8][3] = {{0, 0, 0}, {0, 0, 42}, {0, 42, 0}, {0, 42, 42}, {42, 0, 0}, {42, 0, 42}, {42, 21, 0}, {42, 42, 42}};
    for (int i = 0; i < 8; i++) memcpy(pal[i], kBase[i], 3);
    memcpy(pal[0x14], kBase[6], 3);
    // DAC 8-15 hold the bright colours of the standard VGA 16-colour set; programs that write ac[i]=i rely on them.
    for (int i = 8; i < 16; i++)
        for (int k = 0; k < 3; k++) pal[i][k] = (uint8_t)((((i & 7) >> (2 - k)) & 1) ? 63 : 21);
    for (int i = 0; i < 8; i++)
        for (int k = 0; k < 3; k++) pal[0x38 + i][k] = (uint8_t)(((i >> (2 - k)) & 1) ? 63 : 21);
    // EGA games (Cosmo) map the bright colours 8-15 to palette registers 0x10-0x17 and rely on the DAC defaults.
    // Entries 0x18-0x37 are otherwise black; EGA games that use 6-bit palette values (Lemmings 0x20, 0x21, 0x31...) need them.
    for (int i = 0x18; i < 0x38; i++) {
        pal[i][0] = (uint8_t)((((i >> 2) & 1) * 2 + ((i >> 5) & 1)) * 21);
        pal[i][1] = (uint8_t)((((i >> 1) & 1) * 2 + ((i >> 4) & 1)) * 21);
        pal[i][2] = (uint8_t)(((i & 1) * 2 + ((i >> 3) & 1)) * 21);
    }
    if (egaFull64) {
        for (int i = 0; i < 64; i++) {
            pal[i][0] = (uint8_t)((((i >> 2) & 1) * 2 + ((i >> 5) & 1)) * 21);
            pal[i][1] = (uint8_t)((((i >> 1) & 1) * 2 + ((i >> 4) & 1)) * 21);
            pal[i][2] = (uint8_t)(((i & 1) * 2 + ((i >> 3) & 1)) * 21);
        }
    } else if (videoMode == 0x0D || videoMode == 0x10)
        for (int i = 0; i < 8; i++) memcpy(pal[0x10 + i], pal[8 + i], 3);
    memset(vgaRegs_, 0, sizeof(vgaRegs_));
    vgaRegs_[2][0x18] = 0xFF;
    vgaRegs_[2][0x12] = 0xDF;
    vgaRegs_[2][0x15] = 0xE7;
    vgaRegs_[2][7] = 0x3E;
    vgaRegs_[2][9] = 0x40;
    vgaRegs_[0][2] = 0x0F;
    vgaRegs_[1][8] = 0xFF;
    vgaRegs_[1][7] = 0x0F;
    paletteDirty = true;
    mouseMinX_ = 0;
    mouseMinY_ = 0;
    mouseMaxX_ = 639;
    mouseMaxY_ = 479;
}

uint8_t Dos::vgaRd(uint32_t a) {
    ++vgaRdCount;
    uint32_t o = a - 0xA0000;
    if (!planes_ || o >= 0x10000) return 0xFF;
    ++heatRd_[o >> 10];
    memcpy(latch_, planes_ + o * 4, 4);
    const uint8_t* gc = vgaRegs_[1];
    if (!(gc[5] & 8)) return latch_[gc[4] & 3];
    uint8_t res = 0xFF;
    for (int p = 0; p < 4; p++) {
        if (!(gc[7] & (1 << p))) continue;
        uint8_t want = (gc[2] & (1 << p)) ? 0xFF : 0x00;
        res &= (uint8_t)~(latch_[p] ^ want);
    }
    return res;
}

void Dos::vgaWr(uint32_t a, uint8_t v) {
    uint32_t o = a - 0xA0000;
    if (!planes_ || o >= 0x10000) return;
    ++vgaGen;
    ++heatWr_[o >> 10];
    dirty_[o >> 11] |= 1u << ((o >> 6) & 31);
    const uint8_t* gc = vgaRegs_[1];
    if (o >= 0xF91F && videoMode == 0x0D) {
        ++pwTotal_;
        if (v) ++pwNonZero_;
        if (pwN_ < 48 && v) pwRec_[pwN_++] = {(uint16_t)o, (uint16_t)cpu.ip, v, (uint8_t)(gc[5] & 3), (uint8_t)((gc[3] >> 3) & 3), gc[8], gc[1], gc[0], vgaRegs_[0][2]};
    }
    uint8_t mapMask = vgaRegs_[0][2];
    int wm = gc[5] & 3, rot = gc[3] & 7, fn = (gc[3] >> 3) & 3;
    uint8_t rv = rot ? (uint8_t)((v >> rot) | (v << (8 - rot))) : v;
    uint8_t bm = gc[8];
    if (wm == 0 && rot == 0 && fn == 0 && bm == 0xFF) {
        // Common case: plain write, no rotate, no logic op, full bit mask.
        const uint8_t sre = gc[1], sr = gc[0];
        for (int p = 0; p < 4; p++) {
            if (!(mapMask & (1 << p))) continue;
            planes_[o * 4 + p] = (sre & (1 << p)) ? ((sr & (1 << p)) ? 0xFF : 0x00) : v;
        }
        return;
    }
    if (wm == 1 && mapMask == 0x0F) {
        // Latch copy (sprite/background blits): store all four latches, skip the diagnostics below once logged.
        if (wmSeenN_ == 0) { wmSeen_[wmSeenN_++] = 0xFFFF; log("vga write wm=1 latch copy fast path"); }
        memcpy(planes_ + o * 4, latch_, 4);
        return;
    }
    if (wmSeenN_ < 32) {
        const uint16_t key = (uint16_t)(1 | wm << 1 | fn << 3 | (rot ? 1 : 0) << 5 | (bm != 0xFF ? 1 : 0) << 6 | (gc[1] ? 1 : 0) << 7 |
                                       (gc[5] & 8 ? 1 : 0) << 8 | (mapMask != 0x0F ? 1 : 0) << 9);
        bool seen = false;
        for (int i = 0; i < wmSeenN_; i++) seen |= wmSeen_[i] == key;
        if (!seen) {
            wmSeen_[wmSeenN_++] = key;
            log("vga write wm=%d fn=%d rot=%d bm=%02X sre=%02X rm1=%d mask=%X", wm, fn, rot, gc[8], gc[1], (gc[5] >> 3) & 1, mapMask);
        }
    }
    if (wm == 3) bm &= rv;
    for (int p = 0; p < 4; p++) {
        if (!(mapMask & (1 << p))) continue;
        uint8_t& dst = planes_[o * 4 + p];
        if (wm == 1) { dst = latch_[p]; continue; }
        uint8_t val;
        if (wm == 0) val = (gc[1] & (1 << p)) ? ((gc[0] & (1 << p)) ? 0xFF : 0x00) : rv;
        else if (wm == 2) val = (v & (1 << p)) ? 0xFF : 0x00;
        else val = (gc[0] & (1 << p)) ? 0xFF : 0x00;
        if (fn == 1) val &= latch_[p];
        else if (fn == 2) val |= latch_[p];
        else if (fn == 3) val ^= latch_[p];
        dst = (uint8_t)((val & bm) | (latch_[p] & ~bm));
    }
}

static inline void markDirty(uint32_t* dirty, uint32_t o, uint32_t n) {
    for (uint32_t c = o >> 6, e = (o + n - 1) >> 6; c <= e; c++) dirty[c >> 5] |= 1u << (c & 31);
}

// Latch copy (write mode 1, all planes) between VRAM ranges, as used by REP MOVSB; forward, non-overlapping or dst < src only.
bool Dos::vgaCopy(uint32_t da, uint32_t sa, uint32_t n) {
    uint32_t d = da - 0xA0000, s = sa - 0xA0000;
    if (!planes_ || n == 0 || d >= 0x10000 || s >= 0x10000 || d + n > 0x10000 || s + n > 0x10000) return false;
    if ((vgaRegs_[1][5] & 3) != 1 || vgaRegs_[0][2] != 0x0F || (d > s && d < s + n)) return false;
    if (videoMode == 0x0D && s >= 0xF000) {
        unsigned nzs = 0;
        for (uint32_t i = 0; i < n; i++) nzs += planes_[(s + i) * 4] | planes_[(s + i) * 4 + 1] | planes_[(s + i) * 4 + 2] | planes_[(s + i) * 4 + 3] ? 1u : 0u;
        log("watch copy d=%04X s=%04X n=%u srcnz=%u ip=%04X:%04X", (unsigned)d, (unsigned)s, (unsigned)n, nzs, cpu.s[CS], cpu.ip);
    }
    vgaGen += n;
    vgaRdCount += n;
    for (uint32_t b = s >> 10; b <= (s + n - 1) >> 10; b++) heatRd_[b] += n;
    for (uint32_t b = d >> 10; b <= (d + n - 1) >> 10; b++) heatWr_[b] += n;
    memmove(planes_ + d * 4, planes_ + s * 4, (size_t)n * 4);
    memcpy(latch_, planes_ + (s + n - 1) * 4, 4);
    markDirty(dirty_, d, n);
    return true;
}

// REP STOSB in plain write mode 0 (no rotate, no logic op, full bit mask).
bool Dos::vgaFill(uint32_t da, uint32_t n, uint8_t v) {
    uint32_t d = da - 0xA0000;
    if (!planes_ || n == 0 || d >= 0x10000 || d + n > 0x10000) return false;
    const uint8_t* gc = vgaRegs_[1];
    if ((gc[5] & 3) != 0 || (gc[3] & 0x1F) != 0 || gc[8] != 0xFF) return false;
    const uint8_t mapMask = vgaRegs_[0][2], sre = gc[1], sr = gc[0];
    vgaGen += n;
    uint8_t val[4];
    for (int p = 0; p < 4; p++) val[p] = (sre & (1 << p)) ? ((sr & (1 << p)) ? 0xFF : 0x00) : v;
    for (uint32_t b = d >> 10; b <= (d + n - 1) >> 10; b++) heatWr_[b] += n;
    uint8_t* dst = planes_ + d * 4;
    if (mapMask == 0x0F) {
        uint32_t w;
        memcpy(&w, val, 4);
        for (uint32_t i = 0; i < n; i++) memcpy(dst + i * 4, &w, 4);
    } else {
        for (uint32_t i = 0; i < n; i++)
            for (int p = 0; p < 4; p++)
                if (mapMask & (1 << p)) dst[i * 4 + p] = val[p];
    }
    markDirty(dirty_, d, n);
    return true;
}

uint16_t Dos::planarHeight() const {
    if (videoMode == 0x0D) return 200;
    const uint8_t* c = vgaRegs_[2];
    uint16_t vde = (uint16_t)((c[0x12] | ((c[7] & 2) << 7) | ((c[7] & 0x40) << 3)) + 1);
    uint16_t vbs = (uint16_t)(c[0x15] | ((c[7] & 8) << 5) | ((c[9] & 0x20) << 4));
    uint16_t h = vbs < vde ? (uint16_t)(vbs + 1) : vde;
    return h < 100 ? 480 : (h > 480 ? 480 : h);
}

uint8_t Dos::planarPixel(int x, int y) const {
    if (!planes_ || x < 0 || y < 0 || x >= 640 || y >= 480) return 0;
    uint32_t start = ((uint32_t)vgaRegs_[2][0x0C] << 8) | vgaRegs_[2][0x0D];
    uint32_t lc = vgaRegs_[2][0x18] | ((uint32_t)(vgaRegs_[2][7] & 0x10) << 4) | ((uint32_t)(vgaRegs_[2][9] & 0x40) << 3);
    uint32_t o = (y > (int)lc) ? ((uint32_t)(y - lc - 1) * 80 + (uint32_t)(x >> 3)) & 0xFFFF
                               : (start + (uint32_t)y * 80 + (uint32_t)(x >> 3)) & 0xFFFF;
    int bit = 7 - (x & 7);
    int c = 0;
    for (int p = 0; p < 4; p++) c |= ((planes_[o * 4 + p] >> bit) & 1) << p;
    return ac_[c] & 0x3F;
}

void Dos::planarParts(uint32_t p[kKeyParts]) const {
    p[0] = ((uint32_t)vgaRegs_[2][0x0C] << 8) | vgaRegs_[2][0x0D];
    p[1] = vgaRegs_[2][0x18] | ((uint32_t)(vgaRegs_[2][7] & 0x10) << 4) | ((uint32_t)(vgaRegs_[2][9] & 0x40) << 3);
    p[2] = (uint32_t)planarHeight();
    p[3] = videoMode;
    p[4] = ac_[0x13];
    p[5] = vgaRegs_[2][0x13];
    uint32_t k = 2166136261u;
    for (int c = 0; c < 16; c++) k = (k ^ ac_[c]) * 16777619u;
    p[6] = k;
}

uint32_t Dos::planarKey() const {
    uint32_t p[kKeyParts];
    planarParts(p);
    uint32_t k = 2166136261u;
    for (int i = 1; i < kKeyParts; i++) k = (k ^ p[i]) * 16777619u;   // the start address (page flip) is handled by a compare pass, not a full redraw
    return k;
}

void Dos::renderPlanar(uint8_t* out, size_t pitch, uint32_t* seen, bool full, int* yMin, int* yMax, bool ignoreDirty) const {
    const int h = planarHeight();
    const uint32_t start = ((uint32_t)vgaRegs_[2][0x0C] << 8) | vgaRegs_[2][0x0D];
    const uint32_t lc = vgaRegs_[2][0x18] | ((uint32_t)(vgaRegs_[2][7] & 0x10) << 4) | ((uint32_t)(vgaRegs_[2][9] & 0x40) << 3);
    uint8_t lut[16];
    for (int c = 0; c < 16; c++) lut[c] = ac_[c] & 0x3F;
    static uint64_t spread[256];   // byte lane i = bit (7-i) of the index
    static bool spreadInit = false;
    if (!spreadInit) {
        for (int b = 0; b < 256; b++) {
            uint64_t s = 0;
            for (int i = 0; i < 8; i++) s |= (uint64_t)((b >> (7 - i)) & 1) << (8 * i);
            spread[b] = s;
        }
        spreadInit = true;
    }
    int lo = h, hi = -1;
    if (videoMode == 0x0D) {
        // EGA 320x200x16: CRTC offset gives the row stride, the attribute pel-panning register scrolls by whole pixels,
        // and each pixel is doubled to fill the 640-wide frame.
        const uint32_t stride = vgaRegs_[2][0x13] ? (uint32_t)vgaRegs_[2][0x13] * 2 : 40;
        const int pan = ac_[0x13] & 7;
        for (int y = 0; y < h; y++) {
            const uint32_t row = (y * 2 > (int)lc) ? (uint32_t)(y * 2 - lc - 1) / 2 * stride : start + (uint32_t)y * stride;
            bool changed = !seen || full;
            if (seen) {
                for (int bx = 0; bx < 41; bx++) {
                    const uint32_t o = (row + (uint32_t)bx) & 0xFFFF;
                    if (!full && !ignoreDirty && !((dirty_[o >> 11] >> ((o >> 6) & 31)) & 1)) continue;
                    uint32_t word;
                    memcpy(&word, planes_ + o * 4, 4);
                    uint32_t& sw = seen[y * 80 + bx];
                    if (sw != word) { sw = word; changed = true; }
                }
            }
            if (!changed) continue;
            uint8_t px[41 * 8];
            for (int bx = 0; bx < 41; bx++) {
                const uint32_t o = (row + (uint32_t)bx) & 0xFFFF;
                const uint8_t* q = planes_ + o * 4;
                const uint64_t v = spread[q[0]] | (spread[q[1]] << 1) | (spread[q[2]] << 2) | (spread[q[3]] << 3);
                for (int i = 0; i < 8; i++) px[bx * 8 + i] = lut[(v >> (8 * i)) & 0xF];
            }
            uint8_t* d = out + (size_t)y * pitch;
            for (int x = 0; x < 320; x++) d[2 * x] = d[2 * x + 1] = px[x + pan];
            if (y < lo) lo = y;
            hi = y;
        }
        if (seen) memset(dirty_, 0, sizeof(dirty_));
        if (yMin) *yMin = seen ? lo : 0;
        if (yMax) *yMax = seen ? hi : h - 1;
        return;
    }
    for (int y = 0; y < h; y++) {
        uint8_t* d = out + (size_t)y * pitch;
        const uint32_t row = (y > (int)lc) ? (uint32_t)(y - lc - 1) * 80 : start + (uint32_t)y * 80;
        for (int bx = 0; bx < 80; bx++, d += 8) {
            const uint32_t o = (row + (uint32_t)bx) & 0xFFFF;
            if (seen && !full && !ignoreDirty && !((dirty_[o >> 11] >> ((o >> 6) & 31)) & 1)) continue;
            // One 32-bit load per 8-pixel group (one byte per plane); compare before any pixel work.
            uint32_t word;
            memcpy(&word, planes_ + o * 4, 4);
            if (seen) {
                uint32_t& sw = seen[y * 80 + bx];
                if (!full && sw == word) continue;
                sw = word;
                if (y < lo) lo = y;
                hi = y;
            }
            const uint8_t b0 = uint8_t(word), b1 = uint8_t(word >> 8), b2 = uint8_t(word >> 16), b3 = uint8_t(word >> 24);
            // One bit per byte lane for each plane, combined into 4-bit pixel indices, then mapped through the palette.
            const uint64_t v = spread[b0] | (spread[b1] << 1) | (spread[b2] << 2) | (spread[b3] << 3);
            for (int i = 0; i < 8; i++) d[i] = lut[(v >> (8 * i)) & 0xF];
        }
    }
    if (seen) memset(dirty_, 0, sizeof(dirty_));
    if (yMin) *yMin = seen ? lo : 0;
    if (yMax) *yMax = seen ? hi : h - 1;
}
void Dos::setLinearVga() {
    memset(vgaRegs_, 0, sizeof(vgaRegs_));
    vgaRegs_[0][2] = 0x0F;
    vgaRegs_[0][4] = 0x0E;   // chain-4 on
    vgaRegs_[1][5] = 0x40;
    vgaRegs_[1][7] = 0x0F;
    vgaRegs_[1][8] = 0xFF;
    static const uint8_t kCrtc[][2] = {{7, 0x1F}, {9, 0x41}, {0x12, 0x8F}, {0x13, 0x28}, {0x14, 0x40}, {0x17, 0xA3}, {0x18, 0xFF}};
    for (const auto& r : kCrtc) vgaRegs_[2][r[0]] = r[1];
    ac_[0x13] = 0;
}

void Dos::syncModeX() {
    if (videoMode != 0x13 || !planes_) return;
    const bool x = !(vgaRegs_[0][4] & 8);
    if (x == modeX_) return;
    // Chain-4 maps linear address a to plane a&3, offset a>>2; carry the picture over so the switch does not blank the screen.
    if (x) {
        for (uint32_t a = 0; a < 0x10000; a++) planes_[(a >> 2) * 4 + (a & 3)] = cpu.mem[0xA0000 + a];
        memset(dirty_, 0xFF, sizeof(dirty_));
    } else {
        for (uint32_t a = 0; a < 0x10000; a++) cpu.mem[0xA0000 + a] = planes_[(a >> 2) * 4 + (a & 3)];
    }
    modeX_ = x;
    cpu.vgaPlanar = x;
    ++vgaGen;
    log("mode 13h chain-4 %s (%s)", x ? "off" : "on", x ? "Mode X" : "linear");
}

void Dos::stateLine(char* buf, size_t n) const {
    auto vec = [&](int v) { return cpu.rd16(0, (uint16_t)(v * 4)); };
    auto vseg = [&](int v) { return cpu.rd16(0, (uint16_t)(v * 4 + 2)); };
    snprintf(buf, n, "state: int8=%04X:%04X int9=%04X:%04X int1C=%04X:%04X pit0=%u IF=%d pendIrq=%X kbdPend=%d kbdQ=%u irq1=%u/%u in60=%u CS:IP=%04X:%04X DS=%04X [2B60]=%04X [A0C0]=%04X [030C]=%02X",
             vseg(8), vec(8), vseg(9), vec(9), vseg(0x1C), vec(0x1C), (unsigned)pitDiv_[0], (cpu.fl & F_IF) ? 1 : 0, (unsigned)cpu.pendingIrq,
             kbdPending_ ? 1 : 0, (unsigned)scanQ_.size(), (unsigned)irq1Raised_, (unsigned)cpu.irq1Delivered, (unsigned)port60Reads_, cpu.s[CS], cpu.ip, cpu.s[DS], cpu.rd16(cpu.s[DS], 0x2B60), cpu.rd16(cpu.s[DS], 0xA0C0), cpu.rd16(cpu.s[DS], 0x030C) & 0xFF);
}

// Diagnostics for EGA graphics: palette registers with their RGB and the colour indices of a few rows near the bottom panel.
void Dos::dumpPanel() {
    if (!planes_ || !cpu.vgaPlanar || (videoMode != 0x0D && videoMode != 0x10)) return;
    char b[200];
    int n = 0;
    for (int i = 0; i < 16; i++) n += snprintf(b + n, sizeof b - n, "%02X:%02X%02X%02X ", ac_[i], pal[ac_[i] & 63][0], pal[ac_[i] & 63][1], pal[ac_[i] & 63][2]);
    log("palette ac:rgb %s", b);
    const uint32_t start = ((uint32_t)vgaRegs_[2][0x0C] << 8) | vgaRegs_[2][0x0D];
    const uint32_t lc = vgaRegs_[2][0x18] | ((uint32_t)(vgaRegs_[2][7] & 0x10) << 4) | ((uint32_t)(vgaRegs_[2][9] & 0x40) << 3);
    const uint32_t stride = videoMode == 0x0D ? (vgaRegs_[2][0x13] ? (uint32_t)vgaRegs_[2][0x13] * 2 : 40) : 80;
    log("panel master F91F..: writes=%u nonzero=%u", pwTotal_, pwNonZero_);
    for (int i = 0; i < pwN_; i++)
        log("pwr o=%04X v=%02X wm=%d fn=%d bm=%02X sre=%02X sr=%02X mask=%X ip=%04X", (unsigned)pwRec_[i].o, pwRec_[i].v, pwRec_[i].wm, pwRec_[i].fn, pwRec_[i].bm, pwRec_[i].sre, pwRec_[i].sr, pwRec_[i].mask, (unsigned)pwRec_[i].ip);
    pwN_ = 0;
    log("panel start=%04X linecmp=%u stride=%u", (unsigned)start, (unsigned)lc, (unsigned)stride);
    for (int y = 158; y < 200; y += 3) {
        n = 0;
        for (int x = 0; x < 24; x++) {
            const uint32_t o = ((int)(y * 2) > (int)lc ? (uint32_t)(y * 2 - lc - 1) / 2 * stride : start + (uint32_t)y * stride) + (x >> 3);
            int c = 0;
            for (int p = 0; p < 4; p++) c |= ((planes_[(o & 0xFFFF) * 4 + p] >> (7 - (x & 7))) & 1) << p;
            b[n++] = "0123456789ABCDEF"[c];
        }
        b[n] = 0;
        log("panel y=%d %s", y, b);
    }
    // Lemmings flips between two pages (02C2 and 27E2): show the panel rows of the page that is not displayed, too.
    {
        const uint32_t other = start == 0x02C2 ? 0x27E2 : 0x02C2;
        for (int y = 158; y < 200; y += 3) {
            n = 0;
            for (int x = 0; x < 48; x++) {
                const uint32_t o = other + (uint32_t)y * stride + (x >> 3);
                int c = 0;
                for (int p = 0; p < 4; p++) c |= ((planes_[(o & 0xFFFF) * 4 + p] >> (7 - (x & 7))) & 1) << p;
                b[n++] = "0123456789ABCDEF"[c];
            }
            b[n] = 0;
            log("panel2 %04X y=%d %s", (unsigned)other, y, b);
        }
    }
    // Where does the VRAM content actually live? Non-zero bytes per 1K address block, then address 0 as 44-byte rows.
    n = 0;
    for (int blk = 0; blk < 64; blk++) {
        unsigned nz = 0;
        for (uint32_t a = 0; a < 1024; a++) nz += planes_[((uint32_t)blk * 1024 + a) * 4] | planes_[((uint32_t)blk * 1024 + a) * 4 + 1] | planes_[((uint32_t)blk * 1024 + a) * 4 + 2] | planes_[((uint32_t)blk * 1024 + a) * 4 + 3] ? 1u : 0u;
        n += snprintf(b + n, sizeof b - n, "%X ", nz > 999 ? 99 : (nz + 9) / 10);
    }
    log("vram nz/10 per 1K: %s", b);
    // Bytes that are solid colour 15 (the white count boxes) per 1K address block: shows where the panel was drawn.
    n = 0;
    for (int blk = 0; blk < 64; blk++) {
        unsigned w = 0;
        for (uint32_t a = 0; a < 1024; a++) {
            const uint8_t* q = planes_ + ((uint32_t)blk * 1024 + a) * 4;
            if ((q[0] & q[1] & q[2] & q[3]) == 0xFF) ++w;
        }
        n += snprintf(b + n, sizeof b - n, "%X ", w > 255 ? 255 : w);
    }
    b[n] = 0;
    log("white bytes per 1K: %s", b);
    for (int y = 0; y < 42; y += 3) {
        n = 0;
        for (int x = 0; x < 24; x++) {
            const uint32_t o = (uint32_t)y * stride + (x >> 3);
            int c = 0;
            for (int p = 0; p < 4; p++) c |= ((planes_[(o & 0xFFFF) * 4 + p] >> (7 - (x & 7))) & 1) << p;
            b[n++] = "0123456789ABCDEF"[c];
        }
        b[n] = 0;
        log("vram0 y=%d %s", y, b);
    }
}

uint16_t Dos::modeXHeight() const {
    const uint8_t* c = vgaRegs_[2];
    const int vde = (c[0x12] | ((c[7] & 2) << 7) | ((c[7] & 0x40) << 3)) + 1;
    const int lines = (c[9] & 0x1F) + 1;
    const int h = vde / lines;
    return (uint16_t)(h < 100 ? 200 : (h > 480 ? 480 : h));
}

void Dos::renderModeX(uint8_t* out, size_t pitch) const {
    const uint8_t* c = vgaRegs_[2];
    const int h = modeXHeight();
    const int lines = (c[9] & 0x1F) + 1;
    const uint32_t start = ((uint32_t)c[0x0C] << 8) | c[0x0D];
    const uint32_t stride = c[0x13] ? (uint32_t)c[0x13] * 2 : 80;   // byte mode: offset register counts byte pairs
    const int lc = c[0x18] | ((c[7] & 0x10) << 4) | ((c[9] & 0x40) << 3);
    const int pan = (ac_[0x13] & 7) >> 1;   // 256-colour panning moves in whole pixels, two register units each
    for (int y = 0; y < h; y++) {
        const int ly = y * lines;
        const bool split = ly > lc;
        const uint32_t row = split ? (uint32_t)((ly - lc - 1) / lines) * stride : start + (uint32_t)y * stride;
        const int p = split ? 0 : pan;
        uint8_t* d = out + (size_t)y * pitch;
        for (int x = 0; x < 320; x++) {
            const int sx = x + p;
            d[2 * x] = d[2 * x + 1] = planes_[(((row + (uint32_t)(sx >> 2)) & 0xFFFF) << 2) + (sx & 3)];
        }
    }
}

void Dos::renderCga(uint8_t* out, size_t pitch) const {
    const uint8_t* m = cpu.mem + 0xB8000;
    const int bg = cgaColor_ & 15;
    if (videoMode == 6) {
        const uint8_t fg = (uint8_t)(cgaColor_ & 15 ? cgaColor_ & 15 : 15);
        for (int y = 0; y < 200; y++) {
            const uint8_t* r = m + (y & 1) * 0x2000 + (y >> 1) * 80;
            uint8_t* d = out + (size_t)y * pitch;
            for (int bx = 0; bx < 80; bx++)
                for (int i = 0; i < 8; i++) d[bx * 8 + i] = (r[bx] >> (7 - i)) & 1 ? fg : 0;
        }
        return;
    }
    const int sel = (cgaCtl_ & 4) ? 2 : (cgaColor_ >> 5) & 1;   // 0 green/red/brown, 1 cyan/magenta/white, 2 cyan/red/white
    static const uint8_t kPal[3][3] = {{2, 4, 6}, {3, 5, 7}, {3, 4, 7}};
    const int hi = (cgaColor_ & 0x10) ? 8 : 0;
    uint8_t col[4] = {(uint8_t)bg, (uint8_t)(kPal[sel][0] + hi), (uint8_t)(kPal[sel][1] + hi), (uint8_t)(kPal[sel][2] + hi)};
    for (int y = 0; y < 200; y++) {
        const uint8_t* r = m + (y & 1) * 0x2000 + (y >> 1) * 80;
        uint8_t* d = out + (size_t)y * pitch;
        for (int bx = 0; bx < 80; bx++)
            for (int i = 0; i < 4; i++) d[bx * 8 + 2 * i] = d[bx * 8 + 2 * i + 1] = col[(r[bx] >> (6 - 2 * i)) & 3];
    }
}

void Dos::flushFileCache() {
    for (auto& e : fileCache_) fclose(e.f);
    fileCache_.clear();
}

Dos::~Dos() {
    flushFileCache();
    for (auto& h : h_) if (h.f) fclose(h.f);
}

void Dos::log(const char* fmt, ...) {
    if (!logCb || logLevel < 2) return;
    char buf[200];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    logCb(logUser, buf);
}

void Dos::logb(const char* fmt, ...) {
    if (!logCb || logLevel < 1) return;
    char buf[200];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    logCb(logUser, buf);
}

void Dos::init(uint8_t* mem, const char* rootDir) {
    memset(mem, 0, kTotalSize);
    cpu.mem = mem;
    planes_ = mem + kMemSize;
    cpu.bus = this;
    root_ = rootDir ? rootDir : "";
    while (!root_.empty() && (root_.back() == '/' || root_.back() == '\\')) root_.pop_back();
    cwd_.clear();
    buildBios();
}

void Dos::buildBios() {
    uint8_t* m = cpu.mem;
    // Text mode is the power-on state; games like Jill never issue a mode set before their text menu.
    for (int i = 0; i < 16; i++) for (int k = 0; k < 3; k++) pal[i][k] = kEgaRgb[i][k];
    for (int n = 0; n < 256; n++) {
        uint8_t* st = m + ((uint32_t)kRomSeg << 4) + n * 8;
        bool irq = (n >= 8 && n <= 15) || n == 0x1C || n == 0x23 || n == 0x24;
        st[0] = 0xF1;
        st[1] = (uint8_t)n;
        if (n == 8) {
            st[0] = 0xCD; st[1] = 0x1C; st[2] = 0xCF;   // BIOS timer tick chains to INT 1Ch; games like Crystal Caves hook only that
        } else if (n == 0x25 || n == 0x26) {
            st[2] = 0xCB;   // absolute disk read/write leave the caller's flags on the stack: plain RETF
        } else if (irq) {
            st[2] = 0xCF;
        } else {
            st[2] = 0xCA; st[3] = 0x02; st[4] = 0x00;
        }
        m[n * 4] = (uint8_t)(n * 8);
        m[n * 4 + 1] = (uint8_t)((n * 8) >> 8);
        m[n * 4 + 2] = (uint8_t)kRomSeg;
        m[n * 4 + 3] = (uint8_t)(kRomSeg >> 8);
    }
    static const uint8_t mouseStub[] = {0x60, 0x1E, 0x06, 0xF1, 0xFE, 0x2E, 0xFF, 0x1E, 0x80, 0x0F, 0x07, 0x1F, 0x61, 0xF1, 0xFD, 0xCF};
    memcpy(m + ((uint32_t)kRomSeg << 4) + kMouseStub, mouseStub, sizeof(mouseStub));
    // BIOS data area.
    m[0x449] = 3;
    m[0x463] = 0xD4;  // CRTC base port 3D4h
    m[0x464] = 0x03;
    m[0x44A] = 80;
    m[0x410] = 0x22;
    m[0x413] = 0x80;
    m[0x414] = 0x02;
    m[0x484] = 24;
    for (int i = 0; i < 80 * 25; i++) { m[0xB8000 + i * 2] = ' '; m[0xB8000 + i * 2 + 1] = 7; }
    memcpy(m + ((uint32_t)kRomSeg << 4) + kFontOff, kVgaFont, sizeof(kVgaFont));   // INT 10h AH=11 AL=30 returns this pointer
    // 0xF000:FFF0 reset vector area and the machine id byte at F000:FFFE.
    m[0xFFFFE] = 0xFC;
}

// ---- memory arena ----------------------------------------------------------------------

uint16_t Dos::alloc(uint16_t paras, uint16_t* largest) {
    uint16_t best = 0;
    for (size_t i = 0; i < blocks_.size(); i++) {
        Block& b = blocks_[i];
        if (b.used) continue;
        best = std::max(best, b.paras);
        if (b.paras >= paras) {
            uint16_t seg = b.seg;
            if (b.paras > paras) {
                Block rest{(uint16_t)(b.seg + paras), (uint16_t)(b.paras - paras), false};
                b.paras = paras;
                blocks_.insert(blocks_.begin() + i + 1, rest);
            }
            blocks_[i].used = true;
            blocks_[i].owner = psp_;
            return seg;
        }
    }
    if (largest) *largest = best;
    return 0;
}

bool Dos::freeBlock(uint16_t seg) {
    for (size_t i = 0; i < blocks_.size(); i++) {
        if (blocks_[i].seg == seg && blocks_[i].used) {
            blocks_[i].used = false;
            for (size_t j = 0; j + 1 < blocks_.size();) {
                if (!blocks_[j].used && !blocks_[j + 1].used) {
                    blocks_[j].paras += blocks_[j + 1].paras;
                    blocks_.erase(blocks_.begin() + j + 1);
                } else j++;
            }
            return true;
        }
    }
    return false;
}

bool Dos::resize(uint16_t seg, uint16_t paras, uint16_t* maxParas) {
    for (size_t i = 0; i < blocks_.size(); i++) {
        Block& b = blocks_[i];
        if (b.seg != seg || !b.used) continue;
        uint32_t avail = b.paras;
        if (i + 1 < blocks_.size() && !blocks_[i + 1].used) avail += blocks_[i + 1].paras;
        if (paras > avail) { *maxParas = (uint16_t)avail; return false; }
        uint32_t extra = avail - paras;
        bool hadFree = i + 1 < blocks_.size() && !blocks_[i + 1].used;
        b.paras = paras;
        if (hadFree) {
            if (extra) { blocks_[i + 1].seg = (uint16_t)(seg + paras); blocks_[i + 1].paras = (uint16_t)extra; }
            else blocks_.erase(blocks_.begin() + i + 1);
        } else if (extra) {
            blocks_.insert(blocks_.begin() + i + 1, Block{(uint16_t)(seg + paras), (uint16_t)extra, false});
        }
        return true;
    }
    *maxParas = 0;
    return false;
}

// ---- loading ---------------------------------------------------------------------------

std::string Dos::hostPath(const char* p) const {
    std::string s = p;
    if (s.size() >= 2 && s[1] == ':') s = s.substr(2);
    for (char& c : s) if (c == '\\') c = '/';
    std::string full = (!s.empty() && s[0] == '/') ? s.substr(1) : (cwd_.empty() ? s : cwd_ + "/" + s);
    std::vector<std::string> parts;
    size_t i = 0;
    while (i <= full.size()) {
        size_t j = full.find('/', i);
        if (j == std::string::npos) j = full.size();
        std::string t = full.substr(i, j - i);
        if (t == "..") { if (!parts.empty()) parts.pop_back(); }
        else if (!t.empty() && t != ".") parts.push_back(t);
        i = j + 1;
    }
    std::string out;
    for (auto& t : parts) { if (!out.empty()) out += "/"; out += t; }
    return out.empty() ? root_ : root_ + "/" + out;
}

bool Dos::loadImpl(const char* name, const char* cmdTail, bool child) {
    std::string path = hostPath(name);
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) { logb("load: cannot open %s", path.c_str()); return false; }
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    std::vector<uint8_t> img((size_t)size);
    if (size > 0 && fread(img.data(), 1, (size_t)size, f) != (size_t)size) { fclose(f); return false; }
    fclose(f);

    cpu.reset();
    if (!child) {
        blocks_.clear();
        blocks_.push_back(Block{0x0100, (uint16_t)(kTopSeg - 0x0100), false});
        flushFileCache();
        for (auto& h : h_) { if (h.f) fclose(h.f); h = Handle(); }
        h_[0].dev = h_[1].dev = h_[2].dev = h_[3].dev = h_[4].dev = true;
        finished = false;
        exitCode = 0;
        progName_ = name;
    }

    bool isExe = size >= 0x1C && img[0] == 'M' && img[1] == 'Z';
    uint16_t envSeg = alloc(0x20, nullptr);
    {
        static const char kEnvSb[] = "PATH=C:\\\0COMSPEC=C:\\COMMAND.COM\0BLASTER=A220 I5 D1 H5 T6\0\0\x01\0C:\\GAME.EXE";
        static const char kEnv[] = "PATH=C:\\\0COMSPEC=C:\\COMMAND.COM\0\0\x01\0C:\\GAME.EXE";
        if (blasterEnv) memcpy(cpu.mem + ((uint32_t)envSeg << 4), kEnvSb, sizeof(kEnvSb));  // sizeof includes the final NUL
        else memcpy(cpu.mem + ((uint32_t)envSeg << 4), kEnv, sizeof(kEnv));
    }

    uint32_t imageBytes = 0;
    uint16_t hdrParas = 0, minAlloc = 0, maxAlloc = 0xFFFF;
    if (isExe) {
        uint16_t lastPage = img[2] | (img[3] << 8), pages = img[4] | (img[5] << 8);
        hdrParas = img[8] | (img[9] << 8);
        minAlloc = img[10] | (img[11] << 8);
        maxAlloc = img[12] | (img[13] << 8);
        imageBytes = (uint32_t)pages * 512 - (lastPage ? 512 - lastPage : 0) - (uint32_t)hdrParas * 16;
    } else {
        imageBytes = (uint32_t)size + 0x100;
    }
    uint32_t needParas = 0x10 + (imageBytes + 15) / 16 + minAlloc;
    uint16_t largest = 0;
    uint16_t block = alloc(0xFFFF, &largest);
    (void)block;
    if (needParas > largest) { logb("load: not enough memory (%u paras needed, %u free)", (unsigned)needParas, (unsigned)largest); return false; }
    uint32_t want = isExe ? std::min<uint32_t>(0x10 + (imageBytes + 15) / 16 + maxAlloc, largest) : largest;
    psp_ = alloc((uint16_t)want, nullptr);
    for (auto& b : blocks_) if (b.seg == psp_ || b.seg == envSeg) b.owner = psp_;

    uint8_t* psp = cpu.mem + ((uint32_t)psp_ << 4);
    psp[0] = 0xCD; psp[1] = 0x20;
    uint16_t top = (uint16_t)(psp_ + want);
    psp[2] = (uint8_t)top; psp[3] = (uint8_t)(top >> 8);
    psp[0x2C] = (uint8_t)envSeg; psp[0x2D] = (uint8_t)(envSeg >> 8);
    size_t tl = strlen(cmdTail);
    if (tl > 126) tl = 126;
    psp[0x80] = (uint8_t)tl;
    memcpy(psp + 0x81, cmdTail, tl);
    psp[0x81 + tl] = 0x0D;
    dtaSeg_ = psp_;
    dtaOff_ = 0x80;

    cpu.s[ES] = cpu.s[DS] = psp_;
    if (isExe) {
        uint16_t loadSeg = psp_ + 0x10;
        memcpy(cpu.mem + ((uint32_t)loadSeg << 4), img.data() + hdrParas * 16u, imageBytes);
        uint16_t nrel = img[6] | (img[7] << 8), relOff = img[0x18] | (img[0x19] << 8);
        for (int i = 0; i < nrel; i++) {
            uint32_t e = relOff + i * 4u;
            if (e + 4 > img.size()) break;
            uint16_t ro = img[e] | (img[e + 1] << 8), rs = img[e + 2] | (img[e + 3] << 8);
            uint32_t a = (((uint32_t)loadSeg + rs) << 4) + ro;
            uint16_t v = (uint16_t)(cpu.mem[a] | (cpu.mem[a + 1] << 8)) + loadSeg;
            cpu.mem[a] = (uint8_t)v;
            cpu.mem[a + 1] = (uint8_t)(v >> 8);
        }
        uint16_t ss = img[0xE] | (img[0xF] << 8), sp = img[0x10] | (img[0x11] << 8);
        uint16_t ipv = img[0x14] | (img[0x15] << 8), cs = img[0x16] | (img[0x17] << 8);
        cpu.s[SS] = loadSeg + ss;
        cpu.r[SP] = sp;
        cpu.s[CS] = loadSeg + cs;
        cpu.ip = ipv;
    } else {
        memcpy(cpu.mem + ((uint32_t)psp_ << 4) + 0x100, img.data(), (size_t)size);
        cpu.s[CS] = cpu.s[SS] = psp_;
        cpu.ip = 0x100;
        cpu.r[SP] = 0xFFFE;
        cpu.wr16(psp_, 0xFFFE, 0);
    }
    cpu.r[AX] = 0;
    return true;
}

void Dos::restoreParent(bool freeChild) {
    const Parent pf = parents_.back();
    parents_.pop_back();
    if (freeChild) {
        for (bool again = true; again;) {
            again = false;
            for (auto& b : blocks_) if (b.used && b.owner == psp_ && b.seg != pf.psp) { freeBlock(b.seg); again = true; break; }
        }
    }
    memcpy(cpu.r, pf.r, sizeof(pf.r)); memcpy(cpu.s, pf.s, sizeof(pf.s));
    cpu.ip = pf.ip; cpu.fl = pf.fl; psp_ = pf.psp; dtaSeg_ = pf.dtaSeg; dtaOff_ = pf.dtaOff; progName_ = pf.name;
    cpu.halted = false;
}

// ---- running ---------------------------------------------------------------------------

void Dos::advanceTime() {
    uint32_t div = pitDiv_[0] ? pitDiv_[0] : 65536;
    uint64_t period = std::max<uint64_t>(1, (uint64_t)ips * div / kPitHz);
    if (instrCount >= pitNext_) {
        cpu.raiseIrq(0);
        pitNext_ = instrCount + period;
    }
    if (kbdDefer_ && instrCount - kbdDeferAt_ > 4000) kbdDeliver();
    // An IRQ1 that ran a handler which never read port 60h (hook installed after the key, or a handler that bailed) would stall the queue forever.
    if (kbdPending_ && !scanRead_ && !kbdDefer_ && !(cpu.pendingIrq & 2) && instrCount - kbdIrqAt_ > 6000) { ++irq1Raised_; kbdDeliver(); }   // handlers that never send EOI
    uint32_t ticks = (uint32_t)((instrCount * 18206ull) / ((uint64_t)ips * 1000ull));
    uint8_t* b = cpu.mem + 0x46C;
    b[0] = (uint8_t)ticks; b[1] = (uint8_t)(ticks >> 8); b[2] = (uint8_t)(ticks >> 16); b[3] = (uint8_t)(ticks >> 24);
}

void Dos::checkMouseCallback() {
    if (inMouse_ || !mouseHandlerSeg_ || !(cpu.fl & F_IF) || cpu.s[CS] == kRomSeg) return;
    if (!(mousePendingMask_ & mouseMask_)) { mousePendingMask_ = 0; return; }
    inMouse_ = true;
    cpu.push(cpu.fl);
    cpu.push(cpu.s[CS]);
    cpu.push(cpu.ip);
    cpu.fl &= ~(F_IF | F_TF);
    cpu.s[CS] = kRomSeg;
    cpu.ip = kMouseStub;
}

// Cosmo's frame limiters spin on a tick counter that the timer ISR increments, in one of two forms:
//   A: cmp word [X],0Dh ; jb back             (83 3E X 0D 72 F9)
//   B: mov ax,[X] ; cmp ax,[bp+6] ; jb back   (A1 X 3B 46 06 72 F8)
// While one spins with nothing pending, nothing else can change, so emulated time jumps to the next timer
// tick instead of burning host cycles on the loop. Returns the instructions skipped (0 if not in a spin).
int Dos::idleSkip(int budget) {
    if (cpu.pendingIrq || !(cpu.fl & F_IF) || pitNext_ <= instrCount) return 0;
    const uint32_t base = ((uint32_t)cpu.s[CS] << 4) + cpu.ip;
    if (base < 8 || base + 8 > 0xFFFFF) return 0;
    const uint32_t dsb = (uint32_t)cpu.s[DS] << 4;
    auto word = [&](uint32_t a) { return (uint32_t)(cpu.mem[a & 0xFFFFF] | (cpu.mem[(a + 1) & 0xFFFFF] << 8)); };
    bool spinning = false;
    for (uint32_t off : {0u, 5u}) {   // loop start at IP, or the jb at IP
        const uint8_t* p = cpu.mem + base - off;
        if (p[0] == 0x83 && p[1] == 0x3E && p[4] == 0x0D && p[5] == 0x72 && p[6] == 0xF9) {
            spinning = word(dsb + (p[2] | (p[3] << 8))) < 0x0D;
            break;
        }
    }
    if (!spinning) {
        for (uint32_t off : {0u, 3u, 6u}) {
            const uint8_t* p = cpu.mem + base - off;
            if (p[0] == 0xA1 && p[3] == 0x3B && p[4] == 0x46 && p[5] == 0x06 && p[6] == 0x72 && p[7] == 0xF8) {
                spinning = word(dsb + (p[1] | (p[2] << 8))) < word(((uint32_t)cpu.s[SS] << 4) + (uint16_t)(cpu.r[BP] + 6));
                break;
            }
        }
    }
    if (!spinning) {
        // .opt wait-flag-loop patterns (and fix=idle): the timer ISR sets a flag byte; until then the loop runs
        // cx + 65536*dx rounds, which is kept in step with the time that is skipped.
        for (const WaitFlagLoop &w : waitLoops) {
            for (int off : w.ipAt) {
                if (base < (uint32_t)off || base - off + w.bytes.size() > 0xFFFFF) continue;
                const uint8_t *q = cpu.mem + base - off;
                bool same = true;
                for (size_t i = 0; i < w.bytes.size() && same; ++i) same = !w.mask[i] || q[i] == w.bytes[i];
                if (!same) continue;
                if (cpu.mem[(dsb + (q[w.flagAt] | (q[w.flagAt + 1] << 8))) & 0xFFFFF] == w.value) break;
                const uint64_t total = (uint64_t)(cpu.r[CX] ? cpu.r[CX] : 65536) + ((uint64_t)cpu.r[DX] << 16);
                if (total <= 8) break;
                const uint64_t d = pitNext_ - instrCount;
                const int skip = (int)std::min<uint64_t>(std::min<uint64_t>(d, (uint64_t)budget), (total - 4) * (uint64_t)w.perRound);
                if (skip < 16) break;
                const uint64_t rest = total - (uint64_t)skip / (uint64_t)w.perRound;
                cpu.r[CX] = (uint16_t)(rest & 0xFFFF);
                cpu.r[DX] = (uint16_t)(rest >> 16);
                ++spinSkips;
                spinInstr += (uint32_t)skip;
                return skip;
            }
        }
    }
    if (!spinning) {
        for (const TickWaitLoop &w : tickLoops) {
            for (int off : w.ipAt) {
                if (base < (uint32_t)off || base - off + w.bytes.size() > 0xFFFFF) continue;
                const uint8_t *q = cpu.mem + base - off;
                bool same = true;
                for (size_t i = 0; i < w.bytes.size() && same; ++i) same = !w.mask[i] || q[i] == w.bytes[i];
                if (!same) continue;
                const uint32_t ticks = (uint32_t)((instrCount * 18206ull) / ((uint64_t)ips * 1000ull));
                const uint8_t last = (uint8_t)word(dsb + (q[w.lastAt] | (q[w.lastAt + 1] << 8)));
                const uint8_t limit = cpu.mem[(dsb + (q[w.limitAt] | (q[w.limitAt + 1] << 8))) & 0xFFFFF];
                if ((uint8_t)(ticks - last) >= limit) break;
                const uint64_t nextTick = ((uint64_t)(ticks + 1) * ips * 1000ull + 18205) / 18206ull;
                const uint64_t d = std::min<uint64_t>(pitNext_, nextTick) - instrCount;
                const int skip = (int)std::min<uint64_t>(d, (uint64_t)budget);
                if (skip < 16) break;
                ++spinSkips;
                spinInstr += (uint32_t)skip;
                return skip;
            }
        }
    }
    if (!spinning) {
        for (const CounterWaitLoop &w : counterLoops) {
            for (int off : w.ipAt) {
                if (base < (uint32_t)off || base - off + w.bytes.size() > 0xFFFFF) continue;
                const uint8_t *q = cpu.mem + base - off;
                bool same = true;
                for (size_t i = 0; i < w.bytes.size() && same; ++i) same = !w.mask[i] || q[i] == w.bytes[i];
                if (!same) continue;
                const uint16_t counter = (uint16_t)word(dsb + (q[w.counterAt] | (q[w.counterAt + 1] << 8)));
                const uint16_t last = (uint16_t)word(dsb + (q[w.lastAt] | (q[w.lastAt + 1] << 8)));
                if ((uint16_t)(counter - last) >= q[w.limitAt]) break;
                const int skip = (int)std::min<uint64_t>(pitNext_ - instrCount, (uint64_t)budget);
                if (skip < 16) break;
                ++spinSkips;
                spinInstr += (uint32_t)skip;
                return skip;
            }
        }
    }
    if (!spinning) return 0;
    uint64_t d = pitNext_ - instrCount;
    int skip = (int)std::min<uint64_t>(d, (uint64_t)budget);
    ++spinSkips;
    spinInstr += (uint32_t)skip;
    return skip;
}
bool Dos::run(int instr) {
    int left = instr;
    while (left > 0 && !finished && !cpu.fault) {
        if (int skip = idleSkip(left)) {
            instrCount += (uint64_t)skip;
            left -= skip;
            advanceTime();
            sbAdvance();
            continue;
        }
        int chunk = std::min(left, 400);
        int n = cpu.run(chunk);
        if (n == 0) n = chunk;  // halted: let emulated time pass so timers fire
        instrCount += (uint64_t)n;
        left -= n;
        advanceTime();
        sbAdvance();
        checkMouseCallback();
    }
    if (cpu.fault) {
        logb("CPU fault: unimplemented opcode %02X at %05X (CS:IP %04X:%04X)", cpu.faultOp, (unsigned)cpu.faultAt, cpu.s[CS], cpu.ip);
        dumpTrace();
        return false;
    }
    return !finished;
}

// ---- keyboard / mouse input ---------------------------------------------------------------

void Dos::key(uint8_t scancode, uint8_t ascii, bool down) {
    const uint8_t code = down ? scancode : (uint8_t)(scancode | 0x80);
    // Modifier keys only update port 60h; queuing them would hand the program a bare scancode with AL=0.
    const uint8_t base = scancode & 0x7F;
    const bool modifier = base == 0x1D || base == 0x2A || base == 0x36 || base == 0x38 || base == 0x3A;
    if (down && kbd_.size() < 16 && (ascii || !modifier)) kbd_.push_back((uint16_t)(scancode << 8 | ascii));
    log("key %02X %s (shift %X, queued %u)", scancode, down ? "down" : "up", (unsigned)shiftFlags_, (unsigned)scanQ_.size());
    uint8_t flag = base == 0x36 ? 1 : base == 0x2A ? 2 : base == 0x1D ? 4 : base == 0x38 ? 8 : 0;
    if (flag) {
        shiftFlags_ = down ? (shiftFlags_ | flag) : (shiftFlags_ & ~flag);
        cpu.wr8(0x40, 0x17, shiftFlags_);
    }
    uint32_t vec = cpu.rd16(0, 9 * 4) | ((uint32_t)cpu.rd16(0, 9 * 4 + 2) << 16);
    if (vec == (((uint32_t)kRomSeg << 16) | 9 * 8)) {
        scancode_ = code;
        scanQ_.clear();
        kbdPending_ = false;
    } else if (!kbdPending_) {
        scancode_ = code;
        kbdPending_ = true;
        scanRead_ = false;
        ++irq1Raised_;
        kbdIrqAt_ = instrCount;
        cpu.raiseIrq(1);
    } else {
        // Events arriving before the handler read the last one would overwrite it (a jump press lost behind a direction press).
        if (scanQ_.size() >= 32) scanQ_.erase(scanQ_.begin());
        scanQ_.push_back(code);
    }
}

void Dos::mouse(int x, int y, int buttons) {
    // Map the frame position onto the range the game set with INT 33h 7/8 (640x480 by default in planar mode).
    int vx = std::clamp(mouseMinX_ + x * (mouseMaxX_ - mouseMinX_ + 1) / (int)width(), mouseMinX_, mouseMaxX_);
    // Use the same units-per-pixel as X so the game's pointer lands under ours even when the CRTC height (400/448/471/480) differs from its Y range.
    const int vy = std::clamp(mouseMinY_ + y * (mouseMaxX_ - mouseMinX_ + 1) / (int)width(), mouseMinY_, mouseMaxY_);
    int mask = 0;
    if (vx != mx_ || vy != my_) mask |= 1;
    if ((buttons & 1) && !(mb_ & 1)) mask |= 2;
    if (!(buttons & 1) && (mb_ & 1)) mask |= 4;
    if ((buttons & 2) && !(mb_ & 2)) mask |= 8;
    if (!(buttons & 2) && (mb_ & 2)) mask |= 16;
    mx_ = vx; my_ = vy; mb_ = buttons;
    mousePendingMask_ |= mask;
}

// ---- ports -----------------------------------------------------------------------------

uint8_t Dos::in8(uint16_t port) {
    switch (port) {
        case 0x40: case 0x41: case 0x42: {
            int ch = port - 0x40;
            instrCount += 20;
            uint32_t div = pitDiv_[ch] ? pitDiv_[ch] : 65536;
            uint32_t cnt = div - (uint32_t)((instrCount * kPitHz / ips) % div);
            pitHiNext_[ch] = !pitHiNext_[ch];
            return pitHiNext_[ch] ? (uint8_t)cnt : (uint8_t)(cnt >> 8);
        }
        case 0x60: {
            const uint8_t v = scancode_;
            ++port60Reads_;
            scanRead_ = true;
            if (kbdPending_) {
                if (scanQ_.empty()) kbdPending_ = false;
                else { scancode_ = scanQ_.front(); scanQ_.erase(scanQ_.begin()); scanRead_ = false; kbdDefer_ = true; kbdDeferAt_ = instrCount; }
            }
            return v;
        }
        case 0x61: return port61_ | (uint8_t)(((instrCount >> 5) & 1) << 4);
        case 0x64: return 0;
        case 0x20: case 0x21: case 0xA0: case 0xA1: return 0;
        case 0x201: return 0xFF;
        case 0x388: case 0x220: case 0x228: return oplStatus_;
        case 0x3C9: {
            uint8_t v = pal[dacReadIndex_][dacReadPhase_];
            if (++dacReadPhase_ == 3) { dacReadPhase_ = 0; dacReadIndex_++; }
            return v;
        }
        case 0x3C5: return vgaRegs_[0][seqIndex_];
        case 0x3CF: return vgaRegs_[1][gcIndex_];
        case 0x3D5: return vgaRegs_[2][crtcIndex_];
        case 0x3C7: return 0x03;
        case 0x3DA: {
            instrCount += 30;
            ++vrPolls;
            uint64_t period = std::max<uint64_t>(1, ips / 70);
            uint64_t ph = instrCount % period;
            bool vr = ph * 100 / period > 90;
            if (vr) ++frameEvt;
            bool hr = ((instrCount >> 4) & 1) != 0;
            attrFlip_ = 0;
            return (uint8_t)((vr ? 8 : 0) | ((vr || hr) ? 1 : 0));
        }
        default:
            if (port >= 0x3C0 && port < 0x3E0) return 0;
            if (port >= 0x220 && port < 0x240) {
                uint8_t r = 0xFF;
                if (port < 0x230 && sbIn(port, r)) return r;
                return 0xFF;
            }
            if (port < 0x10 || (port >= 0x80 && port <= 0x8F) || (port >= 0xC0 && port <= 0xDF)) {
                uint8_t r;
                if (dmaIn(port, r)) return r;
            }
            if (portWarn_ < 40) { portWarn_++; log("IN  %04X (unhandled)", port); }
            return 0xFF;
    }
}

void Dos::out8(uint16_t port, uint8_t v) {
    switch (port) {
        case 0x40: case 0x41: case 0x42: {
            int ch = port - 0x40;
            uint8_t acc = pitAccess_[ch];
            if (acc == 1) pitDiv_[ch] = v ? v : 256;
            else if (acc == 2) pitDiv_[ch] = v ? (uint32_t)v << 8 : 65536;
            else if (!pitHiNext_[ch]) { pitLatchHi_[ch] = v; pitHiNext_[ch] = true; }
            else {
                uint32_t d = ((uint32_t)v << 8) | pitLatchHi_[ch];
                pitDiv_[ch] = d ? d : 65536;
                pitHiNext_[ch] = false;
                if (ch == 0) pitNext_ = instrCount + std::max<uint64_t>(1, (uint64_t)ips * pitDiv_[0] / kPitHz);
            }
            if (ch == 2 && speakerCb) speakerCb(soundUser, (port61_ & 3) == 3 && pitDiv_[2] ? kPitHz / pitDiv_[2] : 0);
            break;
        }
        case 0x43: {
            int ch = v >> 6;
            if (ch < 3) {
                int acc = (v >> 4) & 3;
                if (acc) { pitAccess_[ch] = (uint8_t)acc; pitHiNext_[ch] = false; }
            }
            break;
        }
        case 0x61:
            port61_ = v & 0x03;
            if (speakerCb) speakerCb(soundUser, (port61_ & 3) == 3 && pitDiv_[2] ? kPitHz / pitDiv_[2] : 0);
            break;
        case 0x388: case 0x220: case 0x228: oplAddr_ = v; break;
        case 0x389: case 0x221: case 0x229:
            if (oplAddr_ == 4) {
                if (v & 0x80) oplStatus_ = 0;
                else {
                    if (v & 0x40) oplStatus_ &= ~0xC0;
                    if (v & 0x20) oplStatus_ &= ~0xA0;
                    if ((v & 1) && !(v & 0x40)) oplStatus_ |= 0xC0;
                    if ((v & 2) && !(v & 0x20)) oplStatus_ |= 0xA0;
                }
            }
            if (oplCb) oplCb(soundUser, oplAddr_, v);
            break;
        case 0x3C8: dacIndex_ = v; dacPhase_ = 0; break;
        case 0x3C7: dacReadIndex_ = v; dacReadPhase_ = 0; break;
        case 0x3C9:
            if (dacLog_++ < 400) log("dac[%02X].%d=%02X", dacIndex_, dacPhase_, v);
            pal[dacIndex_][dacPhase_] = v & 63;
            paletteDirty = true; ++vgaGen;
            if (++dacPhase_ == 3) { dacPhase_ = 0; dacIndex_++; }
            break;
        case 0x20: if (v == 0x20 && kbdDefer_) kbdDeliver(); break;
        case 0x21: case 0xA0: case 0xA1: case 0x80: case 0x64: case 0x70: case 0x71: break;
        case 0x3C0:
            if (!attrFlip_) { acIndex_ = v & 31; attrFlip_ = 1; }
            else {
                if ((acIndex_ & 31) < 21) ac_[acIndex_ & 31] = v;
                ++vgaGen;
                if (acLog_++ < 40) log("ac[%02X]=%02X", acIndex_, v);
                attrFlip_ = 0;
            }
            break;
        case 0x3C4: seqIndex_ = v & 31; break;
        case 0x3C5:
            vgaRegs_[0][seqIndex_] = v;
            if (seqIndex_ == 4) syncModeX();
            break;
        // CGA mode/colour-select ports do nothing on an EGA/VGA (and in DOSBox with machine=vgaonly): only INT 10h AH=0B sets the CGA palette.
        case 0x3D8: case 0x3D9:
            if (honorCgaPorts) { if (port == 0x3D9) cgaColor_ = v; else cgaCtl_ = v; break; }   // fix=cgaports: real-CGA programs that select the palette here
            if (warned_[0x10][3]++ < 4) log("CGA port %03X=%02X ignored (VGA)", port, v);
            break;
        case 0x3CE: gcIndex_ = v & 31; break;
        case 0x3CF:
            vgaRegs_[1][gcIndex_] = v;
            break;
        case 0x3D4: crtcIndex_ = v & 31; break;
        case 0x3D5:
            vgaRegs_[2][crtcIndex_] = v;
            if (crtcIndex_ == 0x0C || crtcIndex_ == 0x0D) {
                ++frameEvt; ++vgaGen; ++startWrites;
                const unsigned sv = ((unsigned)vgaRegs_[2][0x0C] << 8) | v;
                if (crtcIndex_ == 0x0D && sv != lastStartLog_ && startLog_ < 60) {
                    lastStartLog_ = sv;
                    ++startLog_;
                    log("start now %02X%02X ip=%04X:%04X", vgaRegs_[2][0x0C], v, cpu.s[CS], cpu.ip);
                }
            }
            if (crtcIndex_ != 0x0C && crtcIndex_ != 0x0D && crtcLog_++ < 80) log("crtc[%02X]=%02X", crtcIndex_, v);
            break;
        default:
            if (port >= 0x3C0 && port < 0x3E0) break;
            if (port >= 0x220 && port < 0x240) { if (port < 0x230) sbOutPort(port, v); break; }
            if (port < 0x10 || (port >= 0x80 && port <= 0x8F) || (port >= 0xC0 && port <= 0xDF)) { if (dmaOut(port, v)) break; }
            if (portWarn_ < 40) { portWarn_++; log("OUT %04X=%02X (unhandled)", port, v); }
            break;
    }
}

// ---- host calls --------------------------------------------------------------------------

std::string Dos::readDosString(uint16_t seg, uint16_t off, uint32_t maxLen) {
    std::string s;
    for (uint32_t i = 0; i < maxLen; i++) {
        uint8_t c = cpu.rd8(seg, (uint16_t)(off + i));
        if (!c) break;
        s += (char)c;
    }
    return s;
}

int Dos::allocHandle() {
    for (int i = 5; i < 32; i++) if (!h_[i].f && !h_[i].dev) return i;
    return -1;
}

void Dos::hle(Cpu& c, uint8_t n) {
    const uint32_t t0 = otr_x86::cpuCycles();
    const uint8_t ah = c.r8(4);
    hleRun(c, n);
    const uint32_t dt = otr_x86::cpuCycles() - t0;
    hleCyc[n] += dt;
    ++hleCnt[n];
    if (n == 0x21) { dosCyc[ah] += dt; ++dosCnt[ah]; }
}

void Dos::hleRun(Cpu& c, uint8_t n) {
    if (n == 0xFE) {
        c.r[AX] = (uint16_t)mousePendingMask_;
        c.r[BX] = (uint16_t)mb_;
        c.r[CX] = (uint16_t)mx_;
        c.r[DX] = (uint16_t)my_;
        mousePendingMask_ = 0;
        return;
    }
    if (n == 0xFD) { inMouse_ = false; return; }
    bool savedIf = (c.rd16(c.s[SS], (uint16_t)(c.r[SP] + 4)) & F_IF) != 0;
    switch (n) {
        case 0x10: int10(); break;
        case 0x11: c.r[AX] = 0x0022; break;
        case 0x12: c.r[AX] = 640; break;
        case 0x13: c.r8(4) = 1; setCarry(true); break;
        case 0x15:
            if (c.r8(4) == 0x88) { c.r[AX] = 0; setCarry(false); }
            else { c.r8(4) = 0x86; setCarry(true); }
            break;
        case 0x16: int16(); break;
        case 0x1A: int1a(); break;
        case 0x20: finished = true; exitCode = 0; c.halted = true; break;
        case 0x21: int21(); break;
        case 0x25: case 0x26: c.r[AX] = 0x0802; setCarry(true); break;   // no raw disk access: report an error
        case 0x28: break;
        case 0x2F:
            if (c.r[AX] == 0x1680) c.r8(0) = 0;
            break;
        case 0x33: int33(); break;
        case 0x67: c.r8(4) = 0x84; break;
        case 9:   // BIOS keyboard handler: a game that hooks INT 9 and chains here without reading port 60 itself would otherwise stall the scancode queue
            if (kbdPending_ && !scanRead_) in8(0x60);
            if (kbdDefer_) kbdDeliver();
            break;
        case 8: case 0x1C: case 0x23: case 0x24: break;
        default:
            if (warned_[n][0]++ == 0) {
                logb("unhandled INT %02X AX=%04X BX=%04X", n, c.r[AX], c.r[BX]);
                if (n == 0) dumpTrace();
                const uint16_t rip = c.rd16(c.s[SS], c.r[SP]), rcs = c.rd16(c.s[SS], (uint16_t)(c.r[SP] + 2));
                const uint32_t ra = ((uint32_t)rcs << 4) + rip - 8;
                logb("  caller %04X:%04X bytes %02X %02X %02X %02X %02X %02X %02X %02X", rcs, rip, c.mem[ra & 0xFFFFF], c.mem[(ra + 1) & 0xFFFFF], c.mem[(ra + 2) & 0xFFFFF], c.mem[(ra + 3) & 0xFFFFF], c.mem[(ra + 4) & 0xFFFFF], c.mem[(ra + 5) & 0xFFFFF], c.mem[(ra + 6) & 0xFFFFF], c.mem[(ra + 7) & 0xFFFFF]);
            }
            break;
    }
    c.setFlag(F_IF, savedIf);
}

void Dos::int16() {
    uint8_t ah = cpu.r8(4);
    switch (ah) {
        case 0: case 0x10:
            if (kbd_.empty()) { cpu.ip -= 2; cpu.fl |= F_IF; return; }
            cpu.r[AX] = kbd_.front();
            kbd_.erase(kbd_.begin());
            break;
        case 1: case 0x11:
            if (kbd_.empty()) cpu.fl |= F_ZF; else { cpu.fl &= ~F_ZF; cpu.r[AX] = kbd_.front(); }
            break;
        case 2: case 0x12: cpu.r[AX] = shiftFlags_; break;
        default: break;
    }
}

void Dos::int1a() {
    uint8_t ah = cpu.r8(4);
    uint32_t ticks = cpu.rd16(0, 0x46C) | ((uint32_t)cpu.rd16(0, 0x46E) << 16);
    switch (ah) {
        case 0: cpu.r[CX] = (uint16_t)(ticks >> 16); cpu.r[DX] = (uint16_t)ticks; cpu.r8(0) = 0; break;
        case 2: cpu.r[CX] = 0x1200; cpu.r[DX] = 0; setCarry(false); break;
        case 4: cpu.r[CX] = 0x1993; cpu.r[DX] = 0x0101; setCarry(false); break;
        default: break;
    }
}

// ---- text mode ---------------------------------------------------------------------------


void Dos::textClear() {
    uint8_t* b = textBase();
    for (int i = 0; i < textCols() * 25; i++) { b[i * 2] = ' '; b[i * 2 + 1] = 7; }
    cpu.mem[0x450] = 0; cpu.mem[0x451] = 0;
}

void Dos::textPut(int col, int row, uint8_t ch, int attr) {
    if (col < 0 || row < 0 || col >= textCols() || row >= 25) return;
    uint8_t* b = textBase() + (row * textCols() + col) * 2;
    b[0] = ch;
    if (attr >= 0) b[1] = (uint8_t)attr;
}

void Dos::textScroll(bool up, int lines, int attr, int top, int left, int bottom, int right) {
    const int cols = textCols();
    bottom = std::min(bottom, 24);
    right = std::min(right, cols - 1);
    if (top > bottom || left > right) return;
    const int h = bottom - top + 1;
    uint8_t* b = textBase();
    if (lines <= 0 || lines >= h) {
        for (int y = top; y <= bottom; y++)
            for (int x = left; x <= right; x++) { b[(y * cols + x) * 2] = ' '; b[(y * cols + x) * 2 + 1] = (uint8_t)attr; }
        return;
    }
    for (int i = 0; i < h; i++) {
        const int y = up ? top + i : bottom - i;
        const int sy = up ? y + lines : y - lines;
        for (int x = left; x <= right; x++) {
            if (sy >= top && sy <= bottom) memcpy(b + (y * cols + x) * 2, b + (sy * cols + x) * 2, 2);
            else { b[(y * cols + x) * 2] = ' '; b[(y * cols + x) * 2 + 1] = (uint8_t)attr; }
        }
    }
}

void Dos::teletype(uint8_t ch) {
    const int cols = textCols();
    int col = cpu.mem[0x450], row = cpu.mem[0x451];
    switch (ch) {
        case 7: return;
        case 8: if (col > 0) col--; break;
        case 10: row++; break;
        case 13: col = 0; break;
        default:
            textPut(col, row, ch, -1);
            if (++col >= cols) { col = 0; row++; }
            break;
    }
    if (row >= 25) { textScroll(true, 1, 7, 0, 0, 24, cols - 1); row = 24; }
    cpu.mem[0x450] = (uint8_t)col; cpu.mem[0x451] = (uint8_t)row;
}

void Dos::gfxPut(int col, int row, uint8_t ch, uint8_t color) {
    const int bpp = videoMode == 6 ? 1 : 2;
    if (col < 0 || row < 0 || col >= 320 * bpp / 8 || row >= 25) return;
    const uint8_t* g = cpu.mem + ((uint32_t)kRomSeg << 4) + kFontOff + ch * 16;
    for (int r = 0; r < 8; r++) {
        const uint8_t bits = g[2 * r + 1];
        const int y = row * 8 + r;
        for (int i = 0; i < 8; i++) {
            const int x = col * 8 + i;
            uint8_t* b = cpu.mem + 0xB8000 + (y & 1) * 0x2000 + (y >> 1) * 80 + (x * bpp >> 3);
            const int sh = 8 - bpp - (int)((x * bpp) & 7);
            const uint8_t mask = (uint8_t)(((1 << bpp) - 1) << sh);
            const uint8_t c = (uint8_t)(((color & ((1 << bpp) - 1)) << sh) & mask);
            if ((bits >> (7 - i)) & 1) *b = (color & 0x80) ? (uint8_t)(*b ^ c) : (uint8_t)((*b & ~mask) | c);
            else if (!(color & 0x80)) *b &= (uint8_t)~mask;
        }
    }
}

void Dos::egaPut(int col, int row, uint8_t ch, uint8_t color) {
    const bool narrow = videoMode == 0x0D;
    const int cellH = narrow ? 8 : videoMode == 0x10 ? 14 : 16, bpr = narrow ? 40 : 80;
    if (!planes_ || col < 0 || row < 0 || col >= bpr || row * cellH + cellH > (narrow ? 200 : videoMode == 0x10 ? 350 : 480)) return;
    const uint8_t* g = cpu.mem + ((uint32_t)kRomSeg << 4) + kFontOff + ch * 16;
    for (int r = 0; r < cellH; r++) {
        const uint8_t bits = narrow ? g[2 * r + 1] : g[r];
        const uint32_t o = (uint32_t)(row * cellH + r) * bpr + col;
        for (int p = 0; p < 4; p++) planes_[o * 4 + p] = (color >> p) & 1 ? bits : 0;
        dirty_[o >> 11] |= 1u << ((o >> 6) & 31);
    }
    ++vgaGen;
}

void Dos::egaTeletype(uint8_t ch, uint8_t color) {
    const bool narrow = videoMode == 0x0D;
    const int cols = narrow ? 40 : 80, rows = narrow ? 25 : videoMode == 0x10 ? 25 : 30;
    int col = cpu.mem[0x450], row = cpu.mem[0x451];
    switch (ch) {
        case 7: return;
        case 8: if (col > 0) col--; break;
        case 10: row++; break;
        case 13: col = 0; break;
        default:
            egaPut(col, row, ch, color);
            if (++col >= cols) { col = 0; row++; }
            break;
    }
    if (row >= rows) row = rows - 1;
    cpu.mem[0x450] = (uint8_t)col; cpu.mem[0x451] = (uint8_t)row;
}

void Dos::conOut(uint8_t ch) {
    if (ch == '\n') { log("con: %s", con_.c_str()); con_.clear(); } else if (ch != '\r') con_ += (char)ch;
    if (textMode()) teletype(ch);
    else if (egaGfx()) egaTeletype(ch, 15);
}

void Dos::renderText(uint8_t* out, size_t pitch) const {
    const int cols = textCols();
    const int cw = 640 / cols;   // 8 px for 80 columns, 16 px for 40 (each font pixel doubled)
    const uint8_t* m = textMem();
    for (int r = 0; r < 25; r++) {
        for (int c = 0; c < cols; c++) {
            const uint8_t ch = m[(r * cols + c) * 2], at = m[(r * cols + c) * 2 + 1];
            const uint8_t fg = at & 15, bg = (at >> 4) & 15;
            const uint8_t* g = cpu.mem + ((uint32_t)kRomSeg << 4) + kFontOff + ch * 16;
            for (int y = 0; y < 16; y++) {
                uint8_t* d = out + (size_t)(r * 16 + y) * pitch + c * cw;
                const uint8_t bits = g[y];
                if (cw == 8) for (int x = 0; x < 8; x++) d[x] = (bits >> (7 - x)) & 1 ? fg : bg;
                else for (int x = 0; x < 8; x++) d[2 * x] = d[2 * x + 1] = (bits >> (7 - x)) & 1 ? fg : bg;
            }
        }
    }
}
void Dos::int10() {
    uint8_t ah = cpu.r8(4), al = cpu.r8(0);
    switch (ah) {
        case 0x00: {
            uint8_t mode = al & 0x7F;
            videoMode = mode;
            modeX_ = false;
            cpu.mem[0x449] = mode;
            if (mode == 0x12 || mode == 0x10) {
                setPlanarMode((al & 0x80) != 0);
                if (mode == 0x10) { vgaRegs_[2][0x12] = 0x5D; mouseMaxY_ = 349; }
            }
            else if (mode == 0x0D) {
                setPlanarMode((al & 0x80) != 0);
                vgaRegs_[2][0x13] = 20;
                mouseMaxX_ = 639; mouseMaxY_ = 199;
            } else {
                cpu.vgaPlanar = false;
                mouseMinX_ = 0; mouseMaxX_ = 639; mouseMinY_ = 0; mouseMaxY_ = 199;
                if (!(al & 0x80)) memset(cpu.mem + 0xA0000, 0, 0x10000);
                if (mode == 0x13) setLinearVga();
                if (cgaMode()) {
                    if (!(al & 0x80)) memset(cpu.mem + 0xB8000, 0, 0x4000);
                    for (int i = 0; i < 16; i++) for (int k = 0; k < 3; k++) pal[i][k] = kEgaRgb[i][k];
                    paletteDirty = true;
                    cgaColor_ = 0x30;
                    cgaCtl_ = mode == 5 ? 0x0E : 0x0A;
                    cpu.mem[0x44A] = mode == 6 ? 80 : 40;
                }
                if (textMode()) {
                    for (int i = 0; i < 16; i++) for (int k = 0; k < 3; k++) pal[i][k] = kEgaRgb[i][k];
                    paletteDirty = true;
                    cpu.mem[0x44A] = (uint8_t)textCols();
                    cpu.mem[0x484] = 24;
                    if (!(al & 0x80)) textClear();
                }
            }
            if (mode != 0x13 && !cgaMode() && !(mode <= 3 || mode == 7) && mode != 0x12 && mode != 0x10 && mode != 0x0D) logb("set video mode %02X (not supported yet)", mode);
            else log("set video mode %02X (al=%02X%s)", mode, al, (al & 0x80) ? ", VRAM kept" : "");
            break;
        }
        case 0x05: {
            // Select active display page: games (Cosmo) draw on the hidden page and flip with this call instead of the CRTC.
            uint32_t pageSize = 0;
            switch (videoMode) {
                case 0x0D: pageSize = 0x2000; break;
                case 0x0E: pageSize = 0x4000; break;
                case 0x10: pageSize = 0x8000; break;
                default: break;
            }
            if (pageSize && honorPageSelect) {
                const uint32_t start = (uint32_t)al * pageSize;
                vgaRegs_[2][0x0C] = (uint8_t)(start >> 8);
                vgaRegs_[2][0x0D] = (uint8_t)start;
                ++frameEvt; ++vgaGen; ++startWrites;
            } else if (!pageSize && warned_[0x10][2]++ < 12) log("INT 10h AH=05 AL=%02X ignored in mode %02X", al, videoMode);
            break;
        }
        case 0x02:
            if ((textMode() || cgaGfx()) && cpu.r8(7) == 0) { cpu.mem[0x450] = cpu.r8(2); cpu.mem[0x451] = cpu.r8(6); }
            break;
        case 0x06: case 0x07:
            if (textMode()) textScroll(ah == 0x06, al, cpu.r8(7), cpu.r8(5), cpu.r8(1), cpu.r8(6), cpu.r8(2));
            break;
        case 0x0B:
            if (warned_[0x10][5]++ < 20) log("INT 10h AH=0B BH=%02X BL=%02X", cpu.r8(7), cpu.r8(3));
            if (cpu.r8(7) == 0) cgaColor_ = (uint8_t)((cgaColor_ & 0xF0) | (cpu.r8(3) & 15) | ((cpu.r8(3) & 0x10) ? 0x10 : 0));
            else if (cpu.r8(7) == 1) { cgaColor_ = (uint8_t)((cgaColor_ & ~0x20) | ((cpu.r8(3) & 1) << 5)); cgaCtl_ &= (uint8_t)~4; }
            break;
        case 0x03:
            cpu.r[DX] = textMode() ? (uint16_t)((cpu.mem[0x451] << 8) | cpu.mem[0x450]) : 0;
            cpu.r[CX] = 0x0607;
            break;
        case 0x08:
            if (textMode()) {
                const uint8_t* b = textMem() + (cpu.mem[0x451] * textCols() + cpu.mem[0x450]) * 2;
                cpu.r[AX] = (uint16_t)(b[0] | (b[1] << 8));
            } else cpu.r[AX] = 0x0720;
            break;
        case 0x09: case 0x0A: {
            if (textMode()) {
                const int n = cpu.r[CX];
                for (int i = 0; i < n; i++) textPut(cpu.mem[0x450] + i, cpu.mem[0x451], al, ah == 0x09 ? cpu.r8(3) : -1);
            }
            else if (cgaGfx()) {
                for (int i = 0; i < (int)cpu.r[CX]; i++) gfxPut(cpu.mem[0x450] + i, cpu.mem[0x451], al, cpu.r8(3));
            }
            else if (egaGfx()) {
                for (int i = 0; i < (int)cpu.r[CX]; i++) egaPut(cpu.mem[0x450] + i, cpu.mem[0x451], al, cpu.r8(3) & 15 ? cpu.r8(3) & 15 : 15);
            }
            if (al == '\n') { log("con: %s", con_.c_str()); con_.clear(); }
            else if (al != '\r') con_ += (char)al;
            break;
        }
        case 0x0E:
            if (cgaGfx()) {
                const int cols = videoMode == 6 ? 80 : 40;
                int cx = cpu.mem[0x450], cy = cpu.mem[0x451];
                if (al == 13) cx = 0;
                else if (al == 10) cy++;
                else if (al == 8) { if (cx > 0) cx--; }
                else if (al != 7) { gfxPut(cx, cy, al, cpu.r8(3) ? cpu.r8(3) : 3); cx++; }
                if (cx >= cols) { cx = 0; cy++; }
                if (cy > 24) cy = 24;
                cpu.mem[0x450] = (uint8_t)cx; cpu.mem[0x451] = (uint8_t)cy;
            }
            conOut(al);
            break;
        case 0x0C: case 0x0D:
            // Write/read graphics pixel, CGA modes 4/5/6 (AL bit 7 = XOR on write).
            if (videoMode == 4 || videoMode == 5 || videoMode == 6) {
                const int bpp = videoMode == 6 ? 1 : 2;
                const uint32_t x = cpu.r[CX], y = cpu.r[DX];
                if (x < (uint32_t)(bpp == 1 ? 640 : 320) && y < 200) {
                    uint8_t* b = cpu.mem + 0xB8000 + (y & 1) * 0x2000 + (y >> 1) * 80 + (x * bpp >> 3);
                    const int sh = 8 - bpp - (int)((x * bpp) & 7);
                    const uint8_t mask = (uint8_t)(((1 << bpp) - 1) << sh);
                    if (ah == 0x0D) cpu.r8(0) = (uint8_t)((*b & mask) >> sh);
                    else {
                        const uint8_t c = (uint8_t)((al << sh) & mask);
                        *b = (al & 0x80) ? (uint8_t)(*b ^ c) : (uint8_t)((*b & ~mask) | c);
                    }
                }
            } else if (warned_[0x10][0]++ < 5) log("INT 10h AH=%02X pixel in mode %02X unhandled", ah, videoMode);
            break;
        case 0x13:
            if (textMode()) {
                int col = cpu.r8(2), row = cpu.r8(6);
                uint16_t off = cpu.r[BP];
                for (int i = 0; i < cpu.r[CX]; i++) {
                    const uint8_t ch = cpu.rd8(cpu.s[ES], off++);
                    int at = cpu.r8(3);
                    if (al & 2) at = cpu.rd8(cpu.s[ES], off++);
                    if (ch == 13) col = 0;
                    else if (ch == 10) row++;
                    else if (ch == 8) { if (col > 0) col--; }
                    else { textPut(col, row, ch, at); col++; }
                    if (col >= textCols()) { col = 0; row++; }
                    if (row >= 25) { textScroll(true, 1, 7, 0, 0, 24, textCols() - 1); row = 24; }
                }
                if (al & 1) { cpu.mem[0x450] = (uint8_t)col; cpu.mem[0x451] = (uint8_t)row; }
            }
            break;
        case 0x11:
            if (al == 0x30) { cpu.s[ES] = kRomSeg; cpu.r[BP] = kFontOff; cpu.r[CX] = 16; cpu.r8(2) = 24; }
            else if (al == 0x00 || al == 0x10) {
                // Load user font: ES:BP table, CX chars, DX first char, BH bytes per char.
                const uint8_t bh = cpu.r8(7) ? cpu.r8(7) : 16;
                const uint32_t src = ((uint32_t)cpu.s[ES] << 4) + cpu.r[BP];
                for (uint32_t i = 0; i < cpu.r[CX]; i++) {
                    const uint32_t ch = cpu.r[DX] + i;
                    if (ch > 255) break;
                    uint8_t* d = cpu.mem + ((uint32_t)kRomSeg << 4) + kFontOff + ch * 16;
                    for (int y = 0; y < 16; y++) d[y] = y < bh ? cpu.mem[(src + i * bh + y) & 0xFFFFF] : 0;
                }
                if (fontLog_++ < 4) log("int10 load user font AL=%02X chars=%u first=%u height=%u", al, cpu.r[CX], cpu.r[DX], bh);
            }
            else if (fontLog_++ < 8) log("int10 AH=11 AL=%02X ignored", al);
            break;
        case 0x0F: cpu.r[AX] = (uint16_t)(0x5000 | videoMode); cpu.r8(7) = 0; break;
        case 0x10: {
            ++vgaGen;
            switch (al) {
                case 0x00:
                    if (acLog_++ < 40) log("int10 ac[%02X]=%02X", cpu.r8(3), cpu.r8(7));
                    if ((cpu.r8(3)) < 16) ac_[cpu.r8(3)] = cpu.r8(7);
                    break;
                case 0x02:
                    if (acLog_++ < 40) log("int10 ac all, table %04X:%04X", cpu.s[ES], cpu.r[DX]);
                    for (int i = 0; i < 17; i++) if (i < 16) ac_[i] = cpu.rd8(cpu.s[ES], (uint16_t)(cpu.r[DX] + i));
                    break;
                case 0x10:
                    pal[cpu.r[BX] & 0xFF][0] = cpu.r8(6) & 63;
                    pal[cpu.r[BX] & 0xFF][1] = cpu.r8(5) & 63;
                    pal[cpu.r[BX] & 0xFF][2] = cpu.r8(1) & 63;
                    paletteDirty = true;
                    break;
                case 0x12:
                    for (int i = 0; i < cpu.r[CX]; i++)
                        for (int k = 0; k < 3; k++)
                            pal[(cpu.r[BX] + i) & 0xFF][k] = cpu.rd8(cpu.s[ES], (uint16_t)(cpu.r[DX] + i * 3 + k)) & 63;
                    paletteDirty = true;
                    break;
                case 0x15:
                    cpu.r8(6) = pal[cpu.r[BX] & 0xFF][0];
                    cpu.r8(5) = pal[cpu.r[BX] & 0xFF][1];
                    cpu.r8(1) = pal[cpu.r[BX] & 0xFF][2];
                    break;
                case 0x17:
                    for (int i = 0; i < cpu.r[CX]; i++)
                        for (int k = 0; k < 3; k++)
                            cpu.wr8(cpu.s[ES], (uint16_t)(cpu.r[DX] + i * 3 + k), pal[(cpu.r[BX] + i) & 0xFF][k]);
                    break;
                default:
                    if (warned_[0x10][1]++ < 12) log("INT 10h AH=10 AL=%02X BX=%04X CX=%04X (ignored)", al, cpu.r[BX], cpu.r[CX]);
                    break;
            }
            break;
        }
        case 0x12:
            if (cpu.r8(3) == 0x10) { cpu.r8(7) = 0; cpu.r8(3) = 3; cpu.r[CX] = 0x0009; }
            break;
        case 0x1A: cpu.r8(0) = 0x1A; cpu.r[BX] = 0x0008; break;
        default:
            if (warned_[0x10][0]++ < 5) log("INT 10h AH=%02X AL=%02X unhandled", ah, al);
            break;
    }
}

void Dos::int33() {
    uint16_t ax = cpu.r[AX];
    switch (ax) {
        case 0x0000: case 0x0021: cpu.r[AX] = 0xFFFF; cpu.r[BX] = 2; mouseShown_ = false; break;
        case 0x0001: mouseShown_ = true; break;
        case 0x0002: mouseShown_ = false; break;
        case 0x0003: cpu.r[BX] = (uint16_t)mb_; cpu.r[CX] = (uint16_t)mx_; cpu.r[DX] = (uint16_t)my_; break;
        case 0x0004: mx_ = cpu.r[CX]; my_ = cpu.r[DX]; if (warned_[0x33][1]++ < 6) log("mouse set pos %d,%d", mx_, my_); break;
        case 0x0005: case 0x0006: cpu.r[AX] = (uint16_t)mb_; cpu.r[BX] = 0; cpu.r[CX] = (uint16_t)mx_; cpu.r[DX] = (uint16_t)my_; break;
        case 0x0007: mouseMinX_ = (int16_t)cpu.r[CX]; mouseMaxX_ = (int16_t)cpu.r[DX]; log("mouse X range %d..%d", mouseMinX_, mouseMaxX_); break;
        case 0x0008: mouseMinY_ = (int16_t)cpu.r[CX]; mouseMaxY_ = (int16_t)cpu.r[DX]; log("mouse Y range %d..%d, frame rows %d", mouseMinY_, mouseMaxY_, (int)height()); break;
        case 0x000B: cpu.r[CX] = (uint16_t)((mx_ - mouseLastX_) * 8 / 2); cpu.r[DX] = (uint16_t)((my_ - mouseLastY_) * 8 / 1); mouseLastX_ = mx_; mouseLastY_ = my_; break;
        case 0x000C:
            mouseMask_ = cpu.r[CX];
            mouseHandlerSeg_ = cpu.s[ES];
            mouseHandlerOff_ = cpu.r[DX];
            cpu.wr16(kRomSeg, kMouseVec, mouseHandlerOff_);
            cpu.wr16(kRomSeg, kMouseVec + 2, mouseHandlerSeg_);
            if (!mouseMask_) mouseHandlerSeg_ = 0;
            break;
        case 0x000F: case 0x0010: case 0x0013: case 0x001A: case 0x001D: break;
        case 0x0024: cpu.r[BX] = 0x0805; cpu.r[CX] = 0x0400; break;
        default:
            if (warned_[0x33][0]++ < 8) logb("INT 33h AX=%04X unhandled", ax);
            break;
    }
}

void Dos::findFile(bool first) {
    if (first) {
        std::string spec = readDosString(cpu.s[DS], cpu.r[DX]);
        std::string hp = hostPath(spec.c_str());
        size_t slash = hp.find_last_of('/');
        findDir_ = slash == std::string::npos ? "." : hp.substr(0, slash);
        findPattern_ = slash == std::string::npos ? hp : hp.substr(slash + 1);
        findList_.clear();
        findPos_ = 0;
        if (DIR* d = opendir(findDir_.c_str())) {
            while (dirent* e = readdir(d)) {
                if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
                if (wildMatch(findPattern_.c_str(), e->d_name)) findList_.push_back(e->d_name);
            }
            closedir(d);
        }
        std::sort(findList_.begin(), findList_.end());
    }
    if (findPos_ >= findList_.size()) { dosError(first ? 2 : 18); return; }
    const std::string& name = findList_[findPos_++];
    struct stat st;
    std::string full = findDir_ + "/" + name;
    uint32_t size = 0;
    uint8_t attr = 0x20;
    if (stat(full.c_str(), &st) == 0) {
        size = (uint32_t)st.st_size;
        if (S_ISDIR(st.st_mode)) { attr = 0x10; size = 0; }
    }
    uint16_t sg = dtaSeg_, o = dtaOff_;
    cpu.wr8(sg, (uint16_t)(o + 0x15), attr);
    cpu.wr16(sg, (uint16_t)(o + 0x16), 0);
    cpu.wr16(sg, (uint16_t)(o + 0x18), 0x2021);
    cpu.wr16(sg, (uint16_t)(o + 0x1A), (uint16_t)size);
    cpu.wr16(sg, (uint16_t)(o + 0x1C), (uint16_t)(size >> 16));
    for (size_t i = 0; i < 13; i++) {
        uint8_t ch = i < name.size() && i < 12 ? (uint8_t)toupper((unsigned char)name[i]) : 0;
        cpu.wr8(sg, (uint16_t)(o + 0x1E + i), ch);
        if (!ch) break;
    }
    setCarry(false);
}

void Dos::dumpTrace() {
    for (int i = 0; i < 16; i++) {
        const uint16_t* t = trace_[(traceN_ + i) & 15];
        if (t[0] || t[1]) log("  int21 %04X:%04X AX=%04X BX=%04X CX=%04X DX=%04X DS=%04X", t[0], t[1], t[2], t[3], t[4], t[5], t[6]);
    }
}

void Dos::int21() {
    uint8_t ah = cpu.r8(4), al = cpu.r8(0);
    Cpu& c = cpu;
    {
        uint16_t* t = trace_[traceN_++ & 15];
        t[0] = c.s[CS]; t[1] = c.ip; t[2] = c.r[AX]; t[3] = c.r[BX]; t[4] = c.r[CX]; t[5] = c.r[DX]; t[6] = c.s[DS];
    }
    if (logLevel >= 3) log("int21 AX=%04X BX=%04X CX=%04X DX=%04X DS=%04X at %04X:%04X", (unsigned)c.r[AX], (unsigned)c.r[BX], (unsigned)c.r[CX], (unsigned)c.r[DX], (unsigned)c.s[DS], (unsigned)c.s[CS], (unsigned)c.ip);
    setCarry(false);
    switch (ah) {
        case 0x00: finished = true; exitCode = 0; c.halted = true; break;
        case 0x01: case 0x07: case 0x08:
            if (kbd_.empty()) { c.ip -= 2; c.fl |= F_IF; return; }
            c.r8(0) = (uint8_t)kbd_.front();
            kbd_.erase(kbd_.begin());
            break;
        case 0x02: {
            conOut(c.r8(2));
            break;
        }
        case 0x06:
            if (c.r8(2) == 0xFF) {
                if (kbd_.empty()) { c.fl |= F_ZF; c.r8(0) = 0; }
                else { c.fl &= ~F_ZF; c.r8(0) = (uint8_t)kbd_.front(); kbd_.erase(kbd_.begin()); }
            } else if (textMode()) teletype(c.r8(2));
            else if (egaGfx()) egaTeletype(c.r8(2), 15);
            break;
        case 0x09: {
            std::string s;
            for (uint32_t i = 0; i < 4096; i++) {
                uint8_t ch = c.rd8(c.s[DS], (uint16_t)(c.r[DX] + i));
                if (ch == '$') break;
                s += (char)ch;
                if (textMode()) teletype(ch);
                else if (egaGfx()) egaTeletype(ch, 15);
            }
            log("con: %s", s.c_str());
            break;
        }
        case 0x0B: c.r8(0) = kbd_.empty() ? 0 : 0xFF; break;
        case 0x0C: kbd_.clear(); if (al == 1 || al == 6 || al == 7 || al == 8) { c.r8(4) = al; int21(); } break;
        case 0x0D: break;
        case 0x0E: c.r8(0) = 3; break;
        case 0x19: c.r8(0) = 2; break;
        case 0x1A: dtaSeg_ = c.s[DS]; dtaOff_ = c.r[DX]; break;
        case 0x1B: case 0x1C:   // allocation info: AL sectors/cluster, CX bytes/sector, DX clusters, DS:BX -> media descriptor byte
            c.mem[0x500] = 0xF8;
            c.r8(0) = 32; c.r[CX] = 512; c.r[DX] = 0x8000; c.s[DS] = 0; c.r[BX] = 0x500;
            break;
        case 0x25: c.wr16(0, (uint16_t)(al * 4), c.r[DX]); c.wr16(0, (uint16_t)(al * 4 + 2), c.s[DS]); break;
        case 0x2A: c.r[CX] = 1993; c.r8(6) = 1; c.r8(2) = 1; c.r8(0) = 5; break;
        case 0x2C: {
            uint32_t sec = (uint32_t)(instrCount / ips);
            c.r8(5) = (uint8_t)(12 + sec / 3600 % 12);
            c.r8(1) = (uint8_t)(sec / 60 % 60);
            c.r8(6) = (uint8_t)(sec % 60);
            c.r8(2) = (uint8_t)(instrCount % ips * 100 / ips);
            break;
        }
        case 0x2D: c.r8(0) = 0; break;
        case 0x2F: c.s[ES] = dtaSeg_; c.r[BX] = dtaOff_; break;
        case 0x30: c.r[AX] = 0x0005; c.r[BX] = 0; c.r[CX] = 0; break;
        case 0x33: if (al == 0) c.r8(2) = 0; break;
        case 0x35: c.r[BX] = c.rd16(0, (uint16_t)(al * 4)); c.s[ES] = c.rd16(0, (uint16_t)(al * 4 + 2)); break;
        case 0x36: c.r[AX] = 32; c.r[BX] = 0x4000; c.r[CX] = 512; c.r[DX] = 0x8000; break;
        case 0x38: dosError(1); break;
        case 0x39: {
            std::string p = hostPath(readDosString(c.s[DS], c.r[DX]).c_str());
            if (mkdir(p.c_str(), 0777) != 0) dosError(5);
            break;
        }
        case 0x3B: {
            std::string d = readDosString(c.s[DS], c.r[DX]);
            if (d.size() >= 2 && d[1] == ':') d = d.substr(2);
            for (char& ch : d) if (ch == '\\') ch = '/';
            std::string hp = hostPath(d.c_str());
            struct stat st;
            if (stat(hp.c_str(), &st) != 0 || !S_ISDIR(st.st_mode)) { dosError(3); break; }
            cwd_ = hp == root_ ? "" : hp.substr(root_.size() + 1);
            break;
        }
        case 0x3C: case 0x3D: {
            std::string dp = readDosString(c.s[DS], c.r[DX]);
            std::string p = hostPath(dp.c_str());
            int h = allocHandle();
            if (h < 0) { dosError(4); break; }
            FILE* f = nullptr;
            const bool readOnly = ah == 0x3D && (al & 3) == 0;
            if (readOnly) {
                for (size_t i = 0; i < fileCache_.size(); i++) {
                    if (fileCache_[i].key != p) continue;
                    f = fileCache_[i].f;
                    fileCache_.erase(fileCache_.begin() + i);
                    if (ftell(f) != 0) fseek(f, 0, SEEK_SET);
                    break;
                }
            } else {
                flushFileCache();   // a writer may change cached files
            }
            if (!f) {
                if (ah == 0x3C) f = fopen(p.c_str(), "w+b");
                else {
                    f = readOnly ? fopen(p.c_str(), "rb") : fopen(p.c_str(), "r+b");
                    if (!f && !readOnly) f = fopen(p.c_str(), "rb");
                }
                if (!f && readOnly && !fileCache_.empty()) { flushFileCache(); f = fopen(p.c_str(), "rb"); }
                if (f && readOnly) setvbuf(f, nullptr, _IOFBF, 4096);
            }
            if (!f) {
                if (dosTrace_) log("open %s -> not found", dp.c_str());
                dosError(2);
                break;
            }
            h_[h].f = f;
            h_[h].ro = readOnly;
            h_[h].key = readOnly ? p : std::string();
            c.r[AX] = (uint16_t)h;
            break;
        }
        case 0x3E: {
            int h = c.r[BX];
            if (h >= 5 && h < 32 && h_[h].f) {
                if (h_[h].ro) {
                    if (fileCache_.size() >= 12) { fclose(fileCache_.front().f); fileCache_.erase(fileCache_.begin()); }
                    fileCache_.push_back(CachedFile{h_[h].key, h_[h].f});
                } else {
                    fclose(h_[h].f);
                }
                h_[h].f = nullptr;
                h_[h].ro = false;
            }
            break;
        }
        case 0x3F: {
            int h = c.r[BX];
            if (h < 0 || h >= 32 || !h_[h].f) { if (h == 0) { c.r[AX] = 0; break; } dosError(6); break; }
            uint16_t cnt = c.r[CX];
            std::vector<uint8_t> buf(cnt);
            size_t got = cnt ? fread(buf.data(), 1, cnt, h_[h].f) : 0;
            for (size_t i = 0; i < got; i++) c.wr8(c.s[DS], (uint16_t)(c.r[DX] + i), buf[i]);
            c.r[AX] = (uint16_t)got;
            break;
        }
        case 0x40: {
            int h = c.r[BX];
            uint16_t cnt = c.r[CX];
            if (h == 1 || h == 2) {
                for (uint16_t i = 0; i < cnt; i++) {
                    conOut(c.rd8(c.s[DS], (uint16_t)(c.r[DX] + i)));
                }
                c.r[AX] = cnt;
                break;
            }
            if (h < 5 || h >= 32 || !h_[h].f) { dosError(6); break; }
            std::vector<uint8_t> buf(cnt);
            for (uint16_t i = 0; i < cnt; i++) buf[i] = c.rd8(c.s[DS], (uint16_t)(c.r[DX] + i));
            size_t put = cnt ? fwrite(buf.data(), 1, cnt, h_[h].f) : 0;
            c.r[AX] = (uint16_t)put;
            break;
        }
        case 0x41: {
            std::string p = hostPath(readDosString(c.s[DS], c.r[DX]).c_str());
            flushFileCache();
            if (remove(p.c_str()) != 0) dosError(2);
            break;
        }
        case 0x42: {
            int h = c.r[BX];
            if (h < 5 || h >= 32 || !h_[h].f) { dosError(6); break; }
            long off = (long)(((uint32_t)c.r[CX] << 16) | c.r[DX]);
            int whence = al == 0 ? SEEK_SET : al == 1 ? SEEK_CUR : SEEK_END;
            long pos = ftell(h_[h].f);
            // Skip the (slow) fseek when the file is already there, e.g. the get-position idiom SEEK_CUR 0.
            const long target = whence == SEEK_SET ? off : whence == SEEK_CUR ? pos + off : -1;
            if (target != pos) {
                if (fseek(h_[h].f, off, whence) != 0) { dosError(25); break; }
                pos = ftell(h_[h].f);
            }
            c.r[AX] = (uint16_t)pos;
            c.r[DX] = (uint16_t)((uint32_t)pos >> 16);
            break;
        }
        case 0x43:
            if (al == 0) c.r[CX] = 0x20;
            break;
        case 0x44:
            if (al == 0) c.r[DX] = (c.r[BX] < 5) ? 0x80D3 : 0x0000;
            else if (al == 6) c.r8(0) = 0xFF;
            else if (al == 7) c.r8(0) = 0xFF;
            break;
        case 0x45: {
            int h = c.r[BX];
            if (h < 5 || h >= 32 || !h_[h].f) { dosError(6); break; }
            dosError(4);  // duplicating a FILE* is not supported
            break;
        }
        case 0x47: {
            uint16_t o = c.r[SI];
            std::string d = cwd_;
            for (char& ch : d) if (ch == '/') ch = '\\';
            for (size_t i = 0; i <= d.size(); i++) c.wr8(c.s[DS], (uint16_t)(o + i), i < d.size() ? (uint8_t)toupper((unsigned char)d[i]) : 0);
            break;
        }
        case 0x48: {
            uint16_t largest = 0;
            uint16_t seg = alloc(c.r[BX], &largest);
            if (!seg) { dosError(8); c.r[BX] = largest; }
            else c.r[AX] = seg;
            break;
        }
        case 0x49: if (!freeBlock(c.s[ES])) dosError(9); break;
        case 0x4A: {
            uint16_t mx = 0;
            if (!resize(c.s[ES], c.r[BX], &mx)) { dosError(8); c.r[BX] = mx; }
            break;
        }
        case 0x4B: {
            // The parent stays resident (games such as ARK2.COM call back into it); the child runs until INT 21h/4Ch.
            if (al != 0) { dosError(1); break; }
            std::string prog = readDosString(cpu.s[DS], cpu.r[DX]);
            uint16_t tOff = cpu.rd16(cpu.s[ES], (uint16_t)(cpu.r[BX] + 2)), tSeg = cpu.rd16(cpu.s[ES], (uint16_t)(cpu.r[BX] + 4));
            std::string tail;
            for (uint32_t n = cpu.rd8(tSeg, tOff), i = 0; i < n && i < 126; i++) tail += (char)cpu.rd8(tSeg, (uint16_t)(tOff + 1 + i));
            const uint16_t stubIp = cpu.ip, stubCs = cpu.s[CS];
            const uint16_t fl = cpu.fl;
            logb("exec %s", prog.c_str());
            Parent pf;
            memcpy(pf.r, cpu.r, sizeof(pf.r)); memcpy(pf.s, cpu.s, sizeof(pf.s));
            pf.ip = cpu.ip; pf.fl = cpu.fl; pf.psp = psp_; pf.dtaSeg = dtaSeg_; pf.dtaOff = dtaOff_; pf.name = progName_;
            parents_.push_back(pf);
            if (parents_.size() > 8 || !loadImpl(prog.c_str(), tail.c_str(), true)) { restoreParent(false); dosError(parents_.size() > 8 ? 8 : 2); break; }
            const uint16_t eIp = cpu.ip, eCs = cpu.s[CS];
            cpu.push(fl); cpu.push(eCs); cpu.push(eIp);   // the stub's IRET then enters the child
            cpu.s[CS] = stubCs; cpu.ip = stubIp;
            break;
        }
        case 0x4C:
            logb("program exit code %u", al);
            if (!parents_.empty()) { restoreParent(true); exitCode = al; setCarry(false); break; }
            finished = true; exitCode = al; c.halted = true;
            break;
        case 0x4D: c.r[AX] = (uint16_t)exitCode; break;
        case 0x4E: findFile(true); break;
        case 0x4F: findFile(false); break;
        case 0x50: psp_ = c.r[BX]; break;
        case 0x51: case 0x62: c.r[BX] = psp_; break;
        case 0x56: {
            std::string a = hostPath(readDosString(c.s[DS], c.r[DX]).c_str());
            std::string b = hostPath(readDosString(c.s[ES], c.r[DI]).c_str());
            flushFileCache();
            if (rename(a.c_str(), b.c_str()) != 0) dosError(5);
            break;
        }
        case 0x57:
            if (al == 0) { c.r[CX] = 0; c.r[DX] = 0x2021; }
            break;
        case 0x58: if (al == 0) c.r[AX] = 0; break;
        case 0x63: dosError(1); break;
        default:
            if (warned_[0x21][ah >> 5] & (1u << (ah & 31))) { dosError(1); break; }
            warned_[0x21][ah >> 5] |= 1u << (ah & 31);
            logb("INT 21h AH=%02X unhandled (AX=%04X BX=%04X)", ah, c.r[AX], c.r[BX]);
            dosError(1);
            break;
    }
}

// ---- Sound Blaster 16 / DMA ---------------------------------------------------------------
// Reimplemented from the public SB DSP command set; DMA transfers are paced by emulated time (instrCount / ips).

static const int kSbIrq = 5;

bool Dos::dmaIn(uint16_t port, uint8_t& v) {
    int ctl = -1, ch = 0, reg = 0;
    if (port <= 0x07) { ctl = 0; ch = port >> 1; reg = port & 1; }
    else if (port >= 0xC0 && port <= 0xCE && !(port & 1)) { const int k = (port - 0xC0) >> 1; ctl = 1; ch = 4 + (k >> 1); reg = k & 1; }
    if (ctl >= 0) {
        const DmaCh& d = dma_[ch];
        const uint16_t val = reg ? d.curCnt : d.cur;
        v = dmaFlip_[ctl] ? (uint8_t)(val >> 8) : (uint8_t)val;
        dmaFlip_[ctl] = !dmaFlip_[ctl];
        return true;
    }
    if (port == 0x08 || port == 0xD0) { v = 0; return true; }
    return false;
}

bool Dos::dmaOut(uint16_t port, uint8_t v) {
    int ctl = -1, ch = 0, reg = 0;
    if (port <= 0x07) { ctl = 0; ch = port >> 1; reg = port & 1; }
    else if (port >= 0xC0 && port <= 0xCE && !(port & 1)) { const int k = (port - 0xC0) >> 1; ctl = 1; ch = 4 + (k >> 1); reg = k & 1; }
    if (ctl >= 0) {
        DmaCh& d = dma_[ch];
        uint16_t& r = reg ? d.baseCnt : d.base;
        r = dmaFlip_[ctl] ? (uint16_t)((r & 0x00FF) | (v << 8)) : (uint16_t)((r & 0xFF00) | v);
        dmaFlip_[ctl] = !dmaFlip_[ctl];
        if (reg) d.curCnt = d.baseCnt; else d.cur = d.base;
        if (sbLog_ < 80) { sbLog_++; log("DMA ch%d %s=%04X", ch, reg ? "count" : "addr", r); }
        return true;
    }
    switch (port) {
        case 0x0A: dma_[v & 3].masked = (v & 4) != 0; return true;
        case 0xD4: dma_[4 + (v & 3)].masked = (v & 4) != 0; return true;
        case 0x0B: dma_[v & 3].mode = v; if (sbLog_ < 80) { sbLog_++; log("DMA ch%d mode=%02X", v & 3, v); } return true;
        case 0xD6: dma_[4 + (v & 3)].mode = v; if (sbLog_ < 80) { sbLog_++; log("DMA ch%d mode=%02X", 4 + (v & 3), v); } return true;
        case 0x0C: dmaFlip_[0] = false; return true;
        case 0xD8: dmaFlip_[1] = false; return true;
        case 0x0D: case 0xDA: case 0x0E: case 0x0F: case 0xDC: case 0xDE: return true;
        case 0x87: dma_[0].page = v; return true;
        case 0x83: dma_[1].page = v; return true;
        case 0x81: dma_[2].page = v; return true;
        case 0x82: dma_[3].page = v; return true;
        case 0x8B: dma_[5].page = v; return true;
        case 0x89: dma_[6].page = v; return true;
        case 0x8A: dma_[7].page = v; return true;
        default: return false;
    }
}

uint16_t Dos::dmaNext(int ch, uint16_t neutral) {
    DmaCh& d = dma_[ch];
    if (d.masked) return neutral;
    uint16_t v;
    if (ch < 4) {
        v = cpu.mem[(((uint32_t)d.page << 16) | d.cur) & 0xFFFFF];
    } else {
        const uint32_t p = ((((uint32_t)d.page & 0xFE) << 16) | ((uint32_t)d.cur << 1)) & 0xFFFFF;
        v = (uint16_t)(cpu.mem[p] | (cpu.mem[(p + 1) & 0xFFFFF] << 8));
    }
    d.cur = (uint16_t)(d.cur + 1);
    if (d.curCnt == 0) {
        if (d.mode & 0x10) { d.cur = d.base; d.curCnt = d.baseCnt; }
        else { d.curCnt = 0xFFFF; d.masked = true; }
    } else {
        d.curCnt = (uint16_t)(d.curCnt - 1);
    }
    return v;
}

void Dos::sbReset() {
    sbPlay_ = sbPaused_ = sbAuto_ = sbSilent_ = false;
    sbIrq8_ = sbIrq16_ = false;
    sbNeed_ = sbHave_ = 0;
    sbOutN_ = 0;
    sbOut_[sbOutN_++] = 0xAA;
    sbRate_ = 22050;
    for (int i = 0x04; i <= 0x2E; i++) sbMix_[i] = 0xCC;
}

void Dos::sbRaise(bool is16, bool force) {
    bool& flag = is16 ? sbIrq16_ : sbIrq8_;
    if (flag && !force) return;
    flag = true;
    ++sbIrqCount;
    cpu.raiseIrq(kSbIrq);
}

bool Dos::sbIn(uint16_t port, uint8_t& v) {
    if (sbLog_ < 120 && port != 0x22C && port != 0x22E && port != 0x22A) { sbLog_++; log("SB in %03X", port); }
    switch (port) {
        case 0x224: v = sbMixIdx_; return true;
        case 0x225:
            switch (sbMixIdx_) {
                case 0x80: v = 0x02; break;   // IRQ 5
                case 0x81: v = 0x22; break;   // DMA 1 + 5
                case 0x82: v = (uint8_t)((sbIrq8_ ? 1 : 0) | (sbIrq16_ ? 2 : 0)); break;
                default: v = sbMix_[sbMixIdx_]; break;
            }
            return true;
        case 0x22A:
            if (sbOutN_ > 0) { v = sbOut_[0]; memmove(sbOut_, sbOut_ + 1, (size_t)--sbOutN_); }
            else v = 0;
            return true;
        case 0x22C: v = 0x7F; return true;
        case 0x22E: v = sbOutN_ > 0 ? 0xFF : 0x7F; sbIrq8_ = false; return true;
        case 0x22F: v = 0xFF; sbIrq16_ = false; return true;
        default: return false;
    }
}

void Dos::sbOutPort(uint16_t port, uint8_t v) {
    if (sbLog_ < 120) { sbLog_++; log("SB out %03X=%02X", port, v); }
    switch (port) {
        case 0x224: sbMixIdx_ = v; break;
        case 0x225:
            if (sbMixIdx_ == 0) { memset(sbMix_, 0, sizeof(sbMix_)); for (int i = 0x04; i <= 0x2E; i++) sbMix_[i] = 0xCC; }
            else sbMix_[sbMixIdx_] = v;
            break;
        case 0x226:
            if (v == 1) sbResetArm_ = true;
            else if (v == 0 && sbResetArm_) { sbResetArm_ = false; sbReset(); }
            break;
        case 0x22C: sbWrite(v); break;
        default: break;
    }
}

void Dos::sbWrite(uint8_t v) {
    if (sbNeed_ > 0) {
        sbArg_[sbHave_++] = v;
        if (sbHave_ >= sbNeed_) { sbNeed_ = 0; sbExec(); }
        return;
    }
    sbCmd_ = v;
    sbHave_ = 0;
    if (v == 0x10 || v == 0x40 || v == 0xE0 || v == 0xE4) sbNeed_ = 1;
    else if (v == 0x14 || v == 0x41 || v == 0x42 || v == 0x48 || v == 0x80 || v == 0x24) sbNeed_ = 2;
    else if (v >= 0xB0 && v <= 0xCF) sbNeed_ = 3;
    if (sbNeed_ == 0) sbExec();
}

void Dos::sbStart(bool is16, bool autoInit, uint32_t units) {
    sbIs16_ = is16;
    sbAuto_ = autoInit;
    sbBlockLen_ = sbLeft_ = units ? units : 1;
    sbSilent_ = false;
    sbPaused_ = false;
    sbPlay_ = true;
    sbLast_ = instrCount;
    sbAcc_ = 0;
}

void Dos::sbExec() {
    const uint8_t c = sbCmd_;
    if (sbLog_ < 120) { sbLog_++; log("SB cmd %02X args %02X %02X %02X rate %u", c, sbArg_[0], sbArg_[1], sbArg_[2], (unsigned)sbRate_); }
    const uint32_t w01 = (uint32_t)sbArg_[0] | ((uint32_t)sbArg_[1] << 8);
    switch (c) {
        case 0x10: {
            const int16_t s = (int16_t)(((int)sbArg_[0] - 128) << 8);
            if (pcmCb) pcmCb(soundUser, &s, 1, sbRate_);
            break;
        }
        case 0x14: sbSigned_ = false; sbStereo_ = false; sbStart(false, false, w01 + 1); break;
        case 0x1C: case 0x90: sbSigned_ = false; sbStereo_ = false; sbStart(false, true, sbBlock8_); break;
        case 0x91: sbSigned_ = false; sbStereo_ = false; sbStart(false, false, sbBlock8_); break;
        case 0x48: sbBlock8_ = w01 + 1; break;
        case 0x40: sbRate_ = 1000000u / (256u - sbArg_[0]); break;
        case 0x41: case 0x42: sbRate_ = ((uint32_t)sbArg_[0] << 8) | sbArg_[1]; if (!sbRate_) sbRate_ = 22050; break;
        case 0x80: sbStart(false, false, w01 + 1); sbSilent_ = true; break;
        case 0xD0: case 0xD5: sbPaused_ = true; break;
        case 0xD4: case 0xD6: sbPaused_ = false; sbLast_ = instrCount; sbAcc_ = 0; break;
        case 0xD1: sbSpeaker_ = true; break;
        case 0xD3: sbSpeaker_ = false; break;
        case 0xD8: if (sbOutN_ < 16) sbOut_[sbOutN_++] = sbSpeaker_ ? 0xFF : 0x00; break;
        case 0xD9: case 0xDA: sbAuto_ = false; break;
        case 0xE0: if (sbOutN_ < 16) sbOut_[sbOutN_++] = (uint8_t)~sbArg_[0]; break;
        case 0xE1: if (sbOutN_ < 15) { sbOut_[sbOutN_++] = 4; sbOut_[sbOutN_++] = 5; } break;
        case 0xE4: sbTest_ = sbArg_[0]; break;
        case 0xE8: if (sbOutN_ < 16) sbOut_[sbOutN_++] = sbTest_; break;
        case 0xF2: sbRaise(false, true); break;
        case 0xF3: sbRaise(true, true); break;
        default:
            if ((c & 0xF0) == 0xB0 || (c & 0xF0) == 0xC0) {
                if (c & 8) break;   // recording is not supported
                sbSigned_ = (sbArg_[0] & 0x10) != 0;
                sbStereo_ = (sbArg_[0] & 0x20) != 0;
                sbStart((c & 0xF0) == 0xB0, (c & 4) != 0, ((uint32_t)sbArg_[1] | ((uint32_t)sbArg_[2] << 8)) + 1);
            }
            break;
    }
}

void Dos::sbAdvance() {
    if (!sbPlay_ || sbPaused_) { sbLast_ = instrCount; return; }
    sbAcc_ += (instrCount - sbLast_) * sbRate_;
    sbLast_ = instrCount;
    uint64_t n = sbAcc_ / ips;
    sbAcc_ -= n * ips;
    if (n > 4096) n = 4096;
    const int ch = sbIs16_ ? 5 : 1;
    int16_t buf[256];
    int k = 0;
    auto unit = [&]() -> int32_t {
        if (sbSilent_) return 0;
        if (sbIs16_) {
            const uint16_t w = dmaNext(ch, sbSigned_ ? 0 : 0x8000);
            return sbSigned_ ? (int16_t)w : (int32_t)w - 32768;
        }
        const uint8_t b = (uint8_t)dmaNext(ch, sbSigned_ ? 0 : 0x80);
        return sbSigned_ ? (int32_t)(int8_t)b * 256 : ((int32_t)b - 128) * 256;
    };
    while (n--) {
        int32_t s = unit();
        uint32_t used = 1;
        if (sbStereo_) { s = (s + unit()) / 2; used = 2; }
        buf[k++] = (int16_t)s;
        if (k == 256) { if (pcmCb) pcmCb(soundUser, buf, k, sbRate_); sbSamples += (uint32_t)k; k = 0; }
        sbLeft_ = sbLeft_ > used ? sbLeft_ - used : 0;
        if (sbLeft_ == 0) {
            sbRaise(sbIs16_, false);
            if (sbAuto_) sbLeft_ = sbBlockLen_;
            else { sbPlay_ = false; break; }
        }
    }
    if (k) { if (pcmCb) pcmCb(soundUser, buf, k, sbRate_); sbSamples += (uint32_t)k; }
}
}  // namespace otr_dos
