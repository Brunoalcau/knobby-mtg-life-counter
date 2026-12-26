idf_component_register(
    SRCS "ar_registry.c" "ar_app_host.c"
    INCLUDE_DIRS "include"
    REQUIRES lvgl arrudeia_ui
    PRIV_REQUIRES arrudeia_core arrudeia_navigation)
