#pragma once
#include <stdint.h>
#include <stddef.h>
#define ACCESS_LIMIT 8
// Called only on the NimBLE host queue. Addresses are in network byte order.
void access_history_reset(void);
void access_history_sample(uint32_t ip, uint32_t mask, uint32_t gw, unsigned generation, uint32_t uptime);
int access_history_json(double n, char *out, size_t size);
