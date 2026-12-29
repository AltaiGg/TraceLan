#include "cdp_parser.h"
#include <string.h>
#include <stdio.h>
static unsigned word(const uint8_t *p){return ((unsigned)p[0]<<8)|p[1];}
static int valid_checksum(const uint8_t *p,size_t n){
 uint32_t sum=0;while(n>=2){sum+=word(p);p+=2;n-=2;}
 if(n){unsigned last=*p;sum+=last<128?last:0xff00+last-1;}
 while(sum>>16){sum=(sum&65535)+(sum>>16);}return sum==65535;
}
static void display(char *out,size_t capacity,const uint8_t *p,size_t n,bool *truncated){
 static const char hex[]="0123456789ABCDEF";size_t used=0;
 for(size_t i=0;i<n;i++){unsigned byte=p[i];bool plain=byte>=32&&byte<=126&&byte!='\\';unsigned need=plain?1:4;if(used+need>=capacity){*truncated=true;break;}if(plain)out[used++]=byte;else{out[used++]='\\';out[used++]='x';out[used++]=hex[byte>>4];out[used++]=hex[byte&15];}}
 out[used]=0;
}
int cdp_parse(const uint8_t *p,size_t length,struct lldp_neighbor *out){
 memset(out,0,sizeof(*out));if(length<4||(p[0]!=1&&p[0]!=2)||!valid_checksum(p,length))return -1;
 out->protocol=2;out->ttl=p[1];unsigned seen=0;bool preferred_ipv4=false,preferred_ipv6=false;size_t pos=4;
 while(pos<length){
 if(length-pos<4)return -1;
 unsigned type=word(p+pos),size=word(p+pos+2);if(size<4||size>length-pos)return -1;
 const uint8_t *value=p+pos+4;unsigned n=size-4;pos+=size;
 if(type==1||type==3||type==4||type==5||type==6){if(seen&(1U<<type))return -1;seen|=1U<<type;}
 if(type==1||type==3){
 if(!n||n>255)return -1;
 if(type==1){out->chassis_type=7;out->chassis_length=n+1;out->chassis_id[0]=7;memcpy(out->chassis_id+1,value,n);display(out->chassis,sizeof(out->chassis),value,n,&out->truncated);display(out->name,sizeof(out->name),value,n,&out->truncated);}
 else{out->port_type=7;out->port_length=n+1;out->port_id[0]=7;memcpy(out->port_id+1,value,n);display(out->port,sizeof(out->port),value,n,&out->truncated);}
 }else if(type==2||type==22){
 if(n<4)return -1;
 uint32_t count=((uint32_t)word(value)<<16)|word(value+2);size_t offset=4;
 for(uint32_t i=0;i<count;i++){
 if(offset+2>n)return -1;
 unsigned protocol_type=value[offset++],protocol_length=value[offset++];
 if(!protocol_length||offset+protocol_length+2>n)return -1;
 bool ipv4=protocol_type==1&&protocol_length==1&&value[offset]==0xcc;
 static const uint8_t ipv6_snap[]={0xaa,0xaa,3,0,0,0,0x86,0xdd};
 bool ipv6=protocol_type==2&&protocol_length==sizeof(ipv6_snap)&&!memcmp(value+offset,ipv6_snap,sizeof(ipv6_snap));
 offset+=protocol_length;
 unsigned address_length=word(value+offset);offset+=2;if(!address_length||offset+address_length>n)return -1;
 if(ipv4){
     if(address_length!=4)return -1;
     if(!out->management_ipv4[0]||(type==22&&!preferred_ipv4)){
         snprintf(out->management_ipv4,sizeof(out->management_ipv4),"%u.%u.%u.%u",
                  value[offset],value[offset+1],value[offset+2],value[offset+3]);
         preferred_ipv4=type==22;
     }
 }
 if(ipv6){
     if(address_length!=16)return -1;
     if(!out->has_management_ipv6||(type==22&&!preferred_ipv6)){
         memcpy(out->management_ipv6,value+offset,16);
         out->has_management_ipv6=true;
         preferred_ipv6=type==22;
     }
 }
 offset+=address_length;
 }
 if(offset!=n)return -1;
 }else if(type==4){if(n!=4)return -1;out->capabilities=((uint32_t)word(value)<<16)|word(value+2);}
 else if(type==5)display(out->description,sizeof(out->description),value,n,&out->truncated);
 else if(type==6)display(out->port_description,sizeof(out->port_description),value,n,&out->truncated);
 }
 return (seen&(1U<<1))&&(seen&(1U<<3))?0:-1;
}
int cdp_parse_ethernet(const uint8_t *frame,size_t length,struct lldp_neighbor *out){
 if(length<14)return -1;
 static const uint8_t destination[]={1,0,0x0c,0xcc,0xcc,0xcc},snap[]={0xaa,0xaa,3,0,0,0x0c,0x20,0};
 if(memcmp(frame,destination,6))return 1;
 if((frame[6]&1)||!memcmp(frame+6,"\0\0\0\0\0\0",6))return -1;
 size_t pos=14;unsigned size=word(frame+12);
 for(unsigned tags=0;size==0x8100||size==0x88a8;tags++){if(tags>=2||pos+4>length)return -1;size=word(frame+pos+2);pos+=4;}
 if(size>1500||size<12||pos+size>length)return -1;
 if(memcmp(frame+pos,snap,8))return 1;
 return cdp_parse(frame+pos+8,size-8,out);
}
