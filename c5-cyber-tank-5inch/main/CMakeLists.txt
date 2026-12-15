idf_component_register(SRCS "app_main.c" "tank_engine.c" "panel_500.c" "tank_frame.c"
    EMBED_FILES "lagoon.pack"
    INCLUDE_DIRS "." REQUIRES aqua-proto esp_driver_gpio esp_rom soc esp_timer esp_hw_support)
set_source_files_properties(tank_frame.c panel_500.c PROPERTIES COMPILE_OPTIONS "-O3")
