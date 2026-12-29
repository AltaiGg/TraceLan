#pragma once
#include "esp_netif.h"
void port_scan_init(esp_netif_t *eth);
int port_scan_config(const uint8_t *ip);
int port_scan_add(const uint16_t *ports,unsigned count);
int port_scan_start(void);
void port_scan_cancel(void);
int port_scan_json(char *out,int capacity,unsigned cursor);
bool port_scan_running(void);
