#include "lldp_parser.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
int main(void){
 uint8_t frame[]={2,7,4,0,1,2,3,4,5,4,4,5,'G','i','1',6,2,0,120,10,6,'S','w','i','t','c','h',0,0};
 struct lldp_neighbor n;assert(lldp_parse(frame,sizeof(frame),&n)==0);assert(n.ttl==120&&n.chassis_type==4&&n.port_type==5&&!strcmp(n.port,"Gi1")&&!strcmp(n.name,"Switch"));
 for(unsigned i=0;i<sizeof(frame);i++)assert(lldp_parse(frame,i,&n)<0);
 frame[18]=0;assert(lldp_parse(frame,sizeof(frame),&n)==0&&n.ttl==0);frame[18]=120;
 frame[0]=4;assert(lldp_parse(frame,sizeof(frame),&n)<0);frame[0]=2;
 frame[2]=0;assert(lldp_parse(frame,sizeof(frame),&n)<0);frame[2]=4;
 uint8_t ethernet[128]={1,0x80,0xc2,0,0,0x0e,2,1,2,3,4,5,0x88,0xcc};
 memcpy(ethernet+14,frame,sizeof(frame));assert(lldp_parse_ethernet(ethernet,14+sizeof(frame),&n)==0);
 ethernet[12]=8;ethernet[13]=0;assert(lldp_parse_ethernet(ethernet,14+sizeof(frame),&n)==1);
 ethernet[12]=0x81;ethernet[13]=0;ethernet[14]=0;ethernet[15]=100;ethernet[16]=0x88;ethernet[17]=0xcc;
 memcpy(ethernet+18,frame,sizeof(frame));assert(lldp_parse_ethernet(ethernet,18+sizeof(frame),&n)==0);
 assert(lldp_parse_ethernet(ethernet,17,&n)<0);
 ethernet[5]=1;assert(lldp_parse_ethernet(ethernet,18+sizeof(frame),&n)==1);ethernet[5]=0x0e;
 ethernet[6]=3;assert(lldp_parse_ethernet(ethernet,18+sizeof(frame),&n)<0);
 uint8_t enriched[128];unsigned base=sizeof(frame)-2;memcpy(enriched,frame,base);
 uint8_t extra[]={14,4,0,20,0,4,16,12,5,1,192,168,99,1,2,0,0,0,7,0,0,0};
 memcpy(enriched+base,extra,sizeof(extra));assert(lldp_parse(enriched,base+sizeof(extra),&n)==0);assert(n.capabilities==20&&n.enabled_capabilities==4&&!strcmp(n.management_ipv4,"192.168.99.1"));
 enriched[base+5]=32;assert(lldp_parse(enriched,base+sizeof(extra),&n)<0);enriched[base+5]=4;
 enriched[base+19]=128;assert(lldp_parse(enriched,base+sizeof(extra),&n)<0);enriched[base+19]=0;
 uint8_t ipv6[]={16,24,17,2,0x20,1,0x0d,0xb8,0,0,0,0,0,0,0,0,0,0,0,1,2,0,0,0,7,0,0,0};
 memcpy(enriched+base+sizeof(extra)-2,ipv6,sizeof(ipv6));
 size_t dual_length=base+sizeof(extra)-2+sizeof(ipv6);
 assert(lldp_parse(enriched,dual_length,&n)==0&&n.has_management_ipv6);
 assert(!memcmp(n.management_ipv6,ipv6+4,16)&&!strcmp(n.management_ipv4,"192.168.99.1"));
 enriched[base+sizeof(extra)]=16;
 assert(lldp_parse(enriched,dual_length,&n)<0);
 frame[20]=255;assert(lldp_parse(frame,sizeof(frame),&n)<0);
 puts("PASS: LLDP mandatory order/subtypes, binary IDs, optional name, TTL withdrawal, every truncation and malformed length");
}
