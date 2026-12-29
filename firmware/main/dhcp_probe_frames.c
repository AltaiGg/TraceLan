#include "dhcp_probe_frames.h"
#include <string.h>
static unsigned read16(const uint8_t *p){return ((unsigned)p[0]<<8)|p[1];}
static uint32_t sum(const uint8_t *p,size_t n,uint32_t value){while(n>=2){value+=read16(p);p+=2;n-=2;}if(n)value+=(unsigned)p[0]<<8;return value;}
static unsigned fold(uint32_t value){while(value>>16)value=(value&65535)+(value>>16);return value;}
int dhcp_discover_frame(uint32_t id,const uint8_t mac[6],uint8_t *out,size_t capacity){
 if(capacity<342)return -1;
 memset(out,0,342);memset(out,255,6);memcpy(out+6,mac,6);out[12]=8;
 uint8_t *ip=out+14;ip[0]=0x45;ip[2]=1;ip[3]=72;ip[8]=64;ip[9]=17;memset(ip+16,255,4);
 unsigned checksum=~fold(sum(ip,20,0))&65535;ip[10]=checksum>>8;ip[11]=checksum;
 uint8_t *udp=ip+20;udp[1]=68;udp[3]=67;udp[4]=1;udp[5]=52;
 if(dhcp_discover_packet(id,mac,udp+8,300)<0)return -1;
 return 342;
}
int dhcp_offer_frame(const uint8_t *frame,size_t length,uint32_t id,const uint8_t mac[6],struct dhcp_offer *out){
 if(length<14)return -1;
 size_t pos=14;unsigned type=read16(frame+12);
 for(unsigned tags=0;type==0x8100||type==0x88a8;tags++){if(tags>=2||pos+4>length)return -1;type=read16(frame+pos+2);pos+=4;}
 if(type!=0x0800||pos+20>length)return -1;
 const uint8_t *ip=frame+pos;unsigned header=(ip[0]&15)*4,total=read16(ip+2);
 if(ip[0]>>4!=4||header<20||pos+header>length||total<header+8||pos+total>length||ip[9]!=17||(read16(ip+6)&0xbfff)||fold(sum(ip,header,0))!=65535)return -1;
 const uint8_t *udp=ip+header;unsigned size=read16(udp+4);
 if(read16(udp)!=67||read16(udp+2)!=68||size<8||size!=total-header)return -1;
 if(read16(udp+6)&&fold(sum(udp,size,sum(ip+12,8,17+size)))!=65535)return -1;
 int result=dhcp_offer_packet(udp+8,size-8,id,mac,out);
 if(result==0)memcpy(out->source_mac,frame+6,sizeof(out->source_mac));
 return result;
}
