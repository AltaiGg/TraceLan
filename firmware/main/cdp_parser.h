#pragma once
#include "lldp_parser.h"
/* CDP PDU begins after LLC/SNAP. */
int cdp_parse(const uint8_t *data,size_t length,struct lldp_neighbor *out);
/* 0 parsed, 1 other Ethernet traffic, -1 malformed. */
int cdp_parse_ethernet(const uint8_t *frame,size_t length,struct lldp_neighbor *out);
