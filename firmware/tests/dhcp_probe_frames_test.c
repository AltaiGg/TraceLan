#include "dhcp_probe_frames.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
static unsigned checksum(uint8_t *p){unsigned sum=0;for(unsigned i=0;i<20;i+=2)sum+=((unsigned)p[i]<<8)|p[i+1];while(sum>>16)sum=(sum&65535)+(sum>>16);return (~sum)&65535;}
int main(void){
 uint8_t mac[]={2,1,2,3,4,5},frame[400];struct dhcp_offer offer;
 assert(dhcp_discover_frame(123,mac,frame,341)<0);assert(dhcp_discover_frame(123,mac,frame,400)==342);assert(frame[14]==0x45&&frame[35]==68&&frame[37]==67);assert(checksum(frame+14)==0);
 frame[35]=67;frame[37]=68;frame[42]=2;frame[58]=192;frame[59]=168;frame[60]=1;frame[61]=20;
 const uint8_t options[]={53,1,2,54,4,192,168,1,1,255};memcpy(frame+282,options,sizeof(options));
 const uint8_t source[]={2,9,8,7,6,5};
 memcpy(frame+6,source,sizeof(source));
 assert(dhcp_offer_frame(frame,342,123,mac,&offer)==0&&offer.offered[3]==20);
 assert(memcmp(offer.source_mac,source,sizeof(source))==0);
 /* The Ethernet source stays at the same offset when an uplink adds tags. */
 uint8_t tagged[350];
 const uint8_t tags[]={0x88,0xa8,0,17,0x81,0,0,42};
 memcpy(tagged,frame,12);
 memcpy(tagged+12,tags,sizeof(tags));
 memcpy(tagged+12+sizeof(tags),frame+12,342-12);
 assert(dhcp_offer_frame(tagged,sizeof(tagged),123,mac,&offer)==0);
 assert(offer.offered[3]==20&&memcmp(offer.source_mac,source,sizeof(source))==0);
 for(size_t i=0;i<sizeof(tagged);i++)assert(dhcp_offer_frame(tagged,i,123,mac,&offer)<0);

 for(unsigned i=0;i<342;i++)assert(dhcp_offer_frame(frame,i,123,mac,&offer)<0);
 frame[22]^=1;assert(dhcp_offer_frame(frame,342,123,mac,&offer)<0);frame[22]^=1;
 frame[40]=1;assert(dhcp_offer_frame(frame,342,123,mac,&offer)<0);frame[40]=0;
 frame[35]=68;assert(dhcp_offer_frame(frame,342,123,mac,&offer)<0);
 puts("PASS: DHCP raw Ethernet/IP/UDP discover, IP checksum, Offer frame validation, every truncation, checksum corruption and wrong ports");
}
