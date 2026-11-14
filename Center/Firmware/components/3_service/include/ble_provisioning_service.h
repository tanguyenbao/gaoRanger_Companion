#pragma once

#include <stdbool.h>

#include "esp_err.h"
#include "hal_ble.h"

/* Wi-Fi provisioning over BLE (custom GATT, the contract of Tools/hub/core/ble_protocol.py).
 * Service 6e9a0001-6b1a-4c3e-9f0a-47616f526e67, characteristics ...0002 SSID (write), ...0003 PASSWORD (write),
 * ...0004 COMMAND (write 1 byte: 0x01 connect with the written SSID/password and save them, 0x02 forget Wi-Fi),
 * ...0005 STATUS (read: "idle" | "connecting" | "connected <ip>" | "failed <reason>").
 * The password travels unencrypted until BLE pairing/encryption is decided (issue ISS-002). */

#define BLE_PROVISIONING_DEVICE_NAME "GaoRanger-S31"

/* Starts BLE and begins advertising. Needs config_service_init and wifi_service_start first. */
esp_err_t ble_provisioning_service_start(void);

hal_ble_state_t ble_provisioning_service_get_state(void);

/* Silences BLE while a Gemini session streams audio (true) and brings advertising back afterwards (false). */
esp_err_t ble_provisioning_service_set_paused(bool paused);
