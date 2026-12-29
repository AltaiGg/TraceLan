#pragma once
#include <stdint.h>
#include <stddef.h>
struct trace_reply { unsigned kind,code; uint8_t source[4]; };
int trace_echo(uint16_t id,uint16_t sequence,const uint8_t nonce[8],uint8_t out[16]);
/* 0 = matched; 1 = unrelated; -1 = malformed. kind 1 target, 2 TTL exceeded, 3 unreachable. */
int trace_response(const uint8_t *packet,size_t length,const uint8_t target[4],uint16_t id,uint16_t sequence,const uint8_t nonce[8],struct trace_reply *out);
