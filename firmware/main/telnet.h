#pragma once
#include "esp_netif.h"
void telnet_init(esp_netif_t *eth);
int telnet_connect(const uint8_t *ip,unsigned port);
int telnet_send(const uint8_t *data,unsigned length);
void telnet_disconnect(void);
bool telnet_active(void);
int telnet_json(char *out,int capacity,uint32_t cursor);
