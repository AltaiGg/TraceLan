// Production GATT functions with synchronous host stand-ins for NimBLE and ESP.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <CommonCrypto/CommonDigest.h>
#include "access_history.h"
#include "job_queue.h"
#include "probe_json.h"
#include "probe_rx.h"
#include "probe_replay.h"
#include "history_dispatch.inc"
typedef void esp_netif_t;
typedef unsigned ble_npl_time_t;
struct ble_npl_event { int unused; };
struct ble_npl_callout { bool armed; };
struct ble_gap_conn_desc { int unused; };
struct job_event_snapshot { uint32_t id; uint8_t kind,state; int32_t reason; };
struct os_mbuf { uint8_t data[4200]; uint16_t len; };
struct ble_gatt_access_ctxt { struct os_mbuf *om; };
enum { BLE_HS_CONN_HANDLE_NONE=65535, BLE_HS_ENOMEM=1,
 BLE_ATT_ERR_INSUFFICIENT_AUTHEN, BLE_ATT_ERR_UNLIKELY,
 BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN, BLE_ATT_ERR_INSUFFICIENT_RES };
static unsigned releases, notices;
#define ble_npl_callout_stop(c) ((c)->armed=false)
static bool fail_timer;
static unsigned fail_notify;
static int64_t now_us=1000000;
static int ble_npl_callout_reset(struct ble_npl_callout *c,unsigned ticks){
 assert(ticks);
 if(fail_timer){fail_timer=false;return 1;}
 c->armed=true;
 return 0;
}
#define ble_npl_callout_init(c,q,fn,a) ((c)->armed=false)
#define ble_npl_time_ms_to_ticks(t,p) (*(p)=(t))
#define esp_timer_get_time() now_us
#define probe_dispatch_init(e) ((void)0)
#define probe_ping_command_reset() ((void)0)
#define health_command_reset() ((void)0)
#define job_runner_disconnect() (++releases)
static struct job_event_snapshot test_job, second_job, third_job;
static unsigned fail_id;
static unsigned job_runner_events(struct job_event_snapshot *out, unsigned capacity){
 assert(capacity);
 if(!test_job.id)return 0;
 out[0]=test_job;
 if(!second_job.id)return 1;
 assert(capacity>=3);
 out[1]=second_job;
 out[2]=third_job;
 return 3;
}
#define ble_gap_conn_find(c,d) 0
#define ble_att_mtu(c) 23
#define mbedtls_sha256(p,n,d,m) (CC_SHA256(p,(CC_LONG)(n),d) ? 0 : -1)
static struct os_mbuf packet;
static struct os_mbuf *ble_hs_mbuf_from_flat(const void *p,unsigned n){
 assert(n<=20);memcpy(packet.data,p,n);packet.len=n;return &packet;
}
static int ble_gatts_notify_custom(unsigned c,unsigned h,struct os_mbuf *m){
 if(fail_id && m->data[6]==fail_id){fail_id=0;return 1;}
 if(fail_notify){--fail_notify;return 1;}
 ++notices;return 0;
}
static int ble_hs_mbuf_to_flat(struct os_mbuf *m,void *dst,unsigned cap,uint16_t *size){
 assert(m->len<=cap);memcpy(dst,m->data,m->len);*size=m->len;return 0;
}
static int os_mbuf_append(struct os_mbuf *m,const void *p,unsigned n){
 assert(n<=sizeof m->data);memcpy(m->data,p,n);m->len=n;return 0;
}
void probe_gatt_subscribe_events(uint16_t,bool);
#include "session_gatt.inc"
static void erased(const uint8_t *p,size_t n){while(n--)assert(*p++==0);}
int main(void){
 struct os_mbuf input={0},output={0};
 struct ble_gatt_access_ctxt rx={&input},tx={&output};
 input.len=probe_frame_encode(11,17,0,false,(const uint8_t*)"{\"n\":8}",7,input.data,sizeof input.data);
 probe_gatt_init(NULL);
 for(unsigned partial=0;partial<=1;partial++){
   probe_gatt_subscribe(7,true);
   probe_gatt_subscribe_events(7,true);
   access_history_sample(1,UINT32_MAX,0,1,5);
   assert(!probe_gatt_rx(7,0,&rx,NULL));
   assert(sending && replay.valid && response_length>20);
   send_next(NULL);
   assert(sending && send_offset==20);
   if(partial){
     probe_gatt_subscribe(7,false);
     input.len=6;
     assert(!probe_gatt_rx(7,0,&rx,NULL));
     assert(receiver.used==6 && receive_timeout.armed);
     input.len=12;
   }
   probe_gatt_disconnect(8);
   assert(owner==7 && replay.valid && event_owner==7 && releases==2*partial);
   assert(probe_gatt_tx(8,0,&tx,NULL)!=0);
   probe_gatt_disconnect(7);
   assert(releases==2*partial+1 && owner==BLE_HS_CONN_HANDLE_NONE && event_owner==owner);
   assert(!sender.armed && !event_sender.armed && !receive_timeout.armed && !sending && !subscribed);
   assert(!response_length && !replay.valid && !receiver.used);
   erased(response,sizeof response);erased(receiver.data,sizeof receiver.data);erased(replay.data,sizeof replay.data);
   unsigned before=notices;send_next(NULL);send_job_events(NULL);assert(notices==before);
   assert(probe_gatt_tx(7,0,&tx,NULL)!=0);
   // A reused connection handle and identical sequence must not replay the old answer.
   assert(!probe_gatt_rx(7,0,&rx,NULL));
   assert(!probe_gatt_tx(7,0,&tx,NULL));
   assert(output.len==17 && !memcmp(output.data+6,"{\"rows\":[]}",11));
   probe_gatt_disconnect(7);
   assert(releases==2*partial+2);
 }
 probe_gatt_subscribe(7,true);
 input.len=6;
 fail_timer=true;
 assert(probe_gatt_rx(7,0,&rx,NULL)==BLE_ATT_ERR_INSUFFICIENT_RES);
 assert(!receiver.used && !receive_timeout.armed);
 erased(receiver.data,sizeof receiver.data);
 input.len=12;
 access_history_sample(1,UINT32_MAX,0,1,9);
 fail_timer=true;
 assert(probe_gatt_rx(7,0,&rx,NULL)==BLE_ATT_ERR_INSUFFICIENT_RES);
 assert(!sending && replay.valid && response_length>20);
 uint8_t saved[1000];int length=response_length;
 memcpy(saved,response,length);
 access_history_reset(); // Retries must replay the committed answer, not rerun the command.
 assert(!probe_gatt_rx(7,0,&rx,NULL));
 fail_timer=true;
 send_next(NULL);
 assert(!sending && send_offset==20 && !fail_timer);
 assert(!probe_gatt_rx(7,0,&rx,NULL));
 fail_notify=3;
 for(unsigned i=0;i<3;++i){
   assert(sending);send_next(NULL);assert(!send_offset);
 }
 assert(!sending && retries==3);
 assert(!probe_gatt_rx(7,0,&rx,NULL));
 now_us+=5000000;
 send_next(NULL);
 assert(!sending && !send_offset);
 assert(!probe_gatt_rx(7,0,&rx,NULL));
 probe_gatt_subscribe(7,false);
 send_next(NULL);
 assert(!sending && !send_offset);
 probe_gatt_subscribe(7,true);
 assert(!probe_gatt_rx(7,0,&rx,NULL));
 unsigned received=0;
 while(sending){
   send_next(NULL);
   assert(packet.len && received+packet.len<=(unsigned)length);
   assert(!memcmp(saved+received,packet.data,packet.len));
   received+=packet.len;
 }
 assert(received==(unsigned)length);
 input.data[2]++;
 assert(!probe_gatt_rx(7,0,&rx,NULL));
 assert(response_length==17 && !memcmp(response+6,"{\"rows\":[]}",11));
 probe_gatt_disconnect(7);
 // Lost event scheduling must not require reconnect or another subscription.
 test_job=(struct job_event_snapshot){.id=42,.kind=1,.state=2};
 fail_timer=true;
 probe_gatt_subscribe_events(7,true);
 assert(event_retry_pending && !event_sender.armed);
 assert(!probe_gatt_rx(7,0,&rx,NULL));
 assert(event_sender.armed && !event_retry_pending);
 unsigned baseline=notices;
 event_sender.armed=false;
 fail_timer=true;
 send_job_events(NULL);
 assert(notices==baseline+1 && packet.len==16 && packet.data[6]==42 && packet.data[11]==2);
 assert(event_retry_pending && !event_sender.armed);
 assert(probe_gatt_rx(8,0,&rx,NULL)!=0 && event_retry_pending);
 input.data[2]++;
 fail_timer=true;
 assert(!probe_gatt_rx(7,0,&rx,NULL));
 assert(event_retry_pending && !event_sender.armed);
 assert(!probe_gatt_tx(7,0,&tx,NULL) && output.len==17);
 input.data[2]++;
 assert(!probe_gatt_rx(7,0,&rx,NULL));
 assert(event_sender.armed && !event_retry_pending);
 send_job_events(NULL);
 assert(notices==baseline+1); // No duplicate after restart.
 test_job.state=3;
 send_job_events(NULL);
 assert(notices==baseline+2 && packet.data[2]==1 && packet.data[11]==3);
 second_job=(struct job_event_snapshot){.id=43,.kind=4,.state=1};
 third_job=(struct job_event_snapshot){.id=44,.kind=1,.state=2};
 send_job_events(NULL);
 assert(notices==baseline+4 && event_sequence==4);
 test_job.state=4;
 second_job.state=2;
 fail_id=43;
 send_job_events(NULL);
 assert(!fail_id && notices==baseline+5 && event_sequence==5);
 // The failed job moves to the front. Already accepted and unchanged
 // jobs must not be resent, even if the first retry also fails.
 struct job_event_snapshot swap=test_job;
 test_job=second_job;second_job=swap;
 fail_id=43;
 send_job_events(NULL);
 assert(!fail_id && notices==baseline+5 && event_sequence==5);
 send_job_events(NULL);
 assert(notices==baseline+6 && packet.data[6]==43 && packet.data[2]==5);
 send_job_events(NULL);
 assert(notices==baseline+6);
 third_job.id=45;
 fail_id=45;
 send_job_events(NULL);
 assert(!fail_id && previous_count==2);
 send_job_events(NULL);
 assert(previous_count==3 && notices==baseline+7 && packet.data[6]==45);
 puts("PASS: partial event batch retries only missed changes across queue reorder and replacement");
 fail_timer=true;
 send_job_events(NULL);
 assert(event_retry_pending);
 probe_gatt_subscribe_events(7,false);
 assert(!event_retry_pending && !event_sender.armed);
 input.data[2]++;
 assert(!probe_gatt_rx(7,0,&rx,NULL) && !event_sender.armed);
 probe_gatt_disconnect(7);
 puts("PASS: event scheduling retries on owner polls only, preserving sequence and respecting unsubscribe");
 puts("PASS: failed timers, three notification failures, timeout and unsubscribe permit exact replay and next sequence");
 puts("PASS: GATT owner disconnect during RX or TX clears history, partial input, replay and response before handle reuse");
}
