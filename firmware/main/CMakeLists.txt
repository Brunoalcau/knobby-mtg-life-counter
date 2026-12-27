idf_component_register(
    SRCS "app_main.c" "apps.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES arrudeia_core arrudeia_shell arrudeia_sdk jc3636f118 air clock demo dice life media)

# LVGL and everything that uses it read firmware/lv_conf.h.
idf_component_get_property(lvgl_lib lvgl__lvgl COMPONENT_LIB)
target_include_directories(${lvgl_lib} BEFORE PUBLIC "${CMAKE_CURRENT_LIST_DIR}/..")
