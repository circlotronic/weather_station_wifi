#ifndef BME280_H
#define BME280_H

#include <stdint.h>
#include "driver/i2c.h"

// I2C адрес BME280
#define BME280_I2C_ADDRESS_0 0x76
#define BME280_I2C_ADDRESS_1 0x77

// Регистры BME280
#define BME280_REG_ID           0xD0
#define BME280_REG_RESET        0xE0
#define BME280_REG_CTRL_HUM     0xF2
#define BME280_REG_STATUS       0xF3
#define BME280_REG_CTRL_MEAS    0xF4
#define BME280_REG_CONFIG       0xF5
#define BME280_REG_PRESS_MSB    0xF7
#define BME280_REG_TEMP_MSB     0xFA
#define BME280_REG_HUM_MSB      0xFD

// Калибровочные регистры (температура и давление)
#define BME280_REG_DIG_T1       0x88
#define BME280_REG_DIG_P1       0x8E

// Калибровочные регистры (влажность)
#define BME280_REG_DIG_H1       0xA1
#define BME280_REG_DIG_H2       0xE1

// Chip ID
#define BME280_CHIP_ID          0x60

// Режимы работы
#define BME280_MODE_SLEEP       0x00
#define BME280_MODE_FORCED      0x01
#define BME280_MODE_NORMAL      0x03

// Oversampling
#define BME280_OVERSAMPLING_SKIP 0x00
#define BME280_OVERSAMPLING_1X   0x01
#define BME280_OVERSAMPLING_2X   0x02
#define BME280_OVERSAMPLING_4X   0x03
#define BME280_OVERSAMPLING_8X   0x04
#define BME280_OVERSAMPLING_16X  0x05

// Структура для калибровочных коэффициентов
typedef struct {
    // Температура
    uint16_t dig_T1;
    int16_t  dig_T2;
    int16_t  dig_T3;

    // Давление
    uint16_t dig_P1;
    int16_t  dig_P2;
    int16_t  dig_P3;
    int16_t  dig_P4;
    int16_t  dig_P5;
    int16_t  dig_P6;
    int16_t  dig_P7;
    int16_t  dig_P8;
    int16_t  dig_P9;

    // Влажность
    uint8_t  dig_H1;
    int16_t  dig_H2;
    uint8_t  dig_H3;
    int16_t  dig_H4;
    int16_t  dig_H5;
    int8_t   dig_H6;

    int32_t t_fine;
} bme280_calib_data_t;

// Структура для данных BME280
typedef struct {
    i2c_port_t i2c_port;
    uint8_t i2c_address;
    bme280_calib_data_t calib;
} bme280_t;

// Функции для работы с BME280
esp_err_t bme280_init(bme280_t *dev, i2c_port_t i2c_port, uint8_t address);
esp_err_t bme280_read_calibration(bme280_t *dev);
esp_err_t bme280_configure(bme280_t *dev);
esp_err_t bme280_read_temperature(bme280_t *dev, float *temperature);
esp_err_t bme280_read_pressure(bme280_t *dev, float *pressure);
esp_err_t bme280_read_humidity(bme280_t *dev, float *humidity);

#endif // BME280_H
