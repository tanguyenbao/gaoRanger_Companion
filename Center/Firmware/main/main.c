/* Entry point only: starts the layers in order. No feature logic here. */

#include "app_audio.h"
#include "app_ble.h"
#include "app_console.h"
#include "app_doa.h"
#include "app_gemini.h"
#include "app_heartbeat.h"
#include "app_link.h"
#include "app_node.h"
#include "app_selftest.h"
#include "app_wake.h"
#include "app_wifi.h"
#include "audio_service.h"
#include "config_service.h"
#include "connectivity_service.h"
#include "direction_service.h"
#include "esp_log.h"
#include "home_link_service.h"
#include "assistant_service.h"
#include "feedback_service.h"
#include "wakeword_service.h"
#include "wifi_service.h"

static const char *TAG = "main";

/* Logs the failure and keeps booting the rest, so the console stays reachable to diagnose it. */
static void report_if_failed(const char *step, esp_err_t result)
{
    if (result != ESP_OK) {
        ESP_LOGE(TAG, "%s failed: %s", step, esp_err_to_name(result));
    }
}

void app_main(void)
{
    ESP_LOGI(TAG, "GaoRanger Center, Waveshare ESP32-S3-AUDIO-Board");

    report_if_failed("config_service_init", config_service_init());
    report_if_failed("wifi_service_start", wifi_service_start());
    report_if_failed("home_link_service_start", home_link_service_start());

    report_if_failed("audio_service_start", audio_service_start());
    report_if_failed("feedback_service_start", feedback_service_start());
    report_if_failed("direction_service_start", direction_service_start());
    report_if_failed("assistant_service_start", assistant_service_start());
    /* BLE is off unless needed: this decides (saved Wi-Fi -> network, none -> BLE mode) and starts the BOOT-button watch. */
    report_if_failed("connectivity_service_start", connectivity_service_start());

    report_if_failed("app_wifi_register", app_wifi_register());
    report_if_failed("app_ble_register", app_ble_register());
    report_if_failed("app_node_register", app_node_register());
    report_if_failed("app_audio_register", app_audio_register());
    report_if_failed("app_wake_register", app_wake_register());
    report_if_failed("app_doa_register", app_doa_register());
    report_if_failed("app_gemini_register", app_gemini_register());
    report_if_failed("app_link_start", app_link_start());
    report_if_failed("app_selftest_register", app_selftest_register());
    report_if_failed("app_heartbeat_start", app_heartbeat_start());
    report_if_failed("app_console_start", app_console_start());
    if (connectivity_service_get_mode() == CONNECTIVITY_MODE_NETWORK) {
        feedback_service_play(FEEDBACK_READY);   /* in BLE mode the steady blue LED already says what state the board is in */
    }

    /* Last on purpose: creating the wake-word engine is heavy (it unpacks the model) and, if it ever hangs, the console,
     * the `gemini` commands and the configuration link are already up and the log says where it stopped. */
    if (connectivity_service_get_mode() == CONNECTIVITY_MODE_NETWORK) {
        ESP_LOGI(TAG, "starting the wake-word engine, this can take a while");
        report_if_failed("wakeword_service_start", assistant_service_set_listening_enabled(true));
        ESP_LOGI(TAG, "wake-word engine started");
    } else {
        ESP_LOGI(TAG, "BLE mode: the wake-word engine stays off until the network is back");
    }
}
