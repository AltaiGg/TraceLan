#include "job_queue.h"
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
static uint32_t add(struct job_queue *q,unsigned owner,unsigned time){uint32_t id=0;uint8_t bytes[]={1,2,3,4};assert(!job_queue_submit(q,owner,JOB_PING,bytes,sizeof(bytes),1000,time,&id));return id;}
int main(void){struct job_queue q;bool fresh;job_queue_init(&q);assert(!job_queue_reserved(&q));uint32_t a=add(&q,1,0),b=add(&q,1,0),c=add(&q,2,1),d=add(&q,1,2),id;
 assert(job_queue_submit(&q,1,JOB_PING,NULL,0,1000,2,&id)==-2);assert(!job_queue_tick(&q,3,false,&fresh)&&!fresh);const struct queued_job *j=job_queue_tick(&q,4,true,&fresh);assert(fresh&&j->id==a&&job_queue_controls_tools(&q));assert(!job_queue_find(&q,2,a));assert(job_queue_cancel(&q,2,a,5)==-1);assert(job_queue_ack(&q,1,a)==-2);
 assert(!job_queue_finish(&q,1,a,0,10));j=job_queue_tick(&q,11,true,&fresh);assert(!fresh&&j->id==a&&j->state==JOB_DONE);assert(!job_queue_ack(&q,1,a));j=job_queue_tick(&q,12,true,&fresh);assert(fresh&&j->id==b);
 assert(!job_queue_cancel(&q,1,d,13));assert(job_queue_find(&q,1,d)->state==JOB_CANCELLED);assert(!job_queue_ack(&q,1,d));
 assert(!job_queue_cancel(&q,1,b,14));j=job_queue_tick(&q,15,true,&fresh);assert(j->id==b&&j->state==JOB_CANCELLING&&!fresh);assert(!job_queue_finish(&q,1,b,0,16));assert(job_queue_find(&q,1,b)->state==JOB_CANCELLED);assert(!job_queue_ack(&q,1,b));j=job_queue_tick(&q,17,true,&fresh);assert(j->id==c&&fresh);
 job_queue_disconnect(&q,2,18);assert(job_queue_find(&q,2,c)->discard);assert(job_queue_controls_tools(&q));assert(!job_queue_finish(&q,2,c,0,19));assert(!job_queue_find(&q,2,c)&&!job_queue_reserved(&q));
 a=add(&q,1,20);j=job_queue_tick(&q,20,true,&fresh);assert(j->id==a);j=job_queue_tick(&q,1020,true,&fresh);assert(j->state==JOB_CANCELLING&&j->reason==ETIMEDOUT);assert(!job_queue_finish(&q,1,a,0,1030));assert(job_queue_find(&q,1,a)->state==JOB_FAILED);job_queue_tick(&q,31030,false,&fresh);assert(!job_queue_controls_tools(&q));assert(job_queue_find(&q,1,a)->state==JOB_EXPIRED);job_queue_tick(&q,91030,false,&fresh);assert(!job_queue_find(&q,1,a));
 job_queue_init(&q);a=add(&q,1,0);job_queue_tick(&q,JOB_QUEUE_WAIT_MS,false,&fresh);assert(job_queue_find(&q,1,a)->state==JOB_FAILED&&!job_queue_reserved(&q));assert(!job_queue_ack(&q,1,a));
 q.next_id=UINT32_MAX;a=add(&q,1,JOB_QUEUE_WAIT_MS);assert(a==1);q.next_id=UINT32_MAX;b=add(&q,1,JOB_QUEUE_WAIT_MS);assert(b==2);job_queue_disconnect(&q,1,JOB_QUEUE_WAIT_MS+1);assert(!job_queue_reserved(&q));for(unsigned i=0;i<JOB_QUEUE_CAPACITY;i++){const unsigned char *p=(const unsigned char*)&q.jobs[i];for(unsigned k=0;k<sizeof(q.jobs[i]);k++)assert(!p[k]);}
 job_queue_init(&q);a=add(&q,1,100);job_queue_tick(&q,101,true,&fresh);j=job_queue_tick(&q,99,true,&fresh);assert(j->state==JOB_CANCELLING&&j->reason==EPROTO);assert(job_queue_submit(&q,1,JOB_PING,NULL,0,1000,98,&id)==-1);
 job_queue_init(&q);a=add(&q,1,0);q.next_ticket=UINT64_MAX-1;b=add(&q,1,0);c=add(&q,1,0);assert(q.next_ticket==3);j=job_queue_tick(&q,1,true,&fresh);assert(j->id==a);assert(!job_queue_finish(&q,1,a,0,2));assert(!job_queue_ack(&q,1,a));j=job_queue_tick(&q,3,true,&fresh);assert(j->id==b);
 job_queue_init(&q);a=add(&q,1,0);job_queue_tick(&q,1,true,&fresh);assert(!job_queue_finish(&q,1,a,0,1001));assert(job_queue_find(&q,1,a)->state==JOB_FAILED&&job_queue_find(&q,1,a)->reason==ETIMEDOUT);
 job_queue_init(&q);a=add(&q,1,0);job_queue_tick(&q,1,true,&fresh);assert(job_queue_retain_result(&q,1,a,1)==-2);assert(!job_queue_finish(&q,1,a,0,2));
 for(uint64_t now=30001;now<300002;now+=29999){assert(!job_queue_retain_result(&q,1,a,now));j=job_queue_tick(&q,now+1,true,&fresh);assert(j&&j->state==JOB_DONE&&!fresh);}
 assert(job_queue_retain_result(&q,1,a,300002)==-2);job_queue_tick(&q,300002,false,&fresh);assert(job_queue_find(&q,1,a)->state==JOB_EXPIRED);
 job_queue_init(&q);uint8_t too_big[JOB_QUEUE_INPUT_MAX+1]={0};assert(job_queue_submit(&q,0,JOB_PING,NULL,0,1,0,&id)==-1);assert(job_queue_submit(&q,1,JOB_TRACE+1,NULL,0,1,0,&id)==-1);assert(job_queue_submit(&q,1,JOB_PING,too_big,sizeof(too_big),1,0,&id)==-1);assert(job_queue_submit(&q,1,JOB_PING,NULL,1,1,0,&id)==-1);assert(job_queue_submit(&q,1,JOB_PING,NULL,0,0,0,&id)==-1);
 uint32_t random=0x12345678,backend=0;uint64_t clock=0;
 for(unsigned iteration=0;iteration<20000;iteration++){
  random=random*1664525u+1013904223u;clock+=(random>>16)%17000;unsigned op=random%7,slot=(random>>8)%JOB_QUEUE_CAPACITY;struct queued_job copy=q.jobs[slot];
  if(op==0){uint32_t added;job_queue_submit(&q,(random&1)+1,(random>>5)%JOB_TRACE+1,NULL,0,1000,clock,&added);}
  else if(op==1){const struct queued_job *active=job_queue_tick(&q,clock,(random&0x100)!=0,&fresh);if(fresh){assert(!backend);backend=active->id;}}
  else if(op==2&&copy.state)job_queue_cancel(&q,copy.owner,copy.id,clock);
  else if(op==3&&backend){assert(q.active>=0&&q.jobs[q.active].id==backend);assert(!job_queue_finish(&q,q.jobs[q.active].owner,backend,0,clock));backend=0;}
  else if(op==4&&copy.state)job_queue_ack(&q,copy.owner,copy.id);
  else if(op==5)job_queue_disconnect(&q,(random&1)+1,clock);
  else if(op==6&&copy.state)job_queue_retain_result(&q,copy.owner,copy.id,clock);
  unsigned running=0;bool reserved=q.active>=0;
  for(unsigned i=0;i<JOB_QUEUE_CAPACITY;i++){
   const struct queued_job *item=&q.jobs[i];if(!item->state){const uint8_t *bytes=(const uint8_t*)item;for(unsigned k=0;k<sizeof(*item);k++)assert(!bytes[k]);continue;}
   assert(item->id&&item->owner&&item->length<=JOB_QUEUE_INPUT_MAX);for(unsigned k=i+1;k<JOB_QUEUE_CAPACITY;k++)if(q.jobs[k].state)assert(q.jobs[k].id!=item->id);
   if(item->state==JOB_QUEUED)reserved=true;
   if(item->state==JOB_RUNNING||item->state==JOB_CANCELLING){running++;assert(q.active==(int)i);}
  }
  assert(running<=1&&reserved==job_queue_reserved(&q));if(backend)assert(q.active>=0&&q.jobs[q.active].id==backend);
 }
 puts("PASS: production queue core: FIFO/capacity, result lease/ACK, ownership, queued/running cancellation, timeout, disconnect cleanup, ID wrap and input erasure");}
