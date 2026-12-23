// Real-mode 8086/186/286 interpreter used by the DOS emulation (no ESP-IDF dependencies).
#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>

namespace otr_x86 {

enum : uint16_t {
    F_CF = 0x0001, F_PF = 0x0004, F_AF = 0x0010, F_ZF = 0x0040, F_SF = 0x0080,
    F_TF = 0x0100, F_IF = 0x0200, F_DF = 0x0400, F_OF = 0x0800,
};

enum { ES = 0, CS = 1, SS = 2, DS = 3 };
enum { AX = 0, CX = 1, DX = 2, BX = 3, SP = 4, BP = 5, SI = 6, DI = 7 };

class Cpu;

// Port I/O and the host-call escape used by the BIOS/DOS stubs.
class Bus {
public:
    virtual ~Bus() {}
    virtual uint8_t in8(uint16_t port) = 0;
    virtual void out8(uint16_t port, uint8_t v) = 0;
    // Called for opcode 0xF1 <n>, which the emulated IVT stubs use to enter host code.
    virtual void hle(Cpu& cpu, uint8_t n) = 0;
    // Planar VGA memory window (A0000-BFFFF); only called while Cpu::vgaPlanar is set.
    virtual uint8_t vgaRd(uint32_t) { return 0xFF; }
    virtual void vgaWr(uint32_t, uint8_t) {}
};

class Cpu {
public:
    static constexpr uint32_t kMemSize = 0x100000;

    uint16_t r[8] = {0};
    uint16_t s[4] = {0};
    uint16_t ip = 0;
    uint16_t fl = 0x0002;
    uint8_t* mem = nullptr;   // kMemSize bytes, owned by the caller (bind with bindMem)
    // Read path: 4 KB page table. Identity into mem, except pages mirrored in fast internal RAM (shBuf).
    // Writes always go to mem as well, so host code that touches mem directly stays coherent.
    uint8_t* rp[256] = {nullptr};
    uint8_t* shBuf[256] = {nullptr};
    bool shadowOn = false;
    Bus* bus = nullptr;
    bool halted = false;
    bool vgaPlanar = false;   // route A0000-BFFFF accesses through Bus::vgaRd/vgaWr
    bool fault = false;       // set on an unimplemented opcode
    uint8_t faultOp = 0;
    uint32_t faultAt = 0;
    uint32_t pendingIrq = 0;  // bit n = hardware interrupt vector 8+n
    // Profiling: sampled 4 KB page hits (every 64th instruction) for code, stack and the last memory operand.
    uint32_t heat[3][256] = {{0}};
    uint32_t lastEa = 0;

    void bindMem(uint8_t* m) {
        mem = m;
        for (int i = 0; i < 256; i++) rp[i] = m + (i << 12);
        shadowOn = false;
    }
    // Switches the internal-RAM page mirrors on (copying them from mem) or off. Only pages with a shBuf are affected.
    void shadowEnable(bool on) {
        for (int i = 0; i < 256; i++) {
            if (!shBuf[i]) continue;
            if (on) memcpy(shBuf[i], mem + (i << 12), 4096);
            rp[i] = on ? shBuf[i] : mem + (i << 12);
        }
        shadowOn = on;
    }

    void reset();
    // Executes up to maxInstr instructions (a REP string op counts as one). Returns the number executed.
    int run(int maxInstr);
    void interrupt(uint8_t n);
    void raiseIrq(int line) { pendingIrq |= 1u << line; halted = false; }

    uint32_t lin(uint16_t seg, uint16_t off) const { return (((uint32_t)seg << 4) + off) & 0xFFFFF; }
    uint8_t rd8(uint16_t seg, uint16_t off) const {
        uint32_t a = lin(seg, off);
        if (vgaPlanar && a - 0xA0000u < 0x20000u) return bus->vgaRd(a);
        return rp[a >> 12][a & 0xFFF];
    }
    uint16_t rd16(uint16_t seg, uint16_t off) const {
        uint32_t a = lin(seg, off);
        if (vgaPlanar && a - 0xA0000u < 0x1FFFFu) return (uint16_t)(bus->vgaRd(a) | (bus->vgaRd(a + 1) << 8));
        if (a == 0xFFFFF) return (uint16_t)(mem[a] | (mem[0] << 8));
        if ((a & 0xFFF) != 0xFFF) { const uint8_t* p = rp[a >> 12] + (a & 0xFFF); return (uint16_t)(p[0] | (p[1] << 8)); }
        return (uint16_t)(rp[a >> 12][0xFFF] | (rp[((a + 1) & 0xFFFFF) >> 12][0] << 8));
    }
    void wr8(uint16_t seg, uint16_t off, uint8_t v) {
        uint32_t a = lin(seg, off);
        if (vgaPlanar && a - 0xA0000u < 0x20000u) bus->vgaWr(a, v); else { mem[a] = v; if (shadowOn) rp[a >> 12][a & 0xFFF] = v; }
    }
    void wr16(uint16_t seg, uint16_t off, uint16_t v) {
        uint32_t a = lin(seg, off);
        if (vgaPlanar && a - 0xA0000u < 0x1FFFFu) { bus->vgaWr(a, (uint8_t)v); bus->vgaWr(a + 1, (uint8_t)(v >> 8)); return; }
        const uint32_t b = (a + 1) & 0xFFFFF;
        mem[a] = (uint8_t)v;
        mem[b] = (uint8_t)(v >> 8);
        if (shadowOn) { rp[a >> 12][a & 0xFFF] = (uint8_t)v; rp[b >> 12][b & 0xFFF] = (uint8_t)(v >> 8); }
    }
    void push(uint16_t v) { r[SP] -= 2; wr16(s[SS], r[SP], v); }
    uint16_t pop() { uint16_t v = rd16(s[SS], r[SP]); r[SP] += 2; return v; }

    uint8_t& r8(int i) { return reinterpret_cast<uint8_t*>(&r[i & 3])[i >> 2]; }
    bool flag(uint16_t f) const { return (fl & f) != 0; }
    void setFlag(uint16_t f, bool v) { if (v) fl |= f; else fl &= ~f; }

private:
    struct M { uint8_t mod, reg, rm; uint16_t seg, off; };
    int seg_ = -1;            // active segment override
    int rep_ = 0;             // 0 none, 1 repe/rep, 2 repne

    uint8_t f8() { const uint32_t a = lin(s[CS], ip++); return rp[a >> 12][a & 0xFFF]; }
    uint16_t f16() { uint16_t v = rd16(s[CS], ip); ip += 2; return v; }
    void modrm(M& m);
    uint32_t rdE(const M& m, int bits);
    void wrE(const M& m, int bits, uint32_t v);
    uint32_t alu(int op, uint32_t a, uint32_t b, int bits);
    uint32_t shift(int op, uint32_t v, int cnt, int bits);
    void szp(uint32_t v, int bits);
    bool cond(int n) const;
    void group3(int bits);
    void strop(uint8_t op);
    int step();
    uint32_t in(uint16_t port, int bits);
    void out(uint16_t port, uint32_t v, int bits);
    void divError();
};

}  // namespace otr_x86
