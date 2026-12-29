#pragma once
#include <stddef.h>
#include <stdint.h>
/* size is full IPv4 datagram size, including 20-byte IP and 8-byte ICMP headers. */
int mtu_probe_packet(const uint8_t local[4],const uint8_t target[4],unsigned size,uint16_t id,uint16_t sequence,const uint8_t nonce[8],uint8_t *out,size_t capacity);
struct mtu_reply { unsigned kind,code,advertised_mtu; uint8_t source[4]; };
/* kind: 1 exact echo; 2 fragmentation needed; 3 other unreachable; 4 TTL exceeded. */
int mtu_probe_response(const uint8_t *packet,size_t length,const uint8_t target[4],unsigned probe_size,uint16_t id,uint16_t sequence,const uint8_t nonce[8],struct mtu_reply *out);
