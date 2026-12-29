#pragma once
#include <stdint.h>
#include <stddef.h>
#include "cJSON.h"
/* Serialized by NimBLE host; one owner transport session, reset on disconnect. */
void health_command_reset(void);
uint8_t health_command(const cJSON *input,char *out,size_t capacity);
