#include "probe_replay.h"
#include <string.h>
void probe_replay_reset(struct probe_replay *s){if(!s)return;volatile uint8_t *p=s->data;for(size_t i=0;i<sizeof(s->data);i++)p[i]=0;s->length=0;s->valid=false;}
int probe_replay_check(const struct probe_replay *s,const uint8_t *data,size_t length){
 struct probe_frame frame;if(!s||probe_frame_decode(data,length,false,&frame))return -1;
 if(!s->valid)return 0;
 if(s->data[2]!=frame.sequence)return frame.sequence==(uint8_t)(s->data[2]+1)?0:-1;
 return s->length==length&&!memcmp(s->data,data,length)?1:-1;
}
int probe_replay_commit(struct probe_replay *s,const uint8_t *data,size_t length){
 struct probe_frame frame;if(!s||probe_frame_decode(data,length,false,&frame))return -1;
 probe_replay_reset(s);memcpy(s->data,data,length);s->length=length;s->valid=true;return 0;
}
