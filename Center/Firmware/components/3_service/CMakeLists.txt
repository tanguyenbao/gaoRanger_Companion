idf_component_register(SRCS "config_service.c" "wifi_service.c" "ble_provisioning_service.c" "home_link_service.c"
                            "audio_service.c" "wakeword_service.c" "feedback_service.c" "config_link_service.c"
                            "gemini_live_service.c" "assistant_service.c" "connectivity_service.c" "direction_service.c"
                       INCLUDE_DIRS include
                       REQUIRES 0_hal 1_driver 2_protocol board esp_timer esp_hw_support freertos heap lwip
                       PRIV_REQUIRES espressif__esp-sr espressif__cjson espressif__esp_websocket_client mbedtls esp-tls)
