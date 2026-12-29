#include "probe_json.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
static int accepted(const char *s){cJSON *j=probe_json_object((const unsigned char*)s,strlen(s));if(j)cJSON_Delete(j);return j!=NULL;}
int main(void){assert(accepted("{}"));assert(accepted("{\"name\":\"网络\",\"count\":1} \n"));assert(!accepted("[]"));assert(!accepted("{}{}"));assert(!accepted("{\"ip\":1,\"ip\":2}"));assert(!accepted("{\"a\":{\"x\":1,\"x\":2}}"));assert(!accepted("{\"a\":\"\xc0\xaf\"}"));assert(!accepted("{\"a\":\"\xed\xa0\x80\"}"));assert(!accepted("{\"a\":\"\\uD800\"}"));
 char deep[256];unsigned n=0;for(unsigned i=0;i<40;i++){memcpy(deep+n,"{\"a\":",5);n+=5;}deep[n++]='0';for(unsigned i=0;i<40;i++)deep[n++]='}';deep[n]=0;assert(!accepted(deep));
 puts("PASS: production cJSON object gate: UTF-8, trailing bytes, duplicate keys, nested duplicates, invalid UTF-8/surrogates and depth limit");}
