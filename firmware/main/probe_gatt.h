#pragma once
#include "esp_netif.h"
#include "host/ble_gatt.h"
void probe_gatt_init(esp_netif_t *eth);
void probe_gatt_disconnect(uint16_t connection);
int probe_gatt_rx(uint16_t conn,uint16_t attr,struct ble_gatt_access_ctxt *ctxt,void *arg);
int probe_gatt_tx(uint16_t conn,uint16_t attr,struct ble_gatt_access_ctxt *ctxt,void *arg);

extern uint16_t probe_tx_handle;
void probe_gatt_subscribe(uint16_t conn,bool enabled);

extern uint16_t probe_event_handle;
void probe_gatt_subscribe_events(uint16_t conn, bool enabled);
