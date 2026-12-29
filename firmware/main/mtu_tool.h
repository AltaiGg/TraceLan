#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_netif.h"
void mtu_tool_init(esp_netif_t *eth);
int mtu_tool_start(const uint8_t target[4]);
void mtu_tool_cancel(void);
bool mtu_tool_running(void);
int mtu_tool_json(char *out,int capacity);
