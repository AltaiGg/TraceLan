#pragma once
#include "probe_frame.h"
#include "esp_netif.h"
void probe_dispatch_init(esp_netif_t *eth);
/* STATUS 0 success, 1 invalid JSON/parameters, 2 unsupported, 3 busy, 4 missing connection, 5 internal, 6 task not owned/replaced. */
int probe_dispatch(const struct probe_frame *request,bool connected,uint8_t *out,size_t capacity);

esp_err_t probe_system_restore_if_requested(void);
