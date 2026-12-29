#pragma once

#include <stdbool.h>
#include "esp_eth.h"
#include "esp_netif.h"

esp_err_t w5500_board_initialize(bool hardware_reset,
                                 esp_eth_handle_t *eth_handle,
                                 esp_netif_t **eth_netif);
