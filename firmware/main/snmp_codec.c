#include "snmp_codec.h"
#include <string.h>
#include <stdio.h>
#include <inttypes.h>
#include <stdlib.h>
#include <limits.h>
static int arcs(const char *text,uint32_t *out,unsigned *count){
 if(!text||!*text){return -1;}unsigned n=0;
 while(*text){if(n>=32||*text<'0'||*text>'9'){return -1;}uint64_t value=0;while(*text>='0'&&*text<='9'){value=value*10+(*text++-'0');if(value>UINT32_MAX){return -1;}}out[n++]=value;if(!*text)break;if(*text++!='.'||!*text){return -1;}}
 if(n<2||out[0]>2||(out[0]<2&&out[1]>39)){return -1;}*count=n;return 0;
}
static int base128(uint64_t value,uint8_t *out,size_t capacity){uint8_t scratch[10];unsigned n=0;do{scratch[n++]=value&127;value>>=7;}while(value);if(n>capacity){return -1;}for(unsigned i=0;i<n;i++)out[i]=scratch[n-i-1]|(i+1<n?128:0);return n;}
int snmp_oid_encode(const char *text,uint8_t *out,size_t capacity){
 uint32_t values[32];unsigned count;if(arcs(text,values,&count)){return -1;}size_t used=0;
 for(unsigned i=1;i<count;i++){uint64_t v=i==1?(uint64_t)values[0]*40+values[1]:values[i];int n=base128(v,out+used,capacity-used);if(n<0){return -1;}used+=n;}return used;
}
int snmp_oid_decode(const uint8_t *bytes,size_t length,char *out,size_t capacity){
 if(!length||!capacity){return -1;}size_t used=0,pos=0;unsigned count=0;
 while(pos<length){uint64_t value=0;unsigned groups=0;uint8_t b;
 do{if(pos>=length||groups++>=5){return -1;}b=bytes[pos++];value=(value<<7)|(b&127);}while(b&128);
 if(value>(count?UINT32_MAX:(uint64_t)UINT32_MAX+80)){return -1;}
 int n=count?snprintf(out+used,capacity-used,".%" PRIu64,value):snprintf(out+used,capacity-used,"%u.%" PRIu64,value<40?0:value<80?1:2,value<40?value:value<80?value-40:value-80);
 if(n<0||(size_t)n>=capacity-used){return -1;}used+=n;if(++count>31){return -1;}
 }return used;
}
int snmp_oid_compare(const char *a,const char *b){uint32_t x[32],y[32];unsigned nx,ny;if(arcs(a,x,&nx)||arcs(b,y,&ny))return -2;for(unsigned i=0;i<nx&&i<ny;i++)if(x[i]!=y[i])return x[i]>y[i]?1:-1;return nx==ny?0:nx>ny?1:-1;}
bool snmp_oid_within(const char *root,const char *value){uint32_t a[32],b[32];unsigned na,nb;if(arcs(root,a,&na)||arcs(value,b,&nb)||nb<na)return false;for(unsigned i=0;i<na;i++)if(a[i]!=b[i])return false;return true;}
static int wrap(uint8_t tag,const uint8_t *value,size_t length,uint8_t *out,size_t capacity){size_t header=length<128?2:length<256?3:4;if(length>65535||header+length>capacity){return -1;}out[0]=tag;if(header==2)out[1]=length;else if(header==3){out[1]=0x81;out[2]=length;}else{out[1]=0x82;out[2]=length>>8;out[3]=length;}memcpy(out+header,value,length);return header+length;}
int snmp_request(uint8_t *out,size_t capacity,uint32_t id,const char *community,const char *oid,bool next){
 if(!community||strlen(community)>64||id>INT32_MAX){return -1;}
 uint8_t a[512],b[512],c[512],encoded[160];int n=snmp_oid_encode(oid,encoded,sizeof(encoded));if(n<0){return -1;}
 int used=wrap(6,encoded,n,a,sizeof(a));if(used<0){return -1;}a[used++]=5;a[used++]=0;
 n=wrap(0x30,a,used,b,sizeof(b));if(n<0){return -1;}used=wrap(0x30,b,n,c,sizeof(c));if(used<0){return -1;}
 uint8_t header[12]={2,4,id>>24,id>>16,id>>8,id,2,1,0,2,1,0};memcpy(a,header,12);memcpy(a+12,c,used);
 n=wrap(next?0xa1:0xa0,a,12+used,b,sizeof(b));if(n<0){return -1;}
 a[0]=2;a[1]=1;a[2]=1;used=wrap(4,(const uint8_t*)community,strlen(community),a+3,sizeof(a)-3);if(used<0){return -1;}used+=3;if((size_t)used+n>sizeof(a)){return -1;}memcpy(a+used,b,n);return wrap(0x30,a,used+n,out,capacity);
}
struct tlv {uint8_t tag;const uint8_t *body;size_t length;};
static int take(const uint8_t **cursor,const uint8_t *end,struct tlv *value){
 const uint8_t *p=*cursor;if(end-p<2){return -1;}value->tag=*p++;unsigned first=*p++;size_t n=first;
 if(first&128){unsigned size=first&127;if(!size||size>2||(size_t)(end-p)<size){return -1;}n=0;while(size--)n=(n<<8)|*p++;}
 if(n>(size_t)(end-p)){return -1;}value->body=p;value->length=n;*cursor=p+n;return 0;
}
static int integer(const struct tlv *v,int64_t *value){if(v->tag!=2||!v->length||v->length>8){return -1;}uint64_t n=(v->body[0]&128)?UINT64_MAX:0;for(unsigned i=0;i<v->length;i++)n=(n<<8)|v->body[i];*value=(int64_t)n;return 0;}
int snmp_response(const uint8_t *packet,size_t length,uint32_t id,const char *community,struct snmp_value *value){
 memset(value,0,sizeof(*value));const uint8_t *p=packet,*end=packet+length;struct tlv outer,v,seq;
 if(take(&p,end,&outer)||outer.tag!=0x30||p!=end){return -1;}p=outer.body;end=p+outer.length;int64_t number;
 if(take(&p,end,&v)||integer(&v,&number)||number!=1){return -1;}
 if(take(&p,end,&v)||v.tag!=4||v.length!=strlen(community)||memcmp(v.body,community,v.length)){return -1;}
 if(take(&p,end,&seq)||seq.tag!=0xa2||p!=end){return -1;}p=seq.body;end=p+seq.length;
 if(take(&p,end,&v)||integer(&v,&number)||number!=id){return -1;}
 if(take(&p,end,&v)||integer(&v,&number)||number<0||number>18){return -1;}value->agent_error=number;
 if(take(&p,end,&v)||integer(&v,&number)||number<0){return -1;}
 if(value->agent_error)return 1;
 if(take(&p,end,&seq)||seq.tag!=0x30||p!=end){return -1;}p=seq.body;end=p+seq.length;
 if(take(&p,end,&seq)||seq.tag!=0x30||p!=end){return -1;}p=seq.body;end=p+seq.length;
 if(take(&p,end,&v)||v.tag!=6||snmp_oid_decode(v.body,v.length,value->oid,sizeof(value->oid))<0){return -1;}
 if(take(&p,end,&v)||p!=end){return -1;}value->type=v.tag;
 if(v.tag>=0x80&&v.tag<=0x82){if(v.length){return -1;}snprintf(value->value,sizeof(value->value),"%s",v.tag==0x80?"noSuchObject":v.tag==0x81?"noSuchInstance":"endOfMibView");return 2;}
 if(v.tag==2){if(integer(&v,&number)){return -1;}snprintf(value->value,sizeof(value->value),"%" PRId64,number);}
 else if(v.tag==6){if(snmp_oid_decode(v.body,v.length,value->value,sizeof(value->value))<0){return -1;}}
 else if(v.tag==0x40){if(v.length!=4){return -1;}snprintf(value->value,sizeof(value->value),"%u.%u.%u.%u",v.body[0],v.body[1],v.body[2],v.body[3]);}
 else if(v.tag==0x41||v.tag==0x42||v.tag==0x43||v.tag==0x46){
  size_t width=v.tag==0x46?sizeof(uint64_t):sizeof(uint32_t);
  if(!v.length||v.length>width+1||(v.body[0]&128))return -1;
  if(v.length>1&&v.body[0]==0&&!(v.body[1]&128))return -1;
  size_t start=v.body[0]==0?1:0;
  if(v.length-start>width)return -1;
  uint64_t n=0;
  for(size_t i=start;i<v.length;i++)n=(n<<8)|v.body[i];
  snprintf(value->value,sizeof(value->value),"%" PRIu64,n);
 }
 else{value->hex=true;size_t n=v.length;if(n>(sizeof(value->value)-1)/2){n=(sizeof(value->value)-1)/2;value->truncated=true;}for(size_t i=0;i<n;i++)snprintf(value->value+i*2,3,"%02x",v.body[i]);}
 return 0;
}
