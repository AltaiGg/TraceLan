#include "probe_rx.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
int main(void){struct probe_rx state={0};struct probe_frame view;size_t consumed;uint8_t frame[]={0xa5,8,7,2,0,'{','}'};
 for(unsigned split=0;split<sizeof(frame);split++){probe_rx_reset(&state);assert(probe_rx_feed(&state,frame,split,100,&consumed,&view)==0&&consumed==split);assert(probe_rx_feed(&state,frame+split,sizeof(frame)-split,200,&consumed,&view)==1&&view.sequence==7&&view.length==2);}
 uint8_t pair[14];memcpy(pair,frame,7);memcpy(pair+7,frame,7);probe_rx_reset(&state);assert(probe_rx_feed(&state,pair,14,0,&consumed,&view)==1&&consumed==7);assert(probe_rx_feed(&state,pair+7,7,1,&consumed,&view)==1);
 probe_rx_reset(&state);assert(probe_rx_feed(&state,frame,6,100,&consumed,&view)==0);assert(probe_rx_feed(&state,frame+6,1,5100,&consumed,&view)==-2&&consumed==0);for(unsigned i=0;i<sizeof(state.data);i++)assert(state.data[i]==0);
 uint8_t bad[]={0xa5,1,0,1,0x10};assert(probe_rx_feed(&state,bad,5,0,&consumed,&view)==-1);assert(state.used==0);
 assert(probe_rx_feed(&state,frame,2,100,&consumed,&view)==0);assert(probe_rx_feed(&state,frame+2,5,99,&consumed,&view)==-2);
 puts("PASS: every request split point, coalesced frames with consumed bytes, total deadline, rollback, oversize and secret-buffer clearing");}
