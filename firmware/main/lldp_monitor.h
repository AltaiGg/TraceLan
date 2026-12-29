#pragma once
#include <stddef.h>
#include <stdint.h>
void lldp_monitor_init(void);
void lldp_monitor_frame(const uint8_t *frame,size_t length);
void lldp_monitor_clear(void);
int lldp_monitor_json(unsigned index,unsigned field,unsigned offset,char *out,int capacity);
struct cJSON;
uint8_t lldp_command(const struct cJSON *input,char *out,size_t capacity);
