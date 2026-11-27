idf_component_register(SRCS "hal_nvs.c" "hal_wifi.c" "hal_net.c" "hal_ble.c" "hal_audio_bus.c" "hal_io_expander.c" "hal_led.c" "hal_button.c"
                       INCLUDE_DIRS include
                       REQUIRES esp_driver_gpio esp_wifi esp_netif esp_event nvs_flash bt lwip esp_driver_i2c esp_driver_i2s esp_driver_rmt board)
