// Host test for components/otr_dos/otr_x86.cpp
// g++ -std=c++17 -Wall -Wextra -Icomponents/otr_dos/include tests/test_x86.cpp components/otr_dos/otr_x86.cpp -o test_x86
#include "otr_x86.h"
#include "check.h"

#include <string.h>
#include <vector>

using namespace otr_x86;

struct TestBus : Bus {
    int hleCalls = 0, lastHle = -1;
    uint8_t outPort = 0, outVal = 0;
    uint8_t in8(uint16_t) override { return 0x5A; }
    void out8(uint16_t p, uint8_t v) override { outPort = (uint8_t)p; outVal = v; }
    void hle(Cpu& c, uint8_t n) override {
        hleCalls++;
        lastHle = n;
        c.r[AX] = 0x1234;
        c.fl |= F_CF;
    }
};

static uint8_t g_mem[Cpu::kMemSize];
static TestBus g_bus;

static Cpu setup(const std::vector<uint8_t>& code) {
    memset(g_mem, 0, sizeof(g_mem));
    Cpu c;
    c.bindMem(g_mem);
    c.bus = &g_bus;
    c.reset();
    c.s[CS] = c.s[DS] = c.s[ES] = c.s[SS] = 0x1000;
    c.r[SP] = 0xFFFE;
    c.ip = 0x100;
    memcpy(g_mem + 0x10100, code.data(), code.size());
    return c;
}

int main() {
    {  // loop + add
        Cpu c = setup({0xB9, 0x0A, 0x00, 0x31, 0xC0, 0x01, 0xC8, 0xE2, 0xFC, 0xF4});
        c.run(1000);
        CHECK(c.r[AX] == 55 && c.halted && !c.fault);
    }
    {  // 8-bit add carry
        Cpu c = setup({0xB0, 0xFF, 0x04, 0x01, 0xF4});
        c.run(100);
        CHECK(c.r8(0) == 0 && c.flag(F_CF) && c.flag(F_ZF) && c.flag(F_AF));
    }
    {  // div
        Cpu c = setup({0xB8, 0x2C, 0x01, 0xBB, 0x07, 0x00, 0xF7, 0xF3, 0xF4});
        c.run(100);
        CHECK(c.r[AX] == 42 && c.r[DX] == 6);
    }
    {  // rep movsb
        Cpu c = setup({0xBE, 0x00, 0x02, 0xBF, 0x00, 0x03, 0xB9, 0x05, 0x00, 0xF3, 0xA4, 0xF4});
        memcpy(g_mem + 0x10200, "HELLO", 5);
        c.run(100);
        CHECK(memcmp(g_mem + 0x10300, "HELLO", 5) == 0 && c.r[CX] == 0);
    }
    {  // signed compare
        Cpu c = setup({0xB8, 0xFF, 0xFF, 0x3D, 0x01, 0x00, 0x7C, 0x03, 0xBB, 0x01, 0x00, 0xF4});
        c.run(100);
        CHECK(c.r[BX] == 0);
    }
    {  // shl / sar
        Cpu c = setup({0xB0, 0x81, 0xD0, 0xE0, 0xF4});
        c.run(100);
        CHECK(c.r8(0) == 0x02 && c.flag(F_CF));
        Cpu d = setup({0xB8, 0x00, 0x80, 0xB1, 0x04, 0xD3, 0xF8, 0xF4});
        d.run(100);
        CHECK(d.r[AX] == 0xF800);
    }
    {  // call / ret / push / pop
        Cpu c = setup({0xE8, 0x04, 0x00, 0x50, 0xF4, 0x90, 0x90, 0xB8, 0x34, 0x12, 0xC3});
        c.run(100);
        CHECK(c.r[AX] == 0x1234 && c.r[SP] == 0xFFFC && c.halted);
    }
    {  // INT through an IVT stub that enters host code and keeps the returned flags
        Cpu c = setup({0xB4, 0x00, 0xCD, 0x21, 0xF4});
        const uint8_t stub[] = {0xF1, 0x21, 0xCA, 0x02, 0x00};
        memcpy(g_mem + 0xF0000 + 0x100, stub, sizeof(stub));
        g_mem[0x21 * 4] = 0x00; g_mem[0x21 * 4 + 1] = 0x01;
        g_mem[0x21 * 4 + 2] = 0x00; g_mem[0x21 * 4 + 3] = 0xF0;
        c.run(100);
        CHECK(g_bus.lastHle == 0x21 && c.r[AX] == 0x1234 && c.flag(F_CF) && c.r[SP] == 0xFFFE && c.halted);
    }
    {  // port I/O
        Cpu c = setup({0xB0, 0x77, 0xE6, 0x61, 0xE4, 0x60, 0xF4});
        c.run(100);
        CHECK(g_bus.outPort == 0x61 && g_bus.outVal == 0x77 && c.r8(0) == 0x5A);
    }
    {  // hardware interrupt wakes HLT and returns
        Cpu c = setup({0xFB, 0xF4, 0xF4});
        g_mem[8 * 4] = 0x00; g_mem[8 * 4 + 1] = 0x02; g_mem[8 * 4 + 2] = 0x00; g_mem[8 * 4 + 3] = 0x10;
        const uint8_t isr[] = {0x43, 0xCF};  // inc bx; iret
        memcpy(g_mem + 0x10200, isr, sizeof(isr));
        c.run(10);
        CHECK(c.halted);
        c.raiseIrq(0);
        c.run(20);
        CHECK(c.r[BX] == 1 && c.halted);
    }
    {  // unimplemented opcode is reported, not skipped
        Cpu c = setup({0x0F, 0x01});
        c.run(10);
        CHECK(c.fault && c.faultOp == 0x0F);
    }
    CHECK_DONE();
}
