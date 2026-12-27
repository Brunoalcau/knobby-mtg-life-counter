if(NOT CMAKE_BUILD_EARLY_EXPANSION AND NOT IDF_TARGET STREQUAL "esp32s31")
    message(FATAL_ERROR "JC3636F118 is an ESP32-S31. Run: idf.py --preview set-target esp32s31")
endif()

# WHOLE_ARCHIVE: the other components reach this one only through ar_hal.h.
idf_component_register(
    SRCS "board.c" "display.c" "touch.c" "knob.c" "metrics.c" "wifi.c" "http.c"
         "motion.c" "haptics.c" "speaker.c" "microphone.c" "card.c" "supply.c" "bluetooth.c" "update.c" "room.c"
    INCLUDE_DIRS "."
    REQUIRES arrudeia_hal
    PRIV_REQUIRES
        arrudeia_core
        app_update
        esp_app_format
        esp_http_client
        esp_https_ota
        mbedtls
        bt
        esp_adc
        lvgl
        esp_lcd
        esp_lcd_st77916
        esp_lcd_touch
        esp_lcd_touch_cst816s
        esp_event
        esp_netif
        esp_timer
        esp_wifi
        nvs_flash
        fatfs
        sdmmc
        esp_driver_gpio
        esp_driver_i2c
        esp_driver_i2s
        esp_driver_ledc
        esp_driver_sdmmc
        esp_driver_spi
    WHOLE_ARCHIVE)
