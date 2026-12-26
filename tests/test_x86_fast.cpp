// Differential test: Cpu::fastRun (threaded fast path) against the plain step() interpreter on random code.
// ONE=1 runs single-step slices (slow) to pinpoint a mismatching instruction.
// g++ -std=c++17 -O2 -Wall -Wextra -Icomponents/otr_dos/include tests/test_x86_fast.cpp components/otr_dos/otr_x86.cpp -o test_x86_fast
#include "otr_x86.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <vector>
#include <stdlib.h>

using namespace otr_x86;

struct NullBus : Bus {
    uint8_t in8(uint16_t p) override { return (uint8_t)(p * 7 + 3); }
    void out8(uint16_t, uint8_t) override {}
    void hle(Cpu& c, uint8_t n) override { c.r[AX] ^= n; }
    // Order-sensitive planar model: every read/write folds into a hash that both paths must reproduce.
    uint32_t h = 0;
    uint8_t vgaRd(uint32_t a) override { h = h * 31 + a + 1; return (uint8_t)(h >> 5); }
    void vgaWr(uint32_t a, uint8_t v) override { h = h * 131 + a * 7 + v + 3; }
};

static uint64_t rs = 0x9E3779B97F4A7C15ull;
static uint32_t rnd() {
    rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17;
    return (uint32_t)(rs >> 16);
}

static const uint8_t kBias[] = {
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x20, 0x21, 0x22, 0x23, 0x24, 0x25,
    0x28, 0x29, 0x2A, 0x2B, 0x2C, 0x2D, 0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x38, 0x39, 0x3A, 0x3B, 0x3C, 0x3D,
    0x40, 0x41, 0x48, 0x49, 0x50, 0x51, 0x58, 0x59, 0x06, 0x07, 0x0E, 0x16, 0x17, 0x1E, 0x1F, 0x26, 0x2E, 0x36, 0x3E,
    0x70, 0x71, 0x72, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7A, 0x7B, 0x7C, 0x7D, 0x7E, 0x7F,
    0x80, 0x81, 0x82, 0x83, 0x84, 0x85, 0x88, 0x89, 0x8A, 0x8B, 0x8C, 0x8D, 0x8E, 0x90, 0x91, 0x98, 0x99,
    0xA0, 0xA1, 0xA2, 0xA3, 0xA8, 0xA9, 0xB0, 0xB8, 0xBB, 0xC0, 0xC1, 0xC2, 0xC3, 0xC6, 0xC7, 0xD0, 0xD1, 0xD2, 0xD3,
    0xE2, 0xE3, 0xE8, 0xE9, 0xEB, 0xF5, 0xF8, 0xF9, 0xFA, 0xFB, 0xFC, 0xFD, 0xFE, 0xFF,
    0x10, 0x11, 0x18, 0x19, 0xA4, 0xA5, 0xAA, 0xAB, 0x9C, 0x9D, 0x86, 0x87, 0xF6, 0xF7, 0xCD, 0xE4, 0xEE,
    0xA6, 0xA7, 0xAC, 0xAD, 0xAE, 0xAF, 0xF2, 0xF3, 0xF0, 0xC4, 0xC5, 0xCB, 0xCA, 0xCF, 0x9A, 0xEA, 0xC9, 0xD7, 0xE0, 0xE1,
    0x68, 0x6A, 0x8F, 0x9E, 0x9F, 0xF1, 0x12, 0x13, 0x1A, 0x1B, 0x14, 0x15, 0x1C, 0x1D, 0xE5, 0xE6, 0xE7, 0xEC, 0xED, 0xEF, 0xCC, 0xCE, 0xF4,
};

static void fill(uint8_t* m, uint32_t seed) {
    rs = 0x9E3779B97F4A7C15ull ^ ((uint64_t)seed * 0x100000001B3ull);
    for (uint32_t i = 0; i < Cpu::kMemSize; i++) m[i] = (rnd() & 3) ? kBias[rnd() % sizeof(kBias)] : (uint8_t)rnd();
    // Data bytes are random too; keep the interrupt vector table sane enough for INT.
    for (int i = 0; i < 0x400; i++) m[i] = (uint8_t)rnd();
}

static uint8_t lastB[8];
int main() {
    static uint8_t ma[Cpu::kMemSize], mb[Cpu::kMemSize];
    static const uint16_t segs[] = {0x0000, 0x1000, 0x2345, 0x9FF0, 0x9000, 0xB800, 0xF000, 0xFFFF, 0xFFF0, 0xC000, 0xA000};
    int bad = 0;
    uint64_t total = 0, bails = 0;
    for (uint32_t iter = 0; iter < 3000 && bad < 5; iter++) {
        fill(ma, iter);
        memcpy(mb, ma, sizeof(ma));
        Cpu a, b;
        NullBus bus, bus2;
        a.mem = ma; b.mem = mb; a.bus = &bus; b.bus = &bus2;
        a.reset(); b.reset();
        a.fast = false; b.fast = true;
        for (int i = 0; i < 8; i++) a.r[i] = b.r[i] = (uint16_t)((rnd() & 1) ? rnd() : (rnd() % 0x300));
        for (int i = 0; i < 4; i++) a.s[i] = b.s[i] = segs[rnd() % (sizeof(segs) / sizeof(segs[0]))];
        if (rnd() & 1) a.s[CS] = b.s[CS] = 0x1000;
        a.ip = b.ip = (uint16_t)((rnd() & 3) ? (rnd() % 0x400) : rnd());
        a.fl = b.fl = (uint16_t)(0x0002 | (rnd() & (F_CF | F_PF | F_AF | F_ZF | F_SF | F_OF | F_DF | F_IF)));
        a.vgaPlanar = b.vgaPlanar = (iter & 1) != 0;
        for (int slice = 0; slice < (getenv("ONE") ? 300 : 40); slice++) {
            uint8_t pre[8]; { const uint32_t q = (((uint32_t)a.s[CS] << 4) + a.ip) & 0xFFFFF; for (int k = 0; k < 8; k++) pre[k] = ma[(q + k) & 0xFFFFF]; }
            memcpy(lastB, pre, 8);
            const int n = getenv("ONE") ? 1 : 1 + (int)(rnd() % ((rnd() & 3) ? 30 : 300));
            const int da = a.run(n), db = b.run(n);
            total += db;
            bool ok = da == db && !memcmp(a.r, b.r, sizeof(a.r)) && !memcmp(a.s, b.s, sizeof(a.s)) && a.ip == b.ip &&
                      a.fl == b.fl && a.halted == b.halted && a.fault == b.fault && bus.h == bus2.h && !memcmp(ma, mb, sizeof(ma));
            if (!ok) {
                printf("MISMATCH iter %u slice %d n=%d: done %d/%d ip %04X/%04X fl %04X/%04X CS %04X/%04X halted %d/%d fault %d/%d\n", iter,
                       slice, n, da, db, a.ip, b.ip, a.fl, b.fl, a.s[CS], b.s[CS], a.halted, b.halted, a.fault, b.fault);
                for (int i = 0; i < 8; i++) if (a.r[i] != b.r[i]) printf("  r%d %04X/%04X\n", i, a.r[i], b.r[i]);
                for (int i = 0; i < 4; i++) if (a.s[i] != b.s[i]) printf("  s%d %04X/%04X\n", i, a.s[i], b.s[i]);
                printf("  insn bytes:"); for (int k = 0; k < 8; k++) printf(" %02X", lastB[k]); printf("\n");
                bad++;
                break;
            }
            if (a.halted || a.fault) break;
        }
        bails += b.bails;
    }
    // The native unpacker hook must match the plain interpreter, including when its stores alias its own locals.
    {
        static const uint8_t loopCode[] = {
            0xC4, 0x5E, 0xFA, 0x26, 0x8A, 0x07, 0x88, 0x46, 0xE8, 0xFF, 0x46, 0xFA, 0xB4, 0x00, 0xB1, 0x04,
            0xD3, 0xF8, 0x02, 0x46, 0xE9, 0x8B, 0x5E, 0xF0, 0x88, 0x07, 0xFF, 0x46, 0xF0, 0xFE, 0x4E, 0xFF,
            0x80, 0x7E, 0xFF, 0x00, 0x74, 0x13, 0x8A, 0x46, 0xE8, 0x24, 0x0F, 0x02, 0x46, 0xE9, 0x8B, 0x5E,
            0xF0, 0x88, 0x07, 0xFF, 0x46, 0xF0, 0xFE, 0x4E, 0xFF, 0x80, 0x7E, 0xFF, 0x00, 0x75, 0xC1, 0xF4};
        int lbad = 0;
        for (uint32_t iter = 0; iter < 3000 && lbad < 5; iter++) {
            rs = 0x1234567ull + iter * 977;
            for (uint32_t i = 0; i < Cpu::kMemSize; i++) ma[i] = (uint8_t)rnd();
            memcpy(ma + 0x10100, loopCode, sizeof(loopCode));
            const uint16_t bp = (uint16_t)(0x200 + rnd() % 0x100);
            const uint16_t ssg = 0x3000, dsg = (iter & 16) ? 0xA000 : (iter & 1) ? ssg : 0x5000, esg = (iter & 32) ? 0xA000 : (iter & 2) ? ssg : 0x6000;
            auto w16 = [&](uint16_t seg, uint16_t off, uint16_t v) { ma[(seg << 4) + off] = (uint8_t)v; ma[(seg << 4) + off + 1] = (uint8_t)(v >> 8); };
            w16(ssg, (uint16_t)(bp - 6), (uint16_t)(rnd() % 0x300));
            w16(ssg, (uint16_t)(bp - 4), esg);
            w16(ssg, (uint16_t)(bp - 0x10), (iter & 4) ? (uint16_t)(bp - 0x30 + rnd() % 0x40) : (uint16_t)(rnd() % 0x300));
            ma[(ssg << 4) + (uint16_t)(bp - 1)] = (iter % 7 == 0) ? 0 : (uint8_t)(1 + rnd() % 255);
            memcpy(mb, ma, sizeof(ma));
            Cpu a, b;
            NullBus bus, bus2;
            a.mem = ma; b.mem = mb; a.bus = &bus; b.bus = &bus2;
            a.reset(); b.reset();
            a.fast = false; b.fast = true;
            for (int i = 0; i < 8; i++) a.r[i] = b.r[i] = (uint16_t)rnd();
            a.r[BP] = b.r[BP] = bp;
            a.s[CS] = b.s[CS] = 0x1000; a.s[SS] = b.s[SS] = ssg; a.s[DS] = b.s[DS] = dsg; a.s[ES] = b.s[ES] = 0x7000;
            a.ip = b.ip = 0x100;
            a.vgaPlanar = b.vgaPlanar = (iter & 8) != 0;
            a.fl = b.fl = (uint16_t)(0x0002 | (rnd() & (F_CF | F_PF | F_AF | F_ZF | F_SF | F_OF)));
            const int da = a.run(100000), db = b.run(100000);
            const bool ok = !memcmp(a.r, b.r, sizeof(a.r)) && !memcmp(a.s, b.s, sizeof(a.s)) && a.ip == b.ip && a.fl == b.fl &&
                            da == db && bus.h == bus2.h && !memcmp(ma, mb, sizeof(ma));
            if (!ok) {
                printf("LOOP MISMATCH iter %u: done %d/%d ip %04X/%04X fl %04X/%04X\n", iter, da, db, a.ip, b.ip, a.fl, b.fl);
                for (int i = 0; i < 8; i++) if (a.r[i] != b.r[i]) printf("  r%d %04X/%04X\n", i, a.r[i], b.r[i]);
                lbad++;
            }
        }
        bad += lbad;
        printf("unpacker loop hook: %s\n", lbad ? "FAIL" : "OK");
    }
    printf("%s: %llu instructions compared, %llu bails\n", bad ? "FAIL" : "OK", (unsigned long long)total, (unsigned long long)bails);
    return bad ? 1 : 0;
}


