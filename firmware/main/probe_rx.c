#include "probe_rx.h"
void probe_rx_reset(struct probe_rx *s){volatile uint8_t *p=s->data;for(size_t i=0;i<sizeof(s->data);i++)p[i]=0;s->used=s->expected=0;s->started_ms=0;s->ready=false;}
int probe_rx_feed(struct probe_rx *s,const uint8_t *data,size_t length,uint64_t now,size_t *consumed,struct probe_frame *out){
 if(!s||!consumed||!out||(!data&&length))return -1;
 *consumed=0;*out=(struct probe_frame){0};
 if(s->ready)probe_rx_reset(s);
 if(s->used&&(now<s->started_ms||now-s->started_ms>=5000)){probe_rx_reset(s);return -2;}
 while(*consumed<length){
 if(!s->used)s->started_ms=now;
 uint8_t byte=data[(*consumed)++];
 if(s->used>=sizeof(s->data)){probe_rx_reset(s);return -1;}
 s->data[s->used++]=byte;
 if((s->used==1&&byte!=0xa5)||(s->used==2&&(!byte||byte>=0x80))){probe_rx_reset(s);return -1;}
 if(s->used==5){unsigned payload=s->data[3]|((unsigned)s->data[4]<<8);if(payload>PROBE_PAYLOAD_MAX){probe_rx_reset(s);return -1;}s->expected=5+payload;}
 if(s->expected&&s->used==s->expected){if(probe_frame_decode(s->data,s->used,false,out)){probe_rx_reset(s);return -1;}s->ready=true;return 1;}
 }
 return 0;
}
