// Runs the same micro-benchmark as otr_dos' start-up bench on tiny386's CPU core (with its fast path),
// so the two x86 interpreters can be compared on the same device. Diagnostic only.
#define USE_FAST
#define FAST_PD
#include <stdio.h>
#include <stdlib.h>
#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
void *bigmalloc(size_t n) { void *p = heap_caps_calloc(1, n, MALLOC_CAP_SPIRAM); return p ? p : (void *)-1; }
#else
void *bigmalloc(size_t n) { void *p = calloc(1, n); return p ? p : (void *)-1; }
#endif
#include "third_party/tiny386/fast/fast.c"
#include "tiny386_bench.h"

static void fill_words(uint8_t *p, int bytes, uint8_t b0, uint8_t b1)
{
    for (int i = 0; i + 2 <= bytes; i += 2) { p[i] = b0; p[i + 1] = b1; }
}

void tiny386_bench(uint8_t *mem, uint32_t (*cycles)(void), void (*report)(const char *name, unsigned cycPerInstr, int done))
{
    CPUI386 *cpu = cpui386_new(3, (char *)mem, 0x100000, NULL);
    if (!cpu) return;
    uint8_t *base = mem + 0x20000;

    struct { const char *name; int n; } runs[4] = {{"NOP", 30000}, {"MOV AX,imm", 20000}, {"MOV AX,[BX]", 16000}, {"MOV [BX],AX", 16000}};
    for (int i = 0; i < 4; i++) {
        memset(base, 0x90, 0x10000);
        if (i == 1) {
            for (int k = 0; k + 3 <= 0x10000; k += 3) { base[k] = 0xB8; base[k + 1] = 0x34; base[k + 2] = 0x12; }
        } else if (i == 2) {
            fill_words(base, 0x8000, 0x8B, 0x07);
            memset(base + 0x8000, 0, 0x8000);
        } else if (i == 3) {
            fill_words(base, 0x8000, 0x89, 0x07);
        }
        cpui386_reset(cpu);
        cpui386_load_seg(cpu, SEG_CS, 0x2000);
        cpui386_load_seg(cpu, SEG_DS, 0x2000);
        cpui386_set_gpr(cpu, 3, 0x8000);   // BX
        cpu->ip = cpu->next_ip = 0;
        const long c0 = cpui386_get_cycle(cpu);
        const uint32_t t0 = cycles();
        cpui386_step(cpu, runs[i].n);
        const uint32_t dt = cycles() - t0;
        const int done = (int)(cpui386_get_cycle(cpu) - c0);
        report(runs[i].name, done ? dt / (unsigned)done : 0, done);
        // The same first 3000 instructions again, ten times: pre-decoded blocks are reused (a game spends its time in loops).
        long ldone = 0;
        const uint32_t l0 = cycles();
        for (int pass = 0; pass < 10; pass++) {
            cpu->ip = cpu->next_ip = 0;
            const long c1 = cpui386_get_cycle(cpu);
            cpui386_step(cpu, 3000);
            ldone += cpui386_get_cycle(cpu) - c1;
        }
        const uint32_t ldt = cycles() - l0;
        char name[40];
        snprintf(name, sizeof name, "%s loop", runs[i].name);
        report(name, ldone ? ldt / (unsigned)ldone : 0, (int)ldone);
    }
    cpui386_delete(cpu);
}
