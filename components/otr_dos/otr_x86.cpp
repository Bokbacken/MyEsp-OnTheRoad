#include "otr_x86.h"

#include <cstring>

namespace otr_x86 {

static inline uint32_t cycles() { return cpuCycles(); }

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

void Cpu::interrupt(uint8_t n) {
    push(fl);
    push(s[CS]);
    push(ip);
    fl &= ~(F_IF | F_TF);
    ip = rd16(0, (uint16_t)(n * 4));
    s[CS] = rd16(0, (uint16_t)(n * 4 + 2));
}

void Cpu::divError() { interrupt(0); }

int Cpu::run(int maxInstr) {
    int n = 0;
    const uint32_t c0 = cycles();
    while (n < maxInstr) {
        if (pendingIrq && (fl & F_IF)) {
            int line = __builtin_ctz(pendingIrq);
            pendingIrq &= ~(1u << line);
            if (line == 1) ++irq1Delivered;
            halted = false;
            interrupt((uint8_t)(8 + line));
        }
        if (halted || fault) break;
        if (fast) { n += fastRun(maxInstr - n); continue; }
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

void Cpu::modrm(M& m) {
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

uint32_t Cpu::rdE(const M& m, int bits) {
    if (m.mod == 3) return bits == 8 ? r8(m.rm) : r[m.rm];
    return bits == 8 ? rd8(m.seg, m.off) : rd16(m.seg, m.off);
}

void Cpu::wrE(const M& m, int bits, uint32_t v) {
    if (m.mod == 3) {
        if (bits == 8) r8(m.rm) = (uint8_t)v; else r[m.rm] = (uint16_t)v;
    } else if (bits == 8) wr8(m.seg, m.off, (uint8_t)v);
    else wr16(m.seg, m.off, (uint16_t)v);
}

void Cpu::szp(uint32_t v, int bits) {
    v &= maskOf(bits);
    setFlag(F_ZF, v == 0);
    setFlag(F_SF, (v & signOf(bits)) != 0);
    setFlag(F_PF, __builtin_parity(v & 0xFF) == 0);
}

uint32_t Cpu::alu(int op, uint32_t a, uint32_t b, int bits) {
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

uint32_t Cpu::shift(int op, uint32_t v, int cnt, int bits) {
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

bool Cpu::cond(int n) const {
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
    ++ioOps;
    const uint32_t t0 = cycles();
    uint32_t v = bus->in8(port);
    if (bits == 16) v |= (uint32_t)bus->in8(port + 1) << 8;
    ioCyc += cycles() - t0;
    return v;
}

void Cpu::out(uint16_t port, uint32_t v, int bits) {
    ++ioOps;
    const uint32_t t0 = cycles();
    bus->out8(port, (uint8_t)v);
    if (bits == 16) bus->out8(port + 1, (uint8_t)(v >> 8));
    ioCyc += cycles() - t0;
}

void Cpu::group3(int bits) {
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

void Cpu::strop(uint8_t op) {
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
            case 0xA6: case 0xA7: { const uint32_t cs_ = rd(src, r[SI]); const uint32_t cd_ = rd(s[ES], r[DI]); alu(7, cs_, cd_, bits); } r[SI] += stp; r[DI] += stp; break;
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

int Cpu::step() {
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

// ---- Fast path -------------------------------------------------------------------------------------------
// Threaded interpreter in front of step(), after tiny386's "fast" path: the code is read through a host
// pointer into a window around CS:IP (no per-byte lin()), every handler dispatches the next instruction
// itself (computed goto, no prefix loop), operands are reached through direct host pointers, and the
// arithmetic flags are lazy (operands and result are kept, flags are only computed when read).
// Anything uncommon (string ops, INT, I/O, ADC/SBB, VGA memory, wrap-arounds, ...) hands the instruction to
// step() before any state has changed, so the behaviour is identical by construction. tests/test_x86_fast.cpp
// compares both paths on random code.

namespace {

enum : int { L_ADD = 0, L_SUB = 2, L_LOG = 4, L_INC = 6, L_DEC = 8, L_NONE = 99 };
constexpr uint16_t kLazyMask = F_CF | F_PF | F_AF | F_ZF | F_SF | F_OF;

inline uint16_t calcFl(int op, uint32_t a, uint32_t b, uint32_t r, uint32_t cf) {
    const uint32_t sb = (op & 1) ? 0x8000u : 0x80u;
    uint32_t f = 0;
    switch (op >> 1) {
        case 0: case 3:
            if (op >> 1 == 0 ? r < a : cf) f |= F_CF;
            if (~(a ^ b) & (a ^ r) & sb) f |= F_OF;
            if ((a ^ b ^ r) & 0x10) f |= F_AF;
            break;
        case 1: case 4:
            if (op >> 1 == 1 ? a < b : cf) f |= F_CF;
            if ((a ^ b) & (a ^ r) & sb) f |= F_OF;
            if ((a ^ b ^ r) & 0x10) f |= F_AF;
            break;
        default: break;
    }
    if (r == 0) f |= F_ZF;
    if (r & sb) f |= F_SF;
    if (!__builtin_parity(r & 0xFF)) f |= F_PF;
    return (uint16_t)f;
}

// Carry flag of a pending lazy operation without computing the other flags.
inline uint32_t lazyCf(int op, uint32_t a, uint32_t b, uint32_t r, uint32_t cf) {
    switch (op >> 1) {
        case 0: return r < a;
        case 1: return a < b;
        case 2: return 0;
        default: return cf;
    }
}

inline bool condBase(int n, uint32_t fl) {
    switch (n) {
        case 0: return (fl & F_OF) != 0;
        case 1: return (fl & F_CF) != 0;
        case 2: return (fl & F_ZF) != 0;
        case 3: return (fl & (F_CF | F_ZF)) != 0;
        case 4: return (fl & F_SF) != 0;
        case 5: return (fl & F_PF) != 0;
        case 6: return ((fl & F_SF) != 0) != ((fl & F_OF) != 0);
        default: return (fl & F_ZF) || (((fl & F_SF) != 0) != ((fl & F_OF) != 0));
    }
}

constexpr int lopBase(int k) { return k == 0 ? L_ADD : (k == 5 || k == 7) ? L_SUB : L_LOG; }

inline uint32_t aluRes(int k, uint32_t a, uint32_t b) {
    switch (k) {
        case 0: return a + b;
        case 1: return a | b;
        case 4: return a & b;
        case 5: case 7: return a - b;
        default: return a ^ b;
    }
}

// Offset of a 16-bit ModRM memory operand (mod != 3); consumes the displacement.
inline uint16_t ea16(const uint16_t* r, const uint8_t*& pc, uint8_t mb, int& dseg) {
    const unsigned mod = mb >> 6;
    uint16_t off;
    dseg = DS;
    switch (mb & 7) {
        case 0: off = (uint16_t)(r[BX] + r[SI]); break;
        case 1: off = (uint16_t)(r[BX] + r[DI]); break;
        case 2: off = (uint16_t)(r[BP] + r[SI]); dseg = SS; break;
        case 3: off = (uint16_t)(r[BP] + r[DI]); dseg = SS; break;
        case 4: off = r[SI]; break;
        case 5: off = r[DI]; break;
        case 6:
            if (mod == 0) { off = (uint16_t)(pc[0] | (pc[1] << 8)); pc += 2; }
            else { off = r[BP]; dseg = SS; }
            break;
        default: off = r[BX]; break;
    }
    if (mod == 1) off = (uint16_t)(off + (int16_t)(int8_t)*pc++);
    else if (mod == 2) { off = (uint16_t)(off + (pc[0] | (pc[1] << 8))); pc += 2; }
    return off;
}

}  // namespace

#define UNLIKELY(x) __builtin_expect(!!(x), 0)

namespace {
// Machine code of the hot loop in TIM.EXE (the unpacker at CS:1585 in the code-segment layout the game loads).
// Matched by its bytes, so it works wherever the segment is placed.
const uint8_t kNibbleLoop[] = {
    0xC4, 0x5E, 0xFA, 0x26, 0x8A, 0x07, 0x88, 0x46, 0xE8, 0xFF, 0x46, 0xFA, 0xB4, 0x00, 0xB1, 0x04,
    0xD3, 0xF8, 0x02, 0x46, 0xE9, 0x8B, 0x5E, 0xF0, 0x88, 0x07, 0xFF, 0x46, 0xF0, 0xFE, 0x4E, 0xFF,
    0x80, 0x7E, 0xFF, 0x00, 0x74, 0x13, 0x8A, 0x46, 0xE8, 0x24, 0x0F, 0x02, 0x46, 0xE9, 0x8B, 0x5E,
    0xF0, 0x88, 0x07, 0xFF, 0x46, 0xF0, 0xFE, 0x4E, 0xFF, 0x80, 0x7E, 0xFF, 0x00, 0x75, 0xC1};
constexpr int kNibbleLen = (int)sizeof(kNibbleLoop);
}  // namespace

// Runs the unpacker loop (see kNibbleLoop) until its byte counter [bp-1] reaches zero, touching memory in the
// same order as the instructions do. Returns the number of x86 instructions it stands for and leaves
// BX, AX, CL and ES as the last iteration did.
int Cpu::nibbleLoop() {
    const uint16_t bp = r[BP], ss = s[SS], ds = s[DS];
    uint8_t al = 0;
    uint16_t bx = 0;
    int n = 0;
    for (;;) {
        bx = rd16(ss, (uint16_t)(bp - 6));
        s[ES] = rd16(ss, (uint16_t)(bp - 4));
        al = rd8(s[ES], bx);
        wr8(ss, (uint16_t)(bp - 0x18), al);
        wr16(ss, (uint16_t)(bp - 6), (uint16_t)(rd16(ss, (uint16_t)(bp - 6)) + 1));
        al = (uint8_t)((al >> 4) + rd8(ss, (uint16_t)(bp - 0x17)));
        bx = rd16(ss, (uint16_t)(bp - 0x10));
        wr8(ds, bx, al);
        wr16(ss, (uint16_t)(bp - 0x10), (uint16_t)(rd16(ss, (uint16_t)(bp - 0x10)) + 1));
        wr8(ss, (uint16_t)(bp - 1), (uint8_t)(rd8(ss, (uint16_t)(bp - 1)) - 1));
        n += 14;
        if (rd8(ss, (uint16_t)(bp - 1)) != 0) {
            al = (uint8_t)((rd8(ss, (uint16_t)(bp - 0x18)) & 0x0F) + rd8(ss, (uint16_t)(bp - 0x17)));
            bx = rd16(ss, (uint16_t)(bp - 0x10));
            wr8(ds, bx, al);
            wr16(ss, (uint16_t)(bp - 0x10), (uint16_t)(rd16(ss, (uint16_t)(bp - 0x10)) + 1));
            wr8(ss, (uint16_t)(bp - 1), (uint8_t)(rd8(ss, (uint16_t)(bp - 1)) - 1));
            n += 7;
        }
        n += 2;
        if (rd8(ss, (uint16_t)(bp - 1)) == 0) break;
    }
    r8(0) = al;
    r8(4) = 0;
    r8(1) = 4;
    r[BX] = bx;
    return n;
}

int Cpu::fastRun(int maxInstr) {
    static const void* tab[256];
    static bool tabInit = false;
    uint8_t* const M = mem;
    int left = maxInstr;
    const uint8_t* pc = nullptr;
    const uint8_t* cbp = nullptr;    // host address of CS:0
    const uint8_t* wend = nullptr;   // instructions starting below this lie inside the code window
    const uint8_t* ins = nullptr;    // start of the current instruction (including prefixes)
    int sgo = -1;                    // segment override
    int rep = 0;                     // 0 none, 1 REP/REPE, 2 REPNE
    int lop = L_NONE;                // lazy flags: operation, operands, result, saved CF (INC/DEC)
    uint32_t la = 0, lb = 0, lr = 0, lcf = 0;
#if OTR_X86_PROFILE
    uint32_t popc = 256, ptime = cycles();   // opcode profile: previous opcode and the time it started
#define OPPROF() { const uint32_t tn = cycles(); fOpCyc[popc] += tn - ptime; ++fOpCnt[popc]; ptime = tn; popc = *pc; }
#else
#define OPPROF() ((void)0)
#endif

#define MAT() do { if (lop != L_NONE) { fl = (uint16_t)((fl & ~kLazyMask) | calcFl(lop, la, lb, lr, lcf)); lop = L_NONE; } } while (0)
#define CURCF() (lop == L_NONE ? (uint32_t)((fl & F_CF) != 0) : lazyCf(lop, la, lb, lr, lcf))
#define NEXT() do { \
        if (UNLIKELY(--left <= 0)) goto out; \
        if (UNLIKELY(pendingIrq && (fl & F_IF))) goto out; \
        if (UNLIKELY(pc >= wend)) goto refill; \
        OPPROF(); \
        ins = pc; sgo = -1; rep = 0; goto *tab[*pc++]; \
    } while (0)
#define FETCH16() (pc += 2, (uint32_t)(pc[-2] | (pc[-1] << 8)))
#define SETL(k, w, x, y, res) do { lop = lopBase(k) + (w); la = (x); lb = (y); lr = (res); } while (0)
#define GETRM(W) \
    const uint8_t mb = *pc++; const unsigned mreg = (mb >> 3) & 7; (void)mreg; uint8_t* mp = nullptr; uint16_t moff = 0; uint32_t mv = 0; (void)moff; \
    if ((mb >> 6) != 3) { \
        int dsg; const uint16_t off = ea16(r, pc, mb, dsg); moff = off; \
        const uint32_t a = ((((uint32_t)s[sgo >= 0 ? sgo : dsg]) << 4) + off) & 0xFFFFF; \
        if (UNLIKELY(vgaPlanar) && a - 0xA0000u < 0x20000u) { if ((W) && a - 0xA0000u >= 0x1FFFFu) goto bail; mv = a; } \
        else if ((W) && a == 0xFFFFF) goto bail; \
        mp = M + a; \
    }
// Planar VGA operands go through the bus (mv = linear address), everything else touches memory directly.
#define RM_RD8() (mp ? (UNLIKELY(mv) ? (uint32_t)bus->vgaRd(mv) : (uint32_t)*mp) : (uint32_t)r8(mb & 7))
#define RM_RD16() (mp ? (UNLIKELY(mv) ? (uint32_t)(bus->vgaRd(mv) | (bus->vgaRd(mv + 1) << 8)) : (uint32_t)(mp[0] | (mp[1] << 8))) : (uint32_t)r[mb & 7])
#define RM_WR8(v) do { if (mp) { if (UNLIKELY(mv)) bus->vgaWr(mv, (uint8_t)(v)); else *mp = (uint8_t)(v); } else r8(mb & 7) = (uint8_t)(v); } while (0)
#define RM_WR16(v) do { if (mp) { if (UNLIKELY(mv)) { bus->vgaWr(mv, (uint8_t)(v)); bus->vgaWr(mv + 1, (uint8_t)((v) >> 8)); } else { mp[0] = (uint8_t)(v); mp[1] = (uint8_t)((v) >> 8); } } else r[mb & 7] = (uint16_t)(v); } while (0)
#define STK(a, sp) \
    const uint32_t a = ((((uint32_t)s[SS]) << 4) + (sp)) & 0xFFFFF; \
    if (UNLIKELY(vgaPlanar) && a - 0xA0000u < 0x20000u) goto bail; \
    if (a == 0xFFFFF) goto bail;
#define PUSH16(val) do { \
        const uint16_t pv_ = (uint16_t)(val); const uint16_t nsp_ = (uint16_t)(r[SP] - 2); \
        STK(pa_, nsp_) M[pa_] = (uint8_t)pv_; M[pa_ + 1] = (uint8_t)(pv_ >> 8); r[SP] = nsp_; \
    } while (0)
#define POP16(var) uint16_t var; { STK(pa_, r[SP]) var = (uint16_t)(M[pa_] | (M[pa_ + 1] << 8)); r[SP] = (uint16_t)(r[SP] + 2); }
#define IPNOW() ((uint16_t)(pc - cbp))
#define JABS(t) do { pc = cbp + (uint16_t)(t); } while (0)
#define JREL(d) do { pc = cbp + (uint16_t)((uint32_t)(pc - cbp) + (uint32_t)(int32_t)(d)); } while (0)
#define ADDR(a, sg, off, W) \
    const uint32_t a = ((((uint32_t)s[sg]) << 4) + (uint16_t)(off)) & 0xFFFFF; \
    if (UNLIKELY(vgaPlanar) && a - 0xA0000u < 0x20000u) goto bail; \
    if ((W) && a == 0xFFFFF) goto bail;

#define ALU_HANDLERS(K) \
    L_alu_##K##_0: { GETRM(0) const uint32_t x = RM_RD8(), y = r8(mreg); const uint32_t res = aluRes(K, x, y) & 0xFF; \
        SETL(K, 0, x, y, res); if ((K) != 7) RM_WR8(res); NEXT(); } \
    L_alu_##K##_1: { GETRM(1) const uint32_t x = RM_RD16(), y = r[mreg]; const uint32_t res = aluRes(K, x, y) & 0xFFFF; \
        SETL(K, 1, x, y, res); if ((K) != 7) RM_WR16(res); NEXT(); } \
    L_alu_##K##_2: { GETRM(0) const uint32_t x = r8(mreg), y = RM_RD8(); const uint32_t res = aluRes(K, x, y) & 0xFF; \
        SETL(K, 0, x, y, res); if ((K) != 7) r8(mreg) = (uint8_t)res; NEXT(); } \
    L_alu_##K##_3: { GETRM(1) const uint32_t x = r[mreg], y = RM_RD16(); const uint32_t res = aluRes(K, x, y) & 0xFFFF; \
        SETL(K, 1, x, y, res); if ((K) != 7) r[mreg] = (uint16_t)res; NEXT(); } \
    L_alu_##K##_4: { const uint32_t x = r8(0), y = *pc++; const uint32_t res = aluRes(K, x, y) & 0xFF; \
        SETL(K, 0, x, y, res); if ((K) != 7) r8(0) = (uint8_t)res; NEXT(); } \
    L_alu_##K##_5: { const uint32_t x = r[AX], y = FETCH16(); const uint32_t res = aluRes(K, x, y) & 0xFFFF; \
        SETL(K, 1, x, y, res); if ((K) != 7) r[AX] = (uint16_t)res; NEXT(); }
#define ALUC_HANDLERS(K) \
    L_alu_##K##_0: { GETRM(0) MAT(); const uint32_t res = alu(K, RM_RD8(), r8(mreg), 8); RM_WR8(res); NEXT(); } \
    L_alu_##K##_1: { GETRM(1) MAT(); const uint32_t res = alu(K, RM_RD16(), r[mreg], 16); RM_WR16(res); NEXT(); } \
    L_alu_##K##_2: { GETRM(0) MAT(); const uint32_t res = alu(K, r8(mreg), RM_RD8(), 8); r8(mreg) = (uint8_t)res; NEXT(); } \
    L_alu_##K##_3: { GETRM(1) MAT(); const uint32_t res = alu(K, r[mreg], RM_RD16(), 16); r[mreg] = (uint16_t)res; NEXT(); } \
    L_alu_##K##_4: { MAT(); const uint32_t y = *pc++; const uint32_t res = alu(K, r8(0), y, 8); r8(0) = (uint8_t)res; NEXT(); } \
    L_alu_##K##_5: { MAT(); const uint32_t y = FETCH16(); const uint32_t res = alu(K, r[AX], y, 16); r[AX] = (uint16_t)res; NEXT(); }
#define SET_ALU(K) tab[(K) * 8 + 0] = &&L_alu_##K##_0; tab[(K) * 8 + 1] = &&L_alu_##K##_1; tab[(K) * 8 + 2] = &&L_alu_##K##_2; \
    tab[(K) * 8 + 3] = &&L_alu_##K##_3; tab[(K) * 8 + 4] = &&L_alu_##K##_4; tab[(K) * 8 + 5] = &&L_alu_##K##_5;

    if (!tabInit) {
        for (int i = 0; i < 256; i++) tab[i] = &&L_bail;
        SET_ALU(0) SET_ALU(1) SET_ALU(4) SET_ALU(5) SET_ALU(6) SET_ALU(7) SET_ALU(2) SET_ALU(3)
        tab[0x26] = tab[0x2E] = tab[0x36] = tab[0x3E] = &&L_prefix;
        for (int i = 0; i < 8; i++) {
            tab[0x40 + i] = &&L_inc16; tab[0x48 + i] = &&L_dec16;
            tab[0x50 + i] = &&L_push_r; tab[0x58 + i] = &&L_pop_r;
            tab[0xB0 + i] = &&L_mov_r8_imm; tab[0xB8 + i] = &&L_mov_r16_imm;
            if (i) tab[0x90 + i] = &&L_xchg_ax;
        }
        tab[0x54] = &&L_bail; tab[0x5C] = &&L_bail;
        for (int i = 0; i < 16; i++) tab[0x70 + i] = &&L_jcc;
        tab[0x06] = tab[0x0E] = tab[0x16] = tab[0x1E] = &&L_push_s;
        tab[0x07] = tab[0x17] = tab[0x1F] = &&L_pop_s;
        tab[0x80] = tab[0x82] = &&L_grp1_8; tab[0x81] = &&L_grp1_16; tab[0x83] = &&L_grp1_s8;
        tab[0x84] = &&L_test8; tab[0x85] = &&L_test16;
        tab[0x88] = &&L_mov_rm8_r; tab[0x89] = &&L_mov_rm16_r; tab[0x8A] = &&L_mov_r_rm8; tab[0x8B] = &&L_mov_r_rm16;
        tab[0x8C] = &&L_mov_rm_s; tab[0x8D] = &&L_lea; tab[0x8E] = &&L_mov_s_rm;
        tab[0x90] = &&L_nop; tab[0x98] = &&L_cbw; tab[0x99] = &&L_cwd;
        tab[0xA0] = &&L_mov_al_m; tab[0xA1] = &&L_mov_ax_m; tab[0xA2] = &&L_mov_m_al; tab[0xA3] = &&L_mov_m_ax;
        tab[0xA8] = &&L_test_al; tab[0xA9] = &&L_test_ax;
        tab[0xC0] = tab[0xD0] = tab[0xD2] = &&L_shift8; tab[0xC1] = tab[0xD1] = tab[0xD3] = &&L_shift16;
        tab[0xC2] = &&L_ret_n; tab[0xC3] = &&L_ret;
        tab[0xC6] = &&L_mov_rm8_imm; tab[0xC7] = &&L_mov_rm16_imm;
        tab[0xE2] = &&L_loop; tab[0xE3] = &&L_jcxz;
        tab[0xE8] = &&L_call; tab[0xE9] = &&L_jmp; tab[0xEB] = &&L_jmp_s;
        tab[0xF5] = &&L_cmc; tab[0xF8] = &&L_clc; tab[0xF9] = &&L_stc;
        tab[0xFA] = &&L_cli; tab[0xFB] = &&L_sti; tab[0xFC] = &&L_cld; tab[0xFD] = &&L_std;
        tab[0xFE] = &&L_grp_fe; tab[0xFF] = &&L_grp_ff;
        tab[0xF0] = &&L_lock; tab[0xF2] = tab[0xF3] = &&L_rep;
        tab[0xA4] = tab[0xA5] = tab[0xA6] = tab[0xA7] = tab[0xAA] = tab[0xAB] = tab[0xAC] = tab[0xAD] = tab[0xAE] = tab[0xAF] = &&L_str;
        tab[0xE4] = &&L_in_i8; tab[0xE5] = &&L_in_i16; tab[0xE6] = &&L_out_i8; tab[0xE7] = &&L_out_i16;
        tab[0xEC] = &&L_in_dx8; tab[0xED] = &&L_in_dx16; tab[0xEE] = &&L_out_dx8; tab[0xEF] = &&L_out_dx16;
        tab[0xF1] = &&L_hle; tab[0xCD] = &&L_int; tab[0xCC] = &&L_int3; tab[0xCE] = &&L_into; tab[0xCF] = &&L_iret;
        tab[0xCA] = &&L_retf_n; tab[0xCB] = &&L_retf; tab[0x9A] = &&L_callf; tab[0xEA] = &&L_jmpf; tab[0xF4] = &&L_hlt;
        tab[0x9C] = &&L_pushf; tab[0x9D] = &&L_popf; tab[0x9E] = &&L_sahf; tab[0x9F] = &&L_lahf;
        tab[0xC4] = tab[0xC5] = &&L_les; tab[0xF6] = &&L_grp3_8; tab[0xF7] = &&L_grp3_16;
        tab[0x68] = &&L_push_i16; tab[0x6A] = &&L_push_i8; tab[0xC9] = &&L_leave; tab[0x8F] = &&L_pop_rm;
        tab[0x86] = &&L_xchg8; tab[0x87] = &&L_xchg16; tab[0xD7] = &&L_xlat; tab[0xE0] = &&L_loopne; tab[0xE1] = &&L_loope;
        tab[0x69] = tab[0x6B] = &&L_imul_i; tab[0xC8] = &&L_enter;
        tabInit = true;    }

reload:
    {
        const uint32_t cb = (uint32_t)s[CS] << 4;
        uint32_t cap;
        if (cb < 0xA0000u) cap = 0xA0000u;
        else if (cb >= 0xC0000u) cap = 0x100000u;
        else goto slowstep;
        uint32_t segEnd = cb + 0x10000u;
        if (segEnd > cap) segEnd = cap;
        if (cb + ip + 15u >= segEnd) goto slowstep;
        cbp = M + cb;
        wend = M + segEnd - 15;
        pc = cbp + ip;
    }
    ins = pc; sgo = -1; rep = 0;
    goto *tab[*pc++];

    ALU_HANDLERS(0) ALU_HANDLERS(1) ALU_HANDLERS(4) ALU_HANDLERS(5) ALU_HANDLERS(6) ALU_HANDLERS(7)
    ALUC_HANDLERS(2) ALUC_HANDLERS(3)

L_prefix:
    sgo = (pc[-1] >> 3) & 3;
    if (UNLIKELY(pc >= wend)) goto bail;
    goto *tab[*pc++];

L_inc16: {
    const unsigned i = pc[-1] & 7;
    const uint32_t cf = CURCF(), x = r[i], res = (x + 1) & 0xFFFF;
    lop = L_INC + 1; la = x; lb = 1; lr = res; lcf = cf;
    r[i] = (uint16_t)res;
    NEXT();
}
L_dec16: {
    const unsigned i = pc[-1] & 7;
    const uint32_t cf = CURCF(), x = r[i], res = (x - 1) & 0xFFFF;
    lop = L_DEC + 1; la = x; lb = 1; lr = res; lcf = cf;
    r[i] = (uint16_t)res;
    NEXT();
}
L_push_r: { const unsigned i = pc[-1] & 7; PUSH16(r[i]); NEXT(); }
L_pop_r: { const unsigned i = pc[-1] & 7; POP16(v) r[i] = v; NEXT(); }
L_push_s: { const unsigned i = (pc[-1] >> 3) & 3; PUSH16(s[i]); NEXT(); }
L_pop_s: {
    const unsigned i = (pc[-1] >> 3) & 3;
    POP16(v) s[i] = v;
    NEXT();
}
L_mov_r8_imm: { const unsigned i = pc[-1] & 7; r8(i) = *pc++; NEXT(); }
L_mov_r16_imm: { const unsigned i = pc[-1] & 7; r[i] = (uint16_t)FETCH16(); NEXT(); }
L_xchg_ax: { const unsigned i = pc[-1] & 7; const uint16_t t = r[AX]; r[AX] = r[i]; r[i] = t; NEXT(); }
L_nop: NEXT();
L_cbw: { r[AX] = (uint16_t)(int16_t)(int8_t)r8(0); NEXT(); }
L_cwd: { r[DX] = (r[AX] & 0x8000) ? 0xFFFF : 0; NEXT(); }

L_jcc: {
    const unsigned cc = pc[-1] & 15;
    const int8_t d = (int8_t)*pc++;
    bool c;
    switch (cc >> 1) {
        case 2: c = lop == L_NONE ? (fl & F_ZF) != 0 : lr == 0; break;
        case 1:
            if (lop == L_NONE) c = (fl & F_CF) != 0;
            else if ((lop >> 1) == 1) c = la < lb;
            else c = lazyCf(lop, la, lb, lr, lcf) != 0;
            break;
        default:
            if (lop != L_NONE && (lop >> 1) == 1) {
                const bool w = lop & 1;
                const int32_t sa = w ? (int16_t)la : (int8_t)la, sb = w ? (int16_t)lb : (int8_t)lb;
                switch (cc >> 1) {
                    case 3: c = la <= lb; break;
                    case 6: c = sa < sb; break;
                    case 7: c = sa <= sb; break;
                    default: c = condBase(cc >> 1, (fl & ~kLazyMask) | calcFl(lop, la, lb, lr, lcf)); break;
                }
            } else {
                c = condBase(cc >> 1, lop == L_NONE ? fl : (uint32_t)((fl & ~kLazyMask) | calcFl(lop, la, lb, lr, lcf)));
            }
            break;
    }
    if ((cc & 1) ? !c : c) JREL(d);
    NEXT();
}

L_grp1_8: {
    GETRM(0)
    const unsigned k = mreg;
    if (k == 2 || k == 3) { MAT(); const uint32_t y8 = *pc++; const uint32_t r8v = alu((int)k, RM_RD8(), y8, 8); RM_WR8(r8v); NEXT(); }
    const uint32_t x = RM_RD8(), y = *pc++, res = aluRes((int)k, x, y) & 0xFF;
    lop = lopBase((int)k); la = x; lb = y; lr = res;
    if (k != 7) RM_WR8(res);
    NEXT();
}
L_grp1_16: {
    GETRM(1)
    const unsigned k = mreg;
    if (k == 2 || k == 3) { MAT(); const uint32_t y16 = FETCH16(); const uint32_t r16v = alu((int)k, RM_RD16(), y16, 16); RM_WR16(r16v); NEXT(); }
    const uint32_t x = RM_RD16(), y = FETCH16(), res = aluRes((int)k, x, y) & 0xFFFF;
    lop = lopBase((int)k) + 1; la = x; lb = y; lr = res;
    if (k != 7) RM_WR16(res);
    NEXT();
}
L_grp1_s8: {
    GETRM(1)
    const unsigned k = mreg;
    if (k == 2 || k == 3) { MAT(); const uint32_t y16 = (uint16_t)(int16_t)(int8_t)*pc++; const uint32_t r16v = alu((int)k, RM_RD16(), y16, 16); RM_WR16(r16v); NEXT(); }
    const uint32_t x = RM_RD16(), y = (uint16_t)(int16_t)(int8_t)*pc++, res = aluRes((int)k, x, y) & 0xFFFF;
    lop = lopBase((int)k) + 1; la = x; lb = y; lr = res;
    if (k != 7) RM_WR16(res);
    NEXT();
}
L_test8: { GETRM(0) const uint32_t x = RM_RD8(), y = r8(mreg); SETL(4, 0, x, y, x & y); NEXT(); }
L_test16: { GETRM(1) const uint32_t x = RM_RD16(), y = r[mreg]; SETL(4, 1, x, y, x & y); NEXT(); }
L_test_al: { const uint32_t x = r8(0), y = *pc++; SETL(4, 0, x, y, x & y); NEXT(); }
L_test_ax: { const uint32_t x = r[AX], y = FETCH16(); SETL(4, 1, x, y, x & y); NEXT(); }

L_mov_rm8_r: { GETRM(0) RM_WR8(r8(mreg)); NEXT(); }
L_mov_rm16_r: { GETRM(1) RM_WR16(r[mreg]); NEXT(); }
L_mov_r_rm8: { GETRM(0) r8(mreg) = (uint8_t)RM_RD8(); NEXT(); }
L_mov_r_rm16: { GETRM(1) r[mreg] = (uint16_t)RM_RD16(); NEXT(); }
L_mov_rm_s: { GETRM(1) RM_WR16(s[mreg & 3]); NEXT(); }
L_mov_s_rm: { GETRM(1) if ((mreg & 3) == CS) goto bail; s[mreg & 3] = (uint16_t)RM_RD16(); NEXT(); }
L_lea: {
    const uint8_t mb = *pc;
    if ((mb >> 6) == 3) goto bail;
    pc++;
    int dsg;
    r[(mb >> 3) & 7] = ea16(r, pc, mb, dsg);
    NEXT();
}
L_mov_rm8_imm: { GETRM(0) RM_WR8(*pc++); NEXT(); }
L_mov_rm16_imm: { GETRM(1) const uint32_t v = FETCH16(); RM_WR16(v); NEXT(); }
L_mov_al_m: { const uint32_t o = FETCH16(); ADDR(a, sgo >= 0 ? sgo : DS, o, 0) r8(0) = M[a]; NEXT(); }
L_mov_ax_m: { const uint32_t o = FETCH16(); ADDR(a, sgo >= 0 ? sgo : DS, o, 1) r[AX] = (uint16_t)(M[a] | (M[a + 1] << 8)); NEXT(); }
L_mov_m_al: { const uint32_t o = FETCH16(); ADDR(a, sgo >= 0 ? sgo : DS, o, 0) M[a] = r8(0); NEXT(); }
L_mov_m_ax: { const uint32_t o = FETCH16(); ADDR(a, sgo >= 0 ? sgo : DS, o, 1) M[a] = (uint8_t)r[AX]; M[a + 1] = (uint8_t)(r[AX] >> 8); NEXT(); }

L_shift8: {
    const uint8_t op = pc[-1];
    GETRM(0)
    MAT();
    const uint32_t v = RM_RD8();
    const int cnt = op == 0xD0 ? 1 : op == 0xD2 ? r8(1) : *pc++;
    const uint32_t res = shift((int)mreg, v, cnt, 8); RM_WR8(res);
    NEXT();
}
L_shift16: {
    const uint8_t op = pc[-1];
    GETRM(1)
    MAT();
    const uint32_t v = RM_RD16();
    const int cnt = op == 0xD1 ? 1 : op == 0xD3 ? r8(1) : *pc++;
    const uint32_t res = shift((int)mreg, v, cnt, 16); RM_WR16(res);
    NEXT();
}

L_ret: { POP16(t) JABS(t); NEXT(); }
L_ret_n: { const uint32_t n = FETCH16(); POP16(t) JABS(t); r[SP] = (uint16_t)(r[SP] + n); NEXT(); }
L_call: { const int16_t d = (int16_t)FETCH16(); PUSH16(IPNOW()); JREL(d); NEXT(); }
L_jmp: { const int16_t d = (int16_t)FETCH16(); JREL(d); NEXT(); }
L_jmp_s: { const int8_t d = (int8_t)*pc++; JREL(d); NEXT(); }
L_loop: { const int8_t d = (int8_t)*pc++; if (--r[CX]) JREL(d); NEXT(); }
L_jcxz: { const int8_t d = (int8_t)*pc++; if (!r[CX]) JREL(d); NEXT(); }

L_cmc: { MAT(); fl ^= F_CF; NEXT(); }
L_clc: { MAT(); fl &= ~F_CF; NEXT(); }
L_stc: { MAT(); fl |= F_CF; NEXT(); }
L_cli: { fl &= ~F_IF; NEXT(); }
L_sti: { fl |= F_IF; NEXT(); }
L_cld: { fl &= ~F_DF; NEXT(); }
L_std: { fl |= F_DF; NEXT(); }

L_grp_fe: {
    GETRM(0)
    if (mreg > 1) goto bail;
    const uint32_t cf = CURCF(), x = RM_RD8();
    const uint32_t res = (mreg ? x - 1 : x + 1) & 0xFF;
    lop = (mreg ? L_DEC : L_INC); la = x; lb = 1; lr = res; lcf = cf;
    RM_WR8(res);
    NEXT();
}
L_grp_ff: {
    GETRM(1)
    switch (mreg) {
        case 0: case 1: {
            const uint32_t cf = CURCF(), x = RM_RD16();
            const uint32_t res = (mreg ? x - 1 : x + 1) & 0xFFFF;
            lop = (mreg ? L_DEC : L_INC) + 1; la = x; lb = 1; lr = res; lcf = cf;
            RM_WR16(res);
            break;
        }
        case 2: { if (mv) goto bail; const uint16_t t = (uint16_t)RM_RD16(); PUSH16(IPNOW()); JABS(t); break; }
        case 4: { const uint16_t t = (uint16_t)RM_RD16(); JABS(t); break; }
        case 6: { if (mv) goto bail; const uint16_t v = (uint16_t)RM_RD16(); PUSH16(v); break; }
        case 3: case 5: {
            // Far call/jump through a memory pointer: offset, then segment.
            if (!mp || mv || moff > 0xFFFB) goto bail;
            const uint32_t a0 = (uint32_t)(mp - M);
            if (a0 > 0xFFFFCu || (UNLIKELY(vgaPlanar) && a0 + 3 >= 0xA0000u && a0 < 0xC0000u)) goto bail;
            const uint16_t o = (uint16_t)(mp[0] | (mp[1] << 8)), sg = (uint16_t)(mp[2] | (mp[3] << 8));
            ip = IPNOW();
            MAT();
            if (mreg == 3) { ++farCalls; push(s[CS]); push(ip); }
            ip = o; s[CS] = sg;
            goto afterop;
        }
        default: goto bail;
    }
    NEXT();
}

L_rep: rep = (pc[-1] == 0xF3) ? 1 : 2; if (UNLIKELY(pc >= wend)) goto bail; goto *tab[*pc++];
L_lock: if (UNLIKELY(pc >= wend)) goto bail; goto *tab[*pc++];

L_str: {
    const uint8_t op = pc[-1];
    const unsigned w = op & 1;
    const int sz = 1 + (int)w;
    const int st = (fl & F_DF) ? -sz : sz;
    const bool useSrc = op == 0xA4 || op == 0xA5 || op == 0xA6 || op == 0xA7 || op == 0xAC || op == 0xAD;
    const bool useDst = op < 0xAC || op >= 0xAE;
    uint32_t cnt = 1;
    if (rep) { cnt = r[CX]; if (cnt == 0) NEXT(); }
    const int32_t span = (int32_t)(cnt - 1) * st;
    const uint32_t total = cnt * (uint32_t)sz;
    uint8_t* ps = nullptr;
    uint8_t* pd = nullptr;
    bool vga = false;
    // Every address must be a plain, contiguous, non-wrapping, non-VGA range; otherwise step() does it.
    if (useSrc) {
        const int32_t o0 = r[SI], o1 = o0 + span;
        if (o1 < 0 || o1 > 0xFFFF) goto bail;
        const uint32_t base = ((uint32_t)s[sgo >= 0 ? sgo : DS] << 4) + (uint32_t)o0, last = base + (uint32_t)span;
        const uint32_t lo = base < last ? base : last, hi = (base > last ? base : last) + (uint32_t)sz - 1;
        if (hi > 0xFFFFFu) goto bail;
        if (UNLIKELY(vgaPlanar) && hi >= 0xA0000u && lo < 0xC0000u) vga = true;
        ps = M + base;
    }
    if (useDst) {
        const int32_t o0 = r[DI], o1 = o0 + span;
        if (o1 < 0 || o1 > 0xFFFF) goto bail;
        const uint32_t base = ((uint32_t)s[ES] << 4) + (uint32_t)o0, last = base + (uint32_t)span;
        const uint32_t lo = base < last ? base : last, hi = (base > last ? base : last) + (uint32_t)sz - 1;
        if (hi > 0xFFFFFu) goto bail;
        if (UNLIKELY(vgaPlanar) && hi >= 0xA0000u && lo < 0xC0000u) vga = true;
        pd = M + base;
    }
    uint32_t done = cnt;
    if (UNLIKELY(vga)) {
        // Some element lies in the planar VGA window: go element by element through the bus.
        uint32_t sa = ps ? (uint32_t)(ps - M) : 0, da = pd ? (uint32_t)(pd - M) : 0;
        auto rb = [&](uint32_t a) -> uint32_t { return (a - 0xA0000u < 0x20000u) ? bus->vgaRd(a) : M[a]; };
        auto wb = [&](uint32_t a, uint32_t v) { if (a - 0xA0000u < 0x20000u) bus->vgaWr(a, (uint8_t)v); else M[a] = (uint8_t)v; };
        auto rd = [&](uint32_t a) -> uint32_t { return w ? (rb(a) | (rb(a + 1) << 8)) : rb(a); };
        auto wr = [&](uint32_t a, uint32_t v) { wb(a, v); if (w) wb(a + 1, v >> 8); };
        if (rep && st > 0) {
            if (op == 0xA4 && bus->vgaCopy(da, sa, total)) { done = cnt; goto strdone; }
            if ((op == 0xAA || (op == 0xAB && (uint8_t)r[AX] == (uint8_t)(r[AX] >> 8))) && bus->vgaFill(da, total, (uint8_t)r[AX])) { done = cnt; goto strdone; }
        }
        uint32_t x = 0, y = 0, i = 0;
        while (i < cnt) {
            switch (op) {
                case 0xA4: case 0xA5: x = rd(sa); wr(da, x); break;
                case 0xAA: case 0xAB: wr(da, r[AX]); break;
                case 0xAC: case 0xAD: x = rd(sa); if (w) r[AX] = (uint16_t)x; else r8(0) = (uint8_t)x; break;
                case 0xA6: case 0xA7: x = rd(sa); y = rd(da); break;
                default: x = w ? r[AX] : r8(0); y = rd(da); break;
            }
            if (useSrc) sa = (uint32_t)((int32_t)sa + st);
            if (useDst) da = (uint32_t)((int32_t)da + st);
            ++i;
            if (!rep) break;
            if (op == 0xA6 || op == 0xA7 || op == 0xAE || op == 0xAF) {
                const bool z = x == y;
                if ((rep == 1 && !z) || (rep == 2 && z)) break;
            }
        }
        done = i;
        if (op == 0xA6 || op == 0xA7 || op == 0xAE || op == 0xAF) { lop = L_SUB + (int)w; la = x; lb = y; lr = (x - y) & (w ? 0xFFFFu : 0xFFu); }
        goto strdone;
    }    switch (op) {
        case 0xA4: case 0xA5: {
            const bool fwd = st > 0;
            if (cnt > 1 && (fwd ? (pd <= ps || pd >= ps + total) : (pd >= ps || pd + total <= ps))) {
                memmove(fwd ? pd : pd + span, fwd ? ps : ps + span, total);
            } else {
                for (uint32_t i = 0; i < cnt; i++, ps += st, pd += st) {
                    if (w) { const uint8_t b0 = ps[0], b1 = ps[1]; pd[0] = b0; pd[1] = b1; } else *pd = *ps;
                }
            }
            break;
        }
        case 0xAA: case 0xAB: {
            const uint8_t lo8 = (uint8_t)r[AX], hi8 = (uint8_t)(r[AX] >> 8);
            if (!w || lo8 == hi8) memset(st > 0 ? pd : pd + span, lo8, total);
            else for (uint32_t i = 0; i < cnt; i++, pd += st) { pd[0] = lo8; pd[1] = hi8; }
            break;
        }
        case 0xAC: case 0xAD: {
            const uint8_t* q = ps + span;
            if (w) r[AX] = (uint16_t)(q[0] | (q[1] << 8)); else r8(0) = q[0];
            break;
        }
        default: {   // CMPS / SCAS
            const bool cmps = op < 0xA8;
            uint32_t x = 0, y = 0, i = 0;
            while (i < cnt) {
                if (cmps) x = w ? (uint32_t)(ps[0] | (ps[1] << 8)) : ps[0]; else x = w ? r[AX] : r8(0);
                y = w ? (uint32_t)(pd[0] | (pd[1] << 8)) : pd[0];
                if (cmps) ps += st;
                pd += st;
                ++i;
                if (!rep) break;
                const bool z = x == y;
                if ((rep == 1 && !z) || (rep == 2 && z)) break;
            }
            done = i;
            lop = L_SUB + (int)w; la = x; lb = y; lr = (x - y) & (w ? 0xFFFFu : 0xFFu);
            break;
        }
    }
strdone:
    if (useSrc) r[SI] = (uint16_t)(r[SI] + (int32_t)done * st);
    if (useDst) r[DI] = (uint16_t)(r[DI] + (int32_t)done * st);
    if (rep) { r[CX] = (uint16_t)(r[CX] - done); repOps += done; }
    NEXT();
}

L_in_i8: { const uint8_t pt = *pc++; ip = IPNOW(); const uint32_t v = in(pt, 8); r8(0) = (uint8_t)v; NEXT(); }
L_in_i16: { const uint8_t pt = *pc++; ip = IPNOW(); const uint32_t v = in(pt, 16); r[AX] = (uint16_t)v; NEXT(); }
L_out_i8: { const uint8_t pt = *pc++; ip = IPNOW(); out(pt, r8(0), 8); NEXT(); }
L_out_i16: { const uint8_t pt = *pc++; ip = IPNOW(); out(pt, r[AX], 16); NEXT(); }
L_in_dx8: { ip = IPNOW(); const uint32_t v = in(r[DX], 8); r8(0) = (uint8_t)v; NEXT(); }
L_in_dx16: { ip = IPNOW(); const uint32_t v = in(r[DX], 16); r[AX] = (uint16_t)v; NEXT(); }
L_out_dx8: { ip = IPNOW(); out(r[DX], r8(0), 8); NEXT(); }
L_out_dx16: { ip = IPNOW(); out(r[DX], r[AX], 16); NEXT(); }

// Control transfers and host calls change CS or run host code: sync the state, use the members, reload the window.
L_hle: { const uint8_t n = *pc++; ip = IPNOW(); MAT(); bus->hle(*this, n); goto afterop; }
L_int: { const uint8_t n = *pc++; ip = IPNOW(); MAT(); interrupt(n); goto afterop; }
L_int3: { ip = IPNOW(); MAT(); interrupt(3); goto afterop; }
L_into: { ip = IPNOW(); MAT(); if (fl & F_OF) interrupt(4); goto afterop; }
L_iret: { ip = IPNOW(); MAT(); ip = pop(); s[CS] = pop(); fl = (pop() & 0x0FD5) | 0x0002; goto afterop; }
L_retf: { ip = IPNOW(); MAT(); ip = pop(); s[CS] = pop(); goto afterop; }
L_retf_n: { const uint32_t n = FETCH16(); ip = IPNOW(); MAT(); ip = pop(); s[CS] = pop(); r[SP] = (uint16_t)(r[SP] + n); goto afterop; }
L_callf: { ++farCalls; const uint32_t o = FETCH16(); const uint32_t sg = FETCH16(); ip = IPNOW(); MAT(); push(s[CS]); push(ip); ip = (uint16_t)o; s[CS] = (uint16_t)sg; goto afterop; }
L_jmpf: { const uint32_t o = FETCH16(); const uint32_t sg = FETCH16(); ip = (uint16_t)o; s[CS] = (uint16_t)sg; MAT(); goto afterop; }
L_hlt: { ip = IPNOW(); MAT(); halted = true; goto afterop; }

L_pushf: { MAT(); PUSH16(fl); NEXT(); }
L_popf: { MAT(); POP16(v) fl = (uint16_t)((v & 0x0FD5) | 0x0002); NEXT(); }
L_sahf: { MAT(); fl = (uint16_t)((fl & 0xFF00) | (r8(4) & 0xD5) | 0x02); NEXT(); }
L_lahf: { MAT(); r8(4) = (uint8_t)(fl | 0x02); NEXT(); }

L_les: {
    if (UNLIKELY(pc[-1] == 0xC4 && pc[0] == 0x5E && pc[1] == 0xFA && ins == pc - 1 &&
                 pc + kNibbleLen < wend && memcmp(ins, kNibbleLoop, kNibbleLen) == 0)) {
        // Tim's 4-bit to 8-bit sprite unpacker: run the whole loop natively.
        const uint32_t tn0 = cycles();
        const int n = nibbleLoop();
        nibCyc += cycles() - tn0; nibInstr += (uint32_t)n; ++nibHits;
        pc = ins + kNibbleLen;
        lop = L_NONE;
        fl = (uint16_t)((fl & ~kLazyMask) | F_ZF | F_PF);   // last instruction is CMP byte [bp-1],0 with a zero result
        left -= n - 1;
        NEXT();
    }
    const bool isLds = pc[-1] == 0xC5;
    GETRM(1)
    if (!mp || mv || moff > 0xFFFB) goto bail;
    const uint32_t a0 = (uint32_t)(mp - M);
    if (a0 > 0xFFFFCu || (UNLIKELY(vgaPlanar) && a0 + 3 >= 0xA0000u && a0 < 0xC0000u)) goto bail;
    const uint16_t o = (uint16_t)(mp[0] | (mp[1] << 8)), sg = (uint16_t)(mp[2] | (mp[3] << 8));
    r[mreg] = o;
    s[isLds ? DS : ES] = sg;
    NEXT();
}
L_grp3_8: {
    GETRM(0)
    if (mv && mreg >= 6) goto bail;
    const uint32_t v = RM_RD8();
    switch (mreg) {
        case 0: case 1: { const uint32_t y = *pc++; SETL(4, 0, v, y, v & y); break; }
        case 2: { const uint32_t nv = ~v & 0xFF; RM_WR8(nv); break; }
        case 3: { const uint32_t nv = (0u - v) & 0xFF; SETL(5, 0, 0u, v, nv); RM_WR8(nv); break; }
        case 4: {
            MAT();
            const uint32_t pr = (uint32_t)r8(0) * v;
            r[AX] = (uint16_t)pr;
            fl = (uint16_t)((fl & ~(F_CF | F_OF)) | ((pr >> 8) ? (F_CF | F_OF) : 0));
            break;
        }
        case 5: {
            MAT();
            const int32_t pr = (int32_t)(int8_t)r8(0) * (int32_t)(int8_t)v;
            r[AX] = (uint16_t)pr;
            fl = (uint16_t)((fl & ~(F_CF | F_OF)) | (pr != (int8_t)pr ? (F_CF | F_OF) : 0));
            break;
        }
        case 6: {
            if (v == 0) goto bail;
            const uint32_t q = r[AX] / v, rem = r[AX] % v;
            if (q > 0xFF) goto bail;
            r8(0) = (uint8_t)q; r8(4) = (uint8_t)rem;
            break;
        }
        default: {
            const int32_t d = (int8_t)v;
            if (d == 0) goto bail;
            const int32_t n = (int16_t)r[AX], q = n / d, rem = n % d;
            if (q > 127 || q < -128) goto bail;
            r8(0) = (uint8_t)q; r8(4) = (uint8_t)rem;
            break;
        }
    }
    NEXT();
}
L_grp3_16: {
    GETRM(1)
    if (mv && mreg >= 6) goto bail;
    const uint32_t v = RM_RD16();
    switch (mreg) {
        case 0: case 1: { const uint32_t y = FETCH16(); SETL(4, 1, v, y, v & y); break; }
        case 2: { const uint32_t nv = ~v & 0xFFFF; RM_WR16(nv); break; }
        case 3: { const uint32_t nv = (0u - v) & 0xFFFF; SETL(5, 1, 0u, v, nv); RM_WR16(nv); break; }
        case 4: {
            MAT();
            const uint32_t pr = (uint32_t)r[AX] * v;
            r[AX] = (uint16_t)pr; r[DX] = (uint16_t)(pr >> 16);
            fl = (uint16_t)((fl & ~(F_CF | F_OF)) | ((pr >> 16) ? (F_CF | F_OF) : 0));
            break;
        }
        case 5: {
            MAT();
            const int32_t pr = (int32_t)(int16_t)r[AX] * (int32_t)(int16_t)v;
            r[AX] = (uint16_t)pr; r[DX] = (uint16_t)((uint32_t)pr >> 16);
            fl = (uint16_t)((fl & ~(F_CF | F_OF)) | (pr != (int16_t)pr ? (F_CF | F_OF) : 0));
            break;
        }
        case 6: {
            if (v == 0) goto bail;
            const uint32_t n = ((uint32_t)r[DX] << 16) | r[AX], q = n / v, rem = n % v;
            if (q > 0xFFFF) goto bail;
            r[AX] = (uint16_t)q; r[DX] = (uint16_t)rem;
            break;
        }
        default: {
            const int32_t d = (int16_t)v;
            if (d == 0) goto bail;
            const int64_t n = (int32_t)(((uint32_t)r[DX] << 16) | r[AX]), q = n / d, rem = n % d;
            if (q > 32767 || q < -32768) goto bail;
            r[AX] = (uint16_t)q; r[DX] = (uint16_t)rem;
            break;
        }
    }
    NEXT();
}

L_push_i16: { const uint32_t v = FETCH16(); PUSH16(v); NEXT(); }
L_push_i8: { const uint16_t v = (uint16_t)(int16_t)(int8_t)*pc++; PUSH16(v); NEXT(); }
L_leave: { STK(pa, r[BP]) const uint16_t v = (uint16_t)(M[pa] | (M[pa + 1] << 8)); r[SP] = (uint16_t)(r[BP] + 2); r[BP] = v; NEXT(); }
L_pop_rm: { GETRM(1) if (mv) goto bail; POP16(v) RM_WR16(v); NEXT(); }
L_xchg8: { GETRM(0) const uint32_t x = RM_RD8(), y = r8(mreg); RM_WR8(y); r8(mreg) = (uint8_t)x; NEXT(); }
L_xchg16: { GETRM(1) const uint32_t x = RM_RD16(), y = r[mreg]; RM_WR16(y); r[mreg] = (uint16_t)x; NEXT(); }
L_xlat: { ADDR(a, sgo >= 0 ? sgo : DS, r[BX] + r8(0), 0) r8(0) = M[a]; NEXT(); }
L_loopne: { const int8_t d = (int8_t)*pc++; const bool z = lop == L_NONE ? (fl & F_ZF) != 0 : lr == 0; if (--r[CX] && !z) JREL(d); NEXT(); }
L_loope: { const int8_t d = (int8_t)*pc++; const bool z = lop == L_NONE ? (fl & F_ZF) != 0 : lr == 0; if (--r[CX] && z) JREL(d); NEXT(); }
L_imul_i: {
    const uint8_t iop = pc[-1];
    GETRM(1)
    const int32_t x = (int16_t)RM_RD16();
    const int32_t y = iop == 0x69 ? (int32_t)(int16_t)FETCH16() : (int32_t)(int8_t)*pc++;
    const int32_t pr = x * y;
    r[mreg] = (uint16_t)pr;
    MAT();
    if (pr != (int16_t)pr) fl |= (F_CF | F_OF); else fl &= ~(F_CF | F_OF);
    NEXT();
}
L_enter: {
    // Levels 0 and 1 only; the check of both stack slots comes before any state changes.
    if (pc[2] > 1) goto bail;
    const uint16_t size = (uint16_t)(pc[0] | (pc[1] << 8));
    const unsigned level = pc[2];
    const uint16_t sp1 = (uint16_t)(r[SP] - 2), sp2 = (uint16_t)(r[SP] - 4);
    STK(pa1, sp1)
    STK(pa2, sp2)
    pc += 3;
    M[pa1] = (uint8_t)r[BP]; M[pa1 + 1] = (uint8_t)(r[BP] >> 8);
    if (level) { M[pa2] = (uint8_t)sp1; M[pa2 + 1] = (uint8_t)(sp1 >> 8); r[SP] = sp2; }
    else r[SP] = sp1;
    r[BP] = sp1;
    r[SP] = (uint16_t)(r[SP] - size);
    NEXT();
}
L_bail:
bail:
    bails++;
    {
        const uint8_t* q = ins;
        while (q < ins + 4 && (*q == 0x26 || *q == 0x2E || *q == 0x36 || *q == 0x3E || *q == 0xF0 || *q == 0xF2 || *q == 0xF3)) ++q;
        bailOp[*q]++;
    }
    ip = (uint16_t)(ins - cbp);
    MAT();
    goto slowstep;

refill:
    ip = IPNOW();
    MAT();
slowstep:
    step();
afterop:
    --left;
    if (halted || fault || left <= 0) return maxInstr - left;
    if (pendingIrq && (fl & F_IF)) return maxInstr - left;
    goto reload;

out:
    ip = IPNOW();
    MAT();
    return maxInstr - left;
}
}  // namespace otr_x86
