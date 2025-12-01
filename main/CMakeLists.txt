idf_component_register(SRCS "main.c"
                       PRIV_REQUIRES spi_flash
                       INCLUDE_DIRS "."
                       REQUIRES driver esp_timer mqtt esp_wifi nvs_flash esp_event esp_netif)
