#pragma once

#ifndef OTR_HOST_STUB_TASK_PSRAM // Host tests provide their own createPsramStackTask
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#if __has_include("freertos/idf_additions.h")
#include "freertos/idf_additions.h"
#define OTR_HAVE_TASK_CAPS 1
#endif

// Creates a never-exiting task with its stack in PSRAM to save scarce internal/DMA RAM. Do not use it for
// tasks that write flash/NVS, run OTA, or exit with vTaskDelete. Falls back to an internal stack on failure.
inline BaseType_t createPsramStackTask(TaskFunction_t fn, const char *name, uint32_t stackBytes, void *arg,
                                       UBaseType_t prio, BaseType_t core)
{
#ifdef OTR_HAVE_TASK_CAPS
    if (xTaskCreatePinnedToCoreWithCaps(fn, name, stackBytes, arg, prio, nullptr, core,
                                        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) == pdPASS)
        return pdPASS;
#endif
    if (core == tskNO_AFFINITY) return xTaskCreate(fn, name, stackBytes, arg, prio, nullptr);
    return xTaskCreatePinnedToCore(fn, name, stackBytes, arg, prio, nullptr, core);
}

#endif
