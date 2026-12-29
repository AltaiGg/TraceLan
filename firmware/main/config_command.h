#pragma once
#include <stdint.h>
#include <stddef.h>
#include "cJSON.h"
uint8_t config_command(const cJSON *input, char *out, size_t capacity);
