#include "app_console.h"

#include "board_s31_coreboard.h"
#include "esp_console.h"

esp_err_t app_console_start(void)
{
    esp_console_repl_t *repl = NULL;
    esp_console_repl_config_t repl_config = ESP_CONSOLE_REPL_CONFIG_DEFAULT();
    repl_config.prompt = "center> ";
    repl_config.max_cmdline_length = 160;

    esp_console_dev_uart_config_t hardware_config = ESP_CONSOLE_DEV_UART_CONFIG_DEFAULT();
    hardware_config.baud_rate = BOARD_CONSOLE_BAUD_RATE;

    esp_err_t result = esp_console_new_repl_uart(&hardware_config, &repl_config, &repl);
    if (result != ESP_OK) {
        return result;
    }
    result = esp_console_register_help_command();
    if (result != ESP_OK) {
        return result;
    }
    return esp_console_start_repl(repl);
}
