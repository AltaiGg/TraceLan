#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "net_packets.h"
int main(void){
 uint8_t mac[6]={0x02,0x11,0x22,0x33,0x44,0x55},magic[102];assert(build_wol(mac,magic)==102);
 for(int i=0;i<6;i++)assert(magic[i]==255);for(int i=0;i<16;i++)assert(!memcmp(magic+6+i*6,mac,6));
 mac[0]=1;assert(build_wol(mac,magic)<0);memset(mac,0,6);assert(build_wol(mac,magic)<0);
 uint8_t nonce[8]={1,2,3,4,5,6,7,8},ntp[48]={0};ntp[0]=0x24;ntp[1]=2;memcpy(ntp+24,nonce,8);
 uint32_t seconds=2208988800UL+1700000000UL;ntp[40]=seconds>>24;ntp[41]=seconds>>16;ntp[42]=seconds>>8;ntp[43]=seconds;uint32_t actual=0;unsigned stratum=0;
 assert(ntp_reply(ntp,48,nonce,&actual,&stratum)==0&&actual==1700000000UL&&stratum==2);
 const uint32_t wire[]={2208988800U,UINT32_MAX,0,1,2208988799U};
 const uint32_t unix_time[]={0,2085978495U,2085978496U,2085978497U,UINT32_MAX};
 for(unsigned k=0;k<sizeof wire/sizeof wire[0];k++){
   for(unsigned j=0;j<4;j++)ntp[40+j]=(uint8_t)(wire[k]>>(24-8*j));
   ntp[47]=wire[k]==0?1:0;
   assert(!ntp_reply(ntp,sizeof ntp,nonce,&actual,&stratum));
   assert(actual==unix_time[k] && stratum==2);
 }
 memset(ntp+40,0,8);
 assert(ntp_reply(ntp,48,nonce,&actual,&stratum)<0 && actual==UINT32_MAX);
 ntp[43]=1;
 assert(ntp_reply(NULL,48,nonce,&actual,&stratum)<0);
 assert(ntp_reply(ntp,48,NULL,&actual,&stratum)<0);
 assert(ntp_reply(ntp,48,nonce,NULL,&stratum)<0);
 assert(ntp_reply(ntp,48,nonce,&actual,NULL)<0);
 puts("PASS: NTP epoch, 2036 rollover with fractional seconds, 2106 limit and missing timestamp");
 assert(ntp_reply(ntp,47,nonce,&actual,&stratum)<0);ntp[24]^=1;assert(ntp_reply(ntp,48,nonce,&actual,&stratum)<0);ntp[24]^=1;
 ntp[1]=0;assert(ntp_reply(ntp,48,nonce,&actual,&stratum)<0);ntp[1]=2;ntp[0]=0xe4;assert(ntp_reply(ntp,48,nonce,&actual,&stratum)<0);
 uint8_t ip[4]={192,168,99,1},query[96],answer[512];int n=dns_ptr_query(ip,0x1234,query,sizeof(query));assert(n>0);assert(query[0]==0x12&&query[1]==0x34);
 memcpy(answer,query,n);answer[2]=0x81;answer[3]=0x80;answer[7]=1;int pos=n;uint8_t rr[]={0xc0,0x0c,0,12,0,1,0,0,0,60,0,8,6,'r','o','u','t','e','r',0};memcpy(answer+pos,rr,sizeof(rr));pos+=sizeof(rr);char name[64];
 assert(dns_ptr_answer(answer,pos,0x1234,query,n,name,sizeof(name))==0&&!strcmp(name,"router"));
 assert(dns_ptr_answer(answer,pos,0x9999,query,n,name,sizeof(name))<0);
 assert(dns_ptr_answer(answer,pos-1,0x1234,query,n,name,sizeof(name))<0);
 answer[n+12]=0xc0;answer[n+13]=n+12;assert(dns_ptr_answer(answer,pos,0x1234,query,n,name,sizeof(name))<0);
 puts("PASS: WOL bytes/MAC validation, NTP nonce/stratum/sync/truncation, DNS PTR/compression bounds/cycles/ID");
}
