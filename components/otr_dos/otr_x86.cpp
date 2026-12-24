#include "otr_x86.h"

#include <cstring>

#ifdef ESP_PLATFORM
#include "esp_attr.h"
#include "esp_cpu.h"
#else
#define IRAM_ATTR
#endif

namespace otr_x86 {

#ifdef ESP_PLATFORM
static inline uint32_t cycles() { return esp_cpu_get_cycle_count(); }
#else
static inline uint32_t cycles() { return 0; }
#endif

static inline uint32_t maskOf(int bits) { return bits == 8 ? 0xFFu : 0xFFFFu; }
static inline uint32_t signOf(int bits) { return bits == 8 ? 0x80u : 0x8000u; }
static inline int32_t sx(uint32_t v, int bits) { return bits == 8 ? (int32_t)(int8_t)v : (int32_t)(int16_t)v; }

void Cpu::reset() {
    memset(r, 0, sizeof(r));
    memset(s, 0, sizeof(s));
    ip = 0;
    fl = 0x0002 | F_IF;
    halted = false;
    fault = false;
    pendingIrq = 0;
    seg_ = -1;
    rep_ = 0;
}

void IRAM_ATTR Cpu::interrupt(uint8_t n) {
    push(fl);
    push(s[CS]);
    push(ip);
    fl &= ~(F_IF | F_TF);
    ip = rd16(0, (uint16_t)(n * 4));
    s[CS] = rd16(0, (uint16_t)(n * 4 + 2));
}

void Cpu::divError() { interrupt(0); }

int IRAM_ATTR Cpu::run(int maxInstr) {
    int n = 0;
    const uint32_t c0 = cycles();
    while (n < maxInstr) {
        if (pendingIrq && (fl & F_IF)) {
            int line = __builtin_ctz(pendingIrq);
            pendingIrq &= ~(1u << line);
            halted = false;
            interrupt((uint8_t)(8 + line));
        }
        if (halted || fault) break;
        if ((n & 63) == 0) {
            const uint8_t op = mem[lin(s[CS], ip)];
            const uint32_t t0 = cycles();
            step();
            opCyc[op] += cycles() - t0;
            ++opCnt[op];
        } else {
            step();
        }
        n++;
    }
    runCyc += (uint32_t)(cycles() - c0);
    steps += n;
    return n;
}

void IRAM_ATTR Cpu::modrm(M& m) {
    uint8_t b = f8();
    m.mod = b >> 6;
    m.reg = (b >> 3) & 7;
    m.rm = b & 7;
    if (m.mod == 3) return;
    uint16_t off = 0;
    int dseg = DS;
    switch (m.rm) {
        case 0: off = r[BX] + r[SI]; break;
        case 1: off = r[BX] + r[DI]; break;
        case 2: off = r[BP] + r[SI]; dseg = SS; break;
        case 3: off = r[BP] + r[DI]; dseg = SS; break;
        case 4: off = r[SI]; break;
        case 5: off = r[DI]; break;
        case 6:
            if (m.mod == 0) off = f16();
            else { off = r[BP]; dseg = SS; }
            break;
        default: off = r[BX]; break;
    }
    if (m.mod == 1) off += (int16_t)(int8_t)f8();
    else if (m.mod == 2) off += f16();
    m.seg = s[seg_ >= 0 ? seg_ : dseg];
    m.off = off;
}

uint32_t IRAM_ATTR Cpu::rdE(const M& m, int bits) {
    if (m.mod == 3) return bits == 8 ? r8(m.rm) : r[m.rm];
    return bits == 8 ? rd8(m.seg, m.off) : rd16(m.seg, m.off);
}

void IRAM_ATTR Cpu::wrE(const M& m, int bits, uint32_t v) {
    if (m.mod == 3) {
        if (bits == 8) r8(m.rm) = (uint8_t)v; else r[m.rm] = (uint16_t)v;
    } else if (bits == 8) wr8(m.seg, m.off, (uint8_t)v);
    else wr16(m.seg, m.off, (uint16_t)v);
}

void IRAM_ATTR Cpu::szp(uint32_t v, int bits) {
    v &= maskOf(bits);
    setFlag(F_ZF, v == 0);
    setFlag(F_SF, (v & signOf(bits)) != 0);
    setFlag(F_PF, __builtin_parity(v & 0xFF) == 0);
}

uint32_t IRAM_ATTR Cpu::alu(int op, uint32_t a, uint32_t b, int bits) {
    uint32_t m = maskOf(bits), sb = signOf(bits), res;
    uint32_t c = (fl & F_CF) ? 1 : 0;
    a &= m;
    b &= m;
    switch (op) {
        case 0: case 2: {
            uint32_t cc = op == 2 ? c : 0;
            uint32_t t = a + b + cc;
            res = t & m;
            setFlag(F_CF, t > m);
            setFlag(F_AF, ((a ^ b ^ res) & 0x10) != 0);
            setFlag(F_OF, ((~(a ^ b)) & (a ^ res) & sb) != 0);
            break;
        }
        case 3: case 5: case 7: {
            uint32_t cc = op == 3 ? c : 0;
            uint32_t t = a - b - cc;
            res = t & m;
            setFlag(F_CF, (t & ~m) != 0);
            setFlag(F_AF, ((a ^ b ^ res) & 0x10) != 0);
            setFlag(F_OF, (((a ^ b) & (a ^ res)) & sb) != 0);
            break;
        }
        case 1: res = a | b; fl &= ~(F_CF | F_OF | F_AF); break;
        case 4: res = a & b; fl &= ~(F_CF | F_OF | F_AF); break;
        default: res = a ^ b; fl &= ~(F_CF | F_OF | F_AF); break;
    }
    szp(res, bits);
    return res;
}

uint32_t IRAM_ATTR Cpu::shift(int op, uint32_t v, int cnt, int bits) {
    cnt &= 31;
    if (!cnt) return v;
    uint32_t m = maskOf(bits), sb = signOf(bits);
    v &= m;
    switch (op) {
        case 0: {
            uint32_t c = 0;
            for (int i = 0; i < cnt; i++) { c = (v & sb) ? 1 : 0; v = ((v << 1) | c) & m; }
            setFlag(F_CF, c);
            if (cnt == 1) setFlag(F_OF, (((v & sb) != 0) ^ (c != 0)));
            return v;
        }
        case 1: {
            uint32_t c = 0;
            for (int i = 0; i < cnt; i++) { c = v & 1; v = (v >> 1) | (c ? sb : 0); }
            setFlag(F_CF, c);
            if (cnt == 1) setFlag(F_OF, (((v & sb) != 0) ^ ((v & (sb >> 1)) != 0)));
            return v;
        }
        case 2: {
            uint32_t cf = (fl & F_CF) ? 1 : 0;
            for (int i = 0; i < cnt; i++) {
                uint32_t c = (v & sb) ? 1 : 0;
                v = ((v << 1) | cf) & m;
                cf = c;
            }
            setFlag(F_CF, cf);
            if (cnt == 1) setFlag(F_OF, (((v & sb) != 0) ^ (cf != 0)));
            return v;
        }
        case 3: {
            uint32_t cf = (fl & F_CF) ? 1 : 0;
            if (cnt == 1) setFlag(F_OF, (((v & sb) != 0) ^ (cf != 0)));
            for (int i = 0; i < cnt; i++) {
                uint32_t c = v & 1;
                v = (v >> 1) | (cf ? sb : 0);
                cf = c;
            }
            setFlag(F_CF, cf);
            return v;
        }
        case 4: case 6: {
            setFlag(F_CF, cnt <= bits ? ((v >> (bits - cnt)) & 1) != 0 : false);
            v = cnt >= bits ? 0 : (v << cnt) & m;
            if (cnt == 1) setFlag(F_OF, (((v & sb) != 0) ^ ((fl & F_CF) != 0)));
            szp(v, bits);
            return v;
        }
        case 5: {
            if (cnt == 1) setFlag(F_OF, (v & sb) != 0);
            setFlag(F_CF, cnt <= bits ? ((v >> (cnt - 1)) & 1) != 0 : false);
            v = cnt >= bits ? 0 : v >> cnt;
            szp(v, bits);
            return v;
        }
        default: {
            int32_t sv = sx(v, bits);
            setFlag(F_CF, cnt >= bits ? sv < 0 : ((sv >> (cnt - 1)) & 1) != 0);
            v = (uint32_t)(sv >> (cnt > 31 ? 31 : cnt)) & m;
            setFlag(F_OF, false);
            szp(v, bits);
            return v;
        }
    }
}

bool IRAM_ATTR Cpu::cond(int n) const {
    bool r;
    switch (n >> 1) {
        case 0: r = (fl & F_OF) != 0; break;
        case 1: r = (fl & F_CF) != 0; break;
        case 2: r = (fl & F_ZF) != 0; break;
        case 3: r = (fl & (F_CF | F_ZF)) != 0; break;
        case 4: r = (fl & F_SF) != 0; break;
        case 5: r = (fl & F_PF) != 0; break;
        case 6: r = ((fl & F_SF) != 0) != ((fl & F_OF) != 0); break;
        default: r = (fl & F_ZF) || (((fl & F_SF) != 0) != ((fl & F_OF) != 0)); break;
    }
    return (n & 1) ? !r : r;
}

uint32_t Cpu::in(uint16_t port, int bits) {
    uint32_t v = bus->in8(port);
    if (bits == 16) v |= (uint32_t)bus->in8(port + 1) << 8;
    return v;
}

void Cpu::out(uint16_t port, uint32_t v, int bits) {
    bus->out8(port, (uint8_t)v);
    if (bits == 16) bus->out8(port + 1, (uint8_t)(v >> 8));
}

void IRAM_ATTR Cpu::group3(int bits) {
    M m;
    modrm(m);
    uint32_t mk = maskOf(bits);
    uint32_t v = rdE(m, bits);
    switch (m.reg) {
        case 0: case 1: alu(4, v, bits == 8 ? f8() : f16(), bits); break;
        case 2: wrE(m, bits, ~v & mk); break;
        case 3: wrE(m, bits, alu(5, 0, v, bits)); break;
        case 4: {
            if (bits == 8) {
                uint32_t p = (uint32_t)r8(0) * v;
                r[AX] = (uint16_t)p;
                setFlag(F_CF | F_OF, (p >> 8) != 0);
            } else {
                uint32_t p = (uint32_t)r[AX] * v;
                r[AX] = (uint16_t)p;
                r[DX] = (uint16_t)(p >> 16);
                setFlag(F_CF | F_OF, (p >> 16) != 0);
            }
            break;
        }
        case 5: {
            if (bits == 8) {
                int32_t p = (int32_t)(int8_t)r8(0) * sx(v, 8);
                r[AX] = (uint16_t)p;
                setFlag(F_CF | F_OF, p != (int8_t)p);
            } else {
                int32_t p = (int32_t)(int16_t)r[AX] * sx(v, 16);
                r[AX] = (uint16_t)p;
                r[DX] = (uint16_t)((uint32_t)p >> 16);
                setFlag(F_CF | F_OF, p != (int16_t)p);
            }
            break;
        }
        case 6: {
            if (v == 0) { divError(); break; }
            if (bits == 8) {
                uint32_t q = r[AX] / v, rem = r[AX] % v;
                if (q > 0xFF) { divError(); break; }
                r8(0) = (uint8_t)q;
                r8(4) = (uint8_t)rem;
            } else {
                uint32_t n = ((uint32_t)r[DX] << 16) | r[AX];
                uint32_t q = n / v, rem = n % v;
                if (q > 0xFFFF) { divError(); break; }
                r[AX] = (uint16_t)q;
                r[DX] = (uint16_t)rem;
            }
            break;
        }
        default: {
            int32_t d = sx(v, bits);
            if (d == 0) { divError(); break; }
            if (bits == 8) {
                int32_t n = (int16_t)r[AX];
                int32_t q = n / d, rem = n % d;
                if (q > 127 || q < -128) { divError(); break; }
                r8(0) = (uint8_t)q;
                r8(4) = (uint8_t)rem;
            } else {
                int64_t n = (int32_t)(((uint32_t)r[DX] << 16) | r[AX]);
                int64_t q = n / d, rem = n % d;
                if (q > 32767 || q < -32768) { divError(); break; }
                r[AX] = (uint16_t)q;
                r[DX] = (uint16_t)rem;
            }
            break;
        }
    }
}

void IRAM_ATTR Cpu::strop(uint8_t op) {
    int bits = (op & 1) ? 16 : 8;
    int stp = (fl & F_DF) ? -(bits / 8) : (bits / 8);
    uint16_t src = s[seg_ >= 0 ? seg_ : DS];
    bool isCmp = op == 0xA6 || op == 0xA7 || op == 0xAE || op == 0xAF;
    auto rd = [&](uint16_t sg, uint16_t off) -> uint32_t { return bits == 8 ? rd8(sg, off) : rd16(sg, off); };
    auto wr = [&](uint16_t sg, uint16_t off, uint32_t v) { if (bits == 8) wr8(sg, off, (uint8_t)v); else wr16(sg, off, (uint16_t)v); };
    do {
        if (rep_ && r[CX] == 0) break;
        switch (op) {
            case 0xA4: case 0xA5: wr(s[ES], r[DI], rd(src, r[SI])); r[SI] += stp; r[DI] += stp; break;
            case 0xA6: case 0xA7: alu(7, rd(src, r[SI]), rd(s[ES], r[DI]), bits); r[SI] += stp; r[DI] += stp; break;
            case 0xAA: case 0xAB: wr(s[ES], r[DI], r[AX]); r[DI] += stp; break;
            case 0xAC: case 0xAD:
                if (bits == 8) r8(0) = (uint8_t)rd(src, r[SI]); else r[AX] = (uint16_t)rd(src, r[SI]);
                r[SI] += stp;
                break;
            case 0xAE: case 0xAF: alu(7, r[AX], rd(s[ES], r[DI]), bits); r[DI] += stp; break;
            case 0x6C: case 0x6D: wr(s[ES], r[DI], in(r[DX], bits)); r[DI] += stp; break;
            default: out(r[DX], rd(src, r[SI]), bits); r[SI] += stp; break;
        }
        if (rep_) {
            ++repOps;
            r[CX]--;
            if (isCmp) {
                if (rep_ == 1 && !(fl & F_ZF)) break;
                if (rep_ == 2 && (fl & F_ZF)) break;
            }
        }
    } while (rep_ && r[CX]);
}

int IRAM_ATTR Cpu::step() {
    seg_ = -1;
    rep_ = 0;
    uint16_t startIp = ip;
    uint8_t op;
    for (;;) {
        op = f8();
        if (op == 0x26) seg_ = ES;
        else if (op == 0x2E) seg_ = CS;
        else if (op == 0x36) seg_ = SS;
        else if (op == 0x3E) seg_ = DS;
        else if (op == 0xF0) {}
        else if (op == 0xF2) rep_ = 2;
        else if (op == 0xF3) rep_ = 1;
        else break;
    }
    M m;

    if (op < 0x40 && (op & 7) < 6) {
        int a = (op >> 3) & 7;
        switch (op & 7) {
            case 0: modrm(m); { uint32_t x = alu(a, rdE(m, 8), r8(m.reg), 8); if (a != 7) wrE(m, 8, x); } break;
            case 1: modrm(m); { uint32_t x = alu(a, rdE(m, 16), r[m.reg], 16); if (a != 7) wrE(m, 16, x); } break;
            case 2: modrm(m); { uint32_t x = alu(a, r8(m.reg), rdE(m, 8), 8); if (a != 7) r8(m.reg) = (uint8_t)x; } break;
            case 3: modrm(m); { uint32_t x = alu(a, r[m.reg], rdE(m, 16), 16); if (a != 7) r[m.reg] = (uint16_t)x; } break;
            case 4: { uint32_t x = alu(a, r8(0), f8(), 8); if (a != 7) r8(0) = (uint8_t)x; } break;
            default: { uint32_t x = alu(a, r[AX], f16(), 16); if (a != 7) r[AX] = (uint16_t)x; } break;
        }
        return 1;
    }

    switch (op) {
        case 0x06: push(s[ES]); break;
        case 0x0E: push(s[CS]); break;
        case 0x16: push(s[SS]); break;
        case 0x1E: push(s[DS]); break;
        case 0x07: s[ES] = pop(); break;
        case 0x17: s[SS] = pop(); break;
        case 0x1F: s[DS] = pop(); break;
        case 0x27: {
            uint8_t old = r8(0); bool ocf = fl & F_CF; fl &= ~F_CF;
            if ((old & 0xF) > 9 || (fl & F_AF)) { uint32_t t = old + 6; r8(0) = (uint8_t)t; setFlag(F_CF, ocf || t > 0xFF); fl |= F_AF; }
            else fl &= ~F_AF;
            if (old > 0x99 || ocf) { r8(0) += 0x60; fl |= F_CF; } else fl &= ~F_CF;
            szp(r8(0), 8);
            break;
        }
        case 0x2F: {
            uint8_t old = r8(0); bool ocf = fl & F_CF; fl &= ~F_CF;
            if ((old & 0xF) > 9 || (fl & F_AF)) { r8(0) = (uint8_t)(old - 6); setFlag(F_CF, ocf || old < 6); fl |= F_AF; }
            else fl &= ~F_AF;
            if (old > 0x99 || ocf) { r8(0) -= 0x60; fl |= F_CF; }
            szp(r8(0), 8);
            break;
        }
        case 0x37:
            if ((r8(0) & 0xF) > 9 || (fl & F_AF)) { r[AX] += 0x106; fl |= F_AF | F_CF; } else fl &= ~(F_AF | F_CF);
            r8(0) &= 0xF;
            break;
        case 0x3F:
            if ((r8(0) & 0xF) > 9 || (fl & F_AF)) { r[AX] -= 6; r8(4) -= 1; fl |= F_AF | F_CF; } else fl &= ~(F_AF | F_CF);
            r8(0) &= 0xF;
            break;
        case 0x40: case 0x41: case 0x42: case 0x43: case 0x44: case 0x45: case 0x46: case 0x47: {
            bool cf = fl & F_CF;
            r[op & 7] = (uint16_t)alu(0, r[op & 7], 1, 16);
            setFlag(F_CF, cf);
            break;
        }
        case 0x48: case 0x49: case 0x4A: case 0x4B: case 0x4C: case 0x4D: case 0x4E: case 0x4F: {
            bool cf = fl & F_CF;
            r[op & 7] = (uint16_t)alu(5, r[op & 7], 1, 16);
            setFlag(F_CF, cf);
            break;
        }
        case 0x50: case 0x51: case 0x52: case 0x53: case 0x55: case 0x56: case 0x57: push(r[op & 7]); break;
        case 0x54: push(r[SP] - 2); break;  // 286+ pushes the decremented SP
        case 0x58: case 0x59: case 0x5A: case 0x5B: case 0x5D: case 0x5E: case 0x5F: r[op & 7] = pop(); break;
        case 0x5C: r[SP] = pop(); break;
        case 0x60: {
            uint16_t t = r[SP];
            push(r[AX]); push(r[CX]); push(r[DX]); push(r[BX]); push(t); push(r[BP]); push(r[SI]); push(r[DI]);
            break;
        }
        case 0x61:
            r[DI] = pop(); r[SI] = pop(); r[BP] = pop(); pop(); r[BX] = pop(); r[DX] = pop(); r[CX] = pop(); r[AX] = pop();
            break;
        case 0x62: modrm(m); break;
        case 0x68: push(f16()); break;
        case 0x6A: push((uint16_t)(int16_t)(int8_t)f8()); break;
        case 0x69: case 0x6B: {
            modrm(m);
            int32_t a = sx(rdE(m, 16), 16);
            int32_t b = op == 0x69 ? (int16_t)f16() : (int8_t)f8();
            int32_t p = a * b;
            r[m.reg] = (uint16_t)p;
            setFlag(F_CF | F_OF, p != (int16_t)p);
            break;
        }
        case 0x6C: case 0x6D: case 0x6E: case 0x6F: strop(op); break;
        case 0x70: case 0x71: case 0x72: case 0x73: case 0x74: case 0x75: case 0x76: case 0x77:
        case 0x78: case 0x79: case 0x7A: case 0x7B: case 0x7C: case 0x7D: case 0x7E: case 0x7F: {
            int8_t d = (int8_t)f8();
            if (cond(op & 15)) ip += d;
            break;
        }
        case 0x80: case 0x81: case 0x82: case 0x83: {
            int bits = (op & 1) ? 16 : 8;
            modrm(m);
            uint32_t a = rdE(m, bits);
            uint32_t b;
            if (op == 0x81) b = f16();
            else if (op == 0x83) b = (uint16_t)(int16_t)(int8_t)f8();
            else b = f8();
            uint32_t x = alu(m.reg, a, b, bits);
            if (m.reg != 7) wrE(m, bits, x);
            break;
        }
        case 0x84: modrm(m); alu(4, rdE(m, 8), r8(m.reg), 8); break;
        case 0x85: modrm(m); alu(4, rdE(m, 16), r[m.reg], 16); break;
        case 0x86: { modrm(m); uint32_t a = rdE(m, 8); wrE(m, 8, r8(m.reg)); r8(m.reg) = (uint8_t)a; break; }
        case 0x87: { modrm(m); uint32_t a = rdE(m, 16); wrE(m, 16, r[m.reg]); r[m.reg] = (uint16_t)a; break; }
        case 0x88: modrm(m); wrE(m, 8, r8(m.reg)); break;
        case 0x89: modrm(m); wrE(m, 16, r[m.reg]); break;
        case 0x8A: modrm(m); r8(m.reg) = (uint8_t)rdE(m, 8); break;
        case 0x8B: modrm(m); r[m.reg] = (uint16_t)rdE(m, 16); break;
        case 0x8C: modrm(m); wrE(m, 16, s[m.reg & 3]); break;
        case 0x8D: modrm(m); r[m.reg] = m.off; break;
        case 0x8E: modrm(m); s[m.reg & 3] = (uint16_t)rdE(m, 16); break;
        case 0x8F: { uint16_t v = pop(); modrm(m); wrE(m, 16, v); break; }
        case 0x90: break;
        case 0x91: case 0x92: case 0x93: case 0x94: case 0x95: case 0x96: case 0x97: {
            uint16_t t = r[AX]; r[AX] = r[op & 7]; r[op & 7] = t; break;
        }
        case 0x98: r[AX] = (uint16_t)(int16_t)(int8_t)r8(0); break;
        case 0x99: r[DX] = (r[AX] & 0x8000) ? 0xFFFF : 0; break;
        case 0x9A: {
            uint16_t o = f16(), sg = f16();
            push(s[CS]); push(ip);
            ip = o; s[CS] = sg;
            break;
        }
        case 0x9B: break;
        case 0x9C: push(fl); break;
        case 0x9D: fl = (pop() & 0x0FD5) | 0x0002; break;
        case 0x9E: fl = (fl & 0xFF00) | (r8(4) & 0xD5) | 0x02; break;
        case 0x9F: r8(4) = (uint8_t)(fl | 0x02); break;
        case 0xA0: { uint16_t o = f16(); r8(0) = rd8(s[seg_ >= 0 ? seg_ : DS], o); break; }
        case 0xA1: { uint16_t o = f16(); r[AX] = rd16(s[seg_ >= 0 ? seg_ : DS], o); break; }
        case 0xA2: { uint16_t o = f16(); wr8(s[seg_ >= 0 ? seg_ : DS], o, r8(0)); break; }
        case 0xA3: { uint16_t o = f16(); wr16(s[seg_ >= 0 ? seg_ : DS], o, r[AX]); break; }
        case 0xA4: case 0xA5: case 0xA6: case 0xA7: case 0xAA: case 0xAB: case 0xAC: case 0xAD: case 0xAE: case 0xAF:
            strop(op);
            break;
        case 0xA8: alu(4, r8(0), f8(), 8); break;
        case 0xA9: alu(4, r[AX], f16(), 16); break;
        case 0xB0: case 0xB1: case 0xB2: case 0xB3: case 0xB4: case 0xB5: case 0xB6: case 0xB7: r8(op & 7) = f8(); break;
        case 0xB8: case 0xB9: case 0xBA: case 0xBB: case 0xBC: case 0xBD: case 0xBE: case 0xBF: r[op & 7] = f16(); break;
        case 0xC0: case 0xC1: {
            int bits = (op & 1) ? 16 : 8;
            modrm(m);
            uint32_t v = rdE(m, bits);
            wrE(m, bits, shift(m.reg, v, f8(), bits));
            break;
        }
        case 0xC2: { uint16_t n = f16(); ip = pop(); r[SP] += n; break; }
        case 0xC3: ip = pop(); break;
        case 0xC4: case 0xC5: {
            modrm(m);
            r[m.reg] = rd16(m.seg, m.off);
            s[op == 0xC4 ? ES : DS] = rd16(m.seg, (uint16_t)(m.off + 2));
            break;
        }
        case 0xC6: modrm(m); wrE(m, 8, f8()); break;
        case 0xC7: modrm(m); wrE(m, 16, f16()); break;
        case 0xC8: {
            uint16_t size = f16();
            int level = f8() & 31;
            push(r[BP]);
            uint16_t fp = r[SP];
            for (int i = 1; i < level; i++) { r[BP] -= 2; push(rd16(s[SS], r[BP])); }
            if (level > 0) push(fp);
            r[BP] = fp;
            r[SP] -= size;
            break;
        }
        case 0xC9: r[SP] = r[BP]; r[BP] = pop(); break;
        case 0xCA: { uint16_t n = f16(); ip = pop(); s[CS] = pop(); r[SP] += n; break; }
        case 0xCB: ip = pop(); s[CS] = pop(); break;
        case 0xCC: interrupt(3); break;
        case 0xCD: { uint8_t n = f8(); interrupt(n); break; }
        case 0xCE: if (fl & F_OF) interrupt(4); break;
        case 0xCF: ip = pop(); s[CS] = pop(); fl = (pop() & 0x0FD5) | 0x0002; break;
        case 0xD0: case 0xD1: {
            int bits = (op & 1) ? 16 : 8;
            modrm(m);
            wrE(m, bits, shift(m.reg, rdE(m, bits), 1, bits));
            break;
        }
        case 0xD2: case 0xD3: {
            int bits = (op & 1) ? 16 : 8;
            modrm(m);
            wrE(m, bits, shift(m.reg, rdE(m, bits), r8(1), bits));
            break;
        }
        case 0xD4: {
            uint8_t b = f8();
            if (!b) { divError(); break; }
            uint8_t al = r8(0);
            r8(4) = al / b; r8(0) = al % b;
            szp(r8(0), 8);
            break;
        }
        case 0xD5: {
            uint8_t b = f8();
            r8(0) = (uint8_t)(r8(4) * b + r8(0)); r8(4) = 0;
            szp(r8(0), 8);
            break;
        }
        case 0xD6: r8(0) = (fl & F_CF) ? 0xFF : 0; break;
        case 0xD7: r8(0) = rd8(s[seg_ >= 0 ? seg_ : DS], (uint16_t)(r[BX] + r8(0))); break;
        case 0xD8: case 0xD9: case 0xDA: case 0xDB: case 0xDC: case 0xDD: case 0xDE: case 0xDF: modrm(m); break;
        case 0xE0: { int8_t d = (int8_t)f8(); if (--r[CX] && !(fl & F_ZF)) ip += d; break; }
        case 0xE1: { int8_t d = (int8_t)f8(); if (--r[CX] && (fl & F_ZF)) ip += d; break; }
        case 0xE2: { int8_t d = (int8_t)f8(); if (--r[CX]) ip += d; break; }
        case 0xE3: { int8_t d = (int8_t)f8(); if (!r[CX]) ip += d; break; }
        case 0xE4: { uint8_t p = f8(); r8(0) = (uint8_t)in(p, 8); break; }
        case 0xE5: { uint8_t p = f8(); r[AX] = (uint16_t)in(p, 16); break; }
        case 0xE6: { uint8_t p = f8(); out(p, r8(0), 8); break; }
        case 0xE7: { uint8_t p = f8(); out(p, r[AX], 16); break; }
        case 0xE8: { int16_t d = (int16_t)f16(); push(ip); ip += d; break; }
        case 0xE9: { int16_t d = (int16_t)f16(); ip += d; break; }
        case 0xEA: { uint16_t o = f16(), sg = f16(); ip = o; s[CS] = sg; break; }
        case 0xEB: { int8_t d = (int8_t)f8(); ip += d; break; }
        case 0xEC: r8(0) = (uint8_t)in(r[DX], 8); break;
        case 0xED: r[AX] = (uint16_t)in(r[DX], 16); break;
        case 0xEE: out(r[DX], r8(0), 8); break;
        case 0xEF: out(r[DX], r[AX], 16); break;
        case 0xF1: bus->hle(*this, f8()); break;
        case 0xF4: halted = true; break;
        case 0xF5: fl ^= F_CF; break;
        case 0xF6: group3(8); break;
        case 0xF7: group3(16); break;
        case 0xF8: fl &= ~F_CF; break;
        case 0xF9: fl |= F_CF; break;
        case 0xFA: fl &= ~F_IF; break;
        case 0xFB: fl |= F_IF; break;
        case 0xFC: fl &= ~F_DF; break;
        case 0xFD: fl |= F_DF; break;
        case 0xFE: {
            modrm(m);
            if (m.reg > 1) { fault = true; faultOp = op; faultAt = lin(s[CS], startIp); ip = startIp; break; }
            bool cf = fl & F_CF;
            wrE(m, 8, alu(m.reg ? 5 : 0, rdE(m, 8), 1, 8));
            setFlag(F_CF, cf);
            break;
        }
        case 0xFF: {
            modrm(m);
            switch (m.reg) {
                case 0: case 1: {
                    bool cf = fl & F_CF;
                    wrE(m, 16, alu(m.reg ? 5 : 0, rdE(m, 16), 1, 16));
                    setFlag(F_CF, cf);
                    break;
                }
                case 2: { uint16_t t = (uint16_t)rdE(m, 16); push(ip); ip = t; break; }
                case 3: {
                    uint16_t o = rd16(m.seg, m.off), sg = rd16(m.seg, (uint16_t)(m.off + 2));
                    push(s[CS]); push(ip); ip = o; s[CS] = sg;
                    break;
                }
                case 4: ip = (uint16_t)rdE(m, 16); break;
                case 5: {
                    uint16_t o = rd16(m.seg, m.off), sg = rd16(m.seg, (uint16_t)(m.off + 2));
                    ip = o; s[CS] = sg;
                    break;
                }
                case 6: push((uint16_t)rdE(m, 16)); break;
                default: fault = true; faultOp = op; faultAt = lin(s[CS], startIp); ip = startIp; break;
            }
            break;
        }
        default:
            fault = true;
            faultOp = op;
            faultAt = lin(s[CS], startIp);
            ip = startIp;
            break;
    }
    return 1;
}

}  // namespace otr_x86
