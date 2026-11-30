/* Waveshare ESP32-S3-AUDIO-Board. Constants only. Sources and open points: .doc/waveshare/esp32-s3-audio-board_notes.md
 * Pins: Waveshare pinout picture and the working xiaozhi-esp32 config for this board. */

/* Console: native USB Serial/JTAG on the USB-C port (GPIO19/20, keep both free). */
#define BOARD_BOOT_BUTTON_GPIO     0

/* Ring of WS2812 LEDs on one data pin (the Waveshare docs: 7 LEDs). */
#define BOARD_RGB_LED_GPIO         38
#define BOARD_RGB_LED_COUNT        7

/* Sound side (feature `doa`). [DRAFT: not measured or confirmed; `doa axis` changes it at run time, so the board needs no
 * rebuild to calibrate.]
 * - LED ring: LED n sits at n * 360 / BOARD_RGB_LED_COUNT degrees, evenly spread; LED 0 is the 0 degree mark.
 * - BOARD_MIC_AXIS_ANGLE_DEG: on that same angle scale, the direction in which microphone A lies (from the board centre);
 *   microphone B is assumed on the opposite side. */
#define BOARD_MIC_AXIS_ANGLE_DEG       0
/* Raw-sample threshold: while the largest raw sample (16 bit, as the ADC delivers it, offset included) of both microphones is
 * under this, the ring shows nothing. */
#define BOARD_DOA_MIN_RAW              50

/* I2C bus shared by the audio codecs and the TCA9555 IO expander */
#define BOARD_AUDIO_I2C_PORT       0
#define BOARD_AUDIO_I2C_SDA_GPIO   11
#define BOARD_AUDIO_I2C_SCL_GPIO   10

/* esp_codec_dev takes the 8-bit I2C address form */
#define BOARD_AUDIO_ADC_I2C_ADDRESS    0x80   /* ES7210, microphones (0x40 as a 7-bit address) */
#define BOARD_AUDIO_DAC_I2C_ADDRESS    0x30   /* ES8311, speaker (0x18 as a 7-bit address) */

/* I2S, the ESP is master. DIN/DOUT are named from the ESP side. The Waveshare picture names GPIO15 "I2S_DOUT" and GPIO16
 * "I2S_DIN" (codec side); the xiaozhi code uses DIN = 15, DOUT = 16. If nothing is heard or nothing plays, swap them. */
#define BOARD_AUDIO_I2S_PORT       0
#define BOARD_AUDIO_I2S_MCLK_GPIO  12
#define BOARD_AUDIO_I2S_BCLK_GPIO  13
#define BOARD_AUDIO_I2S_WS_GPIO    14
#define BOARD_AUDIO_I2S_DIN_GPIO   15        /* ES7210 -> ESP (microphones) */
#define BOARD_AUDIO_I2S_DOUT_GPIO  16        /* ESP -> ES8311 (speaker) */

/* TCA9555 IO expander on the audio I2C bus. Only port 1 is ever written (EXIO8..EXIO15); port 0 holds LCD/touch/USB-mux
 * related lines and is left alone. */
#define BOARD_IO_EXPANDER_I2C_ADDRESS  0x20   /* 7-bit address, A0..A2 low */
#define BOARD_PA_ENABLE_EXPANDER_PIN   8      /* EXIO8: speaker amplifier enable, active high, off at boot */

/* Microphone capture through the ES7210 in TDM mode: 4 channels of 16 bit per frame. The raw buffer is read as int16[4] per
 * frame (see the notes: the two samples of a 32-bit word are swapped). These are the indices INSIDE that int16[4] frame of
 * the first microphone, the second microphone and the echo reference (the ES8311 output looped back in hardware).
 * Default assumes ES7210 slots MIC1, MIC2, MIC3(reference), MIC4 and the pairwise swap. Verify with `audio level`. */
#define BOARD_AUDIO_RAW_CHANNELS       4
#define BOARD_AUDIO_RAW_INDEX_MIC_A    1
#define BOARD_AUDIO_RAW_INDEX_MIC_B    0
#define BOARD_AUDIO_RAW_INDEX_REFERENCE 3

/* 1: feed the front-end "MMR" (2 microphones + echo reference: echo cancellation + noise reduction);
 * 0: feed "MM" (noise reduction only, no echo cancellation). */
#define BOARD_AUDIO_ECHO_REFERENCE     1

/* ES7210 gain in dB: the two microphones follow `audio gain`; the reference channel stays at this fixed gain. */
#define BOARD_AUDIO_REFERENCE_GAIN_DB  0.0f
