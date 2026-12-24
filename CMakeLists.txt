# Главный CMakeLists.txt для проекта Метеостанция ESP32 WiFi
# Минимальная версия CMake
cmake_minimum_required(VERSION 3.16)

# Опциональные настройки проекта
# Раскомментируйте для включения дополнительных опций

# Установка уровня оптимизации компилятора
# set(CMAKE_BUILD_TYPE "Release")  # Release, Debug, MinSizeRel

# Включение дополнительных предупреждений
# set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -Wall -Wextra")
# set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wall -Wextra")

# Отключение предупреждений (если много "мусора" в выводе)
# set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -w")

# Включение LTO (Link Time Optimization) для уменьшения размера
# set(CMAKE_INTERPROCEDURAL_OPTIMIZATION TRUE)

# Подключение ESP-IDF
include($ENV{IDF_PATH}/tools/cmake/project.cmake)

# Имя проекта (будет использоваться для .bin файлов)
project(weather_station_wifi)
