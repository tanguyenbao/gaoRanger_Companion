#include "ble_provisioning_service.h"

#include <stdint.h>
#include <string.h>

#include "config_service.h"
#include "esp_log.h"
#include "wifi_service.h"

static const char *TAG = "ble_prov";

/* UUIDs in little-endian byte order (NimBLE convention). Big-endian text: 6e9a000N-6b1a-4c3e-9f0a-47616f526e67. */
#define PROVISIONING_UUID_BYTES(last_digit) \
    BLE_UUID128_INIT(0x67, 0x6e, 0x52, 0x6f, 0x61, 0x47, 0x0a, 0x9f, 0x3e, 0x4c, 0x1a, 0x6b, (last_digit), 0x00, 0x9a, 0x6e)

static const ble_uuid128_t service_uuid = PROVISIONING_UUID_BYTES(0x01);
static const ble_uuid128_t ssid_uuid = PROVISIONING_UUID_BYTES(0x02);
static const ble_uuid128_t password_uuid = PROVISIONING_UUID_BYTES(0x03);
static const ble_uuid128_t command_uuid = PROVISIONING_UUID_BYTES(0x04);
static const ble_uuid128_t status_uuid = PROVISIONING_UUID_BYTES(0x05);

typedef enum {
    CHARACTERISTIC_SSID,
    CHARACTERISTIC_PASSWORD,
    CHARACTERISTIC_COMMAND,
    CHARACTERISTIC_STATUS,
} characteristic_id_t;

#define COMMAND_CONNECT 0x01
#define COMMAND_FORGET  0x02

static ble_provisioning_credentials_callback_t credentials_callback;
static char written_ssid[CONFIG_SSID_MAX_LENGTH + 1];
static char written_password[CONFIG_PASSWORD_MAX_LENGTH + 1];

/* Copies a written value into text (terminated). Returns false when it is longer than max_length. */
static bool read_written_text(struct ble_gatt_access_ctxt *context, char *text, size_t max_length)
{
    const uint16_t length = OS_MBUF_PKTLEN(context->om);
    if (length > max_length) {
        return false;
    }
    uint16_t copied = 0;
    if (ble_hs_mbuf_to_flat(context->om, text, (uint16_t)max_length, &copied) != 0) {
        return false;
    }
    text[copied] = '\0';
    return true;
}

static int handle_command(struct ble_gatt_access_ctxt *context)
{
    uint8_t command = 0;
    uint16_t copied = 0;
    if (OS_MBUF_PKTLEN(context->om) != 1 || ble_hs_mbuf_to_flat(context->om, &command, 1, &copied) != 0) {
        return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
    }
    if (command == COMMAND_CONNECT) {
        if (config_service_save_wifi(written_ssid, written_password) != ESP_OK ||
            wifi_service_connect(written_ssid, written_password) != ESP_OK) {
            ESP_LOGW(TAG, "connect command rejected (empty or too long SSID/password)");
            return BLE_ATT_ERR_UNLIKELY;
        }
        ESP_LOGI(TAG, "Wi-Fi '%s' received over BLE, connecting", written_ssid);   /* password is never logged */
        if (credentials_callback != NULL) {
            credentials_callback();   /* only posts: this runs in the NimBLE host task, which cannot stop itself */
        }
        return 0;
    }
    if (command == COMMAND_FORGET) {
        wifi_service_forget();
        written_ssid[0] = '\0';
        written_password[0] = '\0';
        ESP_LOGI(TAG, "Wi-Fi forgotten");
        return 0;
    }
    return BLE_ATT_ERR_UNLIKELY;
}

static int on_characteristic_access(uint16_t connection_handle, uint16_t attribute_handle,
                                    struct ble_gatt_access_ctxt *context, void *argument)
{
    (void)connection_handle;
    (void)attribute_handle;
    const characteristic_id_t which = (characteristic_id_t)(uintptr_t)argument;

    if (context->op == BLE_GATT_ACCESS_OP_READ_CHR && which == CHARACTERISTIC_STATUS) {
        char status[48];
        wifi_service_get_status_text(status, sizeof(status));
        return os_mbuf_append(context->om, status, strlen(status)) == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
    }
    if (context->op == BLE_GATT_ACCESS_OP_WRITE_CHR) {
        switch (which) {
        case CHARACTERISTIC_SSID:
            return read_written_text(context, written_ssid, CONFIG_SSID_MAX_LENGTH) ? 0 : BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
        case CHARACTERISTIC_PASSWORD:
            return read_written_text(context, written_password, CONFIG_PASSWORD_MAX_LENGTH) ? 0 : BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
        case CHARACTERISTIC_COMMAND:
            return handle_command(context);
        default:
            break;
        }
    }
    return BLE_ATT_ERR_UNLIKELY;
}

static const struct ble_gatt_svc_def gatt_services[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &service_uuid.u,
        .characteristics = (struct ble_gatt_chr_def[]) {
            {.uuid = &ssid_uuid.u, .access_cb = on_characteristic_access, .arg = (void *)(uintptr_t)CHARACTERISTIC_SSID,
             .flags = BLE_GATT_CHR_F_WRITE},
            {.uuid = &password_uuid.u, .access_cb = on_characteristic_access, .arg = (void *)(uintptr_t)CHARACTERISTIC_PASSWORD,
             .flags = BLE_GATT_CHR_F_WRITE},
            {.uuid = &command_uuid.u, .access_cb = on_characteristic_access, .arg = (void *)(uintptr_t)CHARACTERISTIC_COMMAND,
             .flags = BLE_GATT_CHR_F_WRITE},
            {.uuid = &status_uuid.u, .access_cb = on_characteristic_access, .arg = (void *)(uintptr_t)CHARACTERISTIC_STATUS,
             .flags = BLE_GATT_CHR_F_READ},
            {0},
        },
    },
    {0},
};

esp_err_t ble_provisioning_service_start(void)
{
    return hal_ble_start(BLE_PROVISIONING_DEVICE_NAME, gatt_services, &service_uuid);
}

esp_err_t ble_provisioning_service_stop(void)
{
    written_ssid[0] = '\0';
    written_password[0] = '\0';
    return hal_ble_stop();
}

void ble_provisioning_service_set_credentials_callback(ble_provisioning_credentials_callback_t callback)
{
    credentials_callback = callback;
}

hal_ble_state_t ble_provisioning_service_get_state(void)
{
    return hal_ble_get_state();
}
