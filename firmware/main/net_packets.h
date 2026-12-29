#pragma once
#include <stdint.h>
#include <stddef.h>
int build_wol(const uint8_t mac[6],uint8_t output[102]);
int ntp_reply(const uint8_t *packet,size_t length,const uint8_t nonce[8],uint32_t *unix_seconds,unsigned *stratum);
int dns_ptr_query(const uint8_t ip[4],uint16_t id,uint8_t *out,size_t capacity);
int dns_ptr_answer(const uint8_t *packet,size_t length,uint16_t id,const uint8_t *query,size_t query_length,char *out,size_t capacity);
int nbns_status_query(uint16_t id,uint8_t *out,size_t capacity);
/* 0 = unique active workstation/server name, 1 = no matching name, -1 = malformed. */
int nbns_status_answer(const uint8_t *packet,size_t length,uint16_t id,char *out,size_t capacity);

int dns_a_query(const char *name,uint16_t id,uint8_t *out,size_t capacity);
/* 0 matched A; 1 valid no-A/NXDOMAIN; -1 malformed/unrelated; -2 server error;
 * -3 truncated (TCP retry would be required, not proof DNS is broken). */
int dns_a_answer(const uint8_t *packet,size_t length,uint16_t id,const uint8_t *query,size_t query_length,uint8_t address[4]);
