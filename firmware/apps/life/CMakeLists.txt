# An app may depend on the SDK only.
idf_component_register(
    SRCS "life.c" "life_end.c" "life_game.c" "life_graph.c" "life_people.c" "life_room.c" "life_rules.c" "life_seats.c" "life_table.c"
    INCLUDE_DIRS "include"
    REQUIRES arrudeia_sdk)
