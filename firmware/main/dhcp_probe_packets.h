#pragma once
#include <stdint.h>
#include <stddef.h>
struct dhcp_offer { uint8_t offered[4],server[4],mask[4],gateway[4],dns[4],source_mac[6]; uint32_t lease_seconds; };
int dhcp_discover_packet(uint32_t transaction,const uint8_t mac[6],uint8_t *out,size_t capacity);
int dhcp_offer_packet(const uint8_t *data,size_t length,uint32_t transaction,const uint8_t mac[6],struct dhcp_offer *out);
