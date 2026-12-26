#include "board_internal.h"
#include "pins.h"

#include "ar_hal_devices.h"

#include "driver/i2c_master.h"
#include "esp_check.h"
#include "esp_log.h"

/* QMI8658C, accelerometer only: 2 g range, 125 Hz. Which way each axis points
 * on this board has not been checked. */
#define REG_WHO_AM_I 0x00
#define WHO_AM_I 0x05
#define REG_CTRL1 0x02
#define CTRL1_AUTO_INCREMENT 0x40  /* and little-endian */
#define REG_CTRL2 0x03
#define CTRL2_2G_125HZ 0x06
#define REG_CTRL5 0x06
#define CTRL5_ACCEL_FILTER 0x01
#define REG_CTRL7 0x08
#define CTRL7_ACCEL_ON 0x01
#define REG_ACCEL 0x35
#define COUNTS_PER_G 16384
#define TIMEOUT_MS 5

static const char *TAG = "motion";
static const uint8_t addresses[] = {0x6B, 0x6A};

static i2c_master_dev_handle_t sensor;

static esp_err_t read_registers(uint8_t first, uint8_t *values, size_t count)
{
    return i2c_master_transmit_receive(sensor, &first, 1, values, count, TIMEOUT_MS);
}

static esp_err_t write_register(uint8_t reg, uint8_t value)
{
    const uint8_t message[] = {reg, value};
    return i2c_master_transmit(sensor, message, sizeof(message), TIMEOUT_MS);
}

static esp_err_t find(i2c_master_bus_handle_t bus)
{
    for (size_t i = 0; i < sizeof(addresses); i++) {
        const i2c_device_config_t config = {
            .dev_addr_length = I2C_ADDR_BIT_LEN_7,
            .device_address = addresses[i],
            .scl_speed_hz = 400 * 1000,
        };
        uint8_t id = 0;

        if (i2c_master_probe(bus, addresses[i], TIMEOUT_MS) != ESP_OK) continue;
        ESP_RETURN_ON_ERROR(i2c_master_bus_add_device(bus, &config, &sensor), TAG, "device");
        if (read_registers(REG_WHO_AM_I, &id, 1) == ESP_OK && id == WHO_AM_I) return ESP_OK;
        ESP_LOGW(TAG, "address 0x%02x answers with id 0x%02x", addresses[i], id);
        i2c_master_bus_rm_device(sensor);
        sensor = NULL;
    }
    return ESP_ERR_NOT_FOUND;
}

static esp_err_t start(i2c_master_bus_handle_t *bus)
{
    const i2c_master_bus_config_t bus_config = {
        .i2c_port = I2C_NUM_1,
        .sda_io_num = PIN_MOTION_SDA,
        .scl_io_num = PIN_MOTION_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = 1,
    };

    ESP_RETURN_ON_ERROR(i2c_new_master_bus(&bus_config, bus), TAG, "bus");
    ESP_RETURN_ON_ERROR(find(*bus), TAG, "sensor");
    ESP_RETURN_ON_ERROR(write_register(REG_CTRL1, CTRL1_AUTO_INCREMENT), TAG, "ctrl1");
    ESP_RETURN_ON_ERROR(write_register(REG_CTRL2, CTRL2_2G_125HZ), TAG, "ctrl2");
    ESP_RETURN_ON_ERROR(write_register(REG_CTRL5, CTRL5_ACCEL_FILTER), TAG, "ctrl5");
    return write_register(REG_CTRL7, CTRL7_ACCEL_ON);
}

ar_part_state_t motion_start(void)
{
    i2c_master_bus_handle_t bus = NULL;
    esp_err_t err = start(&bus);

    if (err == ESP_OK) {
        ESP_LOGI(TAG, "ready");
        return AR_PART_READY;
    }
    ESP_LOGE(TAG, "motion unavailable: %s", esp_err_to_name(err));
    if (sensor == NULL && bus != NULL) i2c_del_master_bus(bus);
    sensor = NULL;
    return err == ESP_ERR_NOT_FOUND ? AR_PART_ABSENT : AR_PART_FAILED;
}

static int to_thousandths(const uint8_t *bytes)
{
    return (int16_t)(bytes[0] | bytes[1] << 8) * 1000 / COUNTS_PER_G;
}

bool ar_hal_motion(ar_motion_t *motion)
{
    uint8_t bytes[6];

    if (sensor == NULL || read_registers(REG_ACCEL, bytes, sizeof(bytes)) != ESP_OK) return false;
    motion->x = to_thousandths(&bytes[0]);
    motion->y = to_thousandths(&bytes[2]);
    motion->z = to_thousandths(&bytes[4]);
    return true;
}
