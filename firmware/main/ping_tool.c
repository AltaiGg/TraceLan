#include <stdio.h>
#include "ping_tool.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "ping/ping_sock.h"
#include "lwip/inet.h"
static SemaphoreHandle_t lock;
static esp_netif_t *eth;
static esp_ping_handle_t session;
static uint32_t target,sent,received,sum,minimum,maximum;
static unsigned requested,task_id;
static bool running,cancel;
static int state,error;
static int64_t started,duration;
static void update(esp_ping_handle_t h,void *arg){
 uint32_t tx=0,rx=0,ms=0;esp_ping_get_profile(h,ESP_PING_PROF_REQUEST,&tx,sizeof(tx));esp_ping_get_profile(h,ESP_PING_PROF_REPLY,&rx,sizeof(rx));
 esp_ping_get_profile(h,ESP_PING_PROF_TIMEGAP,&ms,sizeof(ms));
 xSemaphoreTake(lock,portMAX_DELAY);
 if(rx>received){sum+=ms;if(!received||ms<minimum)minimum=ms;if(ms>maximum)maximum=ms;}
 sent=tx;received=rx;xSemaphoreGive(lock);
}
static void ended(esp_ping_handle_t h,void *arg){xTaskNotifyGive((TaskHandle_t)arg);}
static void worker(void *arg){
 esp_ping_config_t cfg=ESP_PING_DEFAULT_CONFIG();cfg.target_addr.type=IPADDR_TYPE_V4;cfg.target_addr.u_addr.ip4.addr=target;cfg.count=requested;cfg.interval_ms=1000;cfg.timeout_ms=1000;
 cfg.interface=esp_netif_get_netif_impl_index(eth);
 esp_ping_callbacks_t cb={.on_ping_success=update,.on_ping_timeout=update,.on_ping_end=ended,.cb_args=xTaskGetCurrentTaskHandle()};
 esp_ping_handle_t h=NULL;esp_err_t rc=esp_ping_new_session(&cfg,&cb,&h);
 xSemaphoreTake(lock,portMAX_DELAY);
 if(rc==ESP_OK){session=h;if(!cancel)rc=esp_ping_start(h);}
 bool wait=rc==ESP_OK&&!cancel;
 xSemaphoreGive(lock);
 if(wait)ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
 xSemaphoreTake(lock,portMAX_DELAY);session=NULL;error=rc;state=rc!=ESP_OK?5:cancel?3:2;duration=(esp_timer_get_time()-started)/1000;
 printf("Ping task=%u state=%d sent=%lu received=%lu ms=%lld\n",task_id,state,(unsigned long)sent,(unsigned long)received,duration);xSemaphoreGive(lock);
 if(h){esp_ping_delete_session(h);}
 xSemaphoreTake(lock,portMAX_DELAY);running=false;xSemaphoreGive(lock);
 vTaskDelete(NULL);
}
void ping_tool_init(esp_netif_t *n){eth=n;lock=xSemaphoreCreateMutex();configASSERT(lock);}
bool ping_tool_running(void){xSemaphoreTake(lock,portMAX_DELAY);bool value=running;xSemaphoreGive(lock);return value;}
int ping_tool_start(const uint8_t *ip,unsigned count){
 uint32_t host=((uint32_t)ip[0]<<24)|((uint32_t)ip[1]<<16)|((uint32_t)ip[2]<<8)|ip[3];
 esp_netif_ip_info_t info={0};esp_netif_get_ip_info(eth,&info);
 uint32_t mask=ntohl(info.netmask.addr),network=ntohl(info.ip.addr)&mask;
 if(!count||count>100||ip[0]==0||ip[0]>=224||ip[0]==127||!host||host==0xffffffff||!info.ip.addr||!esp_netif_is_netif_up(eth)||host==(network|~mask))return 1;
 xSemaphoreTake(lock,portMAX_DELAY);if(running){xSemaphoreGive(lock);return 2;}
 target=htonl(host);requested=count;sent=received=sum=minimum=maximum=0;cancel=false;error=0;running=true;state=1;task_id++;if(!task_id)task_id++;started=esp_timer_get_time();duration=0;
 if(xTaskCreate(worker,"ping_tool",4096,NULL,3,NULL)!=pdPASS){running=false;state=5;xSemaphoreGive(lock);return 3;}xSemaphoreGive(lock);return 0;
}
void ping_tool_cancel(void){if(!lock)return;xSemaphoreTake(lock,portMAX_DELAY);if(running){cancel=true;if(session)esp_ping_stop(session);}xSemaphoreGive(lock);}
int ping_tool_json(char *out,int capacity){
 xSemaphoreTake(lock,portMAX_DELAY);
 int n=snprintf(out,capacity,"{\"task\":%u,\"state\":%d,\"total\":%u,\"sent\":%lu,\"received\":%lu,\"loss\":%lu,\"min\":%ld,\"avg\":%ld,\"max\":%ld,\"ms\":%lld,\"error\":%d}",task_id,state,requested,(unsigned long)sent,(unsigned long)received,(unsigned long)(sent?(sent-received)*100/sent:0),received?(long)minimum:-1L,received?(long)(sum/received):-1L,received?(long)maximum:-1L,running?(esp_timer_get_time()-started)/1000:duration,error);
 xSemaphoreGive(lock);return n;
}

unsigned ping_tool_task_id(void){xSemaphoreTake(lock,portMAX_DELAY);unsigned value=task_id;xSemaphoreGive(lock);return value;}
