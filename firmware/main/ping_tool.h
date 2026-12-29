#pragma once
#include "esp_netif.h"
void ping_tool_init(esp_netif_t *eth);
int ping_tool_start(const uint8_t *ip,unsigned count);
void ping_tool_cancel(void);
bool ping_tool_running(void);
int ping_tool_json(char *out,int capacity);

unsigned ping_tool_task_id(void);
