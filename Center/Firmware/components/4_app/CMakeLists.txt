idf_component_register(SRCS "console/app_console.c" "wifi/app_wifi.c" "ble/app_ble.c" "node/app_node.c"
                            "selftest/app_selftest.c" "heartbeat/app_heartbeat.c" "audio/app_audio.c" "wake/app_wake.c" "doa/app_doa.c" "gemini/app_gemini.c" "link/app_link.c"
                       INCLUDE_DIRS include
                       REQUIRES 3_service 2_protocol board console freertos)
