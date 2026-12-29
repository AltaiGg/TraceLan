#pragma once
#include "esp_netif.h"
void net_config_init(esp_netif_t *eth);
int net_config_start(const uint8_t values[16],bool dhcp);
void net_config_cancel(void);
bool net_config_busy(void);
int net_config_json(char *out,int capacity);

bool net_config_static(void);

int net_config_task_json(unsigned task,bool stop,char *out,int capacity);
int net_config_start_checked(const uint8_t values[16],bool dhcp,const unsigned *expected);

// -1 applying or uncertain after interface rollback failure, 0 DHCP, 1 static.
int net_config_mode(void);
