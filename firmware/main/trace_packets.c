#include "trace_packets.h"
#include <string.h>
static unsigned read16(const uint8_t *p){return ((unsigned)p[0]<<8)|p[1];}
static unsigned checksum(const uint8_t *p,size_t n){unsigned sum=0;while(n>=2){sum+=read16(p);p+=2;n-=2;}if(n)sum+=(unsigned)p[0]<<8;while(sum>>16)sum=(sum&65535)+(sum>>16);return (~sum)&65535;}
int trace_echo(uint16_t id,uint16_t sequence,const uint8_t nonce[8],uint8_t out[16]){
 memset(out,0,16);out[0]=8;out[4]=id>>8;out[5]=id;out[6]=sequence>>8;out[7]=sequence;memcpy(out+8,nonce,8);unsigned sum=checksum(out,16);out[2]=sum>>8;out[3]=sum;return 16;
}
int trace_response(const uint8_t *p,size_t length,const uint8_t target[4],uint16_t id,uint16_t sequence,const uint8_t nonce[8],struct trace_reply *out){
 memset(out,0,sizeof(*out));if(length<20)return -1;
 unsigned header=(p[0]&15)*4,total=read16(p+2);
 if(p[0]>>4!=4||header<20||header>length||total>length||total<header+8||p[9]!=1||(read16(p+6)&0xbfff)||checksum(p,header))return -1;
 const uint8_t *icmp=p+header;unsigned size=total-header;if(checksum(icmp,size))return -1;
 if(icmp[0]==0){
 if(icmp[1]||size!=16)return -1;
 if(memcmp(p+12,target,4)||read16(icmp+4)!=id||read16(icmp+6)!=sequence||memcmp(icmp+8,nonce,8))return 1;
 out->kind=1;
 }else if((icmp[0]==11&&icmp[1]==0)||icmp[0]==3){
 if(size<8+20+8)return -1;
 const uint8_t *inner=icmp+8;unsigned inner_header=(inner[0]&15)*4;
 if(inner[0]>>4!=4||inner_header<20||inner_header+8>size-8||inner[9]!=1||checksum(inner,inner_header))return -1;
 const uint8_t *echo=inner+inner_header;
 if(memcmp(inner+16,target,4)||echo[0]!=8||echo[1]||read16(echo+4)!=id||read16(echo+6)!=sequence)return 1;
 out->kind=icmp[0]==11?2:3;out->code=icmp[1];
 }else return 1;
 memcpy(out->source,p+12,4);return 0;
}
