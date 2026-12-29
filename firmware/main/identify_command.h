#pragma once
#include <stdint.h>
#include <stddef.h>
#include "cJSON.h"

unsigned identify_session(void);
void identify_invalidate_observations(void);
uint8_t identify_command(const cJSON *input, char *out, size_t capacity);
void identify_append_arp(uint32_t address, cJSON *evidence);
void identify_append_tcp(uint32_t address, cJSON *evidence);
void identify_append_http(const char *address, cJSON *evidence);
void identify_append_snmp(uint32_t address, cJSON *evidence);
