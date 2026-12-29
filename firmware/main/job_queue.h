#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define JOB_QUEUE_CAPACITY 4
#define JOB_QUEUE_INPUT_MAX 160
#define JOB_QUEUE_WAIT_MS 300000u
#define JOB_QUEUE_RESULT_MS 30000u
#define JOB_QUEUE_RESULT_MAX_MS 300000u
#define JOB_QUEUE_METADATA_MS 60000u
enum job_state { JOB_FREE=0,JOB_QUEUED=1,JOB_RUNNING=2,JOB_CANCELLING=3,JOB_DONE=4,JOB_CANCELLED=5,JOB_FAILED=6,JOB_EXPIRED=7 };
enum job_kind { JOB_PING=1,JOB_ARP=2,JOB_TCP=3,JOB_HEALTH=4,JOB_MTU=5,JOB_TRACE=6 };
struct queued_job {
 uint32_t id,owner,run_limit_ms;enum job_state state;enum job_kind kind;
 uint64_t ticket,submitted_ms,started_ms,finished_ms,last_result_ms;
 int reason;bool discard;size_t length;uint8_t input[JOB_QUEUE_INPUT_MAX];
};
struct job_queue {struct queued_job jobs[JOB_QUEUE_CAPACITY];uint32_t next_id;uint64_t next_ticket,last_ms;int active;};
/* Pure state machine. ALL access (including returned pointers) must be protected
 * by the adapter's shared admission mutex. Capture now AFTER taking that mutex
 * so concurrent callers cannot manufacture a clock rollback. Core does not
 * spawn or stop tools. */
void job_queue_init(struct job_queue *queue);
int job_queue_submit(struct job_queue *queue,uint32_t owner,enum job_kind kind,const void *input,size_t length,uint32_t run_limit_ms,uint64_t now,uint32_t *id);
const struct queued_job *job_queue_find(const struct job_queue *queue,uint32_t owner,uint32_t id);
/* Tick expiry and return active work. fresh=true only when a queued job is
 * selected. ready=false permits expiry/cancellation but never starts work. */
const struct queued_job *job_queue_tick(struct job_queue *queue,uint64_t now,bool ready,bool *fresh);
int job_queue_cancel(struct job_queue *queue,uint32_t owner,uint32_t id,uint64_t now);
/* Called only AFTER backend resources are released. Finished jobs retain their
 * backend result lease until ACK or 30s expiry; no next job may overwrite it. */
int job_queue_finish(struct job_queue *queue,uint32_t owner,uint32_t id,int error,uint64_t now);
/* Successful data reads can renew the 30s lease, capped at 5min total. */
int job_queue_retain_result(struct job_queue *queue,uint32_t owner,uint32_t id,uint64_t now);
int job_queue_ack(struct job_queue *queue,uint32_t owner,uint32_t id);
void job_queue_disconnect(struct job_queue *queue,uint32_t owner,uint64_t now);
bool job_queue_reserved(const struct job_queue *queue);
bool job_queue_controls_tools(const struct job_queue *queue);
