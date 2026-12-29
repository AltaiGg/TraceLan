#include "access_history.h"
#include "job_queue.h"
#include <string.h>
#include "job_runner.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_npl.h"
#include "host/ble_att.h"
#include "probe_gatt.h"
#include "probe_rx.h"
#include "probe_replay.h"
#include "mbedtls/sha256.h"
#include "probe_ping_command.h"
#include "health_command.h"
#include "probe_dispatch.h"
#include "esp_timer.h"
#include "host/ble_hs.h"
#include "host/ble_gap.h"
#include "os/os_mbuf.h"
uint16_t probe_tx_handle;
uint16_t probe_event_handle;
static struct ble_npl_callout event_sender;
static uint16_t event_owner = BLE_HS_CONN_HANDLE_NONE;
static uint8_t event_sequence;
// NimBLE host queue only. A failed callout has no callback to retry itself.
static bool event_retry_pending;
static void schedule_events(ble_npl_time_t ticks)
{
    event_retry_pending = ble_npl_callout_reset(&event_sender, ticks ? ticks : 1) != 0;
}
static struct job_event_snapshot previous_events[JOB_QUEUE_CAPACITY];
static unsigned previous_count;
static void send_job_events(struct ble_npl_event *event);
static struct ble_npl_callout sender;
static struct ble_npl_callout receive_timeout;
static bool subscribed,sending;
static unsigned send_offset,retries;
static int64_t send_started;
static void send_next(struct ble_npl_event *event);
static struct probe_rx receiver;
static struct probe_replay replay;
static uint8_t response[PROBE_PAYLOAD_MAX+6];static int response_length;
static uint16_t owner=BLE_HS_CONN_HANDLE_NONE;
/* Both callouts and GATT access run on the NimBLE host event queue. */
static void expire_receive(struct ble_npl_event *event){probe_rx_reset(&receiver);}
static void clear(void){access_history_reset();ble_npl_callout_stop(&sender);ble_npl_callout_stop(&receive_timeout);subscribed=sending=false;send_offset=retries=0;probe_rx_reset(&receiver);probe_replay_reset(&replay);probe_ping_command_reset();health_command_reset();volatile uint8_t *p=response;for(unsigned i=0;i<sizeof(response);i++)p[i]=0;response_length=0;owner=BLE_HS_CONN_HANDLE_NONE;}
void probe_gatt_init(esp_netif_t *eth){ble_npl_callout_init(&event_sender,nimble_port_get_dflt_eventq(),send_job_events,NULL);ble_npl_callout_init(&sender,nimble_port_get_dflt_eventq(),send_next,NULL);ble_npl_callout_init(&receive_timeout,nimble_port_get_dflt_eventq(),expire_receive,NULL);clear();probe_dispatch_init(eth);}
void probe_gatt_disconnect(uint16_t conn){if(event_owner==conn)probe_gatt_subscribe_events(conn,false);if(owner==conn){job_runner_disconnect();clear();}}
static bool connected(uint16_t conn){struct ble_gap_conn_desc description;return ble_gap_conn_find(conn,&description)==0;}
void probe_gatt_subscribe_events(uint16_t conn, bool enabled)
{
    if (event_owner != BLE_HS_CONN_HANDLE_NONE && event_owner != conn) return;
    ble_npl_callout_stop(&event_sender);
    event_owner = enabled ? conn : BLE_HS_CONN_HANDLE_NONE;
    previous_count = 0;
    event_sequence = 0;
    event_retry_pending = false;
    if (enabled) schedule_events(1);
}

static void write_le32(uint8_t *out, uint32_t value)
{
    for (unsigned i = 0; i < 4; i++) out[i] = (uint8_t)(value >> (8 * i));
}

static void send_job_events(struct ble_npl_event *event)
{
    if (event_owner == BLE_HS_CONN_HANDLE_NONE || !connected(event_owner)) return;
    if (event_owner == owner && !sending) {
        struct job_event_snapshot current[JOB_QUEUE_CAPACITY];
        unsigned count = job_runner_events(current, JOB_QUEUE_CAPACITY);
        unsigned accepted = count;
        for (unsigned i = 0; i < count; i++) {
            const struct job_event_snapshot *job = &current[i];
            bool changed = true;
            for (unsigned j = 0; j < previous_count; j++) {
                const struct job_event_snapshot *old = &previous_events[j];
                if (old->id == job->id && old->kind == job->kind && old->state == job->state && old->reason == job->reason) changed = false;
            }
            if (!changed) continue;
            uint8_t frame[16] = {0xa5, 0xe0, event_sequence, 0, 10, 0};
            write_le32(frame + 6, job->id);
            frame[10] = job->kind;
            frame[11] = job->state;
            write_le32(frame + 12, (uint32_t)job->reason);
            struct os_mbuf *buffer = ble_hs_mbuf_from_flat(frame, sizeof(frame));
            if (!buffer || ble_gatts_notify_custom(event_owner, probe_event_handle, buffer)) {
                accepted = i;
                break;
            }
            event_sequence++;
        }
        // Commit the accepted prefix. For unsent jobs retain only their last
        // accepted state, even if the queue changed order since the last tick.
        unsigned kept = accepted;
        for (unsigned i = accepted; i < count; ++i) {
            for (unsigned j = 0; j < previous_count; ++j) {
                if (previous_events[j].id == current[i].id) {
                    current[kept++] = previous_events[j];
                    break;
                }
            }
        }
        memcpy(previous_events, current, kept * sizeof(current[0]));
        previous_count = kept;
    }
    ble_npl_time_t ticks;
    ble_npl_time_ms_to_ticks(250, &ticks);
    schedule_events(ticks);
}

void probe_gatt_subscribe(uint16_t conn,bool enabled){
 if(owner!=BLE_HS_CONN_HANDLE_NONE&&owner!=conn)return;
 owner=conn;subscribed=enabled;if(!enabled){ble_npl_callout_stop(&sender);sending=false;}
}
static void send_next(struct ble_npl_event *event){
 if(!sending||!subscribed||owner==BLE_HS_CONN_HANDLE_NONE||!connected(owner)||esp_timer_get_time()-send_started>=5000000){sending=false;return;}
 unsigned mtu=ble_att_mtu(owner),remaining=response_length-send_offset;
 if(mtu<23){sending=false;return;}
 unsigned size=mtu-3;if(size>244)size=244;if(size>remaining)size=remaining;
 struct os_mbuf *buffer=ble_hs_mbuf_from_flat(response+send_offset,size);
 int rc=buffer?ble_gatts_notify_custom(owner,probe_tx_handle,buffer):BLE_HS_ENOMEM;
 if(!rc){send_offset+=size;retries=0;}else if(++retries>=3){sending=false;return;}
 if(send_offset>=(unsigned)response_length){sending=false;return;}
 ble_npl_time_t ticks;ble_npl_time_ms_to_ticks(10,&ticks);
 // Keep the committed response for an identical retry, but unblock RX.
 if(ble_npl_callout_reset(&sender,ticks?ticks:1)!=0)sending=false;
}
int probe_gatt_rx(uint16_t conn,uint16_t attr,struct ble_gatt_access_ctxt *ctxt,void *arg){
 if(!connected(conn))return BLE_ATT_ERR_INSUFFICIENT_AUTHEN;
 if(sending)return BLE_ATT_ERR_UNLIKELY;
 if(owner!=BLE_HS_CONN_HANDLE_NONE&&owner!=conn)return BLE_ATT_ERR_UNLIKELY;
 owner=conn;uint8_t bytes[512];uint16_t length=0;
 if(ble_hs_mbuf_to_flat(ctxt->om,bytes,sizeof(bytes),&length)||!length)return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
 bool first=receiver.used==0;
 size_t consumed=0;struct probe_frame request;int rc=probe_rx_feed(&receiver,bytes,length,esp_timer_get_time()/1000,&consumed,&request);
 bool timer_failed=false;
 if(rc==0&&first){
  ble_npl_time_t ticks;
  ble_npl_time_ms_to_ticks(5000,&ticks);
  timer_failed=ble_npl_callout_reset(&receive_timeout,ticks?ticks:1)!=0;
 }
 if(rc!=0||consumed!=length)ble_npl_callout_stop(&receive_timeout);
 volatile uint8_t *erase=bytes;for(unsigned i=0;i<sizeof(bytes);i++)erase[i]=0;
 if(timer_failed){probe_rx_reset(&receiver);return BLE_ATT_ERR_INSUFFICIENT_RES;}
 if(rc<0||consumed!=length){probe_rx_reset(&receiver);return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;}
 if(rc==1){
  // A normal status poll can restart notifications without another CCCD write.
  if(event_retry_pending && event_owner==conn)schedule_events(1);
  // Cache a fingerprint rather than retaining request bodies that can carry credentials.
  uint8_t digest[32], key[37];
  if(mbedtls_sha256(receiver.data,receiver.used,digest,0)!=0||
     probe_frame_encode(request.command,request.sequence,0,false,digest,sizeof(digest),key,sizeof(key))!=(int)sizeof(key)){
   probe_rx_reset(&receiver);
   return BLE_ATT_ERR_UNLIKELY;
  }
  int cached=probe_replay_check(&replay,key,sizeof(key));
  if(cached<0){probe_rx_reset(&receiver);return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;}
  if(!cached){
   response_length=probe_dispatch(&request,true,response,sizeof(response));
   if(response_length>=0)probe_replay_commit(&replay,key,sizeof(key));
  }
  probe_rx_reset(&receiver);
  if(response_length<0){response_length=0;probe_replay_reset(&replay);return BLE_ATT_ERR_UNLIKELY;}
  if(subscribed){
   sending=true;send_offset=retries=0;send_started=esp_timer_get_time();
   if(ble_npl_callout_reset(&sender,1)!=0){
    sending=false;
    return BLE_ATT_ERR_INSUFFICIENT_RES;
   }
  }
 }
 return 0;
}
int probe_gatt_tx(uint16_t conn,uint16_t attr,struct ble_gatt_access_ctxt *ctxt,void *arg){
 if(!connected(conn))return BLE_ATT_ERR_INSUFFICIENT_AUTHEN;
 if(owner!=conn)return BLE_ATT_ERR_UNLIKELY;
 return os_mbuf_append(ctxt->om,response,response_length)==0?0:BLE_ATT_ERR_INSUFFICIENT_RES;
}
