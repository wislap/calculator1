#pragma once

#include "esp_err.h"

#define BLE_KEYSIM_DEVICE_NAME "Calculator Keys"
#define BLE_KEYSIM_SERVICE_UUID "6e400001-b5a3-f393-e0a9-e50e24dcca9e"
#define BLE_KEYSIM_EVENT_UUID "6e400002-b5a3-f393-e0a9-e50e24dcca9e"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t ble_keysim_init(void);

#ifdef __cplusplus
}
#endif
