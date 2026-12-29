#pragma once
#include "esp_netif.h"
void snmp_client_init(esp_netif_t *eth);
int snmp_client_config(const uint8_t ip[4],bool walk);
int snmp_client_community(const uint8_t *data,unsigned length);
int snmp_client_oids(const uint8_t *data,unsigned length);
int snmp_client_start(void);
void snmp_client_cancel(void);
bool snmp_client_running(void);
int snmp_client_json(char *out,int capacity,unsigned cursor,unsigned part);
