idf_component_register(SRCS "barrier-system.c"
                       PRIV_REQUIRES spi_flash
                       PRIV_REQUIRES mqtt
                       PRIV_REQUIRES nvs_flash
                       PRIV_REQUIRES esp_wifi
                       INCLUDE_DIRS "")
