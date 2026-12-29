#include "net_packets.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void){
 uint8_t query[50],reply[160]={0};char name[80];
 assert(nbns_status_query(0x1234,query,49)<0);
 assert(nbns_status_query(0x1234,query,50)==50);
 assert(query[0]==0x12&&query[1]==0x34&&query[12]==32&&query[13]=='C'&&query[14]=='K'&&query[47]==33&&query[49]==1);
 for(unsigned i=15;i<45;i++)assert(query[i]=='A');
 reply[0]=0x12;reply[1]=0x34;reply[2]=0x84;reply[7]=1;
 memcpy(reply+12,query+12,34);reply[47]=33;reply[49]=1;
 reply[55]=83;reply[56]=2;
 memset(reply+57,' ',16);memcpy(reply+57,"WORKGROUP",9);reply[72]=0;reply[73]=0x84;
 memset(reply+75,' ',16);memcpy(reply+75,"FILESERVER",10);reply[90]=0;reply[91]=4;
 assert(nbns_status_answer(reply,139,0x1234,name,sizeof(name))==0&&!strcmp(name,"FILESERVER"));
 for(unsigned i=0;i<139;i++)assert(nbns_status_answer(reply,i,0x1234,name,sizeof(name))<0);
 assert(nbns_status_answer(reply,139,0x1235,name,sizeof(name))<0);
 assert(nbns_status_answer(reply,139,0x1234,name,5)<0&&name[0]==0);
 reply[91]=0x84;assert(nbns_status_answer(reply,139,0x1234,name,sizeof(name))==1);
 reply[91]=4;reply[90]=0x20;assert(nbns_status_answer(reply,139,0x1234,name,sizeof(name))==0);
 reply[75]=0x80;assert(nbns_status_answer(reply,139,0x1234,name,sizeof(name))==0&&!strncmp(name,"\\x80",4));
 reply[91]=0x14;assert(nbns_status_answer(reply,139,0x1234,name,sizeof(name))==1);
 reply[56]=255;assert(nbns_status_answer(reply,139,0x1234,name,sizeof(name))<0);reply[56]=2;
 reply[12]=0xc0;reply[13]=12;assert(nbns_status_answer(reply,139,0x1234,name,sizeof(name))<0);
 puts("PASS: NBSTAT wildcard encoding, group/unique/active/conflict selection, server fallback, binary name escaping, ID/length/count/compression and output bounds");
}
