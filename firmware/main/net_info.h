#pragma once
#include "esp_netif.h"
#include "esp_eth.h"
void net_info_init(esp_netif_t *eth,esp_eth_handle_t handle);
int net_info_json(char *out,int capacity);
int net_info_sample_json(char *out,int capacity,esp_netif_ip_info_t *sample);
