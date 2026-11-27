#include "app_console.h"

#include "esp_console.h"
#include "sdkconfig.h"

/* The Waveshare ESP32-S3-AUDIO-Board has no USB-to-UART chip: the console runs on the native USB Serial/JTAG port of the
 * USB-C connector (CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG in sdkconfig.defaults). */
#if !CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG
#error "This board needs CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG=y (see sdkconfig.defaults)"
#endif

esp_err_t app_console_start(void)
{
    esp_console_repl_t *repl = NULL;
    esp_console_repl_config_t repl_config = ESP_CONSOLE_REPL_CONFIG_DEFAULT();
    repl_config.prompt = "center> ";
    repl_config.max_cmdline_length = 160;

    esp_console_dev_usb_serial_jtag_config_t hardware_config = ESP_CONSOLE_DEV_USB_SERIAL_JTAG_CONFIG_DEFAULT();

    esp_err_t result = esp_console_new_repl_usb_serial_jtag(&hardware_config, &repl_config, &repl);
    if (result != ESP_OK) {
        return result;
    }
    result = esp_console_register_help_command();
    if (result != ESP_OK) {
        return result;
    }
    return esp_console_start_repl(repl);
}
