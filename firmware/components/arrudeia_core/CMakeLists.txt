idf_component_register(
    SRCS "ar_event.c" "ar_health.c" "ar_parts.c" "ar_storage.c" "ar_version.c"
    INCLUDE_DIRS "include"
    REQUIRES arrudeia_hal)
