#include "hal_io_expander.h"

#include "board_s3_audio.h"

#define REGISTER_INPUT_PORT_1   0x01
#define REGISTER_OUTPUT_PORT_1  0x03
#define REGISTER_CONFIG_PORT_1  0x07   /* bit = 1: input, bit = 0: output */
#define I2C_TIMEOUT_MS          100
#define PORT_1_FIRST_PIN        8
#define PORT_1_LAST_PIN         15

static i2c_master_dev_handle_t expander_device;

static esp_err_t read_register(uint8_t register_address, uint8_t *value)
{
    return i2c_master_transmit_receive(expander_device, &register_address, 1, value, 1, I2C_TIMEOUT_MS);
}

static esp_err_t write_register(uint8_t register_address, uint8_t value)
{
    const uint8_t frame[2] = { register_address, value };
    return i2c_master_transmit(expander_device, frame, sizeof(frame), I2C_TIMEOUT_MS);
}

esp_err_t hal_io_expander_init(i2c_master_bus_handle_t i2c_bus)
{
    if (expander_device != NULL) {
        return ESP_OK;
    }
    const i2c_device_config_t device_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = BOARD_IO_EXPANDER_I2C_ADDRESS,
        .scl_speed_hz = 400000,
    };
    return i2c_master_bus_add_device(i2c_bus, &device_config, &expander_device);
}

esp_err_t hal_io_expander_set_output(int pin, bool high)
{
    if (expander_device == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    if (pin < PORT_1_FIRST_PIN || pin > PORT_1_LAST_PIN) {
        return ESP_ERR_INVALID_ARG;
    }
    const uint8_t bit_mask = (uint8_t)(1u << (pin - PORT_1_FIRST_PIN));
    uint8_t output_value = 0;
    esp_err_t result = read_register(REGISTER_OUTPUT_PORT_1, &output_value);
    if (result != ESP_OK) {
        return result;
    }
    output_value = high ? (uint8_t)(output_value | bit_mask) : (uint8_t)(output_value & ~bit_mask);
    result = write_register(REGISTER_OUTPUT_PORT_1, output_value);   /* level first, then direction: no glitch on the pin */
    if (result != ESP_OK) {
        return result;
    }
    uint8_t config_value = 0xFF;
    result = read_register(REGISTER_CONFIG_PORT_1, &config_value);
    if (result != ESP_OK) {
        return result;
    }
    return write_register(REGISTER_CONFIG_PORT_1, (uint8_t)(config_value & ~bit_mask));
}

esp_err_t hal_io_expander_get_input(int pin, bool *high)
{
    if (expander_device == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    if (pin < PORT_1_FIRST_PIN || pin > PORT_1_LAST_PIN || high == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    uint8_t input_value = 0;
    const esp_err_t result = read_register(REGISTER_INPUT_PORT_1, &input_value);
    if (result == ESP_OK) {
        *high = (input_value >> (pin - PORT_1_FIRST_PIN)) & 1;
    }
    return result;
}
