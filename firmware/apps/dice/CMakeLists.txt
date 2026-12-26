# An app may depend on the SDK only.
idf_component_register(
    SRCS "dice.c"
    INCLUDE_DIRS "include"
    REQUIRES arrudeia_sdk)
