#include "lldp_parser.h"
#include <string.h>
#include <stdio.h>
static void text(char *out,size_t capacity,const uint8_t *data,size_t length,bool *truncated){
 static const char hex[]="0123456789ABCDEF";size_t n=0;
 for(size_t i=0;i<length;i++){
 unsigned byte=data[i];bool plain=byte>=32&&byte<=126&&byte!='\\';size_t need=plain?1:4;
 if(n+need>=capacity){*truncated=true;break;}
 if(plain)out[n++]=byte;else{out[n++]='\\';out[n++]='x';out[n++]=hex[byte>>4];out[n++]=hex[byte&15];}
 }out[n]=0;
}
int lldp_parse(const uint8_t *data,size_t length,struct lldp_neighbor *out){
 memset(out,0,sizeof(*out));out->protocol=1;size_t pos=0;unsigned mandatory=1,seen=0;
 while(pos+2<=length){
 unsigned header=((unsigned)data[pos]<<8)|data[pos+1],type=header>>9,size=header&511;pos+=2;
 if(pos+size>length)return -1;
 const uint8_t *value=data+pos;pos+=size;
 if(!type)return size==0&&mandatory==4?0:-1;
 if(mandatory<=3){if(type!=mandatory)return -1;mandatory++;}else if(type<=3)return -1;
 if(type==1||type==2){
 if(size<2||size>256||value[0]<1||value[0]>7)return -1;
 if(type==1){out->chassis_length=size;memcpy(out->chassis_id,value,size);}
 else{out->port_length=size;memcpy(out->port_id,value,size);}
 if(type==1){out->chassis_type=value[0];text(out->chassis,sizeof(out->chassis),value+1,size-1,&out->truncated);}
 else{out->port_type=value[0];text(out->port,sizeof(out->port),value+1,size-1,&out->truncated);}
 }else if(type==3){if(size!=2)return -1;out->ttl=((unsigned)value[0]<<8)|value[1];}
 else if(type==7){
 if(size!=4||(seen&(1U<<7)))return -1;
 seen|=1U<<7;out->capabilities=((unsigned)value[0]<<8)|value[1];out->enabled_capabilities=((unsigned)value[2]<<8)|value[3];
 if(out->enabled_capabilities&~out->capabilities)return -1;
 }else if(type==8){
 if(size<9||value[0]<2||value[0]>31)return -1;
 unsigned address_length=value[0];
 if(address_length+7>size||value[address_length+1]<1||value[address_length+1]>3)return -1;
 unsigned oid_length=value[address_length+6];if(oid_length>128||address_length+7+oid_length!=size)return -1;
 if(value[1]==1){if(address_length!=5)return -1;if(!out->management_ipv4[0])snprintf(out->management_ipv4,sizeof(out->management_ipv4),"%u.%u.%u.%u",value[2],value[3],value[4],value[5]);}
 if(value[1]==2){
     if(address_length!=17)return -1;
     if(!out->has_management_ipv6){
         memcpy(out->management_ipv6,value+2,16);
         out->has_management_ipv6=true;
     }
 }
 } else if(type>=4&&type<=6){
 if(size>255||(seen&(1U<<type))){return -1;}seen|=1U<<type;
 if(type==4)text(out->port_description,sizeof(out->port_description),value,size,&out->truncated);
 if(type==5)text(out->name,sizeof(out->name),value,size,&out->truncated);
 if(type==6)text(out->description,sizeof(out->description),value,size,&out->truncated);
 }
 }
 return -1;
}
int lldp_parse_ethernet(const uint8_t *frame,size_t length,struct lldp_neighbor *out){
 if(length<14)return -1;
 size_t pos=14;unsigned type=((unsigned)frame[12]<<8)|frame[13];
 for(unsigned tags=0;type==0x8100||type==0x88a8;tags++){
 if(tags>=2||pos+4>length)return -1;
 type=((unsigned)frame[pos+2]<<8)|frame[pos+3];pos+=4;
 }
 if(type!=0x88cc)return 1;
 static const uint8_t prefix[]={0x01,0x80,0xc2,0,0};
 if(memcmp(frame,prefix,5)||(frame[5]!=0x0e&&frame[5]!=0x03&&frame[5]!=0x00))return 1;
 if((frame[6]&1)||!memcmp(frame+6,"\0\0\0\0\0\0",6))return -1;
 return lldp_parse(frame+pos,length-pos,out);
}
