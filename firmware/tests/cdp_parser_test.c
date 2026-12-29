#include "cdp_parser.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
static void fix(uint8_t *p,unsigned n){p[2]=p[3]=0;unsigned sum=0,i=0;for(;i+1<n;i+=2)sum+=((unsigned)p[i]<<8)|p[i+1];if(i<n)sum+=p[i]<128?p[i]:0xff00+p[i]-1;while(sum>>16)sum=(sum&65535)+(sum>>16);sum=(~sum)&65535;p[2]=sum>>8;p[3]=sum;}
int main(void){
 uint8_t p[]={2,120,0,0,0,1,0,6,'s','w',0,3,0,7,'G','i','1'};struct lldp_neighbor n;fix(p,sizeof(p));
 assert(cdp_parse(p,sizeof(p),&n)==0&&!strcmp(n.name,"sw")&&!strcmp(n.port,"Gi1")&&n.ttl==120);
 for(unsigned i=0;i<sizeof(p);i++)assert(cdp_parse(p,i,&n)<0);
 p[16]=0x80;fix(p,sizeof(p));assert(cdp_parse(p,sizeof(p),&n)==0&&!strcmp(n.port,"Gi\\x80"));
 p[16]^=1;assert(cdp_parse(p,sizeof(p),&n)<0);p[16]^=1;
 p[13]=3;fix(p,sizeof(p));assert(cdp_parse(p,sizeof(p),&n)<0);p[13]=7;fix(p,sizeof(p));
 uint8_t addresses[96];memcpy(addresses,p,sizeof(p));
 uint8_t extra[]={0,2,0,17,0,0,0,1,1,1,0xcc,0,4,192,168,99,1};memcpy(addresses+sizeof(p),extra,sizeof(extra));fix(addresses,sizeof(p)+sizeof(extra));
 assert(cdp_parse(addresses,sizeof(p)+sizeof(extra),&n)==0&&!strcmp(n.management_ipv4,"192.168.99.1"));
 addresses[sizeof(p)+9]=250;fix(addresses,sizeof(p)+sizeof(extra));assert(cdp_parse(addresses,sizeof(p)+sizeof(extra),&n)<0);
 memcpy(addresses+sizeof(p),extra,sizeof(extra));
 uint8_t management[]={0,22,0,49,0,0,0,2,1,1,0xcc,0,4,192,168,99,7,
  2,8,0xaa,0xaa,3,0,0,0,0x86,0xdd,0,16,0xfe,0x80,0,0,0,0,0,0,0,0,0,0,0,0,0,7};
 management[3]=sizeof(management);
 memcpy(addresses+sizeof(p)+sizeof(extra),management,sizeof(management));
 size_t dual_length=sizeof(p)+sizeof(extra)+sizeof(management);
 fix(addresses,dual_length);
 assert(cdp_parse(addresses,dual_length,&n)==0&&n.has_management_ipv6&&!strcmp(n.management_ipv4,"192.168.99.7"));
 assert(!memcmp(n.management_ipv6,management+sizeof(management)-16,16));
 addresses[dual_length-17]=15;fix(addresses,dual_length);
 assert(cdp_parse(addresses,dual_length,&n)<0);
 uint8_t frame[80]={1,0,0x0c,0xcc,0xcc,0xcc,2,1,2,3,4,5,0,25,0xaa,0xaa,3,0,0,0x0c,0x20,0};memcpy(frame+22,p,sizeof(p));
 assert(cdp_parse_ethernet(frame,39,&n)==0);assert(cdp_parse_ethernet(frame,38,&n)<0);
 assert(cdp_parse_ethernet(frame,80,&n)==0); /* Ethernet padding excluded by 802.3 length. */
 frame[21]=1;assert(cdp_parse_ethernet(frame,80,&n)==1);frame[21]=0;frame[5]=1;assert(cdp_parse_ethernet(frame,80,&n)==1);
 puts("PASS: CDP IDs/TTL, Cisco odd-byte checksum high/low cases, truncations, corrupt checksum/TLV length, SNAP validation and Ethernet padding");
}
