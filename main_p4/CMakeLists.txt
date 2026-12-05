idf_component_register(SRCS "app_main.c"
                       INCLUDE_DIRS ""
                       REQUIRES esp_driver_uart esp_timer
                       PRIV_REQUIRES cjson)