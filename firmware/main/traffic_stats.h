#pragma once
#include <stdint.h>
#include "esp_netif.h"
struct traffic_snapshot { uint64_t rx_packets, tx_packets, rx_bytes, tx_bytes, rx_errors, tx_errors; };
void traffic_stats_init(esp_netif_t *eth);
void traffic_stats_read(struct traffic_snapshot *out);
