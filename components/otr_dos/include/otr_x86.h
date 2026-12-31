// Real-mode 8086/186/286 interpreter used by the DOS emulation (no ESP-IDF dependencies).
#pragma once
#include <cstdint>
#include <cstddef>

#ifdef ESP_PLATFORM
#include "esp_cpu.h"
#endif

// Off by default (costs about one cycle-counter read per instruction); set -DOTR_X86_PROFILE=1 to add the per-opcode cycle profiling from fastRun for release-speed measurements.
#ifndef OTR_X86_PROFILE
#define OTR_X86_PROFILE 0
#endif

namespace otr_x86 {

// CPU cycle counter for the profiling logs (0 on the host).
inline uint32_t cpuCycles() {
#ifdef ESP_PLATFORM
    return esp_cpu_get_cycle_count();
#else
    return 0;
#endif
}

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
    // Bulk forms for forward REP MOVSB / STOSB; return false when the current VGA state needs the per-byte path.
    virtual bool vgaCopy(uint32_t, uint32_t, uint32_t) { return false; }
    virtual bool vgaFill(uint32_t, uint32_t, uint8_t) { return false; }
};

class Cpu {
public:
    static constexpr uint32_t kMemSize = 0x100000;

    uint16_t r[8] = {0};
    uint16_t s[4] = {0};
    uint16_t ip = 0;
    uint16_t fl = 0x0002;
    uint8_t* mem = nullptr;   // kMemSize bytes, owned by the caller
    Bus* bus = nullptr;
    bool halted = false;
    bool vgaPlanar = false;   // route A0000-BFFFF accesses through Bus::vgaRd/vgaWr
    bool fault = false;       // set on an unimplemented opcode
    uint8_t faultOp = 0;
    uint32_t faultAt = 0;
    uint32_t irq1Delivered = 0;
    uint32_t pendingIrq = 0;  // bit n = hardware interrupt vector 8+n
    // Profiling: CPU cycles spent in step() per opcode, sampled every 64th instruction, plus totals.
    uint32_t opCyc[256] = {0};
    uint32_t opCnt[256] = {0};
    uint64_t runCyc = 0;      // cycles spent inside run()
    uint64_t steps = 0;       // instructions executed
    uint64_t repOps = 0;      // element iterations of REP string instructions
    bool fast = true;         // use the threaded fast path (fastRun) in front of step()
    uint32_t ioOps = 0, farCalls = 0, ioCyc = 0;
    uint32_t nibHits = 0, nibInstr = 0, nibCyc = 0;   // native unpacker hook: entries, instructions replaced, cycles spent
    uint32_t fOpCyc[257] = {}, fOpCnt[257] = {};   // cycles and count per opcode byte in fastRun (256 = entry)   // port accesses and far calls since the last profile report
    uint64_t bails = 0;       // instructions the fast path handed to step()
    uint32_t bailOp[256] = {0};

    void reset();
    // Executes up to maxInstr instructions (a REP string op counts as one). Returns the number executed.
    int run(int maxInstr);
    void interrupt(uint8_t n);
    void raiseIrq(int line) { pendingIrq |= 1u << line; halted = false; }

    uint32_t lin(uint16_t seg, uint16_t off) const { return (((uint32_t)seg << 4) + off) & 0xFFFFF; }
    uint8_t rd8(uint16_t seg, uint16_t off) const {
        uint32_t a = lin(seg, off);
        if (vgaPlanar && a - 0xA0000u < 0x20000u) return bus->vgaRd(a);
        return mem[a];
    }
    uint16_t rd16(uint16_t seg, uint16_t off) const {
        uint32_t a = lin(seg, off);
        if (vgaPlanar && a - 0xA0000u < 0x1FFFFu) return (uint16_t)(bus->vgaRd(a) | (bus->vgaRd(a + 1) << 8));
        if (a == 0xFFFFF) return (uint16_t)(mem[a] | (mem[0] << 8));
        return (uint16_t)(mem[a] | (mem[a + 1] << 8));
    }
    void wr8(uint16_t seg, uint16_t off, uint8_t v) {
        uint32_t a = lin(seg, off);
        if (vgaPlanar && a - 0xA0000u < 0x20000u) bus->vgaWr(a, v); else mem[a] = v;
    }
    void wr16(uint16_t seg, uint16_t off, uint16_t v) {
        uint32_t a = lin(seg, off);
        if (vgaPlanar && a - 0xA0000u < 0x1FFFFu) { bus->vgaWr(a, (uint8_t)v); bus->vgaWr(a + 1, (uint8_t)(v >> 8)); return; }
        mem[a] = (uint8_t)v;
        mem[(a + 1) & 0xFFFFF] = (uint8_t)(v >> 8);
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

    uint8_t f8() { return mem[lin(s[CS], ip++)]; }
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
    int fastRun(int maxInstr);
    int nibbleLoop();
    uint32_t in(uint16_t port, int bits);
    void out(uint16_t port, uint32_t v, int bits);
    void divError();
};

}  // namespace otr_x86
