#pragma once
// Heap line for before/after comparisons when a screen or game is opened (tag "memtrace").
#include "esp_heap_caps.h"
#include "esp_log.h"

namespace MemTrace {
inline void mark(const char *what)
{
    ESP_LOGI("memtrace", "%-18s internal free %u largest %u, DMA largest %u, PSRAM free %u", what,
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_DMA),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
}
}  // namespace MemTrace