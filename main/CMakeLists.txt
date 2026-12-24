# CMakeLists.txt для компонента main
# Регистрация компонента в ESP-IDF

idf_component_register(
    # Список исходных файлов (.c файлы)
    SRCS 
        "main.c"        # Главный файл приложения
        "bme280.c"      # Драйвер датчика BMP280
        "ssd1306.c"     # Драйвер дисплея SSD1306
    
    # Директории с заголовочными файлами (.h файлы)
    INCLUDE_DIRS 
        "."             # Текущая директория
    
    # Зависимости от компонентов ESP-IDF
    REQUIRES 
        driver          # Драйверы GPIO, I2C, SPI и др.
        nvs_flash       # Non-Volatile Storage (сохранение данных)
        esp_wifi        # WiFi стек
        esp_event       # Система событий
        esp_netif       # Сетевой интерфейс
        esp_http_server # HTTP сервер
        json            # Парсер JSON (cJSON)
        spiffs          # Файловая система (опционально)
    
    # Приватные зависимости (не экспортируются)
    # PRIV_REQUIRES
    #     some_private_component
    
    # Встраиваемые файлы (например, HTML, CSS, JS)
    # EMBED_FILES
    #     "data/index.html"
    #     "data/style.css"
    
    # Дополнительные опции компиляции
    # COMPILE_OPTIONS
    #     "-Wno-unused-variable"
    #     "-O2"
)
