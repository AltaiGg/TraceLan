#pragma once
#include "dhcp_probe_packets.h"
int dhcp_discover_frame(uint32_t transaction,const uint8_t mac[6],uint8_t *out,size_t capacity);
int dhcp_offer_frame(const uint8_t *frame,size_t length,uint32_t transaction,const uint8_t mac[6],struct dhcp_offer *out);
