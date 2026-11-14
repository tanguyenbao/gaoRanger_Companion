#pragma once

#include <stdbool.h>

#include "esp_err.h"
#include "host/ble_hs.h"

/* NimBLE peripheral wrapper: starts the host, registers one GATT service table, advertises (connectable) with the
 * device name in the advertising data and the 128-bit service UUID in the scan response. */

typedef enum {
    HAL_BLE_STATE_OFF,
    HAL_BLE_STATE_ADVERTISING,
    HAL_BLE_STATE_CONNECTED,
} hal_ble_state_t;

/* gatt_services: NULL-terminated NimBLE service table (must stay valid for the lifetime of the program).
 * service_uuid: advertised in the scan response. Call once, after NVS and the event loop exist. */
esp_err_t hal_ble_start(const char *device_name, const struct ble_gatt_svc_def *gatt_services,
                        const ble_uuid128_t *service_uuid);

hal_ble_state_t hal_ble_get_state(void);
