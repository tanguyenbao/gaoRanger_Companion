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
    HAL_BLE_STATE_PAUSED,          /* deliberately silent: no advertising, no connection (see hal_ble_set_paused) */
} hal_ble_state_t;

/* gatt_services: NULL-terminated NimBLE service table (must stay valid for the lifetime of the program).
 * service_uuid: advertised in the scan response. Call once, after NVS and the event loop exist. */
esp_err_t hal_ble_start(const char *device_name, const struct ble_gatt_svc_def *gatt_services,
                        const ble_uuid128_t *service_uuid);

hal_ble_state_t hal_ble_get_state(void);

/* paused = true: stops advertising and drops a connected central, and keeps BLE silent so the radio is left to Wi-Fi
 * (BLE and Wi-Fi share one 2.4 GHz radio). paused = false: advertises again. Safe to call from any task. */
esp_err_t hal_ble_set_paused(bool paused);
