#pragma once
#include "esp_netif.h"
void ssh_terminal_init(esp_netif_t *eth);
int ssh_terminal_connect(const uint8_t *ip,unsigned port);
int ssh_terminal_send(const uint8_t *data,unsigned length);
void ssh_terminal_disconnect(void);
bool ssh_terminal_active(void);
int ssh_terminal_json(char *out,int capacity,uint32_t cursor);

int ssh_terminal_approve(void);
int ssh_terminal_credentials(unsigned field,const uint8_t *data,unsigned length,bool finish);
