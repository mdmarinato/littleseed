# CMakeLists.txt for Little Seed by mdmarinato
# Native ESP-IDF build system

cmake_minimum_required(VERSION 3.16)

# Project configuration
set(PROJECT_NAME "little-seed")
set(PROJECT_VERSION "1.0.0")
set(PROJECT_DESCRIPTION "Little Seed by mdmarinato - Musical Firmware for M5Stack Cardputer ADV")

project(${PROJECT_NAME} VERSION ${PROJECT_VERSION} DESCRIPTION ${PROJECT_DESCRIPTION})

# Required ESP-IDF version
set(IDF_TARGET "esp32s3")

# Include ESP-IDF build system
include($ENV{IDF_PATH}/tools/cmake/project.cmake)

# Project settings
set(COMPONENT_SRCDIRS "src")
set(COMPONENT_INCDIRS "src" "src/engine" "src/audio" "src/midi" "src/ui" "src/system")

# Component requirements
set(COMPONENT_REQUIRES
    m5unified
    m5gfx
    esp_adf
    spiffs
    esp_https_ota
    wifi_provisioning
    esp_pm
    driver
    esp_timer
    esp_wifi
    esp_event
    nvs_flash
    spi_flash
    esp_partition
    esp_ota_ops
    esp_app_format
    hal
    soc
    esp_common
    freertos
    heap
    log
    newlib
)

# Compiler options
target_compile_options(${PROJECT_NAME} PRIVATE
    -std=gnu++17
    -O2
    -flto
    -fno-rtti
    -fno-exceptions
    -Wall
    -Wextra
    -Wno-unused-parameter
    -Wno-sign-compare
    -DCARDPUTER_ADV_MUSICAL_FIRMWARE
    -DFIRMWARE_VERSION=\"${PROJECT_VERSION}\"
    -DLAUNCHER_VERSION=30000
    -DOTA_ENABLED=1
)

# Linker options
target_link_options(${PROJECT_NAME} PRIVATE
    -flto
    -Wl,--gc-sections
)

# Partition table
set(PARTITION_TABLE_FILE ${CMAKE_SOURCE_DIR}/partitions_ota_16MB.csv)

# Flash size
set(FLASH_SIZE 16MB)

# Generate build info
configure_file(
    ${CMAKE_SOURCE_DIR}/src/system/build_info.h.in
    ${CMAKE_BINARY_DIR}/build_info.h
    @ONLY
)

# Custom targets
add_custom_target(ota_package
    COMMAND python3 ${CMAKE_SOURCE_DIR}/scripts/create_ota_package.py
        --build-dir ${CMAKE_BINARY_DIR}
        --output-dir ${CMAKE_BINARY_DIR}/ota
        --version ${PROJECT_VERSION}
    COMMENT "Creating OTA package for LAUNCHER 3.0.0"
    VERBATIM
)

add_custom_target(size_report
    COMMAND ${CMAKE_OBJDUMP} -h ${CMAKE_BINARY_DIR}/${PROJECT_NAME}.elf
    COMMENT "Generating size report"
)

# Print configuration
message(STATUS "========================================")
message(STATUS "Project: ${PROJECT_NAME}")
message(STATUS "Version: ${PROJECT_VERSION}")
message(STATUS "Target: ${IDF_TARGET}")
message(STATUS "Flash: ${FLASH_SIZE}")
message(STATUS "Partitions: ${PARTITION_TABLE_FILE}")
message(STATUS "========================================")