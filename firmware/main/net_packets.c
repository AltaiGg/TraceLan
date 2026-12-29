#include "net_packets.h"
#include <stdio.h>
#include <stdbool.h>
#include <string.h>
static uint16_t u16(const uint8_t *p){return ((uint16_t)p[0]<<8)|p[1];}
int build_wol(const uint8_t mac[6],uint8_t output[102]){
 if(mac[0]&1)return -1;
 unsigned sum=0;for(unsigned i=0;i<6;i++)sum|=mac[i];if(!sum)return -1;
 memset(output,255,6);for(unsigned i=0;i<16;i++)memcpy(output+6+i*6,mac,6);return 102;
}
int ntp_reply(const uint8_t *p,size_t length,const uint8_t nonce[8],uint32_t *seconds,unsigned *stratum){
 if(!p||!nonce||!seconds||!stratum||length<48||(p[0]&7)!=4||(((p[0]>>3)&7)<3||((p[0]>>3)&7)>4)||(p[0]>>6)==3||p[1]==0||p[1]>15||memcmp(p+24,nonce,8))return -1;
 uint32_t stamp=((uint32_t)p[40]<<24)|((uint32_t)p[41]<<16)|((uint32_t)p[42]<<8)|p[43];
 // Zero in all 64 bits means no transmit timestamp. The seconds word
 // alone can legitimately be zero at the 2036 NTP era boundary.
 if(!stamp && !(p[44]|p[45]|p[46]|p[47]))return -1;
 // The wire API represents Unix seconds from 1970 through early 2106.
 *seconds=stamp>=2208988800U ? stamp-2208988800U : stamp+2085978496U;
 *stratum=p[1];
 return 0;
}
int dns_ptr_query(const uint8_t ip[4],uint16_t id,uint8_t *out,size_t capacity){
 char name[64];snprintf(name,sizeof(name),"%u.%u.%u.%u.in-addr.arpa",ip[3],ip[2],ip[1],ip[0]);
 if(capacity<strlen(name)+18){return -1;}
 memset(out,0,capacity);out[0]=id>>8;out[1]=id;out[2]=1;out[5]=1;
 size_t n=12;char *part=name;
 while(*part){char *dot=strchr(part,'.');size_t len=dot?(size_t)(dot-part):strlen(part);out[n++]=len;memcpy(out+n,part,len);n+=len;if(!dot)break;part=dot+1;}
 out[n++]=0;out[n++]=0;out[n++]=12;out[n++]=0;out[n++]=1;return n;
}
static int name_decode_mode(const uint8_t *p,size_t length,size_t start,char *out,size_t capacity,size_t *consumed,bool host){
 size_t pos=start,written=0,used=0,expanded=0;int jumped=0;
 for(unsigned hop=0;hop<128;hop++){
 if(pos>=length){return -1;}
 unsigned label=p[pos++];if(!jumped)used++;
 if(!label){if(out){if(written>=capacity)return -1;out[written]=0;}*consumed=used;return 0;}
 if((label&0xc0)==0xc0){if(pos>=length){return -1;}
 unsigned dest=((label&63)<<8)|p[pos];if(!jumped)used++;if(dest>=length)return -1;pos=dest;jumped=1;continue;}
 if(label>63||pos+label>length)return -1;
 if(host){expanded+=label+(expanded?1:0);if(expanded>253)return -1;for(unsigned i=0;i<label;i++){uint8_t c=p[pos+i];if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_'))return -1;}}
 if(out){if(written+label+(written?1:0)>=capacity)return -1;if(written)out[written++]='.';for(unsigned i=0;i<label;i++){if(p[pos+i]<33||p[pos+i]>126)return -1;out[written++]=p[pos+i];}}
 if(!jumped){used+=label;}
 pos+=label;
 }return -1;
}
static int name_decode(const uint8_t *p,size_t length,size_t start,char *out,size_t capacity,size_t *used){return name_decode_mode(p,length,start,out,capacity,used,false);}
int dns_ptr_answer(const uint8_t *p,size_t length,uint16_t id,const uint8_t *query,size_t qlen,char *out,size_t capacity){
 if(length<12||qlen<17||u16(p)!=id||(p[2]&0x80)==0||(p[2]&0x78)||p[2]&2||u16(p+4)!=1)return -1;
 if(p[3]&15)return (p[3]&15)==3?1:-1;
 size_t used=0;if(name_decode(p,length,12,NULL,0,&used))return -1;
 if(12+used+4>length||used+4!=qlen-12||memcmp(p+12,query+12,used+4))return -1;
 size_t pos=12+used+4;
 for(unsigned answer=0;answer<u16(p+6);answer++){
 if(name_decode(p,length,pos,NULL,0,&used)){return -1;}
 pos+=used;if(pos+10>length)return -1;
 unsigned type=u16(p+pos),klass=u16(p+pos+2),rlen=u16(p+pos+8);pos+=10;if(pos+rlen>length)return -1;
 if(type==12&&klass==1){if(name_decode(p,length,pos,out,capacity,&used)||used>rlen)return -1;return 0;}
 pos+=rlen;
 }return 1;
}
/* RFC 1002 NBSTAT, unicast wildcard query. */
int nbns_status_query(uint16_t id,uint8_t *out,size_t capacity){
 if(capacity<50)return -1;
 memset(out,0,50);out[0]=id>>8;out[1]=id;out[5]=1;out[12]=32;
 for(unsigned i=0;i<16;i++){unsigned byte=i==0?'*':0;out[13+i*2]='A'+(byte>>4);out[14+i*2]='A'+(byte&15);}
 out[47]=0x21;out[49]=1;return 50;
}
int nbns_status_answer(const uint8_t *p,size_t length,uint16_t id,char *out,size_t capacity){
 if(!capacity)return -1;
 out[0]=0;
 if(length<12||u16(p)!=id||(p[2]&0x80)==0||(p[2]&0x7b)||(p[3]&15)||u16(p+4)>1||u16(p+6)!=1||u16(p+8)||u16(p+10))return -1;
 size_t used=0,pos=12;
 if(u16(p+4)){
 if(name_decode(p,length,pos,NULL,0,&used))return -1;
 pos+=used;if(pos+4>length||u16(p+pos)!=0x21||u16(p+pos+2)!=1)return -1;pos+=4;
 }
 if(name_decode(p,length,pos,NULL,0,&used))return -1;
 pos+=used;if(pos+10>length||u16(p+pos)!=0x21||u16(p+pos+2)!=1)return -1;
 size_t rlen=u16(p+pos+8);pos+=10;
 if(pos+rlen>length||rlen<47)return -1;
 unsigned count=p[pos++];if(1+18U*count+46>rlen)return -1;
 const uint8_t *selected=NULL;
 for(unsigned i=0;i<count;i++){
 const uint8_t *name=p+pos+i*18;uint16_t flags=u16(name+16);
 if((flags&0x8000)||!(flags&0x0400)||(flags&0x1800))continue;
 if(name[15]==0){selected=name;break;}
 if(name[15]==0x20&&!selected)selected=name;
 }
 if(!selected)return 1;
 size_t size=15;while(size&&(selected[size-1]==' '||!selected[size-1]))size--;
 if(!size)return 1;
 size_t n=0;static const char hex[]="0123456789ABCDEF";
 for(size_t i=0;i<size;i++){
 unsigned byte=selected[i];bool plain=byte>=33&&byte<=126&&byte!='\\';
 size_t need=plain?1:4;if(n+need>=capacity){out[0]=0;return -1;}
 if(plain)out[n++]=byte;else{out[n++]='\\';out[n++]='x';out[n++]=hex[byte>>4];out[n++]=hex[byte&15];}
 }
 out[n]=0;return 0;
}

int dns_a_query(const char *name,uint16_t id,uint8_t *out,size_t capacity){
 if(!name||!out||capacity<18)return -1;
 size_t length=strlen(name);if(!length||length>253||capacity<length+18)return -1;
 memset(out,0,12);out[0]=id>>8;out[1]=id;out[2]=1;out[5]=1;size_t used=12,start=0;
 for(size_t i=0;i<=length;i++){
  if(i<length&&name[i]!='.'){unsigned c=(unsigned char)name[i];if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_'))return -1;continue;}
  size_t label=i-start;if(!label||label>63)return -1;out[used++]=label;memcpy(out+used,name+start,label);used+=label;start=i+1;
 }
 out[used++]=0;out[used++]=0;out[used++]=1;out[used++]=0;out[used++]=1;return used;
}
static bool same_dns_name(const char *a,const char *b){
 while(*a&&*b){unsigned x=(unsigned char)*a++,y=(unsigned char)*b++;if(x>='A'&&x<='Z')x+=32;if(y>='A'&&y<='Z')y+=32;if(x!=y)return false;}
 return *a==*b;
}
int dns_a_answer(const uint8_t *p,size_t length,uint16_t id,const uint8_t *query,size_t qlen,uint8_t address[4]){
 if(!p||!query||!address||length<12||qlen<17||u16(p)!=id||u16(query)!=id||!(p[2]&0x80)||(p[2]&0x78)||u16(p+4)!=1)return -1;
 char expected[254],actual[254],canonical[254];size_t used=0,q_used=0;
 if(name_decode_mode(query,qlen,12,expected,sizeof(expected),&q_used,true)||12+q_used+4!=qlen||u16(query+12+q_used)!=1||u16(query+14+q_used)!=1)return -1;
 if(name_decode_mode(p,length,12,actual,sizeof(actual),&used,true)||12+used+4>length||!same_dns_name(expected,actual)||u16(p+12+used)!=1||u16(p+14+used)!=1)return -1;
 if(p[2]&2)return -3;
 unsigned answers=u16(p+6),total=answers+u16(p+8)+u16(p+10);if(total>64)return -1;
 size_t first=12+used+4,pos=first;
 /* Validate all declared records before using any answer, including ignored sections. */
 for(unsigned i=0;i<total;i++){
  if(name_decode_mode(p,length,pos,NULL,0,&used,true)){return -1;}pos+=used;if(pos+10>length)return -1;
  unsigned type=u16(p+pos),klass=u16(p+pos+2),rlen=u16(p+pos+8);pos+=10;if(pos+rlen>length)return -1;
  if(klass==1&&type==1&&rlen!=4)return -1;
  if(klass==1&&type==5){if(name_decode_mode(p,length,pos,actual,sizeof(actual),&used,true)||used!=rlen||!actual[0])return -1;}
  pos+=rlen;
 }
 if(pos!=length)return -1;
 if((p[3]&15)!=0)return (p[3]&15)==3?1:-2;
 for(unsigned chain=0;chain<8;chain++){
  pos=first;bool found_alias=false,found_address=false;uint8_t candidate[4]={0};
  for(unsigned i=0;i<answers;i++){
   if(name_decode_mode(p,length,pos,actual,sizeof(actual),&used,true)){return -1;}pos+=used;
   unsigned type=u16(p+pos),klass=u16(p+pos+2),rlen=u16(p+pos+8);pos+=10;
   if(klass==1&&same_dns_name(expected,actual)){
    if(type==1){if(!found_address)memcpy(candidate,p+pos,4);found_address=true;}
    if(type==5){if(found_alias)return -1;if(name_decode_mode(p,length,pos,canonical,sizeof(canonical),&used,true)||used!=rlen)return -1;found_alias=true;}
   }
   pos+=rlen;
  }
  if(found_alias&&found_address)return -1;
  if(found_address){memcpy(address,candidate,4);return 0;}
  if(!found_alias)return 1;
  if(same_dns_name(expected,canonical))return -1;
  memcpy(expected,canonical,strlen(canonical)+1);
 }
 return -1;
}
