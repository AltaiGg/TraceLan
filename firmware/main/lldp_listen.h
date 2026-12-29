#pragma once
#include <stdbool.h>
#include "esp_eth.h"
void lldp_listen_init(esp_eth_handle_t handle);
int lldp_listen_start(void);
void lldp_listen_cancel(void);
bool lldp_listen_running(void);

int lldp_listen_error(void);
