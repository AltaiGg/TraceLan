#pragma once
#include "esp_netif.h"
void batch_ping_init(esp_netif_t *eth);
int batch_ping_start(const uint8_t start[4],const uint8_t end[4]);
void batch_ping_cancel(void);
bool batch_ping_running(void);
int batch_ping_json(char *out,int capacity,unsigned cursor);
