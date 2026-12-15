idf_component_register(SRCS "app_main.c" "imu_gesture.c" "panel_201.c" "pod_physics.c" "feed_jar.c" "care.c"
    EMBED_FILES "reef.bin"
    INCLUDE_DIRS "." REQUIRES aqua-proto esp_driver_gpio esp_driver_i2c esp_timer esp_hw_support esp_rom nvs_flash)
set_source_files_properties(feed_jar.c pod_physics.c imu_gesture.c care.c PROPERTIES COMPILE_OPTIONS "-O3")
