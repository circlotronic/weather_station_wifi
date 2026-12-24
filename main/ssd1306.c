#include "ssd1306.h"
#include "esp_log.h"
#include <string.h>

static const char *TAG = "SSD1306";

// 5x7 ASCII шрифт
static const uint8_t font5x7[][5] = {
    {0x00, 0x00, 0x00, 0x00, 0x00}, // пробел
    {0x00, 0x00, 0x5F, 0x00, 0x00}, // !
    {0x00, 0x07, 0x00, 0x07, 0x00}, // "
    {0x14, 0x7F, 0x14, 0x7F, 0x14}, // #
    {0x24, 0x2A, 0x7F, 0x2A, 0x12}, // $
    {0x23, 0x13, 0x08, 0x64, 0x62}, // %
    {0x36, 0x49, 0x55, 0x22, 0x50}, // &
    {0x00, 0x05, 0x03, 0x00, 0x00}, // '
    {0x00, 0x1C, 0x22, 0x41, 0x00}, // (
    {0x00, 0x41, 0x22, 0x1C, 0x00}, // )
    {0x14, 0x08, 0x3E, 0x08, 0x14}, // *
    {0x08, 0x08, 0x3E, 0x08, 0x08}, // +
    {0x00, 0x50, 0x30, 0x00, 0x00}, // ,
    {0x08, 0x08, 0x08, 0x08, 0x08}, // -
    {0x00, 0x60, 0x60, 0x00, 0x00}, // .
    {0x20, 0x10, 0x08, 0x04, 0x02}, // /
    {0x3E, 0x51, 0x49, 0x45, 0x3E}, // 0
    {0x00, 0x42, 0x7F, 0x40, 0x00}, // 1
    {0x42, 0x61, 0x51, 0x49, 0x46}, // 2
    {0x21, 0x41, 0x45, 0x4B, 0x31}, // 3
    {0x18, 0x14, 0x12, 0x7F, 0x10}, // 4
    {0x27, 0x45, 0x45, 0x45, 0x39}, // 5
    {0x3C, 0x4A, 0x49, 0x49, 0x30}, // 6
    {0x01, 0x71, 0x09, 0x05, 0x03}, // 7
    {0x36, 0x49, 0x49, 0x49, 0x36}, // 8
    {0x06, 0x49, 0x49, 0x29, 0x1E}, // 9
    {0x00, 0x36, 0x36, 0x00, 0x00}, // :
    {0x00, 0x56, 0x36, 0x00, 0x00}, // ;
    {0x08, 0x14, 0x22, 0x41, 0x00}, // <
    {0x14, 0x14, 0x14, 0x14, 0x14}, // =
    {0x00, 0x41, 0x22, 0x14, 0x08}, // >
    {0x02, 0x01, 0x51, 0x09, 0x06}, // ?
    {0x32, 0x49, 0x79, 0x41, 0x3E}, // @
    {0x7E, 0x11, 0x11, 0x11, 0x7E}, // A
    {0x7F, 0x49, 0x49, 0x49, 0x36}, // B
    {0x3E, 0x41, 0x41, 0x41, 0x22}, // C
    {0x7F, 0x41, 0x41, 0x22, 0x1C}, // D
    {0x7F, 0x49, 0x49, 0x49, 0x41}, // E
    {0x7F, 0x09, 0x09, 0x09, 0x01}, // F
    {0x3E, 0x41, 0x49, 0x49, 0x7A}, // G
    {0x7F, 0x08, 0x08, 0x08, 0x7F}, // H
    {0x00, 0x41, 0x7F, 0x41, 0x00}, // I
    {0x20, 0x40, 0x41, 0x3F, 0x01}, // J
    {0x7F, 0x08, 0x14, 0x22, 0x41}, // K
    {0x7F, 0x40, 0x40, 0x40, 0x40}, // L
    {0x7F, 0x02, 0x0C, 0x02, 0x7F}, // M
    {0x7F, 0x04, 0x08, 0x10, 0x7F}, // N
    {0x3E, 0x41, 0x41, 0x41, 0x3E}, // O
    {0x7F, 0x09, 0x09, 0x09, 0x06}, // P
    {0x3E, 0x41, 0x51, 0x21, 0x5E}, // Q
    {0x7F, 0x09, 0x19, 0x29, 0x46}, // R
    {0x46, 0x49, 0x49, 0x49, 0x31}, // S
    {0x01, 0x01, 0x7F, 0x01, 0x01}, // T
    {0x3F, 0x40, 0x40, 0x40, 0x3F}, // U
    {0x1F, 0x20, 0x40, 0x20, 0x1F}, // V
    {0x3F, 0x40, 0x38, 0x40, 0x3F}, // W
    {0x63, 0x14, 0x08, 0x14, 0x63}, // X
    {0x07, 0x08, 0x70, 0x08, 0x07}, // Y
    {0x61, 0x51, 0x49, 0x45, 0x43}, // Z
};

// Отправка команды
static esp_err_t ssd1306_write_command(ssd1306_t *dev, uint8_t command)
{
    uint8_t data[2] = {0x00, command}; // 0x00 = command mode
    return i2c_master_write_to_device(dev->i2c_port, dev->i2c_address,
                                     data, 2, pdMS_TO_TICKS(1000));
}

// initialization SSD1306
esp_err_t ssd1306_init(ssd1306_t *dev, i2c_port_t i2c_port, uint8_t address)
{
    dev->i2c_port = i2c_port;
    dev->i2c_address = address;
    
    esp_err_t ret;
    
    // Инициализационная последовательность
    ret = ssd1306_write_command(dev, SSD1306_CMD_DISPLAY_OFF);
    if (ret != ESP_OK) return ret;
    
    ret = ssd1306_write_command(dev, SSD1306_CMD_SET_DISPLAY_CLK);
    if (ret != ESP_OK) return ret;
    ret = ssd1306_write_command(dev, 0x80);
    if (ret != ESP_OK) return ret;
    
    ret = ssd1306_write_command(dev, SSD1306_CMD_SET_MUX_RATIO);
    if (ret != ESP_OK) return ret;
    ret = ssd1306_write_command(dev, SSD1306_HEIGHT - 1);
    if (ret != ESP_OK) return ret;
    
    ret = ssd1306_write_command(dev, SSD1306_CMD_SET_DISPLAY_OFFSET);
    if (ret != ESP_OK) return ret;
    ret = ssd1306_write_command(dev, 0x00);
    if (ret != ESP_OK) return ret;
    
    ret = ssd1306_write_command(dev, SSD1306_CMD_SET_START_LINE | 0x00);
    if (ret != ESP_OK) return ret;
    
    ret = ssd1306_write_command(dev, SSD1306_CMD_CHARGE_PUMP);
    if (ret != ESP_OK) return ret;
    ret = ssd1306_write_command(dev, 0x14);
    if (ret != ESP_OK) return ret;
    
    ret = ssd1306_write_command(dev, SSD1306_CMD_SET_MEMORY_MODE);
    if (ret != ESP_OK) return ret;
    ret = ssd1306_write_command(dev, 0x00); // Horizontal addressing mode
    if (ret != ESP_OK) return ret;
    
    ret = ssd1306_write_command(dev, SSD1306_CMD_SET_SEG_REMAP);
    if (ret != ESP_OK) return ret;
    
    ret = ssd1306_write_command(dev, SSD1306_CMD_SET_COM_SCAN_DEC);
    if (ret != ESP_OK) return ret;
    
    ret = ssd1306_write_command(dev, SSD1306_CMD_SET_COM_PINS);
    if (ret != ESP_OK) return ret;
    ret = ssd1306_write_command(dev, 0x12);
    if (ret != ESP_OK) return ret;
    
    ret = ssd1306_write_command(dev, SSD1306_CMD_SET_CONTRAST);
    if (ret != ESP_OK) return ret;
    ret = ssd1306_write_command(dev, 0xCF);
    if (ret != ESP_OK) return ret;
    
    ret = ssd1306_write_command(dev, SSD1306_CMD_SET_PRECHARGE);
    if (ret != ESP_OK) return ret;
    ret = ssd1306_write_command(dev, 0xF1);
    if (ret != ESP_OK) return ret;
    
    ret = ssd1306_write_command(dev, SSD1306_CMD_SET_VCOM_DETECT);
    if (ret != ESP_OK) return ret;
    ret = ssd1306_write_command(dev, 0x40);
    if (ret != ESP_OK) return ret;
    
    ret = ssd1306_write_command(dev, SSD1306_CMD_NORMAL_DISPLAY);
    if (ret != ESP_OK) return ret;
    
    ret = ssd1306_write_command(dev, SSD1306_CMD_DISPLAY_ON);
    if (ret != ESP_OK) return ret;
    
    // Очистка буфера
    memset(dev->buffer, 0, sizeof(dev->buffer));
    
    ESP_LOGI(TAG, "SSD1306 initialized");
    return ESP_OK;
}

// Очистка дисплея
esp_err_t ssd1306_clear(ssd1306_t *dev)
{
    memset(dev->buffer, 0, sizeof(dev->buffer));
    return ESP_OK;
}

// Отправка буфера на дисплей
esp_err_t ssd1306_display(ssd1306_t *dev)
{
    esp_err_t ret;
    
    ret = ssd1306_write_command(dev, SSD1306_CMD_SET_COLUMN_ADDR);
    if (ret != ESP_OK) return ret;
    ret = ssd1306_write_command(dev, 0);
    if (ret != ESP_OK) return ret;
    ret = ssd1306_write_command(dev, SSD1306_WIDTH - 1);
    if (ret != ESP_OK) return ret;
    
    ret = ssd1306_write_command(dev, SSD1306_CMD_SET_PAGE_ADDR);
    if (ret != ESP_OK) return ret;
    ret = ssd1306_write_command(dev, 0);
    if (ret != ESP_OK) return ret;
    ret = ssd1306_write_command(dev, SSD1306_PAGES - 1);
    if (ret != ESP_OK) return ret;
    
    // Отправка данных порциями
    for (int i = 0; i < sizeof(dev->buffer); i += 16) {
        uint8_t data[17];
        data[0] = 0x40; // Data mode
        memcpy(&data[1], &dev->buffer[i], 16);
        
        ret = i2c_master_write_to_device(dev->i2c_port, dev->i2c_address,
                                        data, 17, pdMS_TO_TICKS(1000));
        if (ret != ESP_OK) return ret;
    }
    
    return ESP_OK;
}

// Рисование пикселя
void ssd1306_draw_pixel(ssd1306_t *dev, int16_t x, int16_t y, uint8_t color)
{
    if (x < 0 || x >= SSD1306_WIDTH || y < 0 || y >= SSD1306_HEIGHT) {
        return;
    }
    
    if (color) {
        dev->buffer[x + (y / 8) * SSD1306_WIDTH] |= (1 << (y % 8));
    } else {
        dev->buffer[x + (y / 8) * SSD1306_WIDTH] &= ~(1 << (y % 8));
    }
}

// Рисование символа
void ssd1306_draw_char(ssd1306_t *dev, int16_t x, int16_t y, char c, uint8_t size)
{
    if (c < 32 || c > 90) return;
    
    const uint8_t *glyph = font5x7[c - 32];
    
    for (int i = 0; i < 5; i++) {
        uint8_t line = glyph[i];
        for (int j = 0; j < 7; j++) {
            if (line & 0x01) {
                if (size == 1) {
                    ssd1306_draw_pixel(dev, x + i, y + j, 1);
                } else {
                    ssd1306_fill_rect(dev, x + i * size, y + j * size, size, size, 1);
                }
            }
            line >>= 1;
        }
    }
}

// Рисование строки
void ssd1306_draw_string(ssd1306_t *dev, int16_t x, int16_t y, const char *str, uint8_t size)
{
    int16_t cursor_x = x;
    while (*str) {
        ssd1306_draw_char(dev, cursor_x, y, *str, size);
        cursor_x += 6 * size;
        str++;
    }
}

// Рисование линии
void ssd1306_draw_line(ssd1306_t *dev, int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint8_t color)
{
    int16_t dx = x1 - x0;
    int16_t dy = y1 - y0;
    int16_t steps = (dx > dy) ? (dx > 0 ? dx : -dx) : (dy > 0 ? dy : -dy);
    
    float x_inc = dx / (float)steps;
    float y_inc = dy / (float)steps;
    
    float x = x0;
    float y = y0;
    
    for (int i = 0; i <= steps; i++) {
        ssd1306_draw_pixel(dev, (int16_t)x, (int16_t)y, color);
        x += x_inc;
        y += y_inc;
    }
}

// Рисование прямоугольника
void ssd1306_draw_rect(ssd1306_t *dev, int16_t x, int16_t y, int16_t w, int16_t h, uint8_t color)
{
    ssd1306_draw_line(dev, x, y, x + w - 1, y, color);
    ssd1306_draw_line(dev, x + w - 1, y, x + w - 1, y + h - 1, color);
    ssd1306_draw_line(dev, x + w - 1, y + h - 1, x, y + h - 1, color);
    ssd1306_draw_line(dev, x, y + h - 1, x, y, color);
}

// Заполнение прямоугольника
void ssd1306_fill_rect(ssd1306_t *dev, int16_t x, int16_t y, int16_t w, int16_t h, uint8_t color)
{
    for (int16_t i = x; i < x + w; i++) {
        for (int16_t j = y; j < y + h; j++) {
            ssd1306_draw_pixel(dev, i, j, color);
        }
    }
}
