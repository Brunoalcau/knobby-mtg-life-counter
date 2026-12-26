set(ARRUDEIA "${CMAKE_CURRENT_LIST_DIR}/../../../arrudeia")

# Shared UI and game code. Same list as sim/Makefile, plus the encoder driver.
set(SHARED_SRCS
    knob.c
    board_pins.c
    bidi_switch_knob.c
    src/ui_1p.c
    src/ui_mp.c
    src/ui_player_menu.c
    src/settings.c
    src/intro.c
    src/timer.c
    src/game.c
    src/damage_log.c
    src/game_mode.c
    src/rename.c
    src/dice.c
    src/hw.c
    src/storage.c
    src/mana.c
    src/fonts/lv_font_montserrat_bold_44.c
    src/fonts/lv_font_montserrat_bold_56.c
    src/fonts/lv_font_montserrat_bold_116.c
    src/fonts/lv_font_montserrat_regular_48.c
    src/fonts/mana_counter_icons_16.c
    src/fonts/mana_poison_icon_bold_16.c
)
list(TRANSFORM SHARED_SRCS PREPEND "${ARRUDEIA}/")

idf_component_register(
    SRCS
        app_main.c
        port_f118.c
        port_metrics.c
        net_sync_off.c
        ${SHARED_SRCS}
    INCLUDE_DIRS
        "."
        "${ARRUDEIA}"
        "${ARRUDEIA}/src"
    REQUIRES
        lvgl
        esp_lcd_st77916
        esp_lcd_touch
        esp_lcd_touch_cst816s
        esp_lcd
        esp_timer
        nvs_flash
        esp_driver_gpio
        esp_driver_i2c
        esp_driver_ledc
        esp_driver_spi
)

# The shared code omits trailing initializers and truncates labels on purpose.
# ESP-IDF turns both warnings into errors; keep them strict for the port files.
set_source_files_properties(${SHARED_SRCS} PROPERTIES COMPILE_OPTIONS
    "-Wno-missing-field-initializers;-Wno-format-truncation;-Wno-deprecated-declarations")

if(NOT IDF_TARGET STREQUAL "esp32s31")
    message(FATAL_ERROR
        "JC3636F118 is an ESP32-S31. Run: idf.py --preview set-target esp32s31")
endif()

# LVGL must find main/lv_conf.h before arrudeia/lv_conf.h, which it wraps.
# The second directory is there for arrudeia_fonts.h.
idf_component_get_property(lvgl_lib lvgl__lvgl COMPONENT_LIB)
target_include_directories(${lvgl_lib} BEFORE PUBLIC
    "${CMAKE_CURRENT_LIST_DIR}"
    "${ARRUDEIA}")
