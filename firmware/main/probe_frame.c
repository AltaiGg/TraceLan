#include "probe_frame.h"
#include <string.h>
int probe_frame_decode(const uint8_t *data,size_t size,bool response,struct probe_frame *out){
 if(!out)return -1;
 memset(out,0,sizeof(*out));unsigned header=response?6:5;
 if(!data||size<header||data[0]!=0xa5||!((data[1]&0x7f))||((data[1]&0x80)!=0)!=response)return -1;
 unsigned length_offset=response?4:3;unsigned length=data[length_offset]|((unsigned)data[length_offset+1]<<8);
 if(length>PROBE_PAYLOAD_MAX||size!=header+length)return -1;
 *out=(struct probe_frame){.command=data[1]&0x7f,.sequence=data[2],.status=response?data[3]:0,.payload=data+header,.length=length,.response=response};return 0;
}
int probe_frame_encode(uint8_t command,uint8_t sequence,uint8_t status,bool response,const uint8_t *payload,size_t length,uint8_t *out,size_t capacity){
 unsigned header=response?6:5;if(!out||!command||command>=0x80||length>PROBE_PAYLOAD_MAX||capacity<header+length||(!payload&&length))return -1;
 out[0]=0xa5;out[1]=command|(response?0x80:0);out[2]=sequence;if(response)out[3]=status;
 unsigned offset=response?4:3;out[offset]=length&255;out[offset+1]=length>>8;if(length)memcpy(out+header,payload,length);return header+length;
}
