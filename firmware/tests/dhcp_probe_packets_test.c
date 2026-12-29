#include "dhcp_probe_packets.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
int main(void){
 uint8_t mac[]={2,1,2,3,4,5},p[300];struct dhcp_offer offer;
 assert(dhcp_discover_packet(0x12345678,mac,p,300)==300);assert(p[10]==0x80&&p[242]==1&&p[28]==2);
 p[0]=2;p[16]=192;p[17]=168;p[18]=99;p[19]=20;
 uint8_t options[]={53,1,2,54,4,192,168,99,1,1,4,255,255,252,0,3,4,192,168,99,1,6,8,223,5,5,5,1,1,1,1,51,4,0,0,14,16,255};
 memcpy(p+240,options,sizeof(options));size_t length=240+sizeof(options);
 assert(dhcp_offer_packet(p,length,0x12345678,mac,&offer)==0&&offer.lease_seconds==3600&&offer.dns[0]==223&&offer.mask[2]==252&&offer.offered[3]==20);
 for(size_t i=0;i<length;i++)assert(dhcp_offer_packet(p,i,0x12345678,mac,&offer)<0);
 assert(dhcp_offer_packet(p,length,0x12345679,mac,&offer)<0);p[28]^=1;assert(dhcp_offer_packet(p,length,0x12345678,mac,&offer)<0);p[28]^=1;
 p[242]=5;assert(dhcp_offer_packet(p,length,0x12345678,mac,&offer)<0);p[242]=2;
 p[245]=255;assert(dhcp_offer_packet(p,length,0x12345678,mac,&offer)<0);
 p[245]=192;
 uint8_t main_options[]={53,1,2,52,1,3,255};memset(p+240,0,60);memcpy(p+240,main_options,sizeof(main_options));
 uint8_t file_options[]={54,4,192,168,99,1,255};memset(p+108,0,128);memcpy(p+108,file_options,sizeof(file_options));
 uint8_t name_options[]={51,4,0,0,14,16,255};memset(p+44,0,64);memcpy(p+44,name_options,sizeof(name_options));
 assert(dhcp_offer_packet(p,300,0x12345678,mac,&offer)==0&&offer.lease_seconds==3600&&offer.server[3]==1);
 uint8_t dns_parts[]={6,1,223,6,3,5,5,5,255};memcpy(p+44,dns_parts,sizeof(dns_parts));
 assert(dhcp_offer_packet(p,300,0x12345678,mac,&offer)==0&&offer.dns[0]==223&&offer.dns[3]==5);
 p[48]=2;assert(dhcp_offer_packet(p,300,0x12345678,mac,&offer)<0);p[48]=3;
 p[44]=52;assert(dhcp_offer_packet(p,300,0x12345678,mac,&offer)<0);
 // Mandatory and optional values split across all three areas, in logical order.
 uint8_t split_main[]={52,1,3,53,0,54,1,192,1,2,255,255,51,1,0,255};
 uint8_t split_file[]={53,1,2,54,2,168,99,1,1,252,51,2,0,14,255};
 uint8_t split_name[]={54,1,1,1,1,0,51,1,16,255};
 memset(p+240,0,60);memcpy(p+240,split_main,sizeof(split_main));
 memset(p+108,0,128);memcpy(p+108,split_file,sizeof(split_file));
 memset(p+44,0,64);memcpy(p+44,split_name,sizeof(split_name));
 assert(dhcp_offer_packet(p,300,0x12345678,mac,&offer)==0);
 assert(!memcmp(offer.server,(uint8_t[]){192,168,99,1},4));
 assert(!memcmp(offer.mask,(uint8_t[]){255,255,252,0},4)&&offer.lease_seconds==3600);
 p[48]=2;assert(dhcp_offer_packet(p,300,0x12345678,mac,&offer)<0);p[48]=1;
 // A second complete Server Identifier is overlong when concatenated, so reject it.
 const uint8_t duplicate_server[]={54,4,192,168,99,2,255};
 memcpy(p+53,duplicate_server,sizeof(duplicate_server));
 assert(dhcp_offer_packet(p,300,0x12345678,mac,&offer)<0);
 assert(offer.server[0]==0&&offer.lease_seconds==0);
 memset(mac,0,6);assert(dhcp_discover_packet(1,mac,p,300)<0);
 puts("PASS: DHCP Discover broadcast/transaction/MAC, Offer fields/first DNS/lease, RFC 3396 reassembly, all truncations, mismatch, non-Offer and invalid server");
}
