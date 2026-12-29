#include "trace_packets.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static void checksum(uint8_t *p,unsigned n,unsigned offset){p[offset]=p[offset+1]=0;unsigned sum=0;for(unsigned i=0;i<n;i+=2)sum+=((unsigned)p[i]<<8)|(i+1<n?p[i+1]:0);while(sum>>16)sum=(sum&65535)+(sum>>16);sum=(~sum)&65535;p[offset]=sum>>8;p[offset+1]=sum;}
static void ip(uint8_t *p,unsigned size,const uint8_t source[4],const uint8_t dest[4]){memset(p,0,20);p[0]=0x45;p[2]=size>>8;p[3]=size;p[8]=64;p[9]=1;memcpy(p+12,source,4);memcpy(p+16,dest,4);checksum(p,20,10);}
int main(void){
 uint8_t target[]={223,5,5,5},local[]={192,168,98,42},router[]={192,168,99,1},nonce[]={1,2,3,4,5,6,7,8},packet[80]={0};struct trace_reply reply;
 ip(packet,36,target,local);trace_echo(123,4,nonce,packet+20);packet[20]=0;checksum(packet+20,16,2);
 assert(trace_response(packet,36,target,123,4,nonce,&reply)==0&&reply.kind==1);
 for(unsigned i=0;i<36;i++)assert(trace_response(packet,i,target,123,4,nonce,&reply)<0);
 assert(trace_response(packet,36,target,123,5,nonce,&reply)==1);
 ip(packet,56,router,local);memset(packet+20,0,36);packet[20]=11;ip(packet+28,36,local,target);uint8_t echo[16];trace_echo(123,4,nonce,echo);memcpy(packet+48,echo,8);checksum(packet+20,36,2);
 assert(trace_response(packet,56,target,123,4,nonce,&reply)==0&&reply.kind==2&&reply.source[2]==99);
 packet[20]=3;packet[21]=1;checksum(packet+20,36,2);assert(trace_response(packet,56,target,123,4,nonce,&reply)==0&&reply.kind==3&&reply.code==1);
 packet[55]^=1;assert(trace_response(packet,56,target,123,4,nonce,&reply)<0);
 puts("PASS: ICMP echo/nonce, all truncations, sequence mismatch, quoted TTL exceeded/unreachable and checksum corruption");
}
