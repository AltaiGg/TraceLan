#pragma once
#include "esp_netif.h"
void mdns_scan_init(esp_netif_t *eth);
int mdns_scan_reset(void);
int mdns_scan_service(const uint8_t *text,unsigned length);
int mdns_scan_start(void);
void mdns_scan_cancel(void);
bool mdns_scan_running(void);
int mdns_scan_json(char *out,int capacity,unsigned cursor,unsigned field);
