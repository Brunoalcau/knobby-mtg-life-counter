# An app may depend on the SDK only.
idf_component_register(
    SRCS "air.c"
    INCLUDE_DIRS "include"
    REQUIRES arrudeia_sdk)
