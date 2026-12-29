#pragma once
#include <stdint.h>
/* IPv4 arguments are network byte order. Stop callback returns errno or zero. */
struct dns_check_result { int status,error,ms;uint8_t address[4]; };
/* Returns 0 for a finished attempt (including timeout), or a cancellation/network
 * errno from stop. Does not change DHCP/default DNS or use the resolver cache. */
int dns_check_run(uint32_t local,uint32_t server,const char *name,int (*stop)(void *),void *context,struct dns_check_result *out);
