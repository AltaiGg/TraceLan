#pragma once
#include "lldp_parser.h"
#define LLDP_CACHE_SIZE 8
struct lldp_entry { bool used; uint8_t source[6]; uint64_t expires_ms,received_ms; struct lldp_neighbor neighbor; };
struct lldp_cache { struct lldp_entry entries[LLDP_CACHE_SIZE]; unsigned evicted; };
void lldp_cache_expire(struct lldp_cache *cache,uint64_t now_ms);
void lldp_cache_update(struct lldp_cache *cache,const uint8_t source[6],const struct lldp_neighbor *neighbor,uint64_t now_ms);
