#pragma once
#include "esp_netif.h"
void net_tools_init(esp_netif_t *eth);
int net_tools_start(unsigned kind,const uint8_t *target);
void net_tools_cancel(void);
bool net_tools_running(void);
int net_tools_json(char *out,int capacity);
