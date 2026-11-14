/* ESP32-S31-Function-CoreBoard-1. Constants only.
 * UART/BOOT/LED pins: board user guide, header J2 table. Audio pins: esp-board-manager board definition
 * esp_boards/esp32_s31_function_coreboard_1 (v0.7.2), confirmed by the user on 2026-11-14. Not yet checked against the
 * schematic: its own file marks the I2C and MCLK pins "TO_BE_CONFIRMED". */

#define BOARD_UART0_TX_GPIO        58   /* J2 pin 3  TX0, also the USB-C-to-UART bridge */
#define BOARD_UART0_RX_GPIO        59   /* J2 pin 4  RXD */
#define BOARD_BOOT_BUTTON_GPIO     61   /* J2 pin 5, BOOT button */
#define BOARD_RGB_LED_GPIO         60   /* addressable RGB LED (WS2812 type) */

#define BOARD_CONSOLE_UART_PORT    0
#define BOARD_CONSOLE_BAUD_RATE    115200

/* Audio: ES8311 codec (mono ADC + DAC, the onboard mic is wired to it) and NS4150B speaker amplifier */
#define BOARD_AUDIO_I2C_PORT       0
#define BOARD_AUDIO_I2C_SDA_GPIO   51
#define BOARD_AUDIO_I2C_SCL_GPIO   50
#define BOARD_AUDIO_I2C_FREQUENCY_HZ 400000
#define BOARD_AUDIO_CODEC_I2C_ADDRESS 0x30   /* 8-bit form (0x18 as a 7-bit address) */

#define BOARD_AUDIO_I2S_PORT       0
#define BOARD_AUDIO_I2S_MCLK_GPIO  52
#define BOARD_AUDIO_I2S_BCLK_GPIO  53
#define BOARD_AUDIO_I2S_WS_GPIO    55
#define BOARD_AUDIO_I2S_DOUT_GPIO  56        /* ESP -> codec (playback) */
#define BOARD_AUDIO_I2S_DIN_GPIO   54        /* codec -> ESP (microphone) */

#define BOARD_AUDIO_PA_ENABLE_GPIO 57        /* NS4150B enable, active high, off at boot */
