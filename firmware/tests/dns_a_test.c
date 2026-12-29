#include "net_packets.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static int rr(uint8_t *p,unsigned pointer,unsigned type,const uint8_t *data,unsigned n){uint8_t header[]={0xc0,pointer,0,type,0,1,0,0,0,60,n>>8,n};memcpy(p,header,12);memcpy(p+12,data,n);return 12+n;}
int main(void){uint8_t q[300],p[600],ip[4]={0},addr[4]={1,2,3,4};int n=dns_a_query("www.baidu.com",0x1234,q,sizeof(q));assert(n>0);assert(dns_a_query("a..b",1,q,sizeof(q))<0);assert(dns_a_query("a/b",1,q,sizeof(q))<0);assert(dns_a_query("a.",1,q,sizeof(q))<0);n=dns_a_query("www.baidu.com",0x1234,q,sizeof(q));
 memcpy(p,q,n);p[2]=0x81;p[3]=0x80;p[7]=1;int size=n+rr(p+n,12,1,addr,4);assert(!dns_a_answer(p,size,0x1234,q,n,ip)&&!memcmp(ip,addr,4));
 for(int cut=0;cut<size;cut++)assert(dns_a_answer(p,cut,0x1234,q,n,ip)!=0);
 assert(dns_a_answer(p,size,0x9999,q,n,ip)==-1);p[13]='x';assert(dns_a_answer(p,size,0x1234,q,n,ip)==-1);p[13]='w';p[2]|=2;assert(dns_a_answer(p,size,0x1234,q,n,ip)==-3);p[2]&=~2;p[3]=0x83;assert(dns_a_answer(p,size,0x1234,q,n,ip)==1);p[3]=0x82;assert(dns_a_answer(p,size,0x1234,q,n,ip)==-2);p[3]=0x80;
 p[n+1]=n;assert(dns_a_answer(p,size,0x1234,q,n,ip)==-1);p[n+1]=12;
 /* CNAME followed by canonical A; question and CNAME targets must both match. */
 uint8_t alias[]={4,'e','d','g','e',3,'c','o','m',0};p[7]=2;int cname=n+rr(p+n,12,5,alias,sizeof(alias));size=cname+rr(p+cname,n+12,1,addr,4);assert(!dns_a_answer(p,size,0x1234,q,n,ip));
 p[cname+1]=12;assert(dns_a_answer(p,size,0x1234,q,n,ip)!=0);p[cname+1]=n+12;
 for(int cut=0;cut<size;cut++)assert(dns_a_answer(p,cut,0x1234,q,n,ip)!=0);
 /* A literal dot within one label cannot impersonate several DNS labels. */
 uint8_t spoof[]={13,'w','w','w','.','b','a','i','d','u','.','c','o','m',0};memcpy(p,q,n);p[2]=0x81;p[3]=0x80;p[7]=1;memcpy(p+n,spoof,sizeof(spoof));uint8_t tail[]={0,1,0,1,0,0,0,1,0,4,1,2,3,4};memcpy(p+n+sizeof(spoof),tail,sizeof(tail));assert(dns_a_answer(p,n+sizeof(spoof)+sizeof(tail),0x1234,q,n,ip)==-1);
 puts("PASS: production DNS A: question/ID/type match, CNAME target chain, truncation, TCP-required, NXDOMAIN/server error, compression cycle and label ambiguity");}
