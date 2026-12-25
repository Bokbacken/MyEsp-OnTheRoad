#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// mem: at least 1 MB of guest RAM (contents are overwritten from 0x20000, 64 KB). cycles: free-running CPU cycle counter.
void tiny386_bench(uint8_t *mem, uint32_t (*cycles)(void), void (*report)(const char *name, unsigned cycPerInstr, int done));

#ifdef __cplusplus
}
#endif
