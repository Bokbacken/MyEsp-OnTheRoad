#pragma once

#include "driver/i2c_master.h"
#include "sdkconfig.h"

namespace OtrI2c {

inline esp_err_t probe(i2c_master_bus_handle_t bus, uint16_t address, int timeoutMs)
{
    return i2c_master_probe(bus, address, timeoutMs);
}
inline esp_err_t transmit(i2c_master_dev_handle_t device, const uint8_t *data, size_t size, int timeoutMs)
{
    return i2c_master_transmit(device, data, size, timeoutMs);
}
inline esp_err_t transmitReceive(i2c_master_dev_handle_t device, const uint8_t *tx, size_t txSize,
                                 uint8_t *rx, size_t rxSize, int timeoutMs)
{
    return i2c_master_transmit_receive(device, tx, txSize, rx, rxSize, timeoutMs);
}

}  // namespace OtrI2c
