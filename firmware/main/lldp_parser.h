#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
struct lldp_neighbor { unsigned protocol,chassis_type,port_type,ttl,capabilities,enabled_capabilities; char management_ipv4[16]; uint8_t management_ipv6[16]; bool has_management_ipv6; uint16_t chassis_length,port_length; uint8_t chassis_id[256],port_id[256]; char chassis[129],port[129],name[129],description[257],port_description[129]; bool truncated; };
/* Input begins at LLDP TLVs, after the Ethernet/VLAN headers. */
int lldp_parse(const uint8_t *data,size_t length,struct lldp_neighbor *out);
/* 0 = parsed LLDP, 1 = other Ethernet traffic, -1 = malformed LLDP/frame. */
int lldp_parse_ethernet(const uint8_t *frame,size_t length,struct lldp_neighbor *out);
