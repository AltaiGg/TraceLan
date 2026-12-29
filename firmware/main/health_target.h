#pragma once
#include "esp_netif.h"
void health_target_init(esp_netif_t *eth);
int health_target_start(const uint8_t ip[4],const uint16_t *ports,unsigned count);
bool health_target_running(void);
void health_target_cancel(void);
unsigned health_target_task(void);
int health_target_json(unsigned index,char *out,int capacity);

int health_target_full_start(const uint8_t ip[4],const uint16_t *ports,unsigned count);
void health_target_network_down(void);
int health_target_start_queued(const uint8_t ip[4],const uint16_t *ports,unsigned count,bool full);

#define HEALTH_START_ADDRESS_MODE_UNKNOWN 4
