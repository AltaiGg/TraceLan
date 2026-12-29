#pragma once
#include "esp_netif.h"
void ssdp_scan_init(esp_netif_t *eth);
int ssdp_scan_start(void);
void ssdp_scan_cancel(void);
bool ssdp_scan_running(void);
int ssdp_scan_json(char *out,int capacity,unsigned cursor,unsigned field);
