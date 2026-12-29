#pragma once
#include <stdint.h>
#include <stddef.h>
#include "esp_netif.h"
/* Called from a worker task, never from the TCP/IP thread. Returns lwIP err_t value. */
int mtu_send_packet(esp_netif_t *eth,const uint8_t *packet,size_t length);
