#pragma once
#include <stdint.h>
/* Values use host byte order. Gateway/DNS may be zero to mean unspecified. */
int validate_static_ip(uint32_t ip,uint32_t mask,uint32_t gateway,uint32_t dns);
