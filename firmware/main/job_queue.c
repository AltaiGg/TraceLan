#include "job_queue.h"
#include <string.h>
#include <errno.h>
static void erase(struct queued_job *job){volatile uint8_t *p=(volatile uint8_t*)job;for(size_t i=0;i<sizeof(*job);i++)p[i]=0;}
void job_queue_init(struct job_queue *q){memset(q,0,sizeof(*q));q->active=-1;}
static int locate(const struct job_queue *q,uint32_t owner,uint32_t id){if(!owner||!id)return -1;for(unsigned i=0;i<JOB_QUEUE_CAPACITY;i++)if(q->jobs[i].state!=JOB_FREE&&q->jobs[i].owner==owner&&q->jobs[i].id==id)return i;return -1;}
const struct queued_job *job_queue_find(const struct job_queue *q,uint32_t owner,uint32_t id){int i=locate(q,owner,id);return i<0?NULL:&q->jobs[i];}
static bool id_used(const struct job_queue *q,uint32_t id){for(unsigned i=0;i<JOB_QUEUE_CAPACITY;i++)if(q->jobs[i].state!=JOB_FREE&&q->jobs[i].id==id)return true;return false;}
static void touch(struct job_queue *q,uint64_t now){if(now>q->last_ms)q->last_ms=now;}
static void renumber_tickets(struct job_queue *q){
 unsigned ranks[JOB_QUEUE_CAPACITY]={0},count=0;
 for(unsigned i=0;i<JOB_QUEUE_CAPACITY;i++)if(q->jobs[i].state!=JOB_FREE){count++;for(unsigned k=0;k<JOB_QUEUE_CAPACITY;k++)if(q->jobs[k].state!=JOB_FREE&&q->jobs[k].ticket<q->jobs[i].ticket)ranks[i]++;}
 for(unsigned i=0;i<JOB_QUEUE_CAPACITY;i++)if(q->jobs[i].state!=JOB_FREE)q->jobs[i].ticket=ranks[i];
 q->next_ticket=count;
}
static void terminal(struct queued_job *j,enum job_state state,int reason,uint64_t now){j->state=state;j->reason=reason;j->finished_ms=j->last_result_ms=now;}
static void request_cancel(struct queued_job *j,int reason){if(j->state==JOB_RUNNING){j->state=JOB_CANCELLING;j->reason=reason;}}
int job_queue_submit(struct job_queue *q,uint32_t owner,enum job_kind kind,const void *input,size_t length,uint32_t limit,uint64_t now,uint32_t *id){
 if(!q||!owner||kind<JOB_PING||kind>JOB_TRACE||length>JOB_QUEUE_INPUT_MAX||(!input&&length)||!limit||limit>300000||!id||now<q->last_ms)return -1;
 int slot=-1;for(unsigned i=0;i<JOB_QUEUE_CAPACITY;i++)if(q->jobs[i].state==JOB_FREE){slot=i;break;}if(slot<0)return -2;
 do{q->next_id++;if(!q->next_id)q->next_id++;}while(id_used(q,q->next_id));
 if(q->next_ticket==UINT64_MAX)renumber_tickets(q);
 struct queued_job *j=&q->jobs[slot];erase(j);j->id=q->next_id;j->owner=owner;j->kind=kind;j->state=JOB_QUEUED;j->ticket=q->next_ticket++;j->submitted_ms=now;j->run_limit_ms=limit;j->length=length;
 if(length)memcpy(j->input,input,length);
 q->last_ms=now;*id=j->id;return 0;
}
const struct queued_job *job_queue_tick(struct job_queue *q,uint64_t now,bool ready,bool *fresh){
 if(!q||!fresh)return NULL;
 *fresh=false;bool rollback=now<q->last_ms;q->last_ms=now;
 for(unsigned i=0;i<JOB_QUEUE_CAPACITY;i++){
  struct queued_job *j=&q->jobs[i];
  if(j->state==JOB_QUEUED&&(rollback||now-j->submitted_ms>=JOB_QUEUE_WAIT_MS))terminal(j,JOB_FAILED,rollback?EPROTO:ETIMEDOUT,now);
  if(rollback&&(int)i!=q->active&&j->state>=JOB_DONE)terminal(j,JOB_EXPIRED,EPROTO,now);
  if((int)i!=q->active&&j->state>=JOB_DONE&&now>=j->finished_ms&&now-j->finished_ms>=JOB_QUEUE_METADATA_MS)erase(j);
 }
 if(q->active>=0){
  struct queued_job *j=&q->jobs[q->active];
  if(j->state==JOB_RUNNING&&(rollback||now-j->started_ms>=j->run_limit_ms))request_cancel(j,rollback?EPROTO:ETIMEDOUT);
  if(j->state>=JOB_DONE){
   if(rollback||(now-j->last_result_ms>=JOB_QUEUE_RESULT_MS||now-j->finished_ms>=JOB_QUEUE_RESULT_MAX_MS)){terminal(j,JOB_EXPIRED,rollback?EPROTO:ETIMEDOUT,now);q->active=-1;}
   else return j;
  }else return j;
 }
 if(!ready||rollback)return NULL;
 int next=-1;for(unsigned i=0;i<JOB_QUEUE_CAPACITY;i++)if(q->jobs[i].state==JOB_QUEUED&&(next<0||q->jobs[i].ticket<q->jobs[next].ticket))next=i;
 if(next<0)return NULL;
 q->active=next;q->jobs[next].state=JOB_RUNNING;q->jobs[next].started_ms=now;*fresh=true;return &q->jobs[next];
}
int job_queue_cancel(struct job_queue *q,uint32_t owner,uint32_t id,uint64_t now){
 touch(q,now);
 int slot=locate(q,owner,id);if(slot<0)return -1;
 struct queued_job *j=&q->jobs[slot];
 if(j->state==JOB_QUEUED){terminal(j,JOB_CANCELLED,ECANCELED,now);return 0;}
 if(j->state==JOB_RUNNING){request_cancel(j,ECANCELED);return 0;}
 return j->state==JOB_CANCELLING?0:1;
}
int job_queue_finish(struct job_queue *q,uint32_t owner,uint32_t id,int error,uint64_t now){
 bool rollback=now<q->last_ms;touch(q,now);
 int slot=locate(q,owner,id);if(slot<0||q->active!=slot)return -1;
 struct queued_job *j=&q->jobs[slot];if(j->state!=JOB_RUNNING&&j->state!=JOB_CANCELLING)return -2;
 if(j->state==JOB_RUNNING&&(rollback||now-j->started_ms>=j->run_limit_ms))request_cancel(j,rollback?EPROTO:ETIMEDOUT);
 if(j->discard){erase(j);q->active=-1;return 0;}
 int reason=j->state==JOB_CANCELLING?j->reason:error;
 terminal(j,reason==ECANCELED?JOB_CANCELLED:reason?JOB_FAILED:JOB_DONE,reason,now);return 0;
}
int job_queue_retain_result(struct job_queue *q,uint32_t owner,uint32_t id,uint64_t now){
 int slot=locate(q,owner,id);if(slot<0)return -1;
 struct queued_job *j=&q->jobs[slot];
 if(slot!=q->active||j->state<JOB_DONE||j->state==JOB_EXPIRED||now<q->last_ms||now-j->last_result_ms>=JOB_QUEUE_RESULT_MS||now-j->finished_ms>=JOB_QUEUE_RESULT_MAX_MS)return -2;
 j->last_result_ms=now;touch(q,now);return 0;
}
int job_queue_ack(struct job_queue *q,uint32_t owner,uint32_t id){
 int slot=locate(q,owner,id);if(slot<0)return -1;
 if(q->jobs[slot].state<JOB_DONE)return -2;
 erase(&q->jobs[slot]);if(q->active==slot)q->active=-1;return 0;
}
void job_queue_disconnect(struct job_queue *q,uint32_t owner,uint64_t now){
 if(!owner)return;
 touch(q,now);
 for(unsigned i=0;i<JOB_QUEUE_CAPACITY;i++){
  struct queued_job *j=&q->jobs[i];if(j->state==JOB_FREE||j->owner!=owner)continue;
  if((int)i==q->active&&(j->state==JOB_RUNNING||j->state==JOB_CANCELLING)){request_cancel(j,ECANCELED);j->discard=true;}
  else{erase(j);if((int)i==q->active)q->active=-1;}
 }
 (void)now;
}
bool job_queue_reserved(const struct job_queue *q){if(q->active>=0)return true;for(unsigned i=0;i<JOB_QUEUE_CAPACITY;i++)if(q->jobs[i].state==JOB_QUEUED)return true;return false;}
bool job_queue_controls_tools(const struct job_queue *q){return q->active>=0;}
