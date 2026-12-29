#include "probe_frame.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
int main(void){uint8_t request[]={0xa5,6,255,2,0,'{','}'},response[]={0xa5,0x86,255,0,2,0,'{','}'},out[4102],payload[4096];struct probe_frame f;
 assert(!probe_frame_decode(request,sizeof(request),false,&f)&&f.command==6&&f.sequence==255&&f.length==2);
 assert(probe_frame_encode(6,255,0,true,(const uint8_t*)"{}",2,out,sizeof(out))==8&&!memcmp(out,response,8));
 for(unsigned n=0;n<sizeof(request);n++)assert(probe_frame_decode(request,n,false,&f)<0);
 assert(probe_frame_decode(request,sizeof(request),true,&f)<0);assert(probe_frame_decode(response,sizeof(response),false,&f)<0);
 memset(payload,0xa5,sizeof(payload));for(unsigned n=0;n<=4096;n++){int size=probe_frame_encode(1,3,7,true,payload,n,out,sizeof(out));assert(size==(int)n+6);assert(!probe_frame_decode(out,size,true,&f)&&f.length==n&&f.status==7&&!memcmp(f.payload,payload,n));assert(probe_frame_encode(1,3,7,true,payload,n,out,n+5)<0);}
 assert(probe_frame_encode(1,0,0,false,payload,4097,out,sizeof(out))<0);request[3]=3;assert(probe_frame_decode(request,sizeof(request),false,&f)<0);
 puts("PASS: protocol wire fixtures, request/response distinction, sequence 255, every payload length 0..4096, truncation, capacity and declared length bounds");}
