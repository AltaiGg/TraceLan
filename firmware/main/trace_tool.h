#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_netif.h"
void trace_tool_init(esp_netif_t *eth);
int trace_tool_start(const uint8_t target[4],unsigned hops);
void trace_tool_cancel(void);
bool trace_tool_running(void);
int trace_tool_json(unsigned index,char *out,int capacity);
