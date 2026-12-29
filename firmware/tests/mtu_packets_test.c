#include "mtu_packets.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned sum(const uint8_t *p,unsigned n){unsigned s=0;while(n>=2){s+=((unsigned)p[0]<<8)|p[1];p+=2;n-=2;}if(n)s+=(unsigned)p[0]<<8;while(s>>16)s=(s&65535)+(s>>16);return s;}
int main(void){uint8_t local[]={192,168,98,42},target[]={223,5,5,5},nonce[]={1,2,3,4,5,6,7,8},p[1500];
 for(unsigned size=36;size<=1500;size++){assert(mtu_probe_packet(local,target,size,123,7,nonce,p,sizeof(p))==(int)size);assert(p[6]==0x40&&p[7]==0);assert((((unsigned)p[2]<<8)|p[3])==size);assert(sum(p,20)==65535&&sum(p+20,size-20)==65535);assert(!memcmp(p+28,nonce,8));}
 struct mtu_reply reply;
 assert(mtu_probe_packet(target,local,1500,123,7,nonce,p,sizeof(p))==1500);p[20]=0;p[22]=p[23]=0;unsigned c=(~sum(p+20,1480))&65535;p[22]=c>>8;p[23]=c;
 assert(mtu_probe_response(p,1500,target,1500,123,7,nonce,&reply)==0&&reply.kind==1);
 assert(mtu_probe_response(p,1499,target,1500,123,7,nonce,&reply)<0);
 assert(mtu_probe_response(p,1500,target,1499,123,7,nonce,&reply)<0);
 p[100]^=1;p[22]=p[23]=0;c=(~sum(p+20,1480))&65535;p[22]=c>>8;p[23]=c;assert(mtu_probe_response(p,1500,target,1500,123,7,nonce,&reply)==1);
 uint8_t error[56],original[1500];
 assert(mtu_probe_packet(local,target,1500,123,7,nonce,original,sizeof(original))==1500);
 assert(mtu_probe_packet(target,local,56,123,7,nonce,error,sizeof(error))==56);
 memset(error+20,0,36);error[20]=3;error[21]=4;error[26]=1400>>8;error[27]=1400&255;memcpy(error+28,original,28);
 c=(~sum(error+20,36))&65535;error[22]=c>>8;error[23]=c;
 assert(mtu_probe_response(error,56,target,1500,123,7,nonce,&reply)==0&&reply.kind==2&&reply.advertised_mtu==1400);
 for(unsigned n=0;n<56;n++)assert(mtu_probe_response(error,n,target,1500,123,7,nonce,&reply)<0);
 assert(mtu_probe_response(error,56,target,1500,123,8,nonce,&reply)==1);
 error[21]=1;error[22]=error[23]=0;c=(~sum(error+20,36))&65535;error[22]=c>>8;error[23]=c;
 assert(mtu_probe_response(error,56,target,1500,123,7,nonce,&reply)==0&&reply.kind==3&&reply.code==1);
 error[20]=11;error[21]=0;error[22]=error[23]=0;c=(~sum(error+20,36))&65535;error[22]=c>>8;error[23]=c;
 assert(mtu_probe_response(error,56,target,1500,123,7,nonce,&reply)==0&&reply.kind==4);
 assert(mtu_probe_packet(local,target,35,123,7,nonce,p,sizeof(p))<0);assert(mtu_probe_packet(local,target,1501,123,7,nonce,p,sizeof(p))<0);assert(mtu_probe_packet(local,target,1500,123,7,nonce,p,1499)<0);
 puts("PASS: every IPv4 size 36..1500, DF flag, total lengths, odd/even IP/ICMP checksums, nonce and capacity bounds");}
