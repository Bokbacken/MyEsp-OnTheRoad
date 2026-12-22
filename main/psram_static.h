#pragma once

#include <new>
#include <stdlib.h>
#include "esp_heap_caps.h"

// Builds a never-freed object in PSRAM at static-init time, so large game state does not take
// internal RAM. Use as `T &s_x = psramStatic<T>();`. Unlike EXT_RAM_BSS_ATTR this keeps non-zero
// default member values (the constructor runs normally); falls back to the internal heap.
template <class T>
T &psramStatic()
{
    const size_t align = alignof(T) > 16 ? alignof(T) : 16;
    void *mem = heap_caps_aligned_alloc(align, sizeof(T), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!mem) mem = heap_caps_aligned_alloc(align, sizeof(T), MALLOC_CAP_8BIT);
    if (!mem) abort();
    return *new (mem) T();
}
