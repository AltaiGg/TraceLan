#include "mtu_packets.h"
#include <string.h>
static unsigned checksum(const uint8_t *p,size_t n){unsigned sum=0;while(n>=2){sum+=((unsigned)p[0]<<8)|p[1];p+=2;n-=2;}if(n)sum+=(unsigned)p[0]<<8;while(sum>>16)sum=(sum&65535)+(sum>>16);return (~sum)&65535;}
int mtu_probe_packet(const uint8_t local[4],const uint8_t target[4],unsigned size,uint16_t id,uint16_t sequence,const uint8_t nonce[8],uint8_t *out,size_t capacity){
 if(size<36||size>1500||capacity<size||!local[0]||local[0]==127||local[0]>=224||!target[0]||target[0]==127||target[0]>=224)return -1;
 memset(out,0,size);out[0]=0x45;out[2]=size>>8;out[3]=size;out[4]=sequence>>8;out[5]=sequence;out[6]=0x40;out[8]=64;out[9]=1;memcpy(out+12,local,4);memcpy(out+16,target,4);
 uint8_t *icmp=out+20;icmp[0]=8;icmp[4]=id>>8;icmp[5]=id;icmp[6]=sequence>>8;icmp[7]=sequence;memcpy(icmp+8,nonce,8);
 for(unsigned i=36;i<size;i++)out[i]=(uint8_t)(i^sequence);
 unsigned sum=checksum(icmp,size-20);icmp[2]=sum>>8;icmp[3]=sum;sum=checksum(out,20);out[10]=sum>>8;out[11]=sum;return size;
}
#include "trace_packets.h"
static unsigned read16(const uint8_t *p){return ((unsigned)p[0]<<8)|p[1];}
int mtu_probe_response(const uint8_t *p,size_t length,const uint8_t target[4],unsigned probe_size,uint16_t id,uint16_t sequence,const uint8_t nonce[8],struct mtu_reply *out){
 memset(out,0,sizeof(*out));if(probe_size<36||probe_size>1500||length<20)return -1;
 unsigned header=(p[0]&15)*4,total=read16(p+2);
 if(p[0]>>4!=4||header<20||header>length||total>length||total<header+8||p[9]!=1||(read16(p+6)&0xbfff)||checksum(p,header))return -1;
 const uint8_t *icmp=p+header;unsigned size=total-header;if(checksum(icmp,size))return -1;
 if(icmp[0]==0){
 if(icmp[1]||size!=probe_size-20)return -1;
 if(memcmp(p+12,target,4)||read16(icmp+4)!=id||read16(icmp+6)!=sequence||memcmp(icmp+8,nonce,8))return 1;
 for(unsigned i=36;i<probe_size;i++)if(icmp[i-20]!=(uint8_t)(i^sequence))return 1;
 out->kind=1;memcpy(out->source,p+12,4);return 0;
 }
 struct trace_reply reply;int rc=trace_response(p,length,target,id,sequence,nonce,&reply);if(rc)return rc;
 out->code=reply.code;memcpy(out->source,reply.source,4);
 if(reply.kind==2)out->kind=4;
 else if(reply.kind==3){out->kind=reply.code==4?2:3;if(reply.code==4)out->advertised_mtu=read16(icmp+6);}
 else return 1;
 return 0;
}
