#include "bme280.h"
#include "esp_log.h"
#include <string.h>

static const char *TAG = "BME280";

// Чтение регистра
static esp_err_t bme280_read_reg(bme280_t *dev, uint8_t reg, uint8_t *data, size_t len)
{
    return i2c_master_write_read_device(dev->i2c_port, dev->i2c_address,
                                       &reg, 1, data, len,
                                       pdMS_TO_TICKS(1000));
}

// Запись регистра
static esp_err_t bme280_write_reg(bme280_t *dev, uint8_t reg, uint8_t data)
{
    uint8_t write_buf[2] = {reg, data};
    return i2c_master_write_to_device(dev->i2c_port, dev->i2c_address,
                                     write_buf, 2, pdMS_TO_TICKS(1000));
}

// Инициализация BME280
esp_err_t bme280_init(bme280_t *dev, i2c_port_t i2c_port, uint8_t address)
{
    dev->i2c_port = i2c_port;
    dev->i2c_address = address;

    uint8_t chip_id;
    esp_err_t ret = bme280_read_reg(dev, BME280_REG_ID, &chip_id, 1);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to read chip ID");
        return ret;
    }

    if (chip_id != BME280_CHIP_ID) {
        ESP_LOGE(TAG, "Invalid chip ID: 0x%02X, expected 0x%02X", chip_id, BME280_CHIP_ID);
        return ESP_ERR_NOT_FOUND;
    }

    ESP_LOGI(TAG, "BME280 found, chip ID: 0x%02X", chip_id);

    // Сброс датчика
    ret = bme280_write_reg(dev, BME280_REG_RESET, 0xB6);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to reset sensor");
        return ret;
    }

    vTaskDelay(pdMS_TO_TICKS(100));

    // Чтение калибровочных данных
    ret = bme280_read_calibration(dev);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to read calibration data");
        return ret;
    }

    // Конфигурация датчика
    ret = bme280_configure(dev);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to configure sensor");
        return ret;
    }

    return ESP_OK;
}

// Чтение калибровочных данных
esp_err_t bme280_read_calibration(bme280_t *dev)
{
    uint8_t calib_data[26];

    // Чтение калибровочных данных температуры и давления (0x88..0x9F, 24 байта)
    esp_err_t ret = bme280_read_reg(dev, BME280_REG_DIG_T1, calib_data, 24);
    if (ret != ESP_OK) {
        return ret;
    }

    dev->calib.dig_T1 = (calib_data[1] << 8) | calib_data[0];
    dev->calib.dig_T2 = (calib_data[3] << 8) | calib_data[2];
    dev->calib.dig_T3 = (calib_data[5] << 8) | calib_data[4];

    dev->calib.dig_P1 = (calib_data[7] << 8) | calib_data[6];
    dev->calib.dig_P2 = (calib_data[9] << 8) | calib_data[8];
    dev->calib.dig_P3 = (calib_data[11] << 8) | calib_data[10];
    dev->calib.dig_P4 = (calib_data[13] << 8) | calib_data[12];
    dev->calib.dig_P5 = (calib_data[15] << 8) | calib_data[14];
    dev->calib.dig_P6 = (calib_data[17] << 8) | calib_data[16];
    dev->calib.dig_P7 = (calib_data[19] << 8) | calib_data[18];
    dev->calib.dig_P8 = (calib_data[21] << 8) | calib_data[20];
    dev->calib.dig_P9 = (calib_data[23] << 8) | calib_data[22];

    // Чтение dig_H1 (регистр 0xA1)
    uint8_t h1;
    ret = bme280_read_reg(dev, BME280_REG_DIG_H1, &h1, 1);
    if (ret != ESP_OK) {
        return ret;
    }
    dev->calib.dig_H1 = h1;

    // Чтение dig_H2..dig_H6 (регистры 0xE1..0xE7, 7 байт)
    uint8_t hum_calib[7];
    ret = bme280_read_reg(dev, BME280_REG_DIG_H2, hum_calib, 7);
    if (ret != ESP_OK) {
        return ret;
    }

    dev->calib.dig_H2 = (int16_t)((hum_calib[1] << 8) | hum_calib[0]);
    dev->calib.dig_H3 = hum_calib[2];
    dev->calib.dig_H4 = (int16_t)((hum_calib[3] << 4) | (hum_calib[4] & 0x0F));
    dev->calib.dig_H5 = (int16_t)((hum_calib[5] << 4) | (hum_calib[4] >> 4));
    dev->calib.dig_H6 = (int8_t)hum_calib[6];

    ESP_LOGI(TAG, "Calibration data loaded (T, P, H)");
    return ESP_OK;
}

// Конфигурация датчика
esp_err_t bme280_configure(bme280_t *dev)
{
    esp_err_t ret;

    // ВАЖНО: ctrl_hum нужно записать ДО ctrl_meas,
    // т.к. изменения ctrl_hum применяются только после записи ctrl_meas
    // Humidity oversampling x1
    ret = bme280_write_reg(dev, BME280_REG_CTRL_HUM, BME280_OVERSAMPLING_1X);
    if (ret != ESP_OK) {
        return ret;
    }

    // Настройка фильтра и времени ожидания
    // Standby time 500ms, filter coefficient 16
    uint8_t config = (0x04 << 5) | (0x04 << 2);
    ret = bme280_write_reg(dev, BME280_REG_CONFIG, config);
    if (ret != ESP_OK) {
        return ret;
    }

    // Настройка oversampling и режима
    // Temp oversampling x2, Pressure oversampling x16, Normal mode
    uint8_t ctrl_meas = (BME280_OVERSAMPLING_2X << 5) |
                        (BME280_OVERSAMPLING_16X << 2) |
                        BME280_MODE_NORMAL;

    ret = bme280_write_reg(dev, BME280_REG_CTRL_MEAS, ctrl_meas);

    return ret;
}

// Компенсация температуры
static int32_t bme280_compensate_temperature(bme280_t *dev, int32_t adc_T)
{
    int32_t var1, var2;

    var1 = ((((adc_T >> 3) - ((int32_t)dev->calib.dig_T1 << 1))) *
            ((int32_t)dev->calib.dig_T2)) >> 11;

    var2 = (((((adc_T >> 4) - ((int32_t)dev->calib.dig_T1)) *
              ((adc_T >> 4) - ((int32_t)dev->calib.dig_T1))) >> 12) *
            ((int32_t)dev->calib.dig_T3)) >> 14;

    dev->calib.t_fine = var1 + var2;

    return (dev->calib.t_fine * 5 + 128) >> 8;
}

// Компенсация давления
static uint32_t bme280_compensate_pressure(bme280_t *dev, int32_t adc_P)
{
    int64_t var1, var2, p;

    var1 = ((int64_t)dev->calib.t_fine) - 128000;
    var2 = var1 * var1 * (int64_t)dev->calib.dig_P6;
    var2 = var2 + ((var1 * (int64_t)dev->calib.dig_P5) << 17);
    var2 = var2 + (((int64_t)dev->calib.dig_P4) << 35);
    var1 = ((var1 * var1 * (int64_t)dev->calib.dig_P3) >> 8) +
           ((var1 * (int64_t)dev->calib.dig_P2) << 12);
    var1 = (((((int64_t)1) << 47) + var1)) * ((int64_t)dev->calib.dig_P1) >> 33;

    if (var1 == 0) {
        return 0;
    }

    p = 1048576 - adc_P;
    p = (((p << 31) - var2) * 3125) / var1;
    var1 = (((int64_t)dev->calib.dig_P9) * (p >> 13) * (p >> 13)) >> 25;
    var2 = (((int64_t)dev->calib.dig_P8) * p) >> 19;
    p = ((p + var1 + var2) >> 8) + (((int64_t)dev->calib.dig_P7) << 4);

    return (uint32_t)p;
}

// Компенсация влажности
static uint32_t bme280_compensate_humidity(bme280_t *dev, int32_t adc_H)
{
    int32_t v_x1_u32r;

    v_x1_u32r = (dev->calib.t_fine - ((int32_t)76800));
    v_x1_u32r = (((((adc_H << 14) - (((int32_t)dev->calib.dig_H4) << 20) -
                    (((int32_t)dev->calib.dig_H5) * v_x1_u32r)) +
                   ((int32_t)16384)) >> 15) *
                 (((((((v_x1_u32r * ((int32_t)dev->calib.dig_H6)) >> 10) *
                      (((v_x1_u32r * ((int32_t)dev->calib.dig_H3)) >> 11) +
                       ((int32_t)32768))) >> 10) +
                    ((int32_t)2097152)) *
                       ((int32_t)dev->calib.dig_H2) + 8192) >> 14));

    v_x1_u32r = (v_x1_u32r - (((((v_x1_u32r >> 15) * (v_x1_u32r >> 15)) >> 7) *
                                ((int32_t)dev->calib.dig_H1)) >> 4));

    v_x1_u32r = (v_x1_u32r < 0) ? 0 : v_x1_u32r;
    v_x1_u32r = (v_x1_u32r > 419430400) ? 419430400 : v_x1_u32r;

    return (uint32_t)(v_x1_u32r >> 12);
}

// Чтение температуры
esp_err_t bme280_read_temperature(bme280_t *dev, float *temperature)
{
    uint8_t data[3];

    esp_err_t ret = bme280_read_reg(dev, BME280_REG_TEMP_MSB, data, 3);
    if (ret != ESP_OK) {
        return ret;
    }

    int32_t adc_T = (data[0] << 12) | (data[1] << 4) | (data[2] >> 4);
    int32_t temp = bme280_compensate_temperature(dev, adc_T);

    *temperature = temp / 100.0f;

    return ESP_OK;
}

// Чтение давления
esp_err_t bme280_read_pressure(bme280_t *dev, float *pressure)
{
    uint8_t data[3];

    // Сначала читаем температуру для обновления t_fine
    float temp;
    esp_err_t ret = bme280_read_temperature(dev, &temp);
    if (ret != ESP_OK) {
        return ret;
    }

    ret = bme280_read_reg(dev, BME280_REG_PRESS_MSB, data, 3);
    if (ret != ESP_OK) {
        return ret;
    }

    int32_t adc_P = (data[0] << 12) | (data[1] << 4) | (data[2] >> 4);
    uint32_t press = bme280_compensate_pressure(dev, adc_P);

    *pressure = press / 256.0f / 100.0f; // в гектопаскалях (hPa)

    return ESP_OK;
}

// Чтение влажности
esp_err_t bme280_read_humidity(bme280_t *dev, float *humidity)
{
    uint8_t data[2];

    // Сначала читаем температуру для обновления t_fine
    float temp;
    esp_err_t ret = bme280_read_temperature(dev, &temp);
    if (ret != ESP_OK) {
        return ret;
    }

    ret = bme280_read_reg(dev, BME280_REG_HUM_MSB, data, 2);
    if (ret != ESP_OK) {
        return ret;
    }

    int32_t adc_H = (data[0] << 8) | data[1];
    uint32_t hum = bme280_compensate_humidity(dev, adc_H);

    *humidity = hum / 1024.0f; // в процентах (% RH)

    return ESP_OK;
}
