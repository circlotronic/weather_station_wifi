#ifndef SSD1306_H
#define SSD1306_H

#include <stdint.h>
#include "driver/i2c.h"

// I2C адрес SSD1306
#define SSD1306_I2C_ADDRESS 0x3C

// Команды SSD1306
#define SSD1306_CMD_DISPLAY_OFF         0xAE
#define SSD1306_CMD_DISPLAY_ON          0xAF
#define SSD1306_CMD_SET_CONTRAST        0x81
#define SSD1306_CMD_NORMAL_DISPLAY      0xA6
#define SSD1306_CMD_INVERSE_DISPLAY     0xA7
#define SSD1306_CMD_SET_MUX_RATIO       0xA8
#define SSD1306_CMD_SET_DISPLAY_OFFSET  0xD3
#define SSD1306_CMD_SET_START_LINE      0x40
#define SSD1306_CMD_SET_SEG_REMAP       0xA1
#define SSD1306_CMD_SET_COM_SCAN_DEC    0xC8
#define SSD1306_CMD_SET_COM_PINS        0xDA
#define SSD1306_CMD_SET_DISPLAY_CLK     0xD5
#define SSD1306_CMD_SET_PRECHARGE       0xD9
#define SSD1306_CMD_SET_VCOM_DETECT     0xDB
#define SSD1306_CMD_CHARGE_PUMP         0x8D
#define SSD1306_CMD_SET_MEMORY_MODE     0x20
#define SSD1306_CMD_SET_COLUMN_ADDR     0x21
#define SSD1306_CMD_SET_PAGE_ADDR       0x22

// Параметры дисплея
#define SSD1306_WIDTH  128
#define SSD1306_HEIGHT 64
#define SSD1306_PAGES  (SSD1306_HEIGHT / 8)

// Структура для SSD1306
typedef struct {
    i2c_port_t i2c_port;
    uint8_t i2c_address;
    uint8_t buffer[SSD1306_WIDTH * SSD1306_PAGES];
} ssd1306_t;

// Функции для работы с SSD1306
esp_err_t ssd1306_init(ssd1306_t *dev, i2c_port_t i2c_port, uint8_t address);
esp_err_t ssd1306_clear(ssd1306_t *dev);
esp_err_t ssd1306_display(ssd1306_t *dev);
void ssd1306_draw_pixel(ssd1306_t *dev, int16_t x, int16_t y, uint8_t color);
void ssd1306_draw_char(ssd1306_t *dev, int16_t x, int16_t y, char c, uint8_t size);
void ssd1306_draw_string(ssd1306_t *dev, int16_t x, int16_t y, const char *str, uint8_t size);
void ssd1306_draw_line(ssd1306_t *dev, int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint8_t color);
void ssd1306_draw_rect(ssd1306_t *dev, int16_t x, int16_t y, int16_t w, int16_t h, uint8_t color);
void ssd1306_fill_rect(ssd1306_t *dev, int16_t x, int16_t y, int16_t w, int16_t h, uint8_t color);

#endif // SSD1306_H
