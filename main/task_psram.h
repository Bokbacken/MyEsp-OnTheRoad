#pragma once

#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/task.h"

// Creates a never-exiting task with its stack in PSRAM to save scarce internal/DMA RAM. Do not use it for
// tasks that write flash/NVS, run OTA, or exit with vTaskDelete. Falls back to an internal stack on failure.
inline BaseType_t createPsramStackTask(TaskFunction_t fn, const char *name, uint32_t stackBytes, void *arg,
                                       UBaseType_t prio, BaseType_t core)
{
    if (xTaskCreatePinnedToCoreWithCaps(fn, name, stackBytes, arg, prio, nullptr, core,
                                        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) == pdPASS)
        return pdPASS;
    return xTaskCreatePinnedToCore(fn, name, stackBytes, arg, prio, nullptr, core);
}
