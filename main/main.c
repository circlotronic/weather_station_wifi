/**
 * @file main.c
 * @brief Метеостанция ESP32 с WiFi, веб-сервером, BME280 и SSD1306
 * 
 * Адаптировано из ESP8266_RTOS_SDK для ESP-IDF 5.5 ESP32
 */

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdbool.h>
#include <math.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_err.h"
#include "nvs_flash.h"
#include "esp_http_server.h"
#include "driver/i2c.h"
#include "driver/gpio.h"
#include "esp_netif.h"
#include "esp_spiffs.h"
#include "cJSON.h"
#include "bme280.h"
#include "ssd1306.h"

static const char *TAG = "METEO_ESP32";

// Настройки I2C
#define I2C_MASTER_NUM          I2C_NUM_0
#define I2C_MASTER_SDA_IO       21    // GPIO для SDA
#define I2C_MASTER_SCL_IO       22    // GPIO для SCL
#define I2C_MASTER_FREQ_HZ      400000
#define I2C_MASTER_TIMEOUT_MS   1000

// Настройки WiFi
#define WIFI_SSID      "STM32F407VET6"
#define WIFI_PASS      "Wy6@cT8#nJ2%fS5"
#define MAXIMUM_RETRY  5

// Глобальные переменные
static EventGroupHandle_t s_wifi_event_group;
#define WIFI_CONNECTED_BIT BIT0
#define WIFI_FAIL_BIT      BIT1

static int s_retry_num = 0;

// Структура для данных датчиков
typedef struct {
    float temperature;
    float pressure;
    float humidity;
    float altitude;
} sensor_data_t;

static sensor_data_t sensor_data = {0};

// Объекты устройств
static bme280_t bme280_dev;
static ssd1306_t ssd1306_dev;

// Переменные для сетевой информации
static char current_ip[16] = "0.0.0.0";
static int current_rssi = 0;

// Усреднение показаний
#define SENSOR_AVG_COUNT 5
typedef struct {
    float values[SENSOR_AVG_COUNT];
    int index;
    int count;
} sensor_avg_t;

static sensor_avg_t temp_avg = {0};
static sensor_avg_t press_avg = {0};
static sensor_avg_t hum_avg = {0};

/**
 * @brief Обновление скользящего среднего
 */
static float update_average(sensor_avg_t *avg, float new_value) {
    avg->values[avg->index] = new_value;
    avg->index = (avg->index + 1) % SENSOR_AVG_COUNT;
    if (avg->count < SENSOR_AVG_COUNT) avg->count++;
    
    float sum = 0;
    for (int i = 0; i < avg->count; i++) {
        sum += avg->values[i];
    }
    return sum / avg->count;
}

/**
 * @brief initialization I2C
 */
static esp_err_t i2c_master_init(void)
{
    ESP_LOGI(TAG, "initialization I2C...");
    
    i2c_config_t conf = {
        .mode = I2C_MODE_MASTER,
        .sda_io_num = I2C_MASTER_SDA_IO,
        .scl_io_num = I2C_MASTER_SCL_IO,
        .sda_pullup_en = GPIO_PULLUP_ENABLE,
        .scl_pullup_en = GPIO_PULLUP_ENABLE,
        .master.clk_speed = I2C_MASTER_FREQ_HZ,
    };
    
    esp_err_t ret = i2c_param_config(I2C_MASTER_NUM, &conf);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "I2C configuration error: %s", esp_err_to_name(ret));
        return ret;
    }
    
    ret = i2c_driver_install(I2C_MASTER_NUM, conf.mode, 0, 0, 0);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "I2C driver installation error: %s", esp_err_to_name(ret));
        return ret;
    }
    
    ESP_LOGI(TAG, "I2C initialize successfully ");
    return ESP_OK;
}

/**
 * @brief Обработчик событий WiFi
 */
static void event_handler(void* arg, esp_event_base_t event_base,
                         int32_t event_id, void* event_data)
{
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        // Соединение потеряно - считаем IP недействительным
        strcpy(current_ip, "0.0.0.0");
        current_rssi = 0;
        xEventGroupClearBits(s_wifi_event_group, WIFI_CONNECTED_BIT);
        
        s_retry_num++;
        if (s_retry_num % MAXIMUM_RETRY == 0) {
            ESP_LOGW(TAG, "%d unsuccessful reconnection attempts in a row", s_retry_num);
        }
        // ВАЖНО: попытки переподключения никогда не прекращаются насовсем.
        // Иначе после временного сбоя связи (перезагрузка роутера, помехи)
        // устройство "зависает" без WiFi до ручной перезагрузки.
        esp_wifi_connect();
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t* event = (ip_event_got_ip_t*) event_data;
        ESP_LOGI(TAG, "Received IP address: " IPSTR, IP2STR(&event->ip_info.ip));
        s_retry_num = 0;
        xEventGroupSetBits(s_wifi_event_group, WIFI_CONNECTED_BIT);
        xEventGroupClearBits(s_wifi_event_group, WIFI_FAIL_BIT);
        
        // Сохранение IP
        snprintf(current_ip, sizeof(current_ip), IPSTR, IP2STR(&event->ip_info.ip));
        
        // Получение RSSI
        wifi_ap_record_t ap_info;
        if (esp_wifi_sta_get_ap_info(&ap_info) == ESP_OK) {
            current_rssi = ap_info.rssi;
        }
    }
}

/**
 * @brief initialization WiFi в режиме станции
 */
static esp_err_t wifi_init_sta(void)
{
    s_wifi_event_group = xEventGroupCreate();
    
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();
    
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &event_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &event_handler, NULL));
    
    wifi_config_t wifi_config = {
        .sta = {
            .ssid = WIFI_SSID,
            .password = WIFI_PASS,
            .threshold.authmode = WIFI_AUTH_WPA2_PSK,
        },
    };
    
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());
    
    ESP_LOGI(TAG, "WiFi initialization completed");
    
    // Ждём подключения при старте максимум 15 секунд.
    // Если сеть недоступна - не блокируем загрузку навсегда:
    // датчики и дисплей должны работать и без WiFi,
    // а переподключение продолжится в фоне через event_handler.
    EventBits_t bits = xEventGroupWaitBits(s_wifi_event_group,
                                           WIFI_CONNECTED_BIT,
                                           pdFALSE, pdFALSE,
                                           pdMS_TO_TICKS(15000));
    
    if (bits & WIFI_CONNECTED_BIT) {
        ESP_LOGI(TAG, "Connected to WiFi: %s", WIFI_SSID);
    } else {
        ESP_LOGW(TAG, "No connect to WiFi in 15s, continuing in background: %s", WIFI_SSID);
    }
    
    return ESP_OK;
}

/**
 * @brief HTTP обработчик GET /
 */
static esp_err_t root_get_handler(httpd_req_t *req)
{
    const char* html = 
        "<!DOCTYPE html><html><head>"
        "<meta charset='UTF-8'><meta name='viewport' content='width=device-width, initial-scale=1.0'>"
        "<title>METEO-STATION ESP32</title>"
        "<style>"
        "body{font-family:Arial,sans-serif;margin:0;padding:20px;background:#121212;color:#e0e0e0}"
        ".container{max-width:600px;margin:0 auto;background:#1e1e1e;padding:20px;border-radius:10px;box-shadow:0 2px 10px rgba(0,0,0,0.5)}"
        "h1{color:#00e5ff;text-align:center;margin-bottom:30px}"
        ".card{background:#2a2a2a;padding:15px;margin:10px 0;border-radius:8px;border-left:4px solid #4CAF50}"
        ".label{color:#aaa;font-size:14px;margin-bottom:5px}"
        ".value{font-size:28px;font-weight:bold;color:#e0e0e0}"
        ".unit{font-size:18px;color:#888;margin-left:5px}"
        ".info{font-size:12px;color:#777;margin-top:20px;text-align:center}"
        "#update{text-align:center;margin-top:10px;color:#888;font-size:12px}"
        "</style>"
        "<script>"
        "function updateData(){"
        "fetch('/data').then(r=>r.json()).then(d=>{"
        "document.getElementById('temp').innerHTML=d.temperature.toFixed(1);"
        "document.getElementById('press').innerHTML=(d.pressure*0.750062).toFixed(1);"
        "document.getElementById('hum').innerHTML=d.humidity.toFixed(1);"
        "document.getElementById('alt').innerHTML=d.altitude.toFixed(0);"
        "document.getElementById('ip').innerHTML=d.ip;"
        "document.getElementById('rssi').innerHTML=d.rssi;"
        "document.getElementById('update').innerHTML='Обновлено: '+new Date().toLocaleTimeString();"
        "}).catch(e=>console.error(e));}"
        "setInterval(updateData,2000);"
        "window.onload=updateData;"
        "</script>"
        "</head><body>"
        "<div class='container'>"
        "<h1>&#127752; METEO-STATION ESP32 &#9925;</h1>"
        "<div class='card'><div class='label'>Температура</div>"
        "<div class='value'><span id='temp'>--</span><span class='unit'>°C</span></div></div>"
        "<div class='card'><div class='label'>Давление</div>"
        "<div class='value'><span id='press'>--</span><span class='unit'>мм рт.ст.</span></div></div>"
        "<div class='card'><div class='label'>Влажность</div>"
        "<div class='value'><span id='hum'>--</span><span class='unit'>%</span></div></div>"
        "<div class='card'><div class='label'>Высота</div>"
        "<div class='value'><span id='alt'>--</span><span class='unit'>м</span></div></div>"
        "<div class='card'><div class='label'>IP адрес</div>"
        "<div class='value' style='font-size:18px'><span id='ip'>--</span></div></div>"
        "<div class='card'><div class='label'>Уровень сигнала WiFi</div>"
        "<div class='value' style='font-size:18px'><span id='rssi'>--</span><span class='unit'>dBm</span></div></div>"
        "<div id='update'>Загрузка...</div>"
        "<div class='info'>ESP32 + BME280 + SSD1306</div>"
        "</div></body></html>";
    
    httpd_resp_send(req, html, HTTPD_RESP_USE_STRLEN);
    return ESP_OK;
}

/**
 * @brief HTTP обработчик GET /data - возвращает JSON с данными
 */
static esp_err_t data_get_handler(httpd_req_t *req)
{
    char json_response[256];
    
    snprintf(json_response, sizeof(json_response),
             "{\"temperature\":%.2f,\"pressure\":%.2f,\"humidity\":%.2f,\"altitude\":%.1f,\"ip\":\"%s\",\"rssi\":%d}",
             sensor_data.temperature, sensor_data.pressure, sensor_data.humidity,
             sensor_data.altitude, current_ip, current_rssi);
    
    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, json_response, HTTPD_RESP_USE_STRLEN);
    return ESP_OK;
}

/**
 * @brief Запуск веб-сервера
 */
static httpd_handle_t start_webserver(void)
{
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    httpd_handle_t server = NULL;
    
    if (httpd_start(&server, &config) == ESP_OK) {
        // Регистрация обработчиков
        httpd_uri_t root_uri = {
            .uri = "/",
            .method = HTTP_GET,
            .handler = root_get_handler,
            .user_ctx = NULL
        };
        httpd_register_uri_handler(server, &root_uri);
        
        httpd_uri_t data_uri = {
            .uri = "/data",
            .method = HTTP_GET,
            .handler = data_get_handler,
            .user_ctx = NULL
        };
        httpd_register_uri_handler(server, &data_uri);
        
        ESP_LOGI(TAG, "The web server is running");
    } else {
        ESP_LOGE(TAG, "Web server startup error");
    }
    
    return server;
}

/**
 * @brief Задача чтения датчиков
 */
static void sensor_task(void *pvParameters)
{
    ESP_LOGI(TAG, "Sensors task started");
    int fail_count = 0;
    const int FAIL_THRESHOLD = 5; // ~10 секунд подряд без ответа датчика
    
    while (1) {
        float temp, press, hum;
        bool ok = true;
        
        // Чтение температуры
        if (bme280_read_temperature(&bme280_dev, &temp) == ESP_OK) {
            temp = update_average(&temp_avg, temp);
            sensor_data.temperature = temp;
        } else {
            ok = false;
        }
        
        // Чтение давления
        if (bme280_read_pressure(&bme280_dev, &press) == ESP_OK) {
            press = update_average(&press_avg, press);
            sensor_data.pressure = press;
            
            // Расчёт высоты над уровнем моря
            sensor_data.altitude = 44330.0 * (1.0 - pow(press / 1013.25, 0.1903));
        } else {
            ok = false;
        }
        
        // Чтение влажности
        if (bme280_read_humidity(&bme280_dev, &hum) == ESP_OK) {
            hum = update_average(&hum_avg, hum);
            sensor_data.humidity = hum;
        } else {
            ok = false;
        }
        
        if (ok) {
            fail_count = 0;
            ESP_LOGI(TAG, "T=%.1fC, P=%.1f hPa, H=%.1f%%, Alt=%.0fm", 
                     sensor_data.temperature, sensor_data.pressure,
                     sensor_data.humidity, sensor_data.altitude);
        } else {
            fail_count++;
            ESP_LOGW(TAG, "Sensor read error (%d/%d)", fail_count, FAIL_THRESHOLD);
            
            // Шина I2C могла "зависнуть" (частая причина зависаний после
            // нескольких дней работы). Переинициализируем драйвер I2C
            // и датчик, вместо того чтобы бесконечно получать таймауты.
            if (fail_count >= FAIL_THRESHOLD) {
                ESP_LOGE(TAG, "Restoring I2C bus and BME280...");
                i2c_driver_delete(I2C_MASTER_NUM);
                vTaskDelay(pdMS_TO_TICKS(100));
                
                if (i2c_master_init() == ESP_OK) {
                    vTaskDelay(pdMS_TO_TICKS(100));
                    esp_err_t r = bme280_init(&bme280_dev, I2C_MASTER_NUM, BME280_I2C_ADDRESS_0);
                    if (r != ESP_OK) {
                        r = bme280_init(&bme280_dev, I2C_MASTER_NUM, BME280_I2C_ADDRESS_1);
                    }
                    if (r == ESP_OK) {
                        ESP_LOGI(TAG, "I2C bus restored");
                    } else {
                        ESP_LOGE(TAG, "I2C bus recovery failed");
                    }
                }
                fail_count = 0;
            }
        }
        
        vTaskDelay(pdMS_TO_TICKS(2000));
    }
}

/**
 * @brief Задача обновления дисплея
 */
static void display_task(void *pvParameters)
{
    ESP_LOGI(TAG, "Display task started");
    char line_buffer[32];
    
    while (1) {
        // Очистка экрана
        ssd1306_clear(&ssd1306_dev);
        
        // Заголовок
        ssd1306_draw_string(&ssd1306_dev, 5, 0, "METEO_ESP32", 1);
        ssd1306_draw_line(&ssd1306_dev, 0, 10, 127, 10, 1);
        
        // Температура
        snprintf(line_buffer, sizeof(line_buffer), "T: %.1fC", sensor_data.temperature);
        ssd1306_draw_string(&ssd1306_dev, 5, 14, line_buffer, 2);
        
        // Давление
        snprintf(line_buffer, sizeof(line_buffer), "P: %.1f mmHg", sensor_data.pressure * 0.750062f);
        ssd1306_draw_string(&ssd1306_dev, 5, 33, line_buffer, 1);
        
        // Влажность
        snprintf(line_buffer, sizeof(line_buffer), "H: %.1f %%", sensor_data.humidity);
        ssd1306_draw_string(&ssd1306_dev, 5, 43, line_buffer, 1);
        
        // IP адрес (если подключен)
        if (strcmp(current_ip, "0.0.0.0") != 0) {
            ssd1306_draw_string(&ssd1306_dev, 5, 56, current_ip, 1);
        } else {
            ssd1306_draw_string(&ssd1306_dev, 20, 56, "No WiFi", 1);
        }
        
        // Отправка на дисплей
        ssd1306_display(&ssd1306_dev);
        
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

/**
 * @brief Главная функция приложения
 */
/**
 * @brief Плановая перезагрузка (2 раза в сутки = каждые 12 часов работы)
 */
#define REBOOT_INTERVAL_HOURS   12

static void scheduled_reboot_task(void *pvParameters)
{
    for (int h = 0; h < REBOOT_INTERVAL_HOURS; h++) {
        vTaskDelay(pdMS_TO_TICKS(3600UL * 1000UL)); // 1 час
    }
    ESP_LOGW(TAG, "Scheduled reboot (every %d h)", REBOOT_INTERVAL_HOURS);
    vTaskDelay(pdMS_TO_TICKS(500)); // дать дописаться логам
    esp_restart();
}

void app_main(void)
{
    ESP_LOGI(TAG, "========================================");
    ESP_LOGI(TAG, "   METEO_ESP32 STARTED...  ");
    ESP_LOGI(TAG, "========================================");
    
    // initialization NVS
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);
    ESP_LOGI(TAG, "✓ NVS initialize");
    
    // initialization I2C
    ESP_ERROR_CHECK(i2c_master_init());
    ESP_LOGI(TAG, "✓ I2C initialize");
    
    vTaskDelay(pdMS_TO_TICKS(100));
    
    // initialization SSD1306
    ESP_LOGI(TAG, "initialization SSD1306...");
    ret = ssd1306_init(&ssd1306_dev, I2C_MASTER_NUM, SSD1306_I2C_ADDRESS);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "✗ Initialization error SSD1306");
    } else {
        ESP_LOGI(TAG, "✓ SSD1306 initialize");
        ssd1306_clear(&ssd1306_dev);
        ssd1306_draw_string(&ssd1306_dev, 10, 20, "METEO_ESP32", 2);
        ssd1306_draw_string(&ssd1306_dev, 15, 45, "Starting...", 1);
        ssd1306_display(&ssd1306_dev);
    }
    
    // initialization BME280
    ESP_LOGI(TAG, "initialization BME280...");
    ret = bme280_init(&bme280_dev, I2C_MASTER_NUM, BME280_I2C_ADDRESS_0);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "An attempt at an alternative address...");
        ret = bme280_init(&bme280_dev, I2C_MASTER_NUM, BME280_I2C_ADDRESS_1);
    }
    
    if (ret != ESP_OK) {
        // Не останавливаем всё устройство из-за сбоя датчика при старте -
        // WiFi, веб-сервер и дисплей должны продолжать работать.
        // sensor_task сам переинициализирует BME280 через FAIL_THRESHOLD
        // неудачных попыток чтения (см. логику восстановления шины I2C).
        ESP_LOGE(TAG, "✗ Initialization error BME280, will retry in background");
        ssd1306_clear(&ssd1306_dev);
        ssd1306_draw_string(&ssd1306_dev, 5, 20, "BME280 ERROR", 1);
        ssd1306_draw_string(&ssd1306_dev, 5, 35, "Retrying...", 1);
        ssd1306_display(&ssd1306_dev);
    } else {
        ESP_LOGI(TAG, "✓ BME280 initialize");
    }
    
    // initialization WiFi
    ESP_LOGI(TAG, "initialization WiFi...");
    wifi_init_sta();
    ESP_LOGI(TAG, "✓ WiFi ready");
    
    // Запуск веб-сервера
    httpd_handle_t server = start_webserver();
    if (server) {
        ESP_LOGI(TAG, "✓ web-server: http://%s", current_ip);
    }
    
    // Создание задач
    xTaskCreate(scheduled_reboot_task, "reboot_task", 2048, NULL, 1, NULL);
    xTaskCreate(sensor_task, "sensor_task", 4096, NULL, 5, NULL);
    xTaskCreate(display_task, "display_task", 4096, NULL, 4, NULL);
    
    ESP_LOGI(TAG, "========================================");
    ESP_LOGI(TAG, "  METEO_ESP32 is working!       ");
    ESP_LOGI(TAG, "========================================");
}