#pragma once
#include <stddef.h>
#include <stdint.h>
#include "cJSON.h"
/* Caller serializes access and scopes this ownership to one GATT connection. */
void probe_ping_command_reset(void);
uint8_t probe_ping_command(uint8_t command,const cJSON *input,char *out,size_t capacity);
