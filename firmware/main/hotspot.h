#pragma once
#include "esp_netif.h"
void hotspot_init(esp_netif_t *ap,esp_netif_t *eth);
int hotspot_request(bool enabled);
int hotspot_toggle(void);
bool hotspot_blocks_scan(void);
int hotspot_json(char *out,int capacity);
int hotspot_load_settings(void);
int hotspot_configure(const char *ssid, const char *pass);
