idf_component_register(
    SRCS "aqua_proto.c" "aqua_transfer.c" "aqua_storage.c" "aqua_radio.c" "aqua_diag.c"
         "aqua_canvas.c" "aqua_panel.c"
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "${CMAKE_CURRENT_BINARY_DIR}"
    REQUIRES esp_driver_spi esp_driver_gpio
    PRIV_REQUIRES esp_event esp_netif esp_wifi esp_timer nvs_flash
)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/pair.py")
execute_process(COMMAND "${PYTHON}" "${CMAKE_CURRENT_LIST_DIR}/pair.py"
                "${CMAKE_CURRENT_BINARY_DIR}/aqua_pair.h" COMMAND_ERROR_IS_FATAL ANY)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/../.aqua-pair")
