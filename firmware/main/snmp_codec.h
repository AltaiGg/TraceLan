#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
struct snmp_value {char oid[192];char value[256];unsigned type;bool hex,truncated;int agent_error;};
int snmp_oid_encode(const char *text,uint8_t *out,size_t capacity);
int snmp_oid_decode(const uint8_t *bytes,size_t length,char *out,size_t capacity);
int snmp_oid_compare(const char *a,const char *b);
bool snmp_oid_within(const char *root,const char *value);
int snmp_request(uint8_t *out,size_t capacity,uint32_t id,const char *community,const char *oid,bool next);
int snmp_response(const uint8_t *packet,size_t length,uint32_t id,const char *community,struct snmp_value *value);
