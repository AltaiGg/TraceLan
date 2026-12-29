#pragma once
#include "esp_netif.h"
void http_probe_init(esp_netif_t *eth);
int http_probe_config(const uint8_t *ip,unsigned port,bool tls);
int http_probe_path(const uint8_t *bytes,unsigned length);
int http_probe_start(void);
void http_probe_cancel(void);
bool http_probe_running(void);
int http_probe_json(char *out,int capacity);
