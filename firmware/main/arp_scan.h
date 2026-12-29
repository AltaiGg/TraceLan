#pragma once
#include "esp_netif.h"
void arp_scan_init(esp_netif_t *n);
int arp_scan_start(const char *a,const char *b);
void arp_scan_cancel(void);
int arp_scan_json(char *out,int capacity,unsigned cursor);

bool arp_scan_running(void);
