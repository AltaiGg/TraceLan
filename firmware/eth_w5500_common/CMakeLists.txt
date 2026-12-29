idf_component_register(SRCS "w5500_board.c"
                       INCLUDE_DIRS "include"
                       REQUIRES esp_eth esp_netif esp_driver_spi esp_driver_gpio)
