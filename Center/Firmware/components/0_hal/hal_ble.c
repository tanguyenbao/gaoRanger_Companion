#include "hal_ble.h"

#include <string.h>

#include "esp_log.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

static const char *TAG = "hal_ble";

static uint8_t own_address_type;
static char advertised_name[32];
static const ble_uuid128_t *advertised_service_uuid;
static volatile hal_ble_state_t current_state = HAL_BLE_STATE_OFF;
static bool host_running;
static volatile bool stopping;        /* set while hal_ble_stop runs: no re-advertising after the disconnect event */
static uint16_t connection_handle = BLE_HS_CONN_HANDLE_NONE;

static void start_advertising(void);

static int on_gap_event(struct ble_gap_event *event, void *argument)
{
    (void)argument;
    switch (event->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (event->connect.status == 0) {
            connection_handle = event->connect.conn_handle;
            current_state = HAL_BLE_STATE_CONNECTED;
            ESP_LOGI(TAG, "central connected");
        } else {
            start_advertising();
        }
        break;
    case BLE_GAP_EVENT_DISCONNECT:
        ESP_LOGI(TAG, "central disconnected (reason %d)", event->disconnect.reason);
        connection_handle = BLE_HS_CONN_HANDLE_NONE;
        start_advertising();
        break;
    case BLE_GAP_EVENT_ADV_COMPLETE:
        start_advertising();
        break;
    default:
        break;
    }
    return 0;
}

static void start_advertising(void)
{
    if (stopping) {
        return;
    }
    struct ble_hs_adv_fields advertising_fields;
    memset(&advertising_fields, 0, sizeof(advertising_fields));
    advertising_fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    advertising_fields.name = (uint8_t *)advertised_name;
    advertising_fields.name_len = (uint8_t)strlen(advertised_name);
    advertising_fields.name_is_complete = 1;
    int result = ble_gap_adv_set_fields(&advertising_fields);
    if (result != 0) {
        ESP_LOGE(TAG, "ble_gap_adv_set_fields failed: %d", result);
        return;
    }

    struct ble_hs_adv_fields response_fields;
    memset(&response_fields, 0, sizeof(response_fields));
    response_fields.uuids128 = advertised_service_uuid;
    response_fields.num_uuids128 = 1;
    response_fields.uuids128_is_complete = 1;
    result = ble_gap_adv_rsp_set_fields(&response_fields);
    if (result != 0) {
        ESP_LOGE(TAG, "ble_gap_adv_rsp_set_fields failed: %d", result);
        return;
    }

    struct ble_gap_adv_params advertising_params;
    memset(&advertising_params, 0, sizeof(advertising_params));
    advertising_params.conn_mode = BLE_GAP_CONN_MODE_UND;
    advertising_params.disc_mode = BLE_GAP_DISC_MODE_GEN;
    result = ble_gap_adv_start(own_address_type, NULL, BLE_HS_FOREVER, &advertising_params, on_gap_event, NULL);
    if (result != 0) {
        ESP_LOGE(TAG, "ble_gap_adv_start failed: %d", result);
        return;
    }
    current_state = HAL_BLE_STATE_ADVERTISING;
    ESP_LOGI(TAG, "advertising as '%s'", advertised_name);
}

static void on_host_sync(void)
{
    int result = ble_hs_util_ensure_addr(0);
    if (result == 0) {
        result = ble_hs_id_infer_auto(0, &own_address_type);
    }
    if (result != 0) {
        ESP_LOGE(TAG, "no usable BLE address: %d", result);
        return;
    }
    start_advertising();
}

static void host_task(void *parameter)
{
    (void)parameter;
    nimble_port_run();   /* returns only when nimble_port_stop() is called */
    nimble_port_freertos_deinit();
}

esp_err_t hal_ble_start(const char *device_name, const struct ble_gatt_svc_def *gatt_services,
                        const ble_uuid128_t *service_uuid)
{
    if (host_running) {
        return ESP_OK;
    }
    strlcpy(advertised_name, device_name, sizeof(advertised_name));
    advertised_service_uuid = service_uuid;

    esp_err_t result = nimble_port_init();
    if (result != ESP_OK) {
        return result;
    }
    ble_hs_cfg.sync_cb = on_host_sync;
    ble_svc_gap_init();
    ble_svc_gatt_init();
    int status = ble_gatts_count_cfg(gatt_services);
    if (status == 0) {
        status = ble_gatts_add_svcs(gatt_services);
    }
    if (status != 0) {
        ESP_LOGE(TAG, "GATT table rejected: %d", status);
        nimble_port_deinit();
        return ESP_FAIL;
    }
    ble_svc_gap_device_name_set(device_name);
    current_state = HAL_BLE_STATE_OFF;
    connection_handle = BLE_HS_CONN_HANDLE_NONE;
    host_running = true;
    nimble_port_freertos_init(host_task);   /* on_host_sync() then starts advertising */
    return ESP_OK;
}

esp_err_t hal_ble_stop(void)
{
    if (!host_running) {
        return ESP_OK;
    }
    /* Never call this from the NimBLE host task (a GATT callback): nimble_port_stop() waits for that task to end. */
    stopping = true;
    ble_gap_adv_stop();
    if (connection_handle != BLE_HS_CONN_HANDLE_NONE) {
        ble_gap_terminate(connection_handle, BLE_ERR_REM_USER_CONN_TERM);
    }
    const int status = nimble_port_stop();
    if (status != 0) {
        ESP_LOGE(TAG, "nimble_port_stop failed: %d", status);
        stopping = false;
        return ESP_FAIL;
    }
    nimble_port_deinit();
    host_running = false;
    stopping = false;
    connection_handle = BLE_HS_CONN_HANDLE_NONE;
    current_state = HAL_BLE_STATE_OFF;
    ESP_LOGI(TAG, "stopped, controller and host released");
    return ESP_OK;
}

hal_ble_state_t hal_ble_get_state(void)
{
    return current_state;
}
