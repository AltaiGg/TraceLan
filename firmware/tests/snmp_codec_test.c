#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "snmp_codec.h"
int main(void){
 uint8_t bytes[512];char text[192];
 const char *oids[]={"1.3.6.1.2.1.1.1.0","2.4294967295.0.128.4294967295","0.39.0","1.39.127"};
 for(unsigned i=0;i<4;i++){int n=snmp_oid_encode(oids[i],bytes,sizeof(bytes));assert(n>0);assert(snmp_oid_decode(bytes,n,text,sizeof(text))>0);assert(!strcmp(oids[i],text));}
 assert(snmp_oid_encode("1.40.0",bytes,sizeof(bytes))<0);assert(snmp_oid_encode("1..3",bytes,sizeof(bytes))<0);assert(snmp_oid_encode("3.1",bytes,sizeof(bytes))<0);
 assert(snmp_oid_compare("1.3.6.9","1.3.6.10")==-1);assert(snmp_oid_within("1.3.6.1","1.3.6.1.2"));assert(!snmp_oid_within("1.3.6.1","1.3.6.10"));
 int request=snmp_request(bytes,sizeof(bytes),1234,"public","1.3.6.1.2.1.1.1.0",0);assert(request>0);
 uint8_t response[]={48,45,2,1,1,4,6,112,117,98,108,105,99,162,32,2,2,4,210,2,1,0,2,1,0,48,20,48,18,6,8,43,6,1,2,1,1,1,0,4,6,114,111,117,116,101,114};
 struct snmp_value value;
 assert(snmp_response(response,sizeof(response),1234,"public",&value)==0);
 assert(!strcmp(value.oid,"1.3.6.1.2.1.1.1.0")&&value.hex&&!strcmp(value.value,"726f75746572"));
 assert(snmp_response(response,sizeof(response),1235,"public",&value)<0);
 assert(snmp_response(response,sizeof(response),1234,"private",&value)<0);
 for(unsigned i=0;i<sizeof(response);i++)assert(snmp_response(response,i,1234,"public",&value)<0);
 uint8_t counter[64];
 memcpy(counter,response,41);
 counter[1]=48;counter[14]=35;counter[26]=23;counter[28]=21;
 counter[40]=9;counter[39]=0x46;counter[41]=0;
 memset(counter+42,0xff,8);
 assert(!snmp_response(counter,50,1234,"public",&value));
 assert(!strcmp(value.value,"18446744073709551615"));
 counter[39]=0x41;assert(snmp_response(counter,50,1234,"public",&value)<0);
 counter[1]=44;counter[14]=31;counter[26]=19;counter[28]=17;counter[40]=5;
 assert(!snmp_response(counter,46,1234,"public",&value)&&!strcmp(value.value,"4294967295"));
 counter[42]=0x7f;assert(snmp_response(counter,46,1234,"public",&value)<0);
 response[1]=0x80;assert(snmp_response(response,sizeof(response),1234,"public",&value)<0);
 puts("PASS: OID base128 boundaries, numeric ordering/subtree, SNMP response fixture, ID/community mismatch, all truncations and indefinite length");
}
