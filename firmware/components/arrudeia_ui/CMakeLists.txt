idf_component_register(
    SRCS
        "ar_ui.c"
        "ar_honeycomb.c"
        "ar_rings.c"
        "ar_dice.c"
        "rings/ar_rings_data.c"
        "fonts/ar_font_16.c"
        "fonts/ar_font_22.c"
        "fonts/ar_font_32.c"
        "fonts/ar_font_44.c"
        "fonts/ar_font_72.c"
        "fonts/ar_font_112.c"
        "fonts/ar_icons_16.c"
        "fonts/ar_icons_24.c"
        "fonts/ar_icons_36.c"
    INCLUDE_DIRS "include"
    REQUIRES lvgl arrudeia_navigation)
