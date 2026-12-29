#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_eth.h"
#include "esp_netif.h"
void dhcp_probe_init(esp_eth_handle_t handle,esp_netif_t *eth);
int dhcp_probe_start(void);
void dhcp_probe_cancel(void);
bool dhcp_probe_running(void);
void dhcp_probe_receive(const uint8_t *frame,size_t length);
int dhcp_probe_json(unsigned index,char *out,int capacity);
struct cJSON;
uint8_t dhcp_probe_command(const struct cJSON *input,char *out,size_t capacity);
