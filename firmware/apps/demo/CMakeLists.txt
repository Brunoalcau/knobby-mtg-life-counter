# An app may depend on the SDK only.
idf_component_register(
    SRCS "demo.c"
    INCLUDE_DIRS "include"
    REQUIRES arrudeia_sdk)
